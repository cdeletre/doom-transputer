# Genere DOOM3X8.DSC : 3 blocs de 8 noeuds (motif de l'annexe 2 de Duncan),
# Usage : python3 gen_doom3x8.py > doom3x8.dsc  (voir notes §18.24)
# 3 maitres T805 (1100, 1200, 1300) et la GDS-II (1400).
import sys
HOST, M, GDS = 10000, [1100, 1200, 1300], 1400
links = []          # (pa, la, pb, lb, commentaire)
def L(pa, la, pb, lb, c=''): links.append((pa, la, pb, lb, c))
# bloc de Duncan (annexe 2, bloc 1) : chaines L2->L0, anneau L1/L3
def bloc(b):
    B = 8 * b
    for r in (0, 4):                       # chaines 0-1-2-3 et 4-5-6-7
        for i in range(3):
            L(B+r+i, 2, B+r+i+1, 0)
    anneau = [0, 4, 3, 7, 2, 6, 1, 5]      # L3 -> L1 du suivant
    for k in range(8):
        L(B+anneau[k], 3, B+anneau[(k+1) % 8], 1)
L(HOST, 0, 0, 0, 'hote')
for b in range(3): bloc(b)
L(4, 0, 8, 0); L(12, 0, 16, 0); L(20, 0, 7, 2)   # anneau des blocs
L(15, 2, 23, 2)                                   # liaison de secours
for b in range(3): L(8*b+3, 2, M[b], 2)            # bloc -> maitre
L(M[0], 1, M[1], 1); L(M[1], 0, M[2], 0); L(M[2], 3, M[0], 3)  # anneau des maitres
L(M[0], 0, GDS, 0); L(M[1], 3, GDS, 1); L(M[2], 1, GDS, 3)     # maitres -> GDS
procs = [HOST] + list(range(24)) + M + [GDS]
# controles : parite, liens uniques
use = {}
for pa, la, pb, lb, c in links:
    for p, l in ((pa, la), (pb, lb)):
        if p == HOST: continue
        assert (p, l) not in use, (p, l); use[(p, l)] = 1
    if HOST not in (pa, pb): assert la % 2 == lb % 2, (pa, la, pb, lb)
for p in range(24): assert all((p, l) in use for l in range(4)), p
out = ['DOOM : 3 blocs de 8 noeuds, 3 maitres T805 (1100-1300), GDS-II (1400)',
       'liens physiques exacts (ncmcfg -x) ; version 1, 2026-12-16']
out += ['PROCESSOR %d %d' % (i, p) for i, p in enumerate(procs)]
out += ['LINK %d %d, %d %d' % (pa, la, pb, lb) for pa, la, pb, lb, c in links]
sys.stdout.write('\r\n'.join(out) + '\r\n')
print(len(links), 'liens', file=sys.stderr)
