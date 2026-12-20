# DOOM3X10 : 3 grappes de 10, 3 maitres T805 en chaine USER1 - M1 - M2 - M3 - USER2,
# GDS-II, noeuds 30 et 31 en pont entre les grappes.
# Usage : python3 gen_doom3x10.py > doom3x10.dsc  (voir notes §18.25, §18.31)
# 2026-12-20, cablage de Duncan : liaisons paires en une seule chaine
# 5-6-7-8-9-0-1-2-3-4 (9 L2 -> 0 L0) ; pont sur le noeud 5 L0.
import sys
HOST, M, GDS = 10000, [1100, 1200, 1300], 1400
links = []
def L(pa, la, pb, lb): links.append((pa, la, pb, lb))
def grappe(b):
    B = 10 * b
    for i in range(4): L(B+i, 2, B+i+1, 0)            # haut : chaine 0-1-2-3-4
    for i in range(4): L(B+5+i, 2, B+6+i, 0)          # bas : chaine 5-6-7-8-9
    L(B+9, 2, B, 0)                                   # 9 -> 0 : 5-...-9-0-...-4
    ring = [0]; c = 0                                 # 0-5-4-9-3-8-2-7-1-6
    for k in range(5):
        ring.append(5 + c); c = (c - 1) % 5
        if k < 4: ring.append(c)
    for k in range(10): L(B+ring[k], 3, B+ring[(k+1) % 10], 1)   # anneau impair
USER2 = 1
L(HOST, 0, M[0], 0)                                   # USER1
if USER2: L(HOST + 2, 0, M[2], 0)                     # USER2 (hote 10002)
for b in range(3): grappe(b)
for b in range(3): L(10*b+4, 2, M[b], 2)              # grappe -> maitre
L(M[0], 1, M[1], 1); L(M[1], 3, M[2], 1)              # chaine des maitres
L(M[0], 3, GDS, 1); L(M[1], 0, GDS, 0); L(M[2], 3, GDS, 3)
L(5, 0, 30, 0); L(15, 0, 30, 2); L(25, 0, 31, 0); L(30, 1, 31, 1)   # pont
use = {}
for pa, la, pb, lb in links:
    for p, l in ((pa, la), (pb, lb)):
        if p in (HOST, HOST + 2): continue
        assert (p, l) not in use, (p, l); use[(p, l)] = 1
    if HOST not in (pa, pb) and HOST + 2 not in (pa, pb): assert la % 2 == lb % 2, (pa, la, pb, lb)
for p in range(30): assert all((p, l) in use for l in range(4)), p
procs = [HOST] + ([HOST + 2] if USER2 else []) + list(range(32)) + M + [GDS]
out = ['DOOM : USER1 (10000) - 1100 - 1200 - 1300 - USER2 (10002), 3 grappes de 10, GDS-II',
       'chaine 5..9-0..4, ponts 30-31 sur 5/15/25 ; liens exacts (-x) ; 2026-12-20']
out += ['PROCESSOR %d %d' % (i, p) for i, p in enumerate(procs)]
out += ['LINK %d %d, %d %d' % l for l in links]
sys.stdout.write('\r\n'.join(out) + '\r\n')
