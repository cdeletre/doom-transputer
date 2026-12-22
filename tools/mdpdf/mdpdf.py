"""mdpdf : Markdown (sous-ensemble) -> PDF, bibliotheque standard Python seulement.

Usage : python3 -I mdpdf.py entree.md sortie.pdf

Sous-ensemble : titres #..###, paragraphes, listes (- et 1.) imbriquees,
blocs de code ```, tableaux |..|, **gras**, `code`, liens [texte](url)
(rendus en texte). Polices DejaVu (Sans, Sans Bold, Sans Mono) incorporees
en TrueType simple, encodage WinAnsi (cp1252) : accents francais, guillemets,
tirets. Les caracteres hors cp1252 sont remplaces (voir SUBST).
Licence MIT.
"""
import re
import struct
import sys
import zlib

FONTDIR = '/usr/share/fonts/truetype/dejavu/'
FONTS = {'R': 'DejaVuSans.ttf', 'B': 'DejaVuSans-Bold.ttf', 'M': 'DejaVuSansMono.ttf'}
SUBST = {'→': '->', '←': '<-', '↔': '<->', '≥': '>=',
         '≤': '<=', '≠': '!=', '≈': '~', ' ': ' ',
         ' ': ' ', ' ': ' ', '‑': '-'}

PW, PH = 595.0, 842.0           # A4 en points
ML, MR, MT, MB = 56.0, 56.0, 60.0, 60.0
TW = PW - ML - MR


# ---------------------------------------------------------------- polices
class TTF:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        d = self.data
        n = struct.unpack_from('>H', d, 4)[0]
        self.tab = {}
        for i in range(n):
            tag, _, off, ln = struct.unpack_from('>4sIII', d, 12 + 16 * i)
            self.tab[tag.decode()] = (off, ln)
        o = self.tab['head'][0]
        self.upem = struct.unpack_from('>H', d, o + 18)[0]
        self.bbox = struct.unpack_from('>hhhh', d, o + 36)
        o = self.tab['hhea'][0]
        self.asc, self.desc = struct.unpack_from('>hh', d, o + 4)
        nhm = struct.unpack_from('>H', d, o + 34)[0]
        o = self.tab['hmtx'][0]
        self.adv = [struct.unpack_from('>H', d, o + 4 * i)[0] for i in range(nhm)]
        self.cmap = self._cmap4()
        self.w = {}
        for code in range(32, 256):
            try:
                u = bytes([code]).decode('cp1252')
            except UnicodeDecodeError:
                u = None
            g = self.cmap.get(ord(u), 0) if u else 0
            a = self.adv[min(g, len(self.adv) - 1)]
            self.w[code] = a * 1000.0 / self.upem

    def _cmap4(self):
        d = self.data
        o = self.tab['cmap'][0]
        n = struct.unpack_from('>H', d, o + 2)[0]
        sub = None
        for i in range(n):
            pid, eid, off = struct.unpack_from('>HHI', d, o + 4 + 8 * i)
            if pid == 3 and eid == 1:
                sub = o + off
        m = {}
        segx2 = struct.unpack_from('>H', d, sub + 6)[0]
        seg = segx2 // 2
        ends = sub + 14
        starts = ends + segx2 + 2
        deltas = starts + segx2
        ranges = deltas + segx2
        for i in range(seg):
            end = struct.unpack_from('>H', d, ends + 2 * i)[0]
            st = struct.unpack_from('>H', d, starts + 2 * i)[0]
            dl = struct.unpack_from('>h', d, deltas + 2 * i)[0]
            ro = struct.unpack_from('>H', d, ranges + 2 * i)[0]
            for c in range(st, min(end, 0xfffe) + 1):
                if ro == 0:
                    g = (c + dl) & 0xffff
                else:
                    a = ranges + 2 * i + ro + 2 * (c - st)
                    g = struct.unpack_from('>H', d, a)[0]
                    if g:
                        g = (g + dl) & 0xffff
                m[c] = g
        return m

    def width(self, s, size):
        return sum(self.w.get(b, 500) for b in enc(s)) * size / 1000.0


