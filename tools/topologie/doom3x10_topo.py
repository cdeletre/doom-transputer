#!/usr/bin/env python3
"""Schema de topologie de DOOM3X10.DSC, style INMOS (boites carrees,
numero de lien physique au bout de chaque fil), en PDF A3 paysage.

    python3 -I -B doom3x10_topo.py DOOM3X10.DSC doom3x10-topologie.pdf

Verifie que les fils dessines sont exactement les LINK du .dsc.
Bibliotheque standard seulement ; polices et TTF de tools/mdpdf/mdpdf.py.
Unites du dessin : millimetres, y vers le haut.
"""
import os
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "mdpdf"))
import mdpdf  # noqa: E402

MM = 72 / 25.4
PW, PH = 420 * MM, 297 * MM          # A3 paysage
OX, OY = 12.0, 174.0                 # origine du dessin sur la page (mm)

S = 5.0            # demi-cote d'une boite de noeud
DX, DY = 20.0, 30.0
XC = [20.0, 142.0, 264.0]   # noeud 0 de chaque grappe
YM, YG = 40.0, 78.0         # rangee des maitres, de la GDS
BLEU = (0.05, 0.25, 0.80)
ROUGE = (0.80, 0.08, 0.08)
GRIS = (0.45, 0.45, 0.45)
NOIR = (0, 0, 0)


