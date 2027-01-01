#!/usr/bin/env python3
"""pcprof.py -- profil par fonction d'un programme Helios sous l'emulateur t4.

  python3 -I pcprof.py binaire prefixe.N.pc prefixe.N.mem [nombre] [base.pc]

base.pc (instantane plus ancien, T4PCPROFSNAP) : ne compte que les cycles
passes depuis cet instantane.

t4 (T4PCPROF=prefixe) ecrit les cycles de chaque adresse de code (.pc) et une
copie de la memoire (.mem). Helios C place devant chaque fonction le mot
0x60f360f3, un mot, puis le nom : on en tire la table des fonctions, et on
retrouve ou le programme est charge en cherchant son code dans la memoire.
"""
import struct, sys
from collections import defaultdict

def fonctions(img):
    f, i = [], img.find(b'\xf3\x60\xf3\x60')
    while i >= 0:
        if i % 4 == 0:
            j = img.find(b'\0', i + 8)
            nom = img[i + 8:j]
            if 0 < len(nom) < 64 and all(32 < c < 127 for c in nom):
                f.append((i, nom.decode()))
        i = img.find(b'\xf3\x60\xf3\x60', i + 1)
    return f

def main():
    bin_, pc, memf = sys.argv[1:4]
    n = int(sys.argv[4]) if len(sys.argv) > 4 else 40
    base_pc = {}
    if len(sys.argv) > 5:
        for ligne in open(sys.argv[5]):
            a, c = ligne.split()
            base_pc[int(a, 16)] = int(c)
    img, mem = open(bin_, 'rb').read(), open(memf, 'rb').read()
    fn = fonctions(img)
    # un morceau de code du milieu du binaire, assez long pour etre unique
    o = fn[len(fn) // 2][0]
    k = mem.find(img[o:o + 256])
    if k < 0 or mem.find(img[o:o + 256], k + 1) >= 0:
        sys.exit('programme introuvable (ou en double) dans la memoire')
    base = k - o
    tot, par = 0, defaultdict(int)
    starts = [a for a, _ in fn]
    import bisect
    for ligne in open(pc):
        a, c = ligne.split()
        a, c = int(a, 16), int(c)
        c -= base_pc.get(a, 0)
        tot += c
        r = a - base
        if 0 <= r < len(img):
            i = bisect.bisect_right(starts, r) - 1
            par[fn[i][1] if i >= 0 else '(debut)'] += c
        else:
            par['(hors programme : noyau, bibliotheques)'] += c
    print(f'charge a 0x{base & 0xffffffff:08X} (memoire), {len(fn)} fonctions, {tot:,} cycles')
    for nom, c in sorted(par.items(), key=lambda x: -x[1])[:n]:
        print(f'{100 * c / tot:6.2f} %  {c:14,}  {nom}')

main()