def enc(s):
    for k, v in SUBST.items():
        s = s.replace(k, v)
    return s.encode('cp1252', 'replace')


# ---------------------------------------------------------------- mise en page
class Doc:
    def __init__(self):
        self.f = {k: TTF(FONTDIR + v) for k, v in FONTS.items()}
        self.pages = []
        self.new_page()

    def new_page(self):
        self.ops = []
        self.pages.append(self.ops)
        self.y = PH - MT

    def need(self, h):
        if self.y - h < MB:
            self.new_page()

    def text(self, x, y, s, font, size):
        b = enc(s).replace(b'\\', b'\\\\').replace(b'(', b'\\(').replace(b')', b'\\)')
        self.ops.append(b'BT /F%s %.2f Tf %.2f %.2f Td (' % (font.encode(), size, x, y) + b + b') Tj ET')

    def rect(self, x, y, w, h, gray):
        self.ops.append(b'%.3f g %.2f %.2f %.2f %.2f re f 0 g' % (gray, x, y, w, h))

    def line(self, x1, y1, x2, y2, wd=0.5):
        self.ops.append(b'%.2f w %.2f %.2f m %.2f %.2f l S' % (wd, x1, y1, x2, y2))

    # découpe d'un texte riche en mots (texte, police)
    def runs(self, s, base='R'):
        s = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', s)
        out = []
        for part in re.split(r'(`[^`]+`|\*\*[^*]+\*\*)', s):
            if not part:
                continue
            if part.startswith('`') and part.endswith('`') and len(part) > 1:
                out.append((part[1:-1], 'M'))
            elif part.startswith('**') and part.endswith('**') and len(part) > 4:
                inner = part[2:-2]
                for p2 in re.split(r'(`[^`]+`)', inner):
                    if p2.startswith('`') and len(p2) > 1:
                        out.append((p2[1:-1], 'M'))
                    elif p2:
                        out.append((p2, 'B'))
            else:
                out.append((part, base))
        return out

    def wrap(self, runs, width, size):
        """Retourne une liste de lignes ; ligne = liste (x, mot, police)."""
        words = []
        for txt, fn in runs:
            for tok in re.findall(r'\s+|[^\s]+', txt):
                words.append((tok, fn))
        lines, cur, x = [], [], 0.0
        for tok, fn in words:
            sz = size * (0.92 if fn == 'M' else 1)
            if tok.isspace():
                if cur:
                    x += self.f[fn].width(' ', sz)
                continue
            w = self.f[fn].width(tok, sz)
            if cur and x + w > width:
                lines.append(cur)
                cur, x = [], 0.0
            if not cur and w > width:  # mot trop long : coupe dure
                while self.f[fn].width(tok, sz) > width and len(tok) > 1:
                    k = len(tok)
                    while k > 1 and self.f[fn].width(tok[:k], sz) > width:
                        k -= 1
                    lines.append([(0.0, tok[:k], fn, sz)])
                    tok = tok[k:]
                w = self.f[fn].width(tok, sz)
            cur.append((x, tok, fn, sz))
            x += w
        if cur:
            lines.append(cur)
        return lines

    def para(self, s, x0=ML, width=TW, size=10, base='R', lead=1.35, gap=4, bullet=None):
        lines = self.wrap(self.runs(s, base), width, size)
        lh = size * lead
        for i, ln in enumerate(lines):
            self.need(lh)
            self.y -= lh
            if i == 0 and bullet:
                self.text(x0 - self.f['R'].width(bullet + ' ', size), self.y, bullet, 'R', size)
            for x, tok, fn, sz in ln:
                self.text(x0 + x, self.y, tok, fn, sz)
        self.y -= gap

    def heading(self, s, level):
        size = {1: 18, 2: 14, 3: 12, 4: 11}.get(level, 11)
        self.need(size * 3)
        self.y -= size * 0.6
        self.para(s, size=size, base='B', gap=size * 0.35)
        if level <= 2:
            self.line(ML, self.y + size * 0.15, PW - MR, self.y + size * 0.15, 0.6 if level == 1 else 0.3)
            self.y -= 4

    def code(self, lines):
        size, lh = 8.5, 8.5 * 1.3
        for raw in lines:
            chunks = [raw[i:i + 95] for i in range(0, max(len(raw), 1), 95)] or ['']
            for c in chunks:
                self.need(lh)
                self.rect(ML, self.y - lh - 2, TW, lh, 0.93)
                self.y -= lh
                self.text(ML + 6, self.y, c, 'M', size)
        self.y -= 8

    def table(self, rows):
        size, pad = 8.5, 3.0
        ncol = max(len(r) for r in rows)
        rows = [r + [''] * (ncol - len(r)) for r in rows]
        nat = [max(self.f['B' if ri == 0 else 'R'].width(re.sub(r'[`*]', '', r[c]), size)
                   for ri, r in enumerate(rows)) + 2 * pad
               for c in range(ncol)]
        tot = sum(nat)
        if tot <= TW:
            cw = nat
        else:
            mn = [min(n, 60.0) for n in nat]
            rest = TW - sum(mn)
            extra = [n - m for n, m in zip(nat, mn)]
            se = sum(extra) or 1
            cw = [m + rest * e / se for m, e in zip(mn, extra)]
        lh = size * 1.3
        for ri, r in enumerate(rows):
            cells = [self.wrap(self.runs(c, 'B' if ri == 0 else 'R'), cw[i] - 2 * pad, size)
                     for i, c in enumerate(r)]
            h = max(len(c) for c in cells) * lh + 2 * pad
            if self.y - h < MB:
                self.new_page()
            top = self.y
            if ri == 0:
                self.rect(ML, top - h, sum(cw), h, 0.88)
            x = ML
            for i, c in enumerate(cells):
                yy = top - pad
                for ln in c:
                    yy -= lh
                    for xx, tok, fn, sz in ln:
                        self.text(x + pad + xx, yy + 2, tok, fn, sz)
                x += cw[i]
            self.line(ML, top - h, ML + sum(cw), top - h, 0.3)
            if ri == 0:
                self.line(ML, top, ML + sum(cw), top, 0.3)
            x = ML
            for i in range(ncol + 1):
                self.line(x, top, x, top - h, 0.3)
                if i < ncol:
                    x += cw[i]
            self.y = top - h
        self.y -= 8

    # ------------------------------------------------------------ sortie
    def save(self, path, title):
        objs = []

        def add(b):
            objs.append(b)
            return len(objs)

        fids = {}
        for k, t in self.f.items():
            ff = zlib.compress(t.data, 9)
            fo = add(b'<< /Length %d /Length1 %d /Filter /FlateDecode >>\nstream\n' % (len(ff), len(t.data))
                     + ff + b'\nendstream')
            sc = 1000.0 / t.upem
            name = FONTS[k][:-4].replace('-', '')
            fd = add(('<< /Type /FontDescriptor /FontName /%s /Flags 32 /FontBBox [%d %d %d %d] '
                      '/ItalicAngle 0 /Ascent %d /Descent %d /CapHeight %d /StemV 80 /FontFile2 %d 0 R >>'
                      % (name, t.bbox[0] * sc, t.bbox[1] * sc, t.bbox[2] * sc, t.bbox[3] * sc,
                         t.asc * sc, t.desc * sc, t.asc * sc, fo)).encode())
            ws = ' '.join('%d' % round(t.w[c]) for c in range(32, 256))
            fids[k] = add(('<< /Type /Font /Subtype /TrueType /BaseFont /%s /FirstChar 32 /LastChar 255 '
                           '/Widths [%s] /Encoding /WinAnsiEncoding /FontDescriptor %d 0 R >>'
                           % (name, ws, fd)).encode())
        res = ('<< /Font << %s >> >>' % ' '.join('/F%s %d 0 R' % (k, v) for k, v in fids.items())).encode()
        pages_id = len(objs) + 1 + 2 * len(self.pages)
        kids = []
        npg = len(self.pages)
        for i, ops in enumerate(self.pages):
            foot = enc('%s  —  page %d / %d' % (title, i + 1, npg))
            fw = self.f['R'].width(foot.decode('cp1252'), 8)
            ops = ops + [b'0.4 g BT /FR 8 Tf %.2f %.2f Td (' % ((PW - fw) / 2, MB - 30)
                         + foot.replace(b'(', b'\\(').replace(b')', b'\\)') + b') Tj ET 0 g']
            c = zlib.compress(b'\n'.join(ops), 9)
            co = add(b'<< /Length %d /Filter /FlateDecode >>\nstream\n' % len(c) + c + b'\nendstream')
            kids.append(add(b'<< /Type /Page /Parent %d 0 R /MediaBox [0 0 595 842] /Resources %s /Contents %d 0 R >>'
                            % (pages_id, res, co)))
        assert add(b'<< /Type /Pages /Kids [%s] /Count %d >>'
                   % (b' '.join(b'%d 0 R' % k for k in kids), len(kids))) == pages_id
        t16 = '﻿' + title
        info = add(b'<< /Title <' + t16.encode('utf-16-be').hex().encode() + b'> /Producer (mdpdf) >>')
        cat = add(b'<< /Type /Catalog /Pages %d 0 R >>' % pages_id)
        out = bytearray(b'%PDF-1.4\n%\xe2\xe3\xcf\xd3\n')
        offs = []
        for i, o in enumerate(objs):
            offs.append(len(out))
            out += b'%d 0 obj\n' % (i + 1) + o + b'\nendobj\n'
        x = len(out)
        out += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1)
        for o in offs:
            out += b'%010d 00000 n \n' % o
        out += b'trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (
            len(objs) + 1, cat, info, x)
        open(path, 'wb').write(out)