class Page:
    def __init__(self):
        self.f = {k: mdpdf.TTF(mdpdf.FONTDIR + v) for k, v in mdpdf.FONTS.items()}
        self.ops = []

    @staticmethod
    def pt(x, y):
        return (x + OX) * MM, (y + OY) * MM

    def poly(self, pts, coul=NOIR, wd=0.8, pointille=False):
        d = b"[1.5 1.5] 0 d " if pointille else b""
        s = b"%.3f %.3f %.3f RG %.2f w " % (*coul, wd) + d
        for i, (x, y) in enumerate(pts):
            px, py = self.pt(x, y)
            s += b"%.2f %.2f %s " % (px, py, b"m" if i == 0 else b"l")
        self.ops.append(s + b"S [] 0 d 0 0 0 RG")

    def boite(self, x, y, w, h, gris=1.0):
        px, py = self.pt(x - w / 2, y - h / 2)
        self.ops.append(b"%.3f g %.2f %.2f %.2f %.2f re B 0 g 0.9 w"
                        % (gris, px, py, w * MM, h * MM))

    def texte(self, x, y, runs, taille, centre=True):
        """runs : liste de (texte, police 'R'/'B', couleur)."""
        if isinstance(runs, str):
            runs = [(runs, "R", NOIR)]
        lg = sum(self.f[f].width(t, taille) for t, f, _ in runs)
        px, py = self.pt(x, y)
        if centre:
            px -= lg / 2
        for t, f, c in runs:
            b = mdpdf.enc(t).replace(b"\\", b"\\\\").replace(
                b"(", b"\\(").replace(b")", b"\\)")
            self.ops.append(b"%.3f %.3f %.3f rg BT /F%s %.2f Tf %.2f %.2f Td ("
                            % (*c, f.encode(), taille, px, py) + b + b") Tj ET 0 g")
            px += self.f[f].width(t, taille)

    def enregistre(self, chemin, titre):
        objs = []

        def add(b):
            objs.append(b)
            return len(objs)

        fids = {}
        for k, t in self.f.items():
            ff = zlib.compress(t.data, 9)
            fo = add(b"<< /Length %d /Length1 %d /Filter /FlateDecode >>\nstream\n"
                     % (len(ff), len(t.data)) + ff + b"\nendstream")
            sc = 1000.0 / t.upem
            nom = mdpdf.FONTS[k][:-4].replace("-", "")
            fd = add(("<< /Type /FontDescriptor /FontName /%s /Flags 32 "
                      "/FontBBox [%d %d %d %d] /ItalicAngle 0 /Ascent %d "
                      "/Descent %d /CapHeight %d /StemV 80 /FontFile2 %d 0 R >>"
                      % (nom, t.bbox[0] * sc, t.bbox[1] * sc, t.bbox[2] * sc,
                         t.bbox[3] * sc, t.asc * sc, t.desc * sc, t.asc * sc,
                         fo)).encode())
            ws = " ".join("%d" % round(t.w[c]) for c in range(32, 256))
            fids[k] = add(("<< /Type /Font /Subtype /TrueType /BaseFont /%s "
                           "/FirstChar 32 /LastChar 255 /Widths [%s] "
                           "/Encoding /WinAnsiEncoding /FontDescriptor %d 0 R >>"
                           % (nom, ws, fd)).encode())
        res = ("<< /Font << %s >> >>" % " ".join(
            "/F%s %d 0 R" % (k, v) for k, v in fids.items())).encode()
        c = zlib.compress(b"\n".join(self.ops), 9)
        co = add(b"<< /Length %d /Filter /FlateDecode >>\nstream\n" % len(c)
                 + c + b"\nendstream")
        pages_id = len(objs) + 2
        pg = add(b"<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %.2f %.2f] "
                 b"/Resources %s /Contents %d 0 R >>"
                 % (pages_id, PW, PH, res, co))
        assert add(b"<< /Type /Pages /Kids [%d 0 R] /Count 1 >>" % pg) == pages_id
        t16 = "﻿" + titre
        info = add(b"<< /Title <" + t16.encode("utf-16-be").hex().encode()
                   + b"> /Producer (doom3x10_topo) >>")
        cat = add(b"<< /Type /Catalog /Pages %d 0 R >>" % pages_id)
        out = bytearray(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
        offs = []
        for i, o in enumerate(objs):
            offs.append(len(out))
            out += b"%d 0 obj\n" % (i + 1) + o + b"\nendobj\n"
        x = len(out)
        out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
        for o in offs:
            out += b"%010d 00000 n \n" % o
        out += (b"trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R >>\n"
                b"startxref\n%d\n%%%%EOF\n" % (len(objs) + 1, cat, info, x))
        open(chemin, "wb").write(out)


P = Page()
pts = {}      # (noeud, lien) -> (x, y, cote)
fils = []     # (a, la, b, lb)


def boite(x, y, lignes, w=2 * S, h=2 * S, gris=1.0):
    P.boite(x, y, w, h, gris)
    n = len(lignes)
    for i, l in enumerate(lignes):
        taille = 9 if i == 0 else 6
        yy = y + (n - 1) * 1.7 - i * 3.6 - (1.1 if i == 0 else 0.8)
        P.texte(x, yy, [(l, "B" if i == 0 else "R", NOIR)], taille)


def attache(n, l, x, y, cote):
    assert (n, l) not in pts, (n, l)
    pts[(n, l)] = (x, y, cote)


def etiquette(n, l, coul):
    x, y, c = pts[(n, l)]
    dx, dy = {"G": (-1.9, 0.9), "D": (1.9, 0.9), "H": (1.6, 1.0),
              "B": (1.6, -3.0)}[c]
    P.texte(x + dx, y + dy, [(str(l), "B", coul)], 7)


def fil(a, la, b, lb, chemin=()):
    assert la % 2 == lb % 2, (a, la, b, lb)
    coul = BLEU if la % 2 == 0 else ROUGE
    P.poly([pts[(a, la)][:2], *chemin, pts[(b, lb)][:2]], coul)
    etiquette(a, la, coul)
    etiquette(b, lb, coul)
    fils.append((a, la, b, lb))


def libre(n, l, long=4.0):
    x, y, c = pts[(n, l)]
    vx, vy = {"G": (-1, 0), "D": (1, 0), "H": (0, 1), "B": (0, -1)}[c]
    P.poly([(x, y), (x + vx * long, y + vy * long)], GRIS, pointille=True)
    etiquette(n, l, GRIS)


# --- les trois grappes --------------------------------------------------
for c, X in enumerate(XC):
    b = 10 * c
    for j in range(5):
        x = X + j * DX
        boite(x, 0, [str(b + j)])
        boite(x, -DY, [str(b + 5 + j)])
        # rangee du haut : L0 gauche, L2 droite, L3 bas (centre), L1 bas droite
        attache(b + j, 0, x - S, 0, "G")
        attache(b + j, 2, x + S, 0, "D")
        attache(b + j, 3, x, -S, "B")
        attache(b + j, 1, x + 3.5, -S, "B")
        # rangee du bas : L0 gauche, L2 droite, L1 haut (centre), L3 haut gauche
        attache(b + 5 + j, 0, x - S, -DY, "G")
        attache(b + 5 + j, 2, x + S, -DY, "D")
        attache(b + 5 + j, 1, x, -DY + S, "H")
        attache(b + 5 + j, 3, x - 3.5, -DY + S, "H")
    P.texte(X + 2 * DX, 9, [("Grappe %d" % c, "B", NOIR),
                            ("  (nœuds %d à %d)" % (b, b + 9), "R", NOIR)], 9)
    for j in range(4):                       # L2 -> L0
        fil(b + j, 2, b + j + 1, 0)
        fil(b + 5 + j, 2, b + 6 + j, 0)
    x4 = X + 4 * DX
    # 9 L2 -> 0 L0 (cablage de Duncan, 2026-12-20) : une seule chaine paire
    fil(b + 9, 2, b, 0, [(x4 + 8, -DY), (x4 + 8, -DY - 15),
                         (X - 15, -DY - 15), (X - 15, 0)])
    for j in range(5):                       # L3 -> L1 : verticales
        fil(b + j, 3, b + 5 + j, 1)
    for i in range(1, 5):                    # L3 -> L1 : diagonales
        fil(b + 5 + i, 3, b + i - 1, 1)
    fil(b + 5, 3, b + 4, 1, [(X - 3.5, -DY + 8), (X - 12, -DY + 8),
                            (X - 12, -DY - 11), (x4 + 11, -DY - 11),
                            (x4 + 11, -8), (x4 + 3.5, -8)])

# --- maitres, GDS, entrees utilisateur ---------------------------------
M = {1100: XC[0] + 4 * DX + 14, 1200: XC[1] + 4 * DX + 14,
     1300: XC[2] + 4 * DX + 14}
for n, x in M.items():
    boite(x, YM, [str(n), "T805"], w=12, h=12, gris=0.85)
    attache(n, 2, x, YM - 6, "B")
attache(1100, 0, M[1100] - 6, YM, "G")
attache(1100, 3, M[1100] - 3.5, YM + 6, "H")
attache(1100, 1, M[1100] + 3.5, YM + 6, "H")
attache(1200, 1, M[1200] - 3.5, YM + 6, "H")
attache(1200, 0, M[1200], YM + 6, "H")
attache(1200, 3, M[1200] + 3.5, YM + 6, "H")
attache(1300, 1, M[1300] - 3.5, YM + 6, "H")
attache(1300, 3, M[1300] + 3.5, YM + 6, "H")
attache(1300, 0, M[1300] + 6, YM, "D")

xg = M[1200]
boite(xg, YG, ["1400", "GDS-II"], w=26, h=12, gris=0.72)
attache(1400, 1, xg - 13, YG, "G")
attache(1400, 0, xg, YG - 6, "B")
attache(1400, 3, xg + 13, YG, "D")
attache(1400, 2, xg, YG + 6, "H")

xu1, xu2 = XC[0] + 38, M[1300] + 36
boite(xu1, YM, ["USER1", "hôte 10000", "canal 64"], w=34, h=14, gris=0.95)
boite(xu2, YM, ["USER2", "hôte 10002", "canal 65"], w=34, h=14, gris=0.95)
attache(10000, 0, xu1 + 17, YM, "D")
attache(10002, 0, xu2 - 17, YM, "G")

fil(10000, 0, 1100, 0)
fil(10002, 0, 1300, 0)
fil(1100, 1, 1200, 1, [(M[1100] + 3.5, YM + 16), (M[1200] - 3.5, YM + 16)])
fil(1200, 3, 1300, 1, [(M[1200] + 3.5, YM + 16), (M[1300] - 3.5, YM + 16)])
fil(1100, 3, 1400, 1, [(M[1100] - 3.5, YG)])
fil(1200, 0, 1400, 0)
fil(1300, 3, 1400, 3, [(M[1300] + 3.5, YG)])
libre(1400, 2)
for c, n in enumerate((1100, 1200, 1300)):
    fil(10 * c + 4, 2, n, 2, [(M[n], 0)])

# --- noeuds 30 et 31 en pont -------------------------------------------
YP = -80.0
x30, x31 = XC[1] - 45, XC[2] + 20
for n, x in ((30, x30), (31, x31)):
    boite(x, YP, [str(n)])
    attache(n, 0, x - S, YP, "G")
    attache(n, 2, x + S, YP, "D")
    attache(n, 3, x, YP + S, "H")
    attache(n, 1, x, YP - S, "B")
fil(5, 0, 30, 0, [(XC[0] - 9, -DY), (XC[0] - 9, YP)])
fil(15, 0, 30, 2, [(XC[1] - 9, -DY), (XC[1] - 9, YP)])
fil(25, 0, 31, 0, [(XC[2] - 9, -DY), (XC[2] - 9, YP)])
fil(30, 1, 31, 1, [(x30, YP - 12), (x31, YP - 12)])
libre(30, 3)
libre(31, 2)
libre(31, 3)
P.texte((x30 + x31) / 2, YP - 17,
        "nœuds 30 et 31 en pont entre les grappes, par les nœuds 5, 15 et 25 "
        "(libres aussi pour le son, le cache du WAD…)", 8)


# --- verification contre le .dsc ----------------------------------------
def liens_dsc(chemin):
    r = set()
    for ligne in open(chemin, encoding="latin-1"):
        m = ligne.split()
        if m and m[0] == "LINK":
            a, la, b, lb = ligne[4:].replace(",", " ").split()
            r.add(frozenset([(int(a), int(la)), (int(b), int(lb))]))
    return r


dessin = {frozenset([(a, la), (b, lb)]) for a, la, b, lb in fils}
assert len(dessin) == len(fils), "fil en double"
dsc = liens_dsc(sys.argv[1])
if dessin != dsc:
    sys.exit("ecart avec le .dsc : en trop %s, manquants %s"
             % (dessin - dsc, dsc - dessin))
sys.stderr.write("%d fils, identiques aux LINK du .dsc\n" % len(fils))

# --- titre et legende ---------------------------------------------------
titre = ("MultiCluster-2 — topologie de DOOM3X10.DSC : "
         "3 grappes de 10, 3 maîtres T805, GDS-II")
P.texte(198, 103, [(titre, "B", NOIR)], 16)
leg = [
    [("Petits chiffres au bout des fils : numéro du lien physique (0 à 3) "
      "de la boîte d'à côté, comme dans DOOM3X10.DSC.", "R", NOIR)],
    [("bleu", "B", BLEU), (" : liens 0 et 2 (niveau pair, 1er NCU)     ", "R", NOIR),
     ("rouge", "B", ROUGE), (" : liens 1 et 3 (niveau impair, 2e NCU), "
      "manuel NCM fig. 1.6.     Pointillés : lien libre.", "R", NOIR)],
    [("Toutes les liaisons sont paire-paire ou impaire-impaire : aucun lien "
      "n'est renuméroté, les numéros du fichier sont les liens physiques.",
      "R", NOIR)],
    [("Nœuds 0 à 31 : T800 25 MHz, 2 Mo (MTM-2).   1100, 1200, 1300 : T805.   "
      "1400 : GDS-II (lien 2 libre).", "R", NOIR)],
    [("Grappe : liens pairs en une seule chaîne 5-6-7-8-9-0-1-2-3-4 (L2 → L0, "
      "9 → 0 : câblage de Duncan) ; anneau de 10 par L3 → L1 : "
      "0-5-4-9-3-8-2-7-1-6-0.", "R", NOIR)],
    [("Un maître atteint toute sa grappe en 4 sauts au plus (2,7 en moyenne) "
      "et la GDS en 1 saut ; chaque entrée utilisateur est à 1 saut d'un "
      "maître ; un pont est à 3 sauts d'un maître.", "R", NOIR)],
    [("Liaisons entre maîtres et vers la GDS-II : ici par les NCU ; elles peuvent "
      "aussi être câblées en direct, HE10 à HE10 (Duncan), sans changer le "
      "fichier.", "R", NOIR)],
    [("USER1 et USER2 : 1er et 2e HE10 de StExE1 (ordre déduit, à confirmer)."
      "   D'après DOOM3X10.DSC du 2026-12-20 ; schéma du 2026-12-20.",
      "R", NOIR)],
]
for i, l in enumerate(leg):
    P.texte(-2, -108 - i * 5.2, l, 9, centre=False)

P.enregistre(sys.argv[2], "Topologie DOOM3X10")
