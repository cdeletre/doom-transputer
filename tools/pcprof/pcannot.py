#!/usr/bin/env python3
"""pcannot.py binaire prefixe.N.pc prefixe.N.mem fonction : desassemble la
fonction avec les cycles de chaque instruction (profil de t4, T4PCPROF)."""
import subprocess, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bin_, pc, memf, nom = sys.argv[1:5]
img, mem = open(bin_, 'rb').read(), open(memf, 'rb').read()
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pcprof.py')).read().split('def main')[0])
fn = fonctions(img)
o = fn[len(fn) // 2][0]
base = mem.find(img[o:o + 256]) - o
i = [k for k, (a, n) in enumerate(fn) if n == nom][0]
deb, fin = fn[i][0], fn[i + 1][0] if i + 1 < len(fn) else len(img)
cyc = {}
for l in open(pc):
    a, c = l.split(); r = int(a, 16) - base
    if deb <= r < fin: cyc[r] = int(c)
tot = sum(cyc.values())
# tdis.py: tools/tdis of RetroTransputers/Parsytec-Transputers-Tools (TDIS=path)
tdis = os.environ.get('TDIS') or os.path.join(os.path.expanduser('~'), 'Parsytec-Transputers-Tools', 'tools', 'tdis', 'tdis.py')
out = subprocess.run([sys.executable, '-I', tdis, bin_, hex(deb), hex(fin)], capture_output=True, text=True).stdout
print(f'{nom} : {tot:,} cycles (par mot de 4 octets : sur la 1re instruction du mot)')
vu = set()
for l in out.splitlines():
    try: a = int(l.split()[0], 16)
    except (ValueError, IndexError): print(l); continue
    w = a & ~3
    c = cyc.get(w - (base & 3) if False else w, 0) if w not in vu else 0
    vu.add(w)
    print(f'{100*c/tot if tot else 0:5.1f}% {c:12,}  {l}' if c else f'{"":19}{l}')
