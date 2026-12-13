"""Annote un desassemblage tdis.py d'un binaire Helios (transputer).

Usage : python3 -I hannot.py <binaire> <fichier.dis> <dossier lib Helios> > annote.dis

- Chaines : les paires "ldc k ; ldpi" sont resolues en adresse + texte.
- Appels de bibliotheque : les souches
      ldl 1 ; ldnl 0 ; ldnl <module> ; ldnl <n> ; gcall
  sont reperees et chaque "call -> souche" recoit "Module.n = nom".
  Le nom vient du fichier .def du module (ordre des symboles) ; un
  decalage par module est applique (OFFSET) : verifie pour Util (0) et
  RmLib (11) sur pa_c.d ; Kernel (0) probable
  (netagent : Configure = 55 pres de "failed to configure link"). Pour les autres modules, nom marque "?".
"""
import re
import sys

MODS = {1: ('Kernel', 'kernel.def'), 2: ('SysLib', 'syslib.def'),
        3: ('ServLib', 'servlib.def'), 4: ('Util', 'util.def'),
        6: ('Posix', 'posix.def'), 7: ('Clib', 'clib.def'),
        24: ('RmLib', 'RmLib.def')}
OFFSET = {1: 0, 4: 0, 24: 11}


def def_syms(path):
    try:
        d = open(path, 'rb').read()
    except OSError:
        return []
    syms = []
    for m in re.finditer(rb'_([A-Za-z]\w*)', d):
        s = m.group(1).decode()
        if s not in syms:
            syms.append(s)
    return syms


def strings(binary):
    d = open(binary, 'rb').read()
    out = {}
    for m in re.finditer(rb'[\x20-\x7e\n]{3,}\x00', d):
        s = m.group()[:-1].decode()
        k = len(s) - len(s.lstrip(' '))
        out[m.start() + k] = s.lstrip(' ')
    return out


def main():
    binary, dis, libdir = sys.argv[1:4]
    lines = open(dis).read().splitlines()
    S = strings(binary)
    syms = {m: def_syms(libdir + '/' + f) for m, (_, f) in MODS.items()}
    addr = [int(l.split()[0], 16) for l in lines]
    ops = [l.split(None, 1)[1] if len(l.split(None, 1)) > 1 else '' for l in lines]
    stub = {}
    for i in range(len(lines) - 4):
        if ops[i] == 'ldl 1' and ops[i + 1] == 'ldnl 0' and ops[i + 4] == 'gcall':
            m1 = re.match(r'ldnl (\d+)', ops[i + 2])
            m2 = re.match(r'ldnl (\d+)', ops[i + 3])
            if m1 and m2:
                stub[addr[i]] = (int(m1.group(1)), int(m2.group(1)))
    for i, l in enumerate(lines):
        note = ''
        if ops[i].startswith('ldpi') and i > 0:
            m = re.match(r'ldc (-?\d+)', ops[i - 1])
            if m and i + 1 < len(lines):
                t = addr[i + 1] + int(m.group(1))
                note = '   ; -> %#x %r' % (t, S.get(t, '')[:70])
        m = re.match(r'call [-+]\d+ -> (0x[0-9a-f]+)', ops[i])
        if m and int(m.group(1), 16) in stub:
            mod, n = stub[int(m.group(1), 16)]
            name, _ = MODS.get(mod, ('mod%d' % mod, ''))
            lst = syms.get(mod, [])
            k = n - OFFSET.get(mod, 0)
            fn = lst[k] if 0 <= k < len(lst) else '?'
            sure = '' if mod in OFFSET else '?'
            note = '   ; %s.%d = %s%s' % (name, n, fn, sure)
        print(l + note)


if __name__ == '__main__':
    main()
