# CLAUDE.md — DOOM sur réseau de transputers

Langue de travail : **français** (code et commentaires du cœur : comme linuxdoom).

## Le projet

Porter DOOM (linuxdoom-1.10, GPL v2) sur un **Parsytec MultiCluster-2/32** : 32 nœuds de grille T800 (25 MHz, 2 Mo),
3 nœuds spéciaux TIP-VPU T805 (30 MHz, 4 Mo), carte graphique **GDS-II** (T800 + Inmos G300, 2 Mo VRAM), hôte PC avec carte **B008**.
Système **Helios 1.31**, compilateur **Helios C 2.08 (Perihelion)** : C89 strict, `char` **non signé**,
pas de `long long`, un T800 lit faux (sans erreur) sur un accès 32 bits non aligné.

Le matériel est chez un ami ; ce serveur (Debian 13, x86-64) ne fait que la base PC, la simulation et les tests.
Tout code destiné au transputer doit passer `make check-c89` et les tests. `tests/helios-emu.sh` le compile
avec le vrai Helios C 2.08 sous un émulateur de T800 (installation Helios 1.31 hors dépôt, variable `HELIOS_EMU`)
et joue les démos image par image contre le PC. L'émulateur ne dit rien des temps, du NCM, de la GDS-II
ni des VPU : le code reste à essayer sur le vrai MC2.

**Toute l'histoire, les faits matériels et les décisions : dans les notes de portage, hors dépôt** (aucune note d'essais dans git ni sur GitHub).
Lire au minimum : §0 (verdict), §10 (réponses du propriétaire du matériel), §12.2 (topologie), §14.3 (timings G300),
§16 (mire et carte mémoire GDS-II), §17 (NCM : NCM 3.0, 2 NCU × 96 canaux, protocole, correspondance canaux).

## Arborescence

| Dossier | Contenu |
|---|---|
| `src/` | Cœur DOOM en C89 strict (sera compilé sous Helios) |
| `gds/` | Code côté GDS-II (agrandissement 320×200 → 640×480, messages de bandes, CRC) |
| `platform/pc/` | Couche plateforme PC sans affichage (PPM, empreintes, son muet) |
| `sim/` | `gds_sim` : simulateur du rendu réparti (N nœuds + GDS-II) |
| `tests/` | Tests unitaires, essai sous l'émulateur Helios (`helios-emu.sh`), `fake_helios/` (en-têtes Helios de substitution pour `make check-c89`) |
| `platform/helios/`, `gds/helios/` | Boucles du rendu en assembleur transputer ; récepteur GDS-II sous Helios |
| `tools/pcprof/` | Profil par fonction d'un programme Helios sous t4 (utilise `tdis` du dépôt des outils Parsytec) |
| `tools/mdpdf/` | `md2ms.py` (Markdown → groff → PostScript) et `mdpdf.py` (Markdown → PDF), bibliothèque standard seulement |
| `upstream/` | Source linuxdoom-1.10 intacte (référence) |
| `docs/` | `idees-pour-plus-tard.md` ; les notes de portage sont hors dépôt |

Documentation **hors dépôt** (droits de tiers, ne jamais committer) : `~/ref/` — manuels Parsytec scannés
(GDS-II, MultiCluster-2, MTM-2, MultiTool Server), fichiers du propriétaire du matériel, archive NCM extraite, en-têtes Helios,
désassemblage de `NCMCTRLM.CEX`. Voir `~/ref/README.md`. Les PDF sont des scans : les lire page par page
en image (outil Read avec `pages`, ou `pdftoppm` si `poppler-utils` est installé) ; l'OCR `*.txt` est approximatif,
surtout dans les tableaux et figures.

## Outils Parsytec (hors de ce dépôt)

`ncmcfg`, `dsc2rm`, `pspy`, la mire G300 (`g300mire`), `tdis`, la carte de ressources de test et les docs MC2
(démarrage du NCM, outils Parsytec sous Helios 1.31, convertisseur UniLink) sont dans le dépôt des outils Parsytec :
https://github.com/RetroTransputers/Parsytec-Transputers-Tools (clone local `~/Parsytec-Transputers-Tools`, `make check`).
Les renvois « notes §… » de ces outils désignent les notes de portage, hors dépôt.

## Commandes

```bash
make                 # build/doom_pc et build/gds_sim
make test            # FixedMul exact au bit près
make check-c89       # cœur + gds en -std=c89 -pedantic, gcc ET clang
make check-uchar     # 3 démos identiques avec char non signé
make check-align     # aucun accès non aligné (UBSan), démos + cartes E1
make check-logic     # noeud de logique central : gds_sim -logic, 3 démos + boucle, identiques au mono-nœud
tests/helios-emu.sh  # sous l'émulateur Helios : compile avec Helios C, 3 démos identiques au PC
```

Les tests de démo demandent `wad/DOOM1.WAD` (v1.9 shareware) et un lien `wad/doom1.wad`.
Rendu de référence vs réparti : voir README.md (`-framelog`, `diff` = 0 différence attendue).

**Avant tout commit qui touche `src/` ou `gds/` :** `make check-c89 test check-uchar check-align`.

## Règles

- Le code pour le transputer reste en **C89** : pas de `//`, déclarations en tête de bloc, pas de `long long`,
  pas d'hypothèse sur le signe de `char`, lectures WAD octet par octet (`M_ReadShortLE` / `M_ReadLongLE`).
- Le rendu réparti doit rester **identique au bit près** au rendu mono-nœud.
- Toute affirmation sur le matériel doit citer sa source (page du manuel, message du propriétaire du matériel, fichier) ;
  marquer clairement ce qui est **déduit** et **à confirmer**.
- Le propriétaire du matériel est crédité sous le nom **Damien Carlier** (section Contributeurs du README). Aucun pseudonyme dans le dépôt ni dans les messages de commit.
- Les questions à poser au propriétaire du matériel vont dans les notes de travail, hors dépôt (section en cours) ; les nouveaux faits aussi, datés. **Jamais de notes d'essais dans git ni sur GitHub.**
- **Jamais dans git** : WAD, clés, jetons, contenu de `~/ref/`.
- Remotes : `origin` = ce dépôt sur ce serveur ; GitHub `cdeletre/doom-transputer` (pousser seulement sur demande).
