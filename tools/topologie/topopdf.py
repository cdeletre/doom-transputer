#!/usr/bin/env python3
"""Petit dessinateur PDF pour les schemas de topologie (style INMOS) :
boites, fils, textes ; une page, unites en millimetres, y vers le haut.
Bibliotheque standard seulement ; polices et TTF de tools/mdpdf/mdpdf.py.
Repris de doom3x10_topo.py (branche pspy), page et origine en parametres.
"""
import os
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "mdpdf"))
import mdpdf  # noqa: E402

MM = 72 / 25.4
BLEU = (0.05, 0.25, 0.80)
ROUGE = (0.80, 0.08, 0.08)
GRIS = (0.45, 0.45, 0.45)
NOIR = (0, 0, 0)


class Page:
    def __init__(self, largeur, hauteur, ox, oy):
        """Page de largeur x hauteur mm ; (ox, oy) : origine du dessin (mm)."""
        self.f = {k: mdpdf.TTF(mdpdf.FONTDIR + v) for k, v in mdpdf.FONTS.items()}
        self.ops = []
        self.pw, self.ph = largeur * MM, hauteur * MM
        self.ox, self.oy = ox, oy

    def pt(self, x, y):
        return (x + self.ox) * MM, (y + self.oy) * MM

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
                 % (pages_id, self.pw, self.ph, res, co))
        assert add(b"<< /Type /Pages /Kids [%d 0 R] /Count 1 >>" % pg) == pages_id
        t16 = "﻿" + titre
        info = add(b"<< /Title <" + t16.encode("utf-16-be").hex().encode()
                   + b"> /Producer (topopdf) >>")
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
