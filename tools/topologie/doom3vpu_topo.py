#!/usr/bin/env python3
"""Schema de topologie de DOOM3VPU (premier essai parallele sur les 3 VPU),
style INMOS (boites carrees, numero de lien physique au bout de chaque fil),
en PDF A4 paysage. Etape 1 : sans GDS-II ; etape 2 : avec GDS-II.

    python3 -I -B doom3vpu_topo.py 1 DOOM3VPU1.DSC doom3vpu1-topologie.pdf
    python3 -I -B doom3vpu_topo.py 2 DOOM3VPU2.DSC doom3vpu2-topologie.pdf

Verifie que les fils dessines sont exactement les LINK du .dsc.
Le PC, la B004 et ConfigIn sont dessines en plus (hors du .dsc).
Bibliotheque standard seulement. Unites du dessin : millimetres, y vers le haut.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from topopdf import Page, NOIR, BLEU, ROUGE, GRIS  # noqa: E402

if len(sys.argv) != 4 or sys.argv[1] not in ("1", "2"):
    sys.exit("usage : doom3vpu_topo.py 1|2 fichier.dsc sortie.pdf")
ETAPE = int(sys.argv[1])
GDS = ETAPE == 2

P = Page(297, 210, 14.0, 118.0)      # A4 paysage
pts = {}      # (noeud, lien) -> (x, y, cote)
fils = []     # (a, la, b, lb)


def boite(x, y, lignes, w=12.0, h=12.0, gris=1.0):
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


def libre(n, l, long=4.0, note=None):
    x, y, c = pts[(n, l)]
    vx, vy = {"G": (-1, 0), "D": (1, 0), "H": (0, 1), "B": (0, -1)}[c]
    P.poly([(x, y), (x + vx * long, y + vy * long)], GRIS, pointille=True)
    etiquette(n, l, GRIS)
    if note:
        P.texte(x + vx * (long + 1.5), y + vy * (long + 1.5) - 2.2,
                [(note, "R", GRIS)], 6, centre=(c in "HB"))


# --- les 3 VPU -----------------------------------------------------------
YM, YG = 0.0, 40.0
M = {1100: 120.0, 1200: 175.0, 1300: 230.0}
for n, x in M.items():
    boite(x, YM, [str(n), "VPU", "T805-30"], w=13, h=14, gris=0.85)
    attache(n, 2, x, YM - 7, "B")
attache(1100, 0, M[1100] - 6.5, YM, "G")
attache(1100, 3, M[1100] - 3.5, YM + 7, "H")
attache(1100, 1, M[1100] + 3.5, YM + 7, "H")
attache(1200, 1, M[1200] - 3.5, YM + 7, "H")
attache(1200, 0, M[1200], YM + 7, "H")
attache(1200, 3, M[1200] + 3.5, YM + 7, "H")
attache(1300, 1, M[1300] - 3.5, YM + 7, "H")
attache(1300, 3, M[1300] + 3.5, YM + 7, "H")
attache(1300, 0, M[1300] + 6.5, YM, "D")

# --- USER1, B004, PC, ConfigIn (seule la liaison USER1 - 1100 est au .dsc)
xu = 70.0
boite(xu, YM, ["USER1", "hôte 10000", "canal 64"], w=30, h=14, gris=0.95)
attache(10000, 0, xu + 15, YM, "D")
xb = 22.0
boite(xb, YM, ["B004", "T800-20, 2 Mo", "racine Helios"], w=30, h=14, gris=0.95)
boite(xb, YM + 30, ["PC (DOS)", "serveur Helios"], w=30, h=12, gris=1.0)
P.poly([(xb, YM + 7), (xb, YM + 24)], NOIR)
P.texte(xb + 2, YM + 15, [("C012 → lien 0", "R", NOIR)], 6, centre=False)
P.poly([(xb + 15, YM), (xu - 15, YM)], BLEU, wd=1.2)
P.texte((xb + xu) / 2, YM + 1.5, [("lien 1 ou 2", "R", NOIR)], 6)
P.texte((xb + xu) / 2, YM - 4.0, [("convertisseur", "R", GRIS)], 6)
P.texte((xb + xu) / 2, YM - 7.0, [("UniLink + reset", "R", GRIS)], 6)
boite(xb, YM - 30, ["ConfigIn", "du NCM"], w=30, h=12, gris=1.0)
P.poly([(xb, YM - 7), (xb, YM - 24)], GRIS, pointille=True)
P.texte(xb + 2, YM - 15, [("lien 3 : ncmcfg -l 3", "R", GRIS)], 6, centre=False)

fil(10000, 0, 1100, 0)
fil(1100, 1, 1200, 1, [(M[1100] + 3.5, YM + 18), (M[1200] - 3.5, YM + 18)])
fil(1200, 3, 1300, 1, [(M[1200] + 3.5, YM + 18), (M[1300] - 3.5, YM + 18)])

# --- GDS-II (etape 2) ----------------------------------------------------
NOTE_GR = "(grappe dans DOOM3X10)"
if GDS:
    xg = M[1200]
    boite(xg, YG, ["1400", "GDS-II"], w=26, h=12, gris=0.72)
    attache(1400, 1, xg - 13, YG, "G")
    attache(1400, 0, xg, YG - 6, "B")
    attache(1400, 3, xg + 13, YG, "D")
    attache(1400, 2, xg, YG + 6, "H")
    fil(1100, 3, 1400, 1, [(M[1100] - 3.5, YG)])
    fil(1200, 0, 1400, 0)
    fil(1300, 3, 1400, 3, [(M[1300] + 3.5, YG)])
    libre(1400, 2)
else:
    libre(1100, 3)
    libre(1200, 0)
    libre(1300, 3)
for n in M:
    libre(n, 2, note=NOTE_GR)
libre(1300, 0, note="(USER2)")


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
dsc = liens_dsc(sys.argv[2])
if dessin != dsc:
    sys.exit("ecart avec le .dsc : en trop %s, manquants %s"
             % (dessin - dsc, dsc - dessin))
sys.stderr.write("%d fils, identiques aux LINK du .dsc\n" % len(fils))

# --- titre et legende ---------------------------------------------------
if GDS:
    titre = ("DOOM3VPU, essai 2 : les 3 VPU T805 rendent "
             "chacune une bande vers la GDS-II")
else:
    titre = ("DOOM3VPU, essai 1 : les 3 VPU T805 rendent, "
             "sans GDS-II (empreintes vers le PC)")
P.texte(134, 72, [(titre, "B", NOIR)], 14)
leg = [
    [("Petits chiffres au bout des fils : numéro du lien physique (0 à 3) "
      "de la boîte d'à côté, comme dans DOOM3VPU%d.DSC." % ETAPE, "R", NOIR)],
    [("bleu", "B", BLEU), (" : liens 0 et 2 (NCU pair)     ", "R", NOIR),
     ("rouge", "B", ROUGE), (" : liens 1 et 3 (NCU impair)     "
      "Pointillés : lien libre.     Aucun lien renuméroté (-x).", "R", NOIR)],
    [("Chaque VPU fait tourner tout le jeu et ne dessine que sa bande "
      "(environ 107 colonnes sur 320). 1100 reçoit les tics de l'hôte "
      "et les relaie à 1200, puis 1300.", "R", NOIR)],
]
if GDS:
    leg += [
        [("Chaque VPU envoie sa bande à la GDS-II par son propre lien "
          "(environ 43 Ko par image) ; la GDS-II assemble les 3 bandes "
          "et affiche en 640 × 480.", "R", NOIR)],
        [("Liaisons identiques à celles des cartes spéciales de DOOM3X10.DSC : "
          "pour passer aux 30 nœuds, on ajoute les grappes sur les liens 2 "
          "et USER2 sur 1300 L0.", "R", NOIR)],
    ]
else:
    leg += [
        [("Chaque VPU renvoie l'empreinte (CRC) de sa bande à chaque image, "
          "par la chaîne, jusqu'au PC ; on la compare à -framelog du "
          "rendu de référence sur PC.", "R", NOIR)],
        [("L'essai 2 ajoute seulement la GDS-II et ses 3 liaisons, sans "
          "toucher aux liaisons ci-dessus.", "R", NOIR)],
    ]
leg += [
    [("Hors du .dsc : le PC, la B004 et ConfigIn. Le lien de la B004 vers "
      "USER1 (1 ou 2) est à choisir ; le lien 3 reste sur ConfigIn "
      "(ncmcfg -l 3, §18.16).", "R", NOIR)],
    [("Liaisons entre VPU et vers la GDS-II : par les NCU, ou en direct "
      "HE10 à HE10 (liens et resets croisés, §18.31).   "
      "D'après DOOM3VPU%d.DSC ; schéma du 2026-12-22." % ETAPE, "R", NOIR)],
]
for i, l in enumerate(leg):
    P.texte(-6, -48 - i * 5.0, l, 8, centre=False)

P.enregistre(sys.argv[3], "Topologie DOOM3VPU, essai %d" % ETAPE)
