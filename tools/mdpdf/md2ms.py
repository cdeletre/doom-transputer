"""md2ms : Markdown (sous-ensemble) -> groff ms, pour sortir du PostScript.

Usage : python3 -I md2ms.py entree.md > sortie.ms
        groff -Kutf8 -t -Tps -dpaper=a4 -P-pa4 sortie.ms > sortie.ps
(aucun paquet de macros : les macros utiles sont definies en tete du fichier)

Meme sous-ensemble que mdpdf.py : titres, paragraphes, listes imbriquees,
blocs de code, tableaux (tbl), **gras**, `code`, liens rendus en texte.
Licence MIT.
"""
import re
import sys

TITLE = ''
LL = 6.3  # longueur de ligne en pouces (A4 avec marges de 1 pouce)


def esc(s):
    s = s.replace('\\', '\\e')
    return s


def inline(s):
    s = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', s)
    out = []
    for part in re.split(r'(`[^`]+`|\*\*[^*]+\*\*)', s):
        if not part:
            continue
        if part.startswith('`') and part.endswith('`') and len(part) > 1:
            out.append('\\f(CW' + esc(part[1:-1]) + '\\fP')
        elif part.startswith('**') and part.endswith('**') and len(part) > 4:
            inner = re.sub(r'`([^`]+)`', lambda m: '\\f(CB' + esc(m.group(1)) + '\\fB', part[2:-2])
            inner = esc_keep(inner)
            out.append('\\fB' + inner + '\\fP')
        else:
            out.append(esc(part))
    return ''.join(out)


def esc_keep(s):
    # echappe les \ qui ne sont pas des sequences \f deja produites
    return re.sub(r'\\(?!f\(C[WB]|fB|fP)', r'\\e', s)


def line(s):
    s = s.strip()
    if s.startswith(('.', "'")):
        s = '\\&' + s
    return s


def table(rows):
    ncol = max(len(r) for r in rows)
    rows = [r + [''] * (ncol - len(r)) for r in rows]
    nat = [max(len(re.sub(r'[`*]', '', r[c])) for r in rows) + 2 for c in range(ncol)]
    tot = float(sum(nat))
    avail = LL - 0.3 * ncol
    if tot * 0.075 <= avail:
        w = [n * 0.075 for n in nat]
    else:
        mn = [min(n * 0.075, 0.9) for n in nat]
        rest = avail - sum(mn)
        extra = [n * 0.075 - m for n, m in zip(nat, mn)]
        se = sum(extra) or 1
        w = [m + rest * e / se for m, e in zip(mn, extra)]
    o = ['.TS', 'allbox tab(\x07);']
    o.append(' '.join('lbw(%.2fi)' % x for x in w))
    o.append(' '.join('lw(%.2fi)' % x for x in w) + '.')
    for r in rows:
        o.append('\x07'.join('T{\n.ps -1\n.vs -1\n' + line(inline(c)) + '\nT}' for c in r))
    o.append('.TE')
    return o


def convert(md):
    lines = md.split('\n')
    out = [r""".\" macros minimales (pas de paquet ms necessaire)
.po 1i
.ll %(ll).2fi
.lt %(ll).2fi
.nh
.ps 10
.vs 12.5p
.nr ri 0
.de hd
'sp 0.8i
..
.de fo
'sp 0.35i
.ps 8
.tl |%(title)s||page %%|
.ps 10
'bp
..
.wh 0 hd
.wh -0.9i fo
.de LP
.sp 0.4v
.in \\n[ri]u
.ft R
.fi
..
.de IP
.sp 0.15v
.in \\n[ri]u+3n
.ti -3n
\&\\$1\h'|3n'\c
..
.de RS
.nr ri +3n
..
.de RE
.nr ri -3n
..
.de SH
.sp 0.9v
.ne 5v
.nr ri 0
.in 0
.ft B
..
.de DS
.sp 0.3v
.in \\n[ri]u+2n
.nf
..
.de DE
.fi
.in \\n[ri]u
.sp 0.3v
..
""" % {'ll': LL, 'title': TITLE}]
    i = 0
    para = []
    first_title = True
    depth = 0

    def flush():
        if para:
            out.append('.LP')
            out.extend(line(inline(p)) for p in para)
            para.clear()

    def set_depth(d):
        nonlocal depth
        while depth < d:
            out.append('.RS')
            depth += 1
        while depth > d:
            out.append('.RE')
            depth -= 1

    while i < len(lines):
        ln = lines[i]
        is_item = re.match(r'(\s*)([-*]|\d+\.)\s+(.*)', ln)
        if not is_item and ln.strip() and not ln.startswith(' '):
            set_depth(0)
        if ln.startswith('```'):
            flush()
            j = i + 1
            out += ['.DS L', '.ft CW', '.ps -1', '.vs -1', '.nf']
            while j < len(lines) and not lines[j].startswith('```'):
                out.append('\\&' + esc(lines[j]))
                j += 1
            out += ['.ps', '.vs', '.ft', '.DE']
            i = j + 1
            continue
        m = re.match(r'(#{1,4})\s+(.*)', ln)
        if m:
            flush()
            set_depth(0)
            lvl = len(m.group(1))
            if lvl == 1 and first_title:
                out += ['.ad c', '.ft B', '.ps 16', '.vs 19p', line(inline(m.group(2))), '.br', '.ad b', '.ft R', '.ps 10', '.vs 12.5p', '.sp 1v']
                first_title = False
            else:
                size = {1: 14, 2: 13, 3: 11, 4: 10}[lvl]
                out += ['.SH', '.ps %d' % size, line(inline(m.group(2))), '.ps 10', '.ft R', '.br', '.sp 0.2v']
            i += 1
            continue
        if ln.lstrip().startswith('|'):
            flush()
            rows = []
            while i < len(lines) and lines[i].lstrip().startswith('|'):
                cells = [c.strip() for c in lines[i].strip().strip('|').split('|')]
                if not all(re.fullmatch(r':?-+:?', c) for c in cells if c):
                    rows.append(cells)
                i += 1
            out += ['.sp 0.3v'] + table(rows) + ['.sp 0.3v']
            continue
        if is_item:
            flush()
            ind = len(is_item.group(1)) // 2
            text = is_item.group(3)
            j = i + 1
            while j < len(lines) and lines[j].strip() and not re.match(r'\s*([-*]|\d+\.)\s+', lines[j]) \
                    and lines[j].startswith(' ') and not lines[j].lstrip().startswith(('|', '```')):
                text += ' ' + lines[j].strip()
                j += 1
            set_depth(ind)
            mark = '\\(bu' if is_item.group(2) in '-*' else is_item.group(2)
            out += ['.IP "%s" 3n' % mark, line(inline(text))]
            i = j
            continue
        if not ln.strip():
            flush()
            i += 1
            continue
        para.append(ln)
        i += 1
    flush()
    set_depth(0)
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    src = open(sys.argv[1], encoding='utf-8').read()
    m = re.search(r'^#\s+(.*)$', src, re.M)
    TITLE = re.sub(r'[`*|]', '', m.group(1)) if m else ''
    sys.stdout.write(convert(src))