# ---------------------------------------------------------------- Markdown
def render(md, doc):
    lines = md.split('\n')
    i = 0
    para = []

    def flush():
        if para:
            doc.para(' '.join(s.strip() for s in para))
            para.clear()

    while i < len(lines):
        ln = lines[i]
        if ln.startswith('```'):
            flush()
            j = i + 1
            block = []
            while j < len(lines) and not lines[j].startswith('```'):
                block.append(lines[j])
                j += 1
            doc.code(block)
            i = j + 1
            continue
        m = re.match(r'(#{1,4})\s+(.*)', ln)
        if m:
            flush()
            doc.heading(m.group(2), len(m.group(1)))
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
            doc.table(rows)
            continue
        m = re.match(r'(\s*)([-*]|\d+\.)\s+(.*)', ln)
        if m:
            flush()
            ind = len(m.group(1)) // 2
            text = m.group(3)
            j = i + 1
            while j < len(lines) and lines[j].strip() and not re.match(r'\s*([-*]|\d+\.)\s+', lines[j]) \
                    and lines[j].startswith(' ') and not lines[j].lstrip().startswith(('|', '```')):
                text += ' ' + lines[j].strip()
                j += 1
            mark = '•' if m.group(2) in '-*' else m.group(2)
            x0 = ML + 16 + 16 * ind
            doc.para(text, x0=x0, width=TW - (x0 - ML), gap=2, bullet=mark)
            i = j
            continue
        if not ln.strip():
            flush()
            i += 1
            continue
        para.append(ln)
        i += 1
    flush()


def main():
    src, dst = sys.argv[1], sys.argv[2]
    md = open(src, encoding='utf-8').read()
    m = re.search(r'^#\s+(.*)$', md, re.M)
    title = m.group(1) if m else src
    doc = Doc()
    render(md, doc)
    doc.save(dst, title)


if __name__ == '__main__':
    main()
