# CLAUDE.md — DOOM sur réseau de transputers

Langue de travail : **français** (code et commentaires du cœur : comme linuxdoom).

## Le projet

Porter DOOM (linuxdoom-1.10, GPL v2) sur un **Parsytec MultiCluster-2/32** : 32 nœuds T805 (30 MHz, 4 Mo),
carte graphique **GDS-II** (T800 + Inmos G300, 2 Mo VRAM), hôte PC avec carte **B008**.
Système **Helios 1.31**, compilateur **Helios C 2.08 (Perihelion)** : C89 strict, `char` **non signé**,
pas de `long long`, un T800 lit faux (sans erreur) sur un accès 32 bits non aligné.

Le matériel est chez un ami ; ce serveur (Debian 13, x86-64) ne fait que la base PC, la simulation et les tests.
Personne ne peut compiler pour Helios ici : tout code destiné au transputer doit passer `make check-c89`
et les tests, puis être essayé par Duncan.

**Toute l'histoire, les faits matériels et les décisions : [docs/DOOM-transputer-port-notes.md](docs/DOOM-transputer-port-notes.md).**
Lire au minimum : §0 (verdict), §10 (réponses de Duncan), §12.2 (topologie), §14.3 (timings G300),
§16 (mire et carte mémoire GDS-II), §17 (NCM : NCM 3.0, 2 NCU × 96 canaux, protocole, correspondance canaux).

## Arborescence

| Dossier | Contenu |
|---|---|
| `src/` | Cœur DOOM en C89 strict (sera compilé sous Helios) |
| `gds/` | Code côté GDS-II (agrandissement 320×200 → 640×480, messages de bandes, CRC) |
| `platform/pc/` | Couche plateforme PC sans affichage (PPM, empreintes, son muet) |
| `sim/` | `gds_sim` : simulateur du rendu réparti (N nœuds + GDS-II) |
| `tests/` | Tests unitaires |
| `tools/g300mire/` | Mire de test G300 pour la vraie GDS-II (**licence MIT**, voir son README) |
| `tools/ncmcfg/` | Configuration du réseau MC2/32 par ConfigIn depuis un `.dsc` (**licence MIT**, DOS et Helios, voir son README) |
| `tools/pspy/` | ispy/mtest de philpem pour DOS, avec mode Parsytec `/pa` (**pas sous licence MIT**, voir `tools/pspy/NOTICE`) |
| `tools/tdis/` | `tdis.py` : désassembleur transputer minimal (`python3 tdis.py fichier [début] [fin]`) ; `hannot.py` : nomme les appels de bibliothèque Helios et les chaînes |
| `tools/helios-rm/` | Resource maps Helios de test pour le MC2 (`b008mc2.rm`) |
| `tools/mdpdf/` | `md2ms.py` (Markdown → groff → PostScript) et `mdpdf.py` (Markdown → PDF), bibliothèque standard seulement |
| `upstream/` | Source linuxdoom-1.10 intacte (référence) |
| `docs/` | Notes de portage ; `MC2-boot-config.md` (pistes de boot et de configuration du MC2) ; `manuel-outils-MC2-helios131.md` (manuel des outils Parsytec sous Helios 1.31) ; `convertisseur-unilink.md` (schéma du convertisseur INMOS <-> UniLink et voyants) |

Documentation **hors dépôt** (droits de tiers, ne jamais committer) : `~/ref/` — manuels Parsytec scannés
(GDS-II, MultiCluster-2, MTM-2, MultiTool Server), fichiers de Duncan, archive NCM extraite, en-têtes Helios,
désassemblage de `NCMCTRLM.CEX`. Voir `~/ref/README.md`. Les PDF sont des scans : les lire page par page
en image (outil Read avec `pages`, ou `pdftoppm` si `poppler-utils` est installé) ; l'OCR `*.txt` est approximatif,
surtout dans les tableaux et figures.

## Commandes

```bash
make                 # build/doom_pc et build/gds_sim
make test            # FixedMul exact au bit près
make check-c89       # cœur + gds en -std=c89 -pedantic, gcc ET clang
make check-uchar     # 3 démos identiques avec char non signé
make check-align     # aucun accès non aligné (UBSan), démos + cartes E1
make check-mire      # mire G300 : contraintes du manuel et ordre des registres (G300 simulé)
make docs            # docs MC2 en .ps et .pdf dans build/docs/
make check-pspy      # pspy : ispy/mtest (sources philpem), tests sous Linux
make check-ncmcfg    # ncmcfg : tests du coeur, faux NCM, syntaxe Helios, build/ncmcfg/ncmcfg.exe (OpenWatcom)
```

Les tests de démo demandent `wad/DOOM1.WAD` (v1.9 shareware) et un lien `wad/doom1.wad`.
Rendu de référence vs réparti : voir README.md (`-framelog`, `diff` = 0 différence attendue).

**Avant tout commit qui touche `src/`, `gds/` ou `tools/g300mire/` :** `make check-c89 test check-uchar check-align check-mire`.
Avant tout commit qui touche `tools/ncmcfg/` : `make check-ncmcfg`.
Avant tout commit qui touche `tools/pspy/` : `make check-pspy`.

## Règles

- Le code pour le transputer reste en **C89** : pas de `//`, déclarations en tête de bloc, pas de `long long`,
  pas d'hypothèse sur le signe de `char`, lectures WAD octet par octet (`M_ReadShortLE` / `M_ReadLongLE`).
- Le rendu réparti doit rester **identique au bit près** au rendu mono-nœud.
- Toute affirmation sur le matériel doit citer sa source (page du manuel, message de Duncan, fichier) ;
  marquer clairement ce qui est **déduit** et **à confirmer**.
- Le propriétaire du matériel est désigné par son pseudonyme **Duncan**, partout dans le dépôt, les documents et les messages de commit. Son vrai prénom ne doit jamais y figurer.
- Les questions à poser à Duncan vont dans les notes (section en cours) ; les nouveaux faits aussi, datés.
- **Jamais dans git** : WAD, clés, jetons, contenu de `~/ref/`.
- Remotes : `origin` = ce dépôt sur ce serveur ; GitHub `cdeletre/doom-transputer` (pousser seulement sur demande).
