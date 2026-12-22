# Portage de DOOM sur réseau de Transputers : notes et analyse de faisabilité

*Analyse du document « description portage doom v3.odt », complétée par les manuels Parsytec (GDS-II, MultiCluster-2, MTM-2) de transputer.net. Rédigée le 2026-12-09.*

> **Mise à jour du 2026-12-10 :** Duncan a répondu aux questions de la section 8. Ses réponses et leurs conséquences sont dans la **section 10**, qui **prime** sur les sections précédentes quand elles divergent. Les changements principaux :
> - 3 nœuds T805 seulement pour l'instant, au lieu de 4 ;
> - pas de module DB-DMA (un coprocesseur maison est en fabrication) ;
> - écran LCD imposant **640×480 à 60 Hz**, donc un agrandissement des pixels est obligatoire ;
> - NCM non fonctionnel ;
> - SCSI uniquement sur la B008 ;
> - débit mesuré de **1,8 Mo/s** par lien.

> **Mise à jour du 2026-12-21 :** les outils Parsytec écrits pendant ce portage (`ncmcfg`, `dsc2rm`, `pspy`, `g300mire`, `tdis`, `helios-rm`) et les docs MC2 (`MC2-boot-config.md`, `manuel-outils-MC2-helios131.md`, `convertisseur-unilink.md`) ont quitté ce dépôt. Ils sont dans le dépôt des outils Parsytec de Duncan, [RetroTransputers/Parsytec-Transputers-Tools](https://github.com/RetroTransputers/Parsytec-Transputers-Tools), aux mêmes chemins (`tools/…`, `docs/…`). Les notes restent ici : les chemins qu'elles citent désignent désormais ce dépôt-là.

---

## 0. Verdict en bref

- **Faisable.** DOOM est un moteur logiciel 8 bits palettisé, déterministe, écrit en C, avec un cache de ressources purgeable. C'est un bon candidat pour un réseau de T800, et la GDS-II (T800 + G300 avec CLUT 256 couleurs) affiche nativement le format d'image de DOOM.
- **320×200 à 25-35 fps est un objectif crédible** avec 4 à 8 nœuds de rendu. Ce chiffre reste une **estimation**, à confirmer par un benchmark sur un seul nœud (phase 1).
- **Les résolutions 640×480 et au-delà à 25-30 fps ne sont pas réalistes** avec ce matériel. Les chiffres de l'Annexe 3 du document sont trop optimistes : ils ignorent le coût de calcul, qui croît avec le nombre de pixels, et ils surestiment ce que la compression RLE gagne sur des images de DOOM.
- Le document contient **plusieurs incohérences matérielles** à corriger avant de coder (section 3) :
  - la « Topologie A » suppose des T805 qui ne sont pas sur la B008 ;
  - la table de topologie contient environ 20 erreurs de liens ;
  - le format de fichier Helios cité n'existe pas (c'est CDL, pas `.cdf`) ;
  - la carte fille DMA n'apparaît pas dans l'inventaire.
- **Bonne nouvelle :** le MC2/32 « full reconfigurable » possède des unités de configuration réseau (crossbars IMS C004). La topologie peut donc être **choisie pour DOOM**, au lieu de subir celle de l'Annexe 2.

---

## 1. Synthèse du document source

**Objectif :** porter DOOM en ANSI C89 sous Helios (compilateur C de Perihelion) sur T80x.

**Matériel déclaré :**

| Élément | Détail |
|---|---|
| Parsytec MultiCluster-2/32 full reconfigurable | 16× MTM-2-11 = 32× T800-25, 2 Mo chacun (T00-T31) |
| | 4× nœuds « TIP-VPU » T805-30, 4 Mo (T32-T35, « concentrateurs ») |
| | 1× T400-20, 1 Mo (T36) |
| | Carte graphique Parsytec GDS-II : T800 à 30 MHz, 2 Mo DRAM + 2 Mo VRAM, contrôleur vidéo IMS G300 |
| | Carte son en développement (T225 + 512 Ko) |
| | Carte d'acquisition clavier, souris et joystick en développement |
| Hôte PC, option 1 | IMS B004 (T800-20, 2 Mo) |
| Hôte PC, option 2 | IMS B008 avec 2× B417 (T800-25, 4 Mo), 1× T800-20 2 Mo, 1× T800-20 1 Mo, B422 (SCSI), B407 (LAN) |

**Fonctionnalités voulues :**
- son activable ou désactivable ;
- choix de l'entrée : clavier de l'hôte ou carte d'acquisition ;
- résolution adaptée au nombre de nœuds, pour 25 à 35 fps ;
- compression RLE entre les nœuds et la carte vidéo ;
- WAD lu depuis le PC hôte ou depuis le SCSI local.

**Annexe 2 :** table de câblage du MC2/32.

**Annexe 3 :** tableau de performances attendues.

**Dernière partie :** un *prompt* destiné à une IA. Il demande des squelettes de code pour 3 topologies (`TOPOLOGY_PIPELINE_4X`, `RUN_ON_B008_ONLY`, grille MC2), des macros de compilation (`ENABLE_DB_DMA`, `WAD_SOURCE_SCSI`, `ENABLE_AUDIO`, `INPUT_SOURCE_ACQUISITION_BOARD`) et un fichier de task force Helios.

> Remarque : l'Annexe 3 et le prompt semblent issus d'une IA. Leurs chiffres et certaines affirmations techniques n'ont pas de source et doivent être traités comme des hypothèses, pas comme des données.

---

## 2. Faits matériels vérifiés dans les manuels Parsytec

### GDS-II (manuel « GDS-II Graphic Display Subsystem », v1.1, juin 1990)

- **Mémoire :** un T800 avec 2 Mo de DRAM et 2 Mo de VRAM double port.
  - La VRAM commence à `0x80200000`, juste après la DRAM. Le T800 voit les deux comme **une seule mémoire continue** et écrit les pixels directement.
- **Format des pixels :** mode 8 bits/pixel avec 4 pixels par mot de 32 bits (octet 0 = pixel 4n). Le G300 dispose d'une **CLUT de 256 entrées de 24 bits**, reprogrammable à chaud.
  - → La palette de DOOM (PLAYPAL) correspond **directement** à la CLUT.
  - → Les flashs rouge (dégâts) et jaune (bonus) peuvent se faire par simple changement de CLUT, sans retoucher les pixels.
- **Double buffering :** matériel, par le registre « Top of Screen » du G300 (section 3.2.3). Échanger les tampons ne coûte rien.
- **Contention VRAM :** pendant le rafraîchissement écran, le G300 coupe l'accès du T800 à la mémoire. Le nœud GDS-II est environ 8 % plus lent qu'un nœud standard (son code et sa pile doivent tenir dans la RAM interne pendant ces cycles).
- **Liens :**
  - 4 liens « UniLinks » du T800 sont sur le fond de panier.
  - 4 liens supplémentaires vont vers l'emplacement de carte fille A, pour une **DB-DMA-Module** (un 2e transputer qui écrit aussi en VRAM) ou une carte DBT-x.
  - Vitesse des liens : 10 ou 20 Mbit/s.
- **Résolutions :** organisation VRAM en 512×1024 mots. Le manuel montre des exemples jusqu'à 1280×1024 et 1152×900, et le double buffering en 800×600.

### MultiCluster-2 (manuel d'installation, rév. 1.1, mai 1990)

- Les versions « full reconfigurable » de plus de 16 processeurs ont **deux unités de configuration réseau (NCU)** à base d'IMS C004 :
  - une NCU gère les liens pairs, l'autre les liens impairs ;
  - le gestionnaire logiciel s'appelle NCM (Network Configuration Manager).
  - → **La topologie peut se reconfigurer par logiciel.** La table de l'Annexe 2 n'est qu'**une** configuration.
  - ~~Les C004 ajoutent un peu de latence mais ne limitent pas le débit d'un lien.~~ **Faux, corrigé au §18.36** : chaque C004 retarde le signal de 1,6 à 2 bits et réduit le débit d'un lien (INMOS TN19).
- Les liens tournent à 20 Mbit/s par défaut, dans le MC2 comme vers l'extérieur.
- Une interface SCSI existe en face arrière, reliée à un contrôleur de stockage dans la section d'extension.

### MTM-2-11

- 2 sections T800/T805 par module, horloge réglable de 17,5 à 30 MHz par cavalier.
- 2 Mo par section (4 Mo sur la MTM-2-12, 8 Mo sur la MTM-2-13).
- Liens à 5, 10 ou 20 Mbit/s.

### Faits connus des transputers (fiches INMOS, à garder en tête)

- **Débit d'un lien à 20 Mbit/s :** environ **1,7 Mo/s** dans un sens, environ 2,3 Mo/s en bidirectionnel. 4 liens donnent environ 6,9 Mo/s, ce qui est cohérent avec le « 6,96 Mo/s » de l'Annexe 3.
- **Convention d'unités de ces notes :** sauf mention contraire, **1 Mo = 10⁶ octets et 1 Ko = 10³ octets** (décimal), comme les débits de liens, qui découlent de Mbit/s décimaux. En binaire (1 Mio = 2²⁰ octets), toutes les valeurs sont environ 4,6 % plus petites, **des deux côtés de la comparaison** : les conclusions ne changent pas.
  - Un lien : environ 1,74×10⁶ o/s, soit **1,66 Mio/s**. 4 liens : environ 6,96×10⁶ o/s, soit **6,64 Mio/s**.
- **Pas de routage matériel sur T800.** Relayer un message par un nœud intermédiaire consomme du CPU et de la bande passante mémoire sur ce nœud. Seul le C004 commute des liens, et de façon statique.
- **Coût des instructions sur T800 :**
  - les **décalages coûtent n+2 cycles** : `x >> 16` coûte environ 18 cycles ;
  - la multiplication entière coûte environ 38 cycles.
  - Or DOOM fait `frac >> FRACBITS` pour **chaque pixel**. C'est le point d'optimisation n°1 (section 4.1).
- **Pas de chargement 16 bits sur T800** : seulement octet et mot. Les `short` des structures WAD sont plus lents à lire.
- **Les accès mot non alignés ne lèvent pas d'erreur** : les bits bas de l'adresse sont ignorés. Un cast non aligné donne donc des **données fausses en silence**.
- **4 Ko de RAM interne rapide.** Y placer la pile de travail et les données chaudes de la boucle de dessin de colonnes est un gain important.
- **Little-endian, comme le PC.** Pas de conversion d'octets pour lire le WAD.

---

## 3. Incohérences et points à corriger dans le document

1. **La Topologie A (`TOPOLOGY_PIPELINE_4X`) est impossible avec l'inventaire déclaré.**
   - Elle suppose « 4× T805 @ 30 MHz / 4 Mo sur la B008 ». Or la B008 porte 2× B417 (T800-25, 4 Mo), un T800-20 de 2 Mo et un T800-20 de 1 Mo.
   - Les seuls T805-30 de 4 Mo sont **T32 à T35, dans le MC2**.
   - Elle suppose aussi que chaque nœud a un lien direct vers la GDS-II, qui est **dans le châssis MC2**.
   - **Proposition :** la « Topologie A » réaliste, c'est **T32-T35** :
     - chacun a déjà un lien direct vers la GDS-II (L2) et un lien vers le SCSI (L0) ;
     - il reste 2 liens par nœud pour les relier entre eux (anneau) ou à des nœuds de calcul ;
     - c'est la meilleure configuration de départ.
2. **Le découpage de l'écran est contradictoire.** Le texte dit « 4 horizontal slices » puis « 80 vertical columns ». Pour DOOM, il faut des **bandes verticales** : le moteur dessine par colonnes, et l'occlusion (`solidsegs`) se gère par plage de colonnes.
3. **La table de topologie de l'Annexe 2 contient des erreurs.** Une vérification automatique de la symétrie (si A.Lx → B.Ly, alors B.Ly doit → A.Lx) a trouvé **20 incohérences**. Ce sont des erreurs de copier-coller, concentrées dans les blocs 3 et 4 :

   | Erreur constatée | Valeur probable |
   |---|---|
   | T19.L0 = T17:L3 | T18:L2 |
   | T20.L0 = T17:L4 (le lien L4 n'existe pas) | T24:L0 (T24.L0 indique T20:L0) |
   | T21.L0 = T17:L5 | T20:L2 |
   | T22.L0 = T17:L6 | T21:L2 |
   | T23.L0 = T17:L7 | T22:L2 |
   | T27.L0 = T26:L3 | T26:L2 |
   | T29.L0 = T28:L5 | T28:L2 |
   | T30.L0 = T29:L6 | T29:L2 |
   | T31.L0 = T30:L7 | T30:L2 |
   | T34.L3 = T24:L2 | T23:L2 (T23.L2 indique T34:L3) |

   Ces corrections suivent le motif régulier des blocs 1 et 2. Elles **doivent être confirmées physiquement** (ou avec le NCM).
4. **Le chemin vers la GDS-II est long dans la topologie actuelle.**
   - Les 32 nœuds forment une **chaîne de blocs** (T04↔T08, T12↔T16, T20↔T24, T28↔T36). L'hôte n'arrive que sur T00.
   - Chaque bloc ne rejoint son concentrateur que par 2 liens (T03 et T07 vers T32, par exemple).
   - Les données de 8 nœuds doivent donc traverser plusieurs sauts, relayés en logiciel.
   - → **Avec le MC2 reconfigurable, mieux vaut définir une topologie dédiée** (arbre ou éventail vers T32-T35).
5. **Les performances de l'Annexe 3 ne sont pas étayées.**
   - **Le calcul est ignoré.** Le 640×480 a 4,8 fois plus de pixels que le 320×200, donc environ 4,8 fois plus de travail dans `R_DrawColumn` et `R_DrawSpan`, indépendamment des liens.
   - **La RLE gagne peu sur DOOM.** Les images sont texturées et bruitées, avec des dégradés d'éclairage. Une RLE par octet compresse mal (souvent ×1,1 à ×1,5, et elle peut même **agrandir** certaines lignes). Le delta entre images est inutile : la vue change à chaque frame.
   - **Le calcul de bande passante est exact pour le non compressé :**
     - 320×200×35 fps = 2 240 000 o/s, soit 2,24 Mo/s ou **2,14 Mio/s**. Cela dépasse un lien (environ 1,7 Mo/s, soit 1,66 Mio/s) mais passe sur **2 à 4 liens**.
     - 640×480×30 fps = 9 216 000 o/s, soit 9,2 Mo/s ou **8,79 Mio/s**. Cela dépasse les 4 liens de la GDS-II (environ 6,96 Mo/s, soit 6,64 Mio/s) d'environ 30 %, quelle que soit l'unité.
   - **Le T800 de la GDS-II est aussi un goulot.** Il doit recevoir et recopier chaque octet en VRAM. Recevoir directement dans la VRAM (destination du `ChanIn` = adresse VRAM) évite la copie.
   - **Alternative réaliste pour « plus grand » :** rendre en 320×200 (ou 320×240) et **doubler les pixels** sur la GDS-II pour un affichage 640×400 ou 640×480. Le lien ne transporte que 64 Ko par image, et le T800 de la GDS-II fait le doublement en écrivant des mots de 32 bits.
6. **La carte fille DMA (`ENABLE_DB_DMA`) n'est pas dans l'inventaire.** La colonne « Avec carte fille DMA » de l'Annexe 3 suppose du matériel que Duncan ne possède peut-être pas. C'est à confirmer. Le manuel la décrit comme un 2e transputer qui écrit en VRAM.
   - L'instruction `MOVE2D` existe bien sur T800 et sert justement à recopier des blocs 2D.
7. **Helios utilise CDL, pas « `.cdf` ».**
   - Les task forces Helios se décrivent en **CDL (Component Distribution Language)**, compilé par l'outil `cdl`.
   - La topologie physique se décrit par une **carte de ressources réseau (`.rm`)**, compilée par `rmgen`.
   - Il faut aussi vérifier la version de Helios installée (1.2.x ou 1.3).
8. **Le SCSI est ambigu.** La table du MC2 montre un nœud « SCSI » relié à T32-T35, alors que l'inventaire place le SCSI (IMS B422) sur la B008. S'agit-il de deux contrôleurs, ou la B422 est-elle câblée vers le MC2 ?
9. **Le chargement du WAD n'est pas un problème de « streaming ».**
   - À environ 200 Ko/s par l'hôte, le WAD shareware de 4 Mo se charge en environ 20 s.
   - Le WAD complet (11 Mo) prend environ 1 minute. Mais seules les données d'un niveau sont nécessaires, et elles peuvent rester en RAM (sections 4.2 et 5).
   - Le SCSI est un **confort**, pas un prérequis. L'expression « thrashing/stuttering » n'est vraie que si les nœuds de 2 Mo rechargent sans cesse des textures depuis l'hôte.
10. **« Registres mappés en mémoire » pour la carte d'acquisition.** Seul le transputer *de* cette carte voit ses registres. Les autres nœuds doivent recevoir les entrées **par un lien**, sous forme de messages d'événements.

---

## 4. Analyse de faisabilité détaillée

### 4.1 Puissance de calcul

Le T800-25 fait environ 12 à 15 MIPS en pointe. En pratique, sur du code C entier qui accède beaucoup à la DRAM externe (avec des cycles d'attente), il se situe à peu près au niveau d'un **386DX-33**, peut-être un peu en dessous. Sur cette classe de machine, DOOM tournait à environ 10-20 fps en plein écran.

**Estimation du coût de `R_DrawColumn` par pixel sur T800 :**
- calcul de l'index texture `(frac >> 16) & 127` : environ 18 cycles pour le décalage, si rien n'est fait ;
- lecture de la texture, puis de la colormap, puis écriture du pixel : 3 accès DRAM ;
- incrément et boucle.

Total : **environ 30 à 40 cycles par pixel**, sans optimisation. Pour 64 000 pixels plus environ 30 % de surdessin, cela donne environ 3 M cycles, soit environ 0,12 s à 25 MHz. **Le dessin des pixels seul plafonnerait donc vers 8 fps sur 1 nœud.**

**Optimisations ciblées :**
- **Éviter le décalage de 16 bits.** Par exemple :
  - lire l'octet de poids fort de `frac` avec `lb` (le transputer est little-endian, l'octet 2 contient les bits 16 à 23) ;
  - ou utiliser un format 8.24 ou 24.8 adapté.
  - Gain attendu : 30 à 40 %.
- **Pile et variables de la boucle en RAM interne.** La colormap courante (256 octets) peut aussi y aller.
- **Boucles internes en assembleur transputer.** Helios le permet (le C Norcroft accepte `__asm` ou des modules `.s` ; à vérifier sur la version disponible).
- `FixedMul` et `FixedDiv` : utiliser `lmul` et `ldiv` (opérations 64 bits natives), ou le FPU du T800 pour certains calculs non critiques pour le déterminisme.

**Estimation (à valider) en 320×200, plein écran :**

| Configuration | fps estimés |
|---|---|
| 1× T800-25 | 5-10 fps |
| 4 nœuds de rendu (T805-30 ou T800-25) | 15-30 fps |
| 8 nœuds | 25-35 fps (plafond moteur : 35 tics/s) |
| 16-32 nœuds | **gain faible** au-delà de 8-12 nœuds |

Au-delà de 8-12 nœuds, chaque nœud ne dessine plus que 10 à 20 colonnes. La partie **répliquée** domine alors : parcours BSP, logique de jeu, réception des données, synchronisation. De plus, le déséquilibre de charge entre bandes augmente. Les 32 nœuds sont plus utiles pour du **pipelining** (image N+1 calculée pendant l'affichage de l'image N) ou pour des résolutions plus hautes **avec doublement**.

### 4.2 Mémoire

- **DOOM d'origine :** zone mémoire d'environ 6 Mo par défaut (4 Mo minimum sous DOS).
- **Nœuds de 2 Mo :**
  - noyau Helios et bibliothèques (à mesurer : probablement 150-400 Ko) ;
  - code de DOOM (environ 300-400 Ko compilé) ;
  - données d'un niveau (BSP, segs, secteurs, lignes : environ 100 à 500 Ko selon la carte) ;
  - il reste environ **0,8 à 1,2 Mo** pour le cache de textures, sprites et flats.
- **Le cache de DOOM est déjà purgeable** (zone PU_CACHE, `W_CacheLumpNum`). Il suffit de remplacer `W_ReadLump` par une requête « donne-moi le lump n » envoyée par lien à un **serveur de lumps** (nœud de 4 Mo ou SCSI). Le moteur gère le reste.
- **Les nœuds de 4 Mo** (T32-T35, B417) peuvent tout garder en RAM pour le WAD shareware.
- **À mesurer en phase 1 :** taille réelle du noyau Helios, et le taux de recharge de lumps sur un nœud de 2 Mo pendant une démo.

### 4.3 Communication

**Pour 320×200 à 35 fps :**
- Vers la GDS-II, il faut 2,24 Mo/s. Cela tient sur **2 à 4 liens directs** (T32-T35 → GDS-II).
- Chaque nœud de rendu envoie sa bande (par exemple 80×200 = 16 Ko par image avec 4 nœuds), soit environ 0,56 Mo/s par lien. **Pas besoin de compression.**
- Des nœuds supplémentaires (au-delà de 4) doivent remonter par T32-T35. Cela fait au plus 2,24 Mo/s cumulés à répartir sur 4 concentrateurs : c'est faisable.

**État de jeu vers les nœuds :**
- **Option lockstep** : diffuser uniquement les `ticcmd` (environ 8 octets par tic et par joueur). Chaque nœud simule le jeu à l'identique, comme le multijoueur de DOOM. C'est très peu de bande passante, mais chaque nœud doit tenir la simulation complète (CPU et mémoire).
- **Option instantané** : diffuser par tic la vue, les sprites visibles et les secteurs modifiés (environ 5 à 10 Ko). Les nœuds de rendu restent légers, mais il faut sérialiser l'état.

### 4.4 Affichage

- La GDS-II reçoit les bandes **directement dans le tampon arrière en VRAM**.
  - En mode « Linear Addressing », une ligne fait un nombre fixe de mots, d'où un « pas » (pitch) entre lignes.
  - Les bandes verticales imposent une écriture avec ce pas. Le plus simple est que les nœuds envoient leur bande déjà **transposée en lignes** (par exemple 80 octets × 200 lignes). La GDS-II fait alors 200 `ChanIn` de 80 octets, ou un `MOVE2D` depuis un tampon de réception.
- Échange des tampons par « Top of Screen » pendant le VBLANK.
- Palette : la CLUT du G300.

### 4.5 Logiciel

**Base de code recommandée : `linuxdoom-1.10`** (source officiel id Software, GPL v2). C'est le plus proche du C89 et il a peu de dépendances. Chocolate Doom et doomgeneric demandent du C99 et la SDL.

**Adaptations C89 et Norcroft :**
- commentaires `//` à convertir (outil à lancer sur PC) ;
- `long long` dans `FixedMul` et `FixedDiv` à remplacer ;
- `alloca` éventuel à remplacer ;
- couche plateforme X11 (`i_video`, `i_system`, `i_sound`, `i_net`) à **réécrire entièrement** ;
- casts non alignés et emballage des structures (*struct packing*) à auditer.

**Données :** le WAD shareware `DOOM1.WAD` est redistribuable. Freedoom est une alternative entièrement libre.

**Validation :** utiliser les **démos** intégrées (DEMO1-3) comme tests de non-régression. Rendu et logique doivent produire des images identiques au pixel près à une référence PC. C'est aussi le **benchmark** standard (`-timedemo`).

---

## 5. Architecture proposée

```
              ┌──────────────── Hôte PC (B008/B004) ────────────────┐
              │  serveur de fichiers Helios, clavier, (son PC ?)     │
              └──────────────┬───────────────────────────────────────┘
                             │ lien hôte
                    ┌────────▼────────┐
                    │  MAÎTRE (4 Mo)  │  logique de jeu (G_Ticker), entrées,
                    │  + serveur WAD  │  serveur de lumps, son -> T225
                    └───┬───┬───┬───┬─┘
         ticcmd / état  │   │   │   │   (diffusion en arbre)
                    ┌───▼┐┌─▼─┐┌▼──┐┌▼──┐
                    │R0  ││R1 ││R2 ││R3 │  nœuds de rendu : bande verticale k
                    │T32 ││T33││T34││T35│  (+ sous-nœuds T00-T31 si besoin)
                    └─┬──┘└─┬─┘└─┬─┘└─┬─┘
                      └──┐  │    │ ┌──┘   1 lien direct chacun
                       ┌─▼──▼────▼─▼─┐
                       │   GDS-II    │  réception -> VRAM arrière,
                       │ T800 + G300 │  échange de tampons au VBLANK, CLUT
                       └─────────────┘
```

**Rôles :**
- **Maître :**
  - exécute la boucle de jeu à 35 tics/s ;
  - lit les entrées (clavier hôte ou carte d'acquisition, reçues par lien) ;
  - envoie les `ticcmd` (lockstep) ou l'état (instantané) ;
  - sert les lumps du WAD ;
  - pilote le son (messages vers le T225, ou rien si `ENABLE_AUDIO` n'est pas défini).
- **Nœuds de rendu k :**
  - `R_RenderPlayerView` limité aux colonnes [x0_k, x1_k] : `solidsegs` initialisé hors de la bande, découpe des sprites, plans et masqués ;
  - envoi de la bande à la GDS-II.
- **Équilibrage de charge :** les largeurs de bande se recalculent à chaque image selon le temps de rendu mesuré à l'image précédente. C'est une technique classique et peu coûteuse.
- **GDS-II :**
  - `ProcAlt` ou `Alt` sur les 4 canaux d'entrée ;
  - assemblage de l'image, puis échange au VBLANK quand les N bandes sont arrivées ;
  - messages de palette → CLUT.
- **Sélection à la compilation**, en gardant les noms du document : `TOPOLOGY_*`, `WAD_SOURCE_SCSI`, `ENABLE_AUDIO`, `INPUT_SOURCE_ACQUISITION_BOARD`, `ENABLE_DB_DMA`. Le nombre de nœuds et la résolution de rendu sont des **paramètres d'exécution** (passés par la CDL ou en arguments) plutôt que des macros, pour éviter de recompiler.

---

## 6. Plan de projet par phases

Chaque phase se termine par un critère de passage (« go / no-go ») mesurable.

| Phase | Contenu | Critère de sortie | Qui |
|---|---|---|---|
| **0. Inventaire et outils** | Confirmer le matériel (T805 sur B008 ? carte DB-DMA ? SCSI ?), corriger la table de topologie, version de Helios et du compilateur, procédure NCM pour reconfigurer le MC2. Mettre en place la chaîne de compilation (sur le PC hôte ou en compilation croisée). | « Hello world » Helios sur T32 et sur la GDS-II. Fichier `.rm` valide. | Duncan, avec mon aide pour la documentation |
| **1. Port mono-nœud** | linuxdoom-1.10 converti en C89, couche `i_*` Helios. Rendu dans un tampon, envoyé à la GDS-II par lien. Clavier de l'hôte. Pas de son. | DEMO1 tourne, images identiques à la référence PC. **`-timedemo` mesuré** sur 1 nœud T805-30 et 1 nœud T800-25. Taille mémoire mesurée. | Code : moi. Exécution et mesures : Duncan |
| **2. Optimisation des boucles internes** | `R_DrawColumn` et `R_DrawSpan` optimisés (sans décalage de 16 bits, RAM interne, éventuellement assembleur), `FixedMul` en `lmul`. | Gain mesuré au `timedemo` ≥ 1,5×, images toujours identiques. | Moi (C et assembleur), Duncan (mesure) |
| **3. Rendu parallèle sur 4 nœuds (T32-T35)** | Maître et 4 nœuds de rendu, bandes verticales, GDS-II à 4 entrées, double buffering. Lockstep par `ticcmd`. | 320×200 ≥ 25 fps sur DEMO1. Images identiques. | Moi (code, protocole, CDL), Duncan (intégration) |
| **4. Mise à l'échelle et équilibrage** | Extension à 8, 16 ou 32 nœuds T800 via une topologie MC2 dédiée, équilibrage dynamique des bandes, serveur de lumps pour les nœuds de 2 Mo, pipelining. | Courbe fps / nombre de nœuds mesurée. Choix de la configuration « officielle ». | Les deux |
| **5. Résolution supérieure** | Doublement de pixels sur la GDS-II (640×400) et, si le calcul suit, rendu natif 640×400 ou 640×480 sur 16-32 nœuds. RLE seulement si des mesures sur de vraies images montrent un gain. | fps mesurés par mode. | Les deux |
| **6. Périphériques** | Carte d'acquisition (entrées par lien), carte son T225 (protocole d'effets sonores), SCSI (`WAD_SOURCE_SCSI`). | Chaque option activable ou désactivable à la compilation. | Duncan (matériel), moi (protocoles et pilotes côté DOOM) |
| **7. Finitions** | Menus, sauvegarde, réglages, documentation. | Version jouable. | Les deux |

**Risques principaux et parades :**
- **Performances d'un nœud trop faibles** (phase 1) : on le saura tôt, puis optimisation en assembleur.
- **Mémoire de 2 Mo trop juste** : réserver les nœuds de 2 Mo au rendu, avec un cache de lumps alimenté par lien.
- **Bugs propres au compilateur Norcroft** (alignement, emballage des structures) : tests de démo identiques au pixel près.
- **Itérations lentes sur le vrai matériel** : tout le code de partition et de protocole est d'abord testé **sur PC**, en simulation (voir ci-dessous).

---

## 7. Ce sur quoi je (Claude) peux travailler

Je n'ai pas accès au matériel. Je peux en revanche produire l'essentiel du **logiciel** et le valider sur PC avant tout essai réel.

1. **Base de code C89 prête pour Helios :**
   - conversion de linuxdoom-1.10 (commentaires, `long long`, `alloca`, alignements) ;
   - un script de vérification « strict C89 » (par exemple `gcc -std=c89 -pedantic`) pour attraper les écarts avant le compilateur Norcroft.
2. **Couche plateforme abstraite** (`i_video`, `i_system`, `i_input`, `i_sound`, `w_lumpserver`) avec les macros du document, plus une implémentation **PC de référence** (SDL ou fichiers PPM) pour comparer les images.
3. **Moteur de rendu partitionné en bandes verticales**, avec équilibrage dynamique, lockstep et protocole de messages (format des paquets, tailles, synchronisation d'image).
4. **Simulateur sur PC du réseau** : N processus ou threads reliés par des « canaux » imitant les liens transputer (débit plafonné à environ 1,7 Mo/s, latence). Il sert à :
   - vérifier que l'image assemblée est **identique au pixel près** au rendu mono-nœud ;
   - **mesurer** les octets par lien et par image, pour chaque topologie ;
   - tester la RLE sur de **vraies images** de DOOM (et confirmer ou infirmer l'Annexe 3).
5. **Code transputer spécifique** :
   - boucles internes optimisées (C et assembleur T800) ;
   - code de réception GDS-II (`Alt` sur 4 liens, écriture VRAM avec pas, échange par Top of Screen, CLUT) ;
   - squelettes des fichiers **CDL** et des **cartes de ressources `.rm`** pour les configurations « T32-T35 + GDS-II » et « grille MC2 ».
   - ⚠️ Ces parties ne peuvent être testées que par Duncan sur le matériel.
6. **Modèle de performance** (tableur ou script) alimenté par les mesures de la phase 1, pour prédire les fps selon le nombre de nœuds et la résolution.
7. **Documentation** : topologie corrigée, guide de compilation et de déploiement, protocole entre nœuds.

**Proposition de premier livrable :**
- la base linuxdoom-1.10 convertie en C89 ;
- la couche plateforme ;
- le simulateur PC à 4 nœuds en bandes verticales, avec vérification au pixel près sur DEMO1 ;
- les statistiques de trafic par lien.

C'est entièrement testable ici et c'est directement réutilisable sur le matériel.

---

## 8. Questions ouvertes pour Duncan

> **Statut au 2026-12-10 :** les questions 1 à 9 ont reçu une réponse (voir la section 10). Les nouvelles questions sont en section 10.10.

1. Où sont physiquement les **T805-30 / 4 Mo** : seulement T32-T35 dans le MC2, ou aussi des TRAM sur la B008 ?
2. A-t-il une **DB-DMA-Module** pour la GDS-II ? Quelle fréquence a le T800 de la GDS-II (le document dit 30 MHz) ?
3. Quelle **version de Helios** (1.2.x ou 1.3) et quel compilateur C exact ? Peut-il compiler sur le PC hôte, et existe-t-il une chaîne croisée ?
4. Le **NCM** (reconfiguration du MC2) est-il fonctionnel ? Peut-on choisir librement les liens T32-T35 ↔ nœuds de calcul ?
5. Le **SCSI** : un seul contrôleur (B422 sur la B008) ou un contrôleur dans le MC2 relié à T32-T35 ? Quel disque, et Helios a-t-il un pilote de système de fichiers pour lui ?
6. Quel **WAD** : shareware DOOM1.WAD (4 Mo), DOOM.WAD, DOOM2.WAD, ou Freedoom ?
7. Quel **moniteur et quel mode vidéo** pour la GDS-II (fréquence de balayage) ? Le 320×200 natif nécessite soit un mode basse résolution sur le G300, soit un doublement de pixels.
8. Pour la carte son T225 et la carte d'acquisition : quel **protocole sur lien** est prévu ? DOOM a besoin d'environ 8 voix d'effets sonores à 11 kHz ; la musique MUS est en option.
9. Le PC hôte peut-il servir de **source sonore** (en attendant la carte T225) ?

---

## 9. Sources

- Document « description portage doom v3.odt » (fourni par Duncan).
- Parsytec, *GDS-II Graphic Display Subsystem – Hardware Description*, v1.1 (G300 B02), juin 1990 : <https://www.transputer.net/mg/parsytec/par-gds2.pdf>
- Parsytec, *MultiCluster-2 Installation, Expansion and Maintenance*, rév. 1.1, mai 1990 : <https://www.transputer.net/mg/parsytec/par-mc2.pdf>
- Parsytec, *MTM-2-11/12/13 Multi Transputer Module*, v1.4, déc. 1991 : <https://www.transputer.net/mg/parsytec/par-mtm2-1x.pdf>
- Parsytec, *Helios MultiTool Server* v2.10, 1989 : <https://www.transputer.net/hbooks/parsytec/par-hel-mts.pdf> (concerne l'outil MultiTool, pas Helios en général).
- Non encore lus : par-ncm.pdf (gestionnaire de configuration, **important pour la phase 0**), par-cable2.pdf, 1861.pdf (B008), hbk.pdf (manuel technique INMOS).
- Faits généraux transputer (débit des liens, temps des instructions T800) : fiches techniques INMOS T800/T805. **À vérifier précisément** dans hbk.pdf pendant la phase 2.

### Annexe : script de vérification de la topologie

La vérification de symétrie des liens de l'Annexe 2 a été faite avec un petit script Python. Il code la table de l'Annexe 2 sous forme de dictionnaire et vérifie, pour chaque lien A.Lx → B.Ly, que B.Ly → A.Lx. Il est réutilisable pour valider une topologie corrigée.

---

## 10. Réponses de Duncan (2026-12-10) et conséquences

*Source : fichier « réponse claude 1.txt ». Cette section remplace les hypothèses des sections précédentes quand elles divergent.*

### 10.1 Nœuds T805 (30 MHz, 4 Mo)

**Réponse :**
- 3 nœuds T805 sont installés sur des cartes Parsytec TIP-VPU/T8-4, dans la section d'extension du MC2/32 (emplacements Lower 0, Lower 1, Upper 0).
- Un 4e T805, sur une carte TIP-CFG, **n'est pas encore installé**. Un adaptateur est en fabrication pour qu'il remplace une des 2 extensions SCSI ou une des 16 MTM-2.

**Conséquences :**
- **La phase 3 se fait avec 3 nœuds de rendu T805**, au lieu de 4. Le 4e nœud viendra en phase 4.
- Avec 3 nœuds, l'écran se découpe en 3 bandes verticales. La largeur de chaque bande doit être un **nombre pair de colonnes**, pour que la bande agrandie ×2 tombe sur des mots de 32 bits (voir 10.6). Par exemple : 106 + 108 + 106 colonnes source.
- Estimation révisée pour 3 T805-30 en 320×200 (avant optimisation de la phase 2) : **environ 15 à 25 fps**. Les optimisations de la phase 2 sont donc nécessaires pour viser 30 fps.
- Le **maître** (logique de jeu, entrées, serveur de WAD, mixage du son) ne doit pas prendre l'un de ces 3 nœuds. Le meilleur candidat est **une B417 (T800-25, 4 Mo) sur la B008** : elle est à côté du SCSI (liens entre TRAM à 1,8 Mo/s) et de l'hôte (clavier, son de secours sur le PC).
  - En lockstep, le maître n'envoie que les `ticcmd` (environ 8 octets par tic). Le long chemin B008 → USER1 → T00 → … → T805 n'est donc pas un problème.
  - Helios achemine lui-même les messages entre processeurs non voisins, ce qui évite d'écrire un routeur.

### 10.2 GDS-II et coprocesseur

**Réponse :**
- Pas de module DB-DMA d'origine. Un **coprocesseur maison** est en fabrication : T800 à 25 ou 30 MHz, 2 ou 4 Mo de RAM.
- La GDS-II tourne bien à 30 MHz et se trouve dans l'emplacement Upper 1.

**Conséquences :**
- On développe d'abord la version **avec le seul T800 de la GDS-II** (`ENABLE_DB_DMA` non défini).
- Le coprocesseur sera une optimisation de la phase 5. Il pourrait :
  - recevoir la moitié des bandes sur ses propres liens (les 4 liens de l'emplacement A) ;
  - ou se charger de l'agrandissement vertical (10.6).
- Il faudra connaître son **interface exacte** : comment il accède à la VRAM, et sur quels liens.

### 10.3 Logiciel : Helios 1.31 et compilateur Perihelion

**Réponse :** la cible est Helios 1.31 avec le compilateur C d'origine de Perihelion. Une chaîne de compilation croisée n'est pas confirmée.

**Conséquences :**
- Tout le code que j'écris sera en **C89 strict**, vérifié sur PC avec `gcc -std=c89 -pedantic -Wall -Wextra` et avec un 2e compilateur. Il n'utilisera ni `//`, ni `long long`, ni déclaration en milieu de bloc, ni `inline`.
- La compilation finale se fera **en natif sous Helios**, ce qui est lent mais faisable pour environ 40 000 lignes.
- **Piste à vérifier :** le projet open source « Helios-NG » contient peut-être les sources du compilateur, ce qui permettrait une compilation croisée.
- **Demandes :**
  - la bannière de version du compilateur ;
  - les en-têtes de `/helios/include` (au minimum la liste des fichiers, puis le contenu de ceux qui concernent les liens, les processus et les sémaphores) ;
  - si possible, le manuel de la bibliothèque C d'Helios.
  - Cela me permettra d'écrire du code qui compile du premier coup.

### 10.4 NCM et topologie

**Réponse :**
- Le NCM n'est pas pleinement fonctionnel, et les outils standards échouent.
- Aujourd'hui, Duncan charge à la main 2 fichiers de boot par `boot_ncm` et l'entrée Config-In. Il configure ensuite les UniLinks un par un sous DOS avec Multitool, ce qui fait 96 liens à déclarer.
- Il envisage un outil qui enverrait toute la topologie d'un coup (fichier `.map`).
- **Anomalie :** l'envoi automatique de topologie par une entrée utilisateur échoue, car le système ne répond pas au signal d'appel (« Ringing »). Il soupçonne la ligne de Reset.

**Conséquences :**
- Reconfigurer coûte cher. **La phase 3 doit marcher avec la topologie actuelle, ou avec très peu de changements.**
  - La topologie actuelle a déjà les liens T32-T35 ↔ GDS-II (L2) et un chemin depuis l'hôte (USER1 → T00 → bloc 1 → T03/T07 → T32).
  - Il faut identifier **quels Txx sont les 3 T805 installés** et confirmer leurs liens. *(Mise à jour : les liens des nœuds spéciaux sont câblés en dur, voir 10.12.)* T34 est relié au bloc 3, la zone où la table contient le plus d'erreurs (section 3).
- **Je peux écrire l'outil de topologie** :
  - un fichier texte de description des liens ;
  - un validateur (symétrie, liens existants, chemins hôte → nœuds → GDS-II) ;
  - un générateur du flux de commandes C004 pour Config-In.
  - Il me faut pour cela le manuel `par-ncm.pdf` (je peux le lire sur transputer.net) et la fiche technique de l'IMS C004.
- Le défaut de « Ringing » et de Reset est **matériel**. Je ne peux pas le diagnostiquer à distance. Une piste : vérifier à l'oscilloscope les signaux Reset et Analyse sur la prise de l'entrée utilisateur, et comparer avec le chemin Config-In qui fonctionne.

### 10.5 Stockage et WAD

**Réponse :**
- Un seul contrôleur SCSI : l'IMS B422 sur la B008, avec un émulateur BlueSCSI.
- Helios le gère via son serveur de fichiers natif.
- Le WAD utilisé est **DOOM1.WAD** (shareware, 4 Mo).

**Conséquences :**
- **Simplification :** le SCSI passe par le système de fichiers Helios. « WAD via l'hôte » et « WAD via le SCSI » deviennent le **même code** (`fopen`/`read` Helios) avec un **chemin différent**, choisi en paramètre d'exécution (`-iwad /chemin/DOOM1.WAD`). La macro `WAD_SOURCE_SCSI` et l'écriture d'un pilote SCSI sur lien brut deviennent inutiles.
- Le nœud « SCSI » relié à T32-T35 (L0) dans la table de l'Annexe 2 n'est donc **pas** la B422. Il faut savoir ce qui est réellement branché sur ces liens (ce sont peut-être les 2 « extensions SCSI » du MC2 mentionnées en 10.1).
- Temps de chargement du WAD complet (4,2 Mo) :
  - par l'hôte (307 Ko/s) : environ **14 s** ;
  - par le SCSI de la B008 : quelques secondes.
  - Les deux sont acceptables : le WAD n'est lu qu'au chargement.

### 10.6 Affichage : LCD en 640×480 à 60 Hz (VESA)

**Réponse :** l'écran est un LCD. Le G300 doit produire un 640×480 à 60 Hz stable, au standard VESA.

**Conséquences :**
- **Le 320×200 natif est exclu à l'écran.** Il faut **agrandir** l'image de DOOM. Le bon choix est **×2 en horizontal et ×2,4 en vertical** :
  - 320×200 → 640×480 remplit tout l'écran ;
  - cela reproduit **exactement** les proportions 4:3 de DOOM sur un écran cathodique, dont les pixels étaient plus hauts que larges ;
  - en vertical, chaque groupe de 5 lignes source donne 12 lignes affichées, en répétant les lignes selon le motif 2-2-3-2-3.
  - Variante : ×2 dans les deux sens → 640×400 avec bandes noires, image écrasée d'environ 17 %.
- **Horloge pixel :** le manuel de la GDS-II (section 3.4.1) indique que l'horloge se programme **par pas de 5 MHz** (PLL du G300, oscillateur de 5 MHz). On peut obtenir 25 MHz, contre 25,175 MHz pour le standard VESA, soit −0,7 %.
  - Avec la trame VESA de 800×525 points, cela donne 59,5 Hz et 31,25 kHz. La plupart des LCD l'acceptent.
  - Sinon, un oscillateur de 5,035 MHz donnerait exactement 25,175 MHz (×5).
  - Je peux calculer les valeurs des registres de timing du G300 à partir du manuel.
- **Mémoire vidéo :** le manuel montre que **3 images de 640×480** tiennent dans les 2 Mo de VRAM. Le **triple buffering** est donc possible.
- **35 fps sur un écran à 60 Hz :** à 35 images par seconde, les images restent affichées tantôt 1 tantôt 2 balayages, ce qui donne des saccades. Le plus fluide est de **viser 30 fps fixes** (1 image tous les 2 balayages). La logique du jeu reste à 35 tics/s.
- **Répartition du travail d'agrandissement (proposition, à mesurer) :**
  - **Les nœuds de rendu font l'agrandissement horizontal ×2.** Ils écrivent chaque pixel 2 fois, comme le mode « basse définition » de DOOM le fait déjà. Le surcoût est faible et réparti sur 3 nœuds.
    - Débit de liens : 640×200 = 128 000 octets par image.
    - À 30 fps : 3,84 Mo/s, soit environ 1,28 Mo/s par lien avec 3 liens (71 % de 1,8 Mo/s).
    - À 35 fps : 1,49 Mo/s par lien (83 %).
  - **La GDS-II fait l'agrandissement vertical ×2,4.**
    - Chaque ligne reçue arrive **directement en VRAM** : le DMA de lien du transputer écrit en mémoire sans le processeur.
    - La GDS-II la recopie ensuite 1 ou 2 fois avec l'instruction de copie de bloc : 280 lignes recopiées de 640 octets, soit environ 180 Ko par image, de l'ordre de 10 % du CPU du T800-30 à 30 fps (à mesurer).
  - Faire tout l'agrandissement sur la GDS-II seule (×2 et ×2,4) diviserait le trafic de liens par 2, mais saturerait probablement son T800. À garder pour le futur coprocesseur.

### 10.7 Carte son et carte d'acquisition (en développement)

**Réponse :**
- Un T225 sur un bus multiplexé AD0-AD15.
- 512 Ko de SRAM, en 8 banques de 64 Ko sélectionnées par un verrou 74HCT574 (A16-A18).
- Un DAC 16 bits PCM54, annoncé en stéréo de 11 à 44 kHz.
- Un port joystick sur ADC0804 (axes X/Y et 2 boutons, prise DB-15).
- En attendant, le PC hôte peut servir de sortie son.

**Conséquences :**
- **Son de DOOM :** les effets sonores de DOOM1.WAD sont en 8 bits non signés, mono, à 11 025 Hz, avec 8 voix mixées.
- **Recommandation : un nœud mixe, et le T225 ne fait que jouer un flux.**
  - Le maître, ou un T800 libre, mixe les voix en 16 bits stéréo à 11 025 Hz, soit 44,1 Ko/s. C'est négligeable pour un lien.
  - Le T225 lit ce flux avec un tampon double et le cadence sur son timer haute priorité (période d'environ 90,7 µs).
  - C'est plus simple et plus robuste que de précharger les échantillons dans la SRAM découpée en banques.
- **Point à vérifier :** le PCM54 est un DAC **mono**. La stéréo demande 2 DAC, ou un multiplexage avec échantillonneur-bloqueur.
- **Joystick :** l'ADC0804 est 8 bits sur une seule voie, donc X et Y doivent être multiplexés. Le T225 enverra des **messages d'événements** (axes et boutons) par lien au maître. Cela confirme le point 10 de la section 3 : pas de registres lus à distance.
- **Son par le PC hôte :** cela demande un programme côté PC qui reçoit le flux et le joue. Le serveur d'E/S Helios standard ne le fait pas a priori. À clarifier : par quel moyen Duncan envisage-t-il ce mode ? Le lien hôte (307 Ko/s) supporte sans problème 44 Ko/s.

### 10.8 Mesures de débit

**Réponse :**
- lien hôte (B008 ↔ PC) : **307 Ko/s** ;
- liens entre TRAM sur la B008 : **1,8 Mo/s**.

**Conséquences :**
- 1,8 Mo/s correspond au maximum théorique d'un lien T800 à 20 Mbit/s dans un sens : 11 bits par octet avec acquittement anticipé, soit 20×10⁶ / 11 ≈ **1,82×10⁶ o/s**. Les liens sont donc en bon état et réglés à 20 Mbit/s.
- **On remplace l'hypothèse de 1,7-1,74 Mo/s par 1,8 Mo/s** (4 liens : 7,2 Mo/s). Les conclusions de la section 3 restent valables :
  - 320×200 non compressé : OK ;
  - 640×200 (agrandi horizontalement, 10.6) : OK sur 3 liens ;
  - 640×480 complet non compressé à 30 fps : 9,2 Mo/s, toujours au-dessus des 7,2 Mo/s.
- **À préciser :** l'unité utilisée par l'outil de mesure (10⁶ ou 2²⁰). Si c'est 1,8 Mio/s, la mesure dépasse légèrement le maximum théorique, donc c'est sûrement du décimal.

### 10.9 Plan révisé (phases 0 à 3)

| Phase | Contenu révisé |
|---|---|
| 0 | Identifier les 3 T805 dans la table (quels Txx ?), vérifier leurs liens jusqu'à la GDS-II et jusqu'à l'hôte, corriger la table. Envoyer les en-têtes Helios et la version du compilateur. *En parallèle, si Duncan le souhaite : outil de topologie → C004 (10.4).* |
| 1 | DOOM sur 1 nœud (une B417 ou un T805), WAD lu par Helios (hôte ou SCSI selon le chemin), sortie vers la GDS-II en **640×480 à 60 Hz avec agrandissement ×2 / ×2,4**, clavier de l'hôte, sans son. Mesure `-timedemo`. |
| 2 | Optimisation des boucles internes (inchangée). |
| 3 | **Maître sur une B417 + 3 T805 de rendu + GDS-II**, lockstep, 3 bandes verticales, objectif **30 fps fixes**. |
| 4+ | 4e T805, T800 d'appoint, coprocesseur de la GDS-II, son (T225 ou PC), joystick. |

### 10.10 Nouvelles questions pour Duncan

1. **Correspondance physique :** quels identifiants de la table (T32 à T35) correspondent aux T805 installés en Lower 0, Lower 1 et Upper 0 ? T35 est-il réservé au futur 4e T805 ?
2. Que sont les nœuds « SCSI » reliés à T32-T35 (L0) dans la table, puisque le seul SCSI est sur la B008 ? S'agit-il des 2 extensions SCSI du MC2 ? Sont-elles utilisées ?
3. Pour cette première version, la **table de topologie actuelle** (avec ses corrections) est-elle celle chargée aujourd'hui ? Peux-tu vérifier les liens du bloc 3 (T19-T23) et de T34 ?
4. **Clavier de l'hôte :** Helios transmet-il des événements bruts « touche enfoncée / relâchée » ? DOOM en a besoin pour avancer tant qu'une touche est maintenue. Un terminal ne transmet souvent que des caractères. Sinon, quelles options ?
   - simuler le relâchement après un délai ;
   - un petit programme côté PC qui envoie les codes clavier ;
   - le joystick.
5. **Carte son :** comment la stéréo est-elle faite avec le PCM54, qui est mono ? À quel nœud la carte T225 sera-t-elle reliée ? Le clavier passera-t-il aussi par cette carte (le schéma ne montre que le joystick) ?
6. **Son via le PC hôte :** avec quel programme côté PC ?
7. **Coprocesseur de la GDS-II :** accède-t-il directement à la VRAM ? Par quels liens est-il relié ?
8. L'unité de la mesure de 1,8 Mo/s (10⁶ ou 2²⁰ octets) et l'outil utilisé.
9. Est-il possible de m'envoyer les en-têtes Helios 1.31 (`/helios/include`) et la sortie de version du compilateur C ?

*(Réponses reçues le 2026-12-10 : voir section 12.)*

### 10.11 Ce que je peux faire dès maintenant (mis à jour)

1. **Base de code C89 et simulateur PC** (inchangé, section 7) :
   - avec 3 bandes de rendu et l'agrandissement ×2 / ×2,4 ;
   - vérification au pixel près sur DEMO1 ;
   - mesure du trafic par lien.
   - C'est faisable **sans attendre** les réponses de la section 10.10.
2. **Code d'initialisation du G300 pour le 640×480 à 60 Hz** : valeurs des registres calculées d'après le manuel, triple buffering, CLUT.
3. **Outil de topologie** (description → validation → commandes C004 pour Config-In), pour remplacer la saisie manuelle de 96 liens sous Multitool.
4. **Mixeur audio et protocole de flux** vers le T225, ou vers un programme PC.

---

### 10.12 Précision : les « nœuds spéciaux » sont câblés en dur (2026-12-10)

> ⚠️ **Section en partie dépassée, voir la section 12.** D'après la v4 du document, les liens « SCSI » étaient des liens de test et ne comptent pas. L'« option A » (maître dans l'emplacement SCSI) n'a donc plus de base. Les concentrateurs sont en réalité chaînés entre eux et reliés directement à la B008.

**Information de Duncan :** la partie « Concentrateurs et nœuds spéciaux » de la table (T32-T35, T36, GDS2, SCSI) est **câblée en dur à l'arrière du fond de panier**. Elle ne passe **pas** par la matrice de routage C004.

**Liens fixes qui en découlent** (d'après la table de l'Annexe 2) :

| Liaison | Nature |
|---|---|
| T32-T35 L2 ↔ GDS-II L0-L3 | Un lien direct par concentrateur |
| T32-T35 L0 ↔ emplacement « SCSI » L0-L3 | Un lien par concentrateur |
| T32 L1/L3 ↔ T03 L2 / T07 L2 | Fixe |
| T33 L1/L3 ↔ T11 L2 / T15 L2 | Fixe |
| T34 L1/L3 ↔ T19 L2 / T23 L2 | Fixe (voir l'erreur de table plus bas) |
| T35 L1/L3 ↔ T27 L2 / T31 L2 | Fixe |
| T36 L0 ↔ T28 L0 | Fixe |

**Conséquences :**
1. **Bonne nouvelle pour la phase 3 :** les liens directs T805 → GDS-II **ne dépendent pas du NCM**, qui est en panne. La partie « bandes vers la carte graphique » marchera sans aucune reconfiguration.
2. **Les T805 n'ont pas de lien libre.** Chaque concentrateur utilise ses 4 liens : GDS-II, emplacement SCSI et 2 nœuds de la grille. Le maître (et l'hôte) ne peut joindre un T805 qu'**en passant par la grille** (T03/T07…), ou par l'emplacement « SCSI ». C'est sans gêne pour le lockstep : environ 8 octets par tic, relayés par Helios. Pour le chargement du WAD, cela prend quelques secondes.
3. **L'emplacement « SCSI » est relié aux 4 concentrateurs, ce qui en fait une position idéale pour le maître.** Un nœud placé là aurait **un lien direct vers chacun des T805**, soit une étoile parfaite pour diffuser les tics. Or Duncan a justement prévu un adaptateur pour mettre le 4e T805 (TIP-CFG) à la place d'une extension SCSI. Deux options :
   - **Option A : maître = 4e T805 dans l'emplacement SCSI**, avec 3 T805 de rendu (T32-T34) en étoile autour de lui.
     - Avantages : diffusion directe sans relais, latence minimale, maître avec 4 Mo et à 30 MHz.
     - Inconvénients : seulement 3 nœuds de rendu. L'hôte (clavier, WAD) reste à plusieurs sauts : B008 → T00 → grille → T03 → T32 → maître.
   - **Option B : maître = B417 sur la B008**, avec 4 T805 de rendu (le 4e en T35, s'il y a de la place).
     - Avantages : un nœud de rendu de plus, maître à côté de l'hôte et du SCSI de la B008.
     - Inconvénients : diffusion relayée par la grille (T00 → … → T03/T07, etc.) jusqu'à chaque concentrateur.
   - **Mon avis :** l'**option A** pour démarrer. C'est la plus simple et elle ne demande aucune reconfiguration de la grille. Les 8 octets par tic venant de l'hôte supportent sans problème quelques sauts. L'option B se justifiera si les mesures de la phase 3 montrent qu'un 4e nœud de rendu est nécessaire.
4. **La grille (T00-T31) reste la seule partie reconfigurable,** et seulement par Multitool à la main tant que le NCM ne marche pas. Les liens L2 de T03, T07, T11, T15, T19, T23, T27 et T31 ne passent pas par la matrice : ils sont réservés aux concentrateurs.
5. **Erreur de table à confirmer, car c'est du câblage physique :** la table indique `T34 L3 → T24 : L2`, mais aussi `T23 L2 → T34 : L3` et `T24 L2 → T25 : L0`. Selon la régularité des autres blocs, le bon câblage est **T34 L3 ↔ T23 L2**. Il faut le vérifier sur le fond de panier.

**Nouvelles questions :**
- Qu'y a-t-il **actuellement** dans l'emplacement « SCSI » relié aux L0 de T32-T35 : une carte, ou rien ? Si c'est vide, ces 4 liens sont aujourd'hui inutilisés.
- L'adaptateur prévu pour la TIP-CFG permet-il de la mettre **dans cet emplacement**, donc avec un lien vers chacun des 4 concentrateurs ?
- Où se situent physiquement les 3 T805 installés (Lower 0, Lower 1, Upper 0) par rapport à T32-T35 ? Autrement dit, lequel de T32-T35 est **vide** aujourd'hui ?

## 11. Journal de développement

### 2026-12-10 : premier livrable, partie code (en attente du WAD pour les tests)

**Où se trouve le code :**
- dépôt git `~/doom-transputer` sur le serveur de dev (`claude@192.168.1.177`, Debian 13) ;
- clone local dans `doom-transputer/`, synchronisé par `git push` (configuration `updateInstead` côté serveur) ;
- organisation et usage : voir `doom-transputer/README.md`.

**Fait :**
1. **Import** de linuxdoom-1.10, avec une copie intacte dans `upstream/`.
2. **Conversion en C89 strict :**
   - les 124 fichiers ont leurs commentaires `//` convertis (outil `tools/c89comments.py`) ;
   - `FixedMul` est réécrit sans `long long`. Il est **identique au bit près** à l'original : 0 différence sur 20 millions de cas (`make test`) ;
   - `FixedDiv2` utilise déjà un `double`, ce qui est valide en C89 ;
   - les fichiers passent par `stdio` (`fopen`/`fread`/`fseek`) au lieu de `open`/`read`/`lseek`/`fstat`/`access`. Lire le WAD depuis l'hôte ou depuis le SCSI sous Helios devient le même code ;
   - plus de `alloca`, `strcasecmp`, `<values.h>`, `mkdir` ni virgule finale dans les `enum` ;
   - les réglages de type chaîne n'utilisent plus de casts pointeur → `int` ;
   - correction de `maptexture_t` (champ obsolète qui était un pointeur) ;
   - correction de comportements indéfinis (`x = (++x) & mask`) ;
   - `offsetof` remplace un calcul d'adresse manuel ;
   - le serveur de son Linux (`SNDSERV`) est désactivé.
   - **`make check-c89` : 0 erreur avec gcc 14 et clang 19** en `-std=c89 -pedantic`. Il reste des avertissements bénins (variables inutilisées, etc.).
   - **Reste à faire pour la sauvegarde :** `p_saveg.c` stocke encore des pointeurs dans des `int`. C'est correct sur transputer (32 bits), pas en 64 bits.
3. **Couche plateforme PC sans affichage** (`platform/pc/`) :
   - empreinte (CRC) de chaque image, en 320×200 et en 640×480 ;
   - export d'images PPM en 640×480 ;
   - son muet ;
   - réseau mono-poste ;
   - zone mémoire réglable (`-mb`, `-zonekb`) pour émuler des nœuds de 2 ou 4 Mo.
4. **Rendu en bandes** (`r_main.c`, `r_segs.c`, `r_plane.c`, `r_things.c`, `r_draw.c`) :
   - variables `r_stripx0` et `r_stripx1` ;
   - **choix important :** chaque nœud calcule toute la géométrie, mais ne dessine que les pixels de sa bande. Les spans de sol sont découpés en avançant le pas de texture exactement (k × pas). Le résultat est **identique au bit près** par construction ;
   - seule exception : l'effet « fuzz » (spectres) est rendu déterministe par colonne et par image. C'est un léger écart visuel avec le DOOM d'origine ;
   - **conséquence pour les performances :** la géométrie est dupliquée sur chaque nœud. Seul le dessin des pixels est réparti. Il faudra mesurer la part de chacun, puis éventuellement découper aussi la géométrie (au prix de l'exactitude au bit près).
5. **Code côté GDS-II** (`gds/`, en C89) :
   - agrandissement vertical ×2,4 (motif de répétition des lignes 2-2-3-2-3) ;
   - doublement horizontal, fait par les nœuds de rendu ;
   - format des messages de bande sur lien (en-tête de 20 octets, palette en option, puis 200 lignes de 2×largeur octets) ;
   - CRC-32.
6. **Simulateur `gds_sim`** :
   - lance N nœuds (des processus) qui jouent la même démo ;
   - reçoit les bandes par des tubes Unix (à la place des liens transputer) ;
   - vérifie que les nœuds restent synchronisés (lockstep) et que leurs palettes sont identiques ;
   - assemble et agrandit l'image en 640×480, écrit le même journal d'empreintes que la référence ;
   - affiche le trafic par lien (octets par image, Mo/s à 30 et 35 fps, charge par rapport à 1,8 Mo/s) et le temps CPU de chaque nœud.

**Mise à jour du même jour :** DOOM1.WAD a été fourni. Les résultats sont ci-dessous.

### 2026-12-10 : premiers résultats avec DOOM1.WAD v1.9 shareware

Fichier utilisé : 4 196 020 octets, SHA-1 `5b2e249b9c5133ec987b3ea77596381dc0d6bc1d` (fourni dans `DOOM-V1.9-shareware/`). Il est copié sur le serveur dans `~/doom-transputer/wad/`, avec un lien `doom1.wad`, car linuxdoom cherche ce nom en minuscules.

**Bugs de linuxdoom-1.10 corrigés** (trouvés avec AddressSanitizer et UBSan) :

| Bug | Cause | Correction |
|---|---|---|
| Débordement de tampon | Chemins des WAD alloués trop courts (`doomu.wad`) | Tampons agrandis |
| Lecture hors tableau | `sprnames[]` sans `NULL` final | `NULL` ajouté |
| Tailles de pointeurs fausses en 64 bits | `numtextures*4` et autres tailles codées en dur | Remplacé par `sizeof(*x)` ; correct aussi sur transputer |
| Démos refusées | Les démos v1.9 (octet de version 109) étaient rejetées par le code 1.10 | Version 109 acceptée (même format) |
| Débordements d'entiers signés | DOOM suppose que les entiers « rebouclent » | Compilation avec `-fwrapv`, comme sur transputer |

**Lecture de démos (référence sur 1 nœud) :**
- les 3 démos jouent jusqu'au bout : DEMO1 dure 5026 tics, DEMO2 3836, DEMO3 2134 ;
- le rendu en 640×480 a été vérifié à l'œil sur des images extraites : carte E1M5, interface, proportions 4:3.
- **Non vérifié :** l'absence de désynchronisation par rapport au vrai DOOM.EXE (comparaison image par image avec une autre implémentation).

**Rendu réparti identique au bit près, résultat principal :**

| Configuration | DEMO1 | DEMO2 | DEMO3 |
|---|---|---|---|
| 3 nœuds (106/108/106) | 0 / 5067 | 0 / 3877 | 0 / 2175 |
| 2, 4, 8, 16 nœuds, bandes égales | 0 | 0 | 0 |
| Bandes inégales (2/316/2, 200/40/80) | 0 | 0 | 0 |
| 3 nœuds avec une zone de seulement 768 Ko | 0 / 5066 | — | — |

*(images différentes / images comparées, par empreinte CRC de l'image 320×200 et de l'image 640×480 agrandie, palette incluse)*

**Comment la dernière différence a disparu :** le premier essai donnait 3 images différentes sur 11 119, soit 8 pixels chacune. C'était le bug « tutti-frutti » de DOOM : le dessin des colonnes lit jusqu'à 127 octets **au-delà** des colonnes de texture courtes. Le contenu lu dépendait de la mémoire de chaque nœud. La correction ajoute 128 octets à zéro après chaque lump en cache et après chaque texture composite, ces dernières étant aussi remises à zéro.

> ⚠️ **Point important pour le matériel :** DOOM attend le temps réel pendant les fondus de transition (« melt »). Le nombre d'images d'un fondu dépend donc de l'horloge et de la vitesse de chaque nœud, ce qui casserait le lockstep sur transputer. **Les nœuds de rendu devront recevoir le temps (les tics) du maître**, pas lire leur propre horloge. Sur PC, l'option `-vtime` (horloge virtuelle) reproduit ce fonctionnement.

**Trafic par lien (3 nœuds, DEMO1) :**
- environ 42-43 Ko par nœud et par image ;
- 1,27 Mo/s à 30 fps, soit **71 %** d'un lien à 1,8 Mo/s ;
- 1,49 Mo/s à 35 fps, soit **83 %** ;
- au total, 128 Ko par image (bande doublée en largeur, plus la palette quand elle change).
- C'est conforme à l'estimation de la section 10.6.

**Travail par nœud (compteurs `DOOM_PROFILE`, DEMO1, 5026 images, vue réduite par défaut) :**
- **Référence (1 nœud) :** 31 200 pixels de colonnes et 15 200 pixels de sols et plafonds par image, soit environ **46 000 pixels par image**.
- **3 nœuds** (pixels de colonnes + pixels de sols, en millions sur toute la démo) :

  | Bande | Colonnes | Sols | Total |
  |---|---|---|---|
  | 0-106 | 53,1 M | 19,7 M | 72,8 M |
  | 106-214 | 55,7 M | 37,2 M | **92,8 M** |
  | 214-320 | 48,1 M | 19,3 M | 67,4 M |

  La bande du milieu fait **27 % de plus que la moyenne**. Il faut donc un **équilibrage dynamique** des largeurs de bande (pas de 2 colonnes).
- **Limite constatée sur PC :** le temps de rendu par nœud baisse peu, de 0,30 s à environ 0,22-0,35 s avec 3 nœuds, et autour de 0,17-0,24 s avec 8 nœuds. **Sur un x86 moderne, la géométrie dupliquée (BSP, murs, plans) coûte à peu près autant que le dessin des pixels.**
  - Sur T800, le dessin d'un pixel est relativement bien plus cher (de l'ordre de 30-40 cycles avant optimisation), donc la part répartie sera plus grande. **Ce ratio reste à mesurer sur le vrai matériel** (phase 1).
  - Estimation brute pour un T805-30, pixels seulement, sans optimisation :
    - 1 nœud : 46 000 px × 35 cycles ≈ 54 ms par image, soit environ 18 fps maximum ;
    - bande la plus chargée sur 3 nœuds : environ 18 500 px, soit environ 22 ms ;
    - auxquels s'ajoute la géométrie dupliquée, pour l'instant inconnue sur T800.
- **Conséquence :** si la géométrie s'avère chère sur T800, il faudra **aussi la répartir**, en découpant le parcours BSP et les murs par bande. Il faudra alors calculer les pas des murs à partir de l'extrémité complète du segment, pour rester identique au bit près. C'est le prochain chantier proposé.

**Mémoire (zone de DOOM, build PC 64 bits) :**
- les 3 démos passent avec une zone de **896 Ko** ;
- avec 768 Ko, DEMO2 échoue ;
- en 32 bits (transputer), les pointeurs sont plus petits, donc le besoin sera un peu inférieur.
- À ajouter hors zone : 4 écrans de 64 Ko (256 Ko), le répertoire du WAD (environ 30 Ko), le code (environ 400 Ko, à mesurer avec le compilateur Helios) et le noyau Helios.
- **Conclusion provisoire :** un T805 de 4 Mo convient largement. Un T800 de 2 Mo est jouable si Helios et le code restent sous environ 700 Ko ; c'est à vérifier.

**Nouveau risque spécifique au T800 :** les définitions de textures (lump TEXTURE1) sont lues à des adresses non alignées sur 4 octets. UBSan le signale. Le x86 le tolère, **mais un T800 lit un mot faux sans erreur** si l'adresse n'est pas alignée. Il faut vérifier comment le compilateur Helios traduit l'accès à un `short` ou un `int` dans une structure non alignée. Sinon, il faudra lire ces structures octet par octet (correction simple et sûre). C'est **à faire avant le premier essai sur matériel**.

## 12. Nouveaux éléments de Duncan (v4 du document, helios.txt, réponse 2) — 2026-12-10

Fichiers dans `input/` : `description portage doom v4.odt`, `helios.txt` (arborescence de `/helios` sur sa machine) et `réponse claude 2.txt`.

### 12.1 Ce qui change dans la v4 du document

| Sujet | v3 | v4 |
|---|---|---|
| Objectif | Porter DOOM | En plus : **utiliser le moins de nœuds possible** pour la résolution choisie ; viser 25-35 fps |
| T805 | 4 × TIP-VPU | **3 × TIP-VPU** (chacun avec en plus un **T400 à 20 MHz / 1 Mo**) + **1 × TIP-CFG** (T805, 4 Mo) |
| GDS-II | T800 à 30 MHz | Marqué **T801** à 30 MHz / 4 Mo dans la table |
| Cartes hôtes | Sans détail | Nombre de cycles d'attente mémoire par carte (B417 : 3, B004 : 4, nœud 2 Mo : 2, nœud 1 Mo : 5) ; carte réseau **IMS B407** (10 Mbit/s) en plus |
| Son | Activable | Peut passer par un **nœud dédié**, au choix vers le PC hôte ou vers une carte son transputer |
| Source du WAD | PC ou SCSI | PC, SCSI **ou réseau (B407)** |
| Compression RLE | Prévue | Seulement « si besoin » |
| Nouveau | — | Lien vers le portage **ansi-doom** ; **Annexe 2 bis** (câblage de test) ; **Annexe 3** (tableau de performances attendues) ; le prompt pour IA a été retiré |

**L'objectif « le moins de nœuds possible » rejoint notre conception.** Le rendu en bandes sur 3 T805 est validé au bit près dans le simulateur. Nos mesures (section 11) montrent que le gain diminue au-delà de quelques nœuds, car chaque nœud refait toute la géométrie.

### 12.2 Nouvelle topologie : la bonne nouvelle

**Câblage en dur des concentrateurs** (en gras dans la v4, par connecteurs à 10 broches, sans passer par la matrice) :

```
 B008 ── USER1 ── T32 ── T33 ── T34 ── T35 ── USER2 ── B008
                   │      │      │      │
                 GDS L0 GDS L1 GDS L2 GDS L3       (lien L2 de chaque T805)
                   │      │      │      │
                  T03    T11    T19    T27         (lien L3 vers la grille)
```

- Les T805 sont **chaînés entre eux** par L0/L1, et les **deux bouts de la chaîne vont directement à la B008** (USER1 et USER2).
- Chaque T805 a son **propre lien vers la GDS-II**, distinct des liens de la chaîne. Les pixels et les tics ne se partagent donc jamais un lien.
- **Annexe 2 bis**, câblage de test avec 3 T805 : USER1 – T32 – T33 – T34 – USER2, GDS L0-L2, et L3 libre (pas de lien vers la grille).
- Correspondance physique : **T32 = Upper 0, T33 = Lower 0, T34 = Lower 1**, et T35 est réservé à la TIP-CFG. La GDS-II est en Upper 1.

**Conséquences :**
1. **La version 1 de DOOM n'a besoin d'AUCUNE configuration de la matrice.** Tout ce qu'elle utilise est câblé en dur : la chaîne de T805, les liens vers la GDS-II et les liens vers la B008. C'est essentiel, car la table de topologie est **remise à zéro à chaque extinction** du MC2 (réponse 3) et le NCM ne marche pas. La grille T00-T31 n'est pas nécessaire pour commencer.
2. **Le maître va naturellement sur la B008** (une B417, à 25 MHz avec 4 Mo). Il a un lien direct vers T32 (USER1) et vers le dernier T805 (USER2). Les tics (environ 8 octets) descendent la chaîne : au plus 2 sauts depuis un des bouts, soit une latence négligeable.
   - **L'« option A » de la section 10.12 est abandonnée,** car les liens « SCSI » n'étaient que des liens de test.
   - Le maître a aussi accès directement au disque (B422 + BlueSCSI) et au PC (clavier, son).
3. **Le chargement du WAD** (4 Mo) se fait depuis le disque de la B008 vers chaque T805 par la chaîne. Au pire, il est relayé 2 fois (environ 1,8 Mo/s par lien), soit quelques secondes. Autre solution : chaque T805 lit le fichier via le serveur de fichiers Helios.
4. **Reste à savoir :** quels emplacements TRAM de la B008 sont reliés à USER1 et USER2 ? Quels transputers de la B008 (B417 ou autre) sont au bout ?

**Erreurs restantes dans la table v4** (script de symétrie de l'annexe, 40 nœuds analysés ; il y en avait 20 dans la v3) :

| Ligne de la table | Indique | Devrait indiquer (déduit de la régularité et de la ligne d'en face) |
|---|---|---|
| T03 L2 | T32 : L1 | **T32 : L3** (la ligne T32 dit L3 → T03 L2) |
| T11 L2 | T33 : L1 | **T33 : L3** |
| T19 L2 | T34 : L1 | **T34 : L3** |
| T27 L2 | T35 : L1 | **T35 : L3** |
| T19 L0 | T18 : L3 | **T18 : L2** |
| T23 L0 | T12 : L2 | **T22 : L2** (T12 L2 va vers T13) |
| T31 L0 | T23 : L3 | **T30 : L2** (T23 L3 va vers T18) |
| T28 L0 | T36 : L0 | T36 (T400) est **non câblé** : le lien est en fait libre |

Les 4 premières lignes sont probablement des restes de l'ancien câblage, côté grille. Les 3 suivantes ressemblent à des fautes de frappe dans le bloc 3 et le bloc 4. **Aucune n'a d'impact sur la version 1,** qui n'utilise pas la grille.

### 12.3 Réponses aux questions de la section 10.10

| N° | Réponse de Duncan | Conséquence |
|---|---|---|
| 1 | Table corrigée dans la v4 ; les liens libres peuvent être reliés à la matrice si besoin | Voir 12.2 |
| 2 | Les liens « SCSI » étaient des liens de test, reliés directement à la B008 à l'époque | Section 10.12 corrigée |
| 3 | **Aucune table chargée** : elle est remise à zéro à chaque extinction | La version 1 se limite aux liens câblés en dur (12.2) |
| 4 | Ne sait pas comment le clavier passe de l'hôte à Helios ; renvoie aux manuels HN10/11/13 | **Bonne piste trouvée** : voir 12.4 |
| 5 | Stéréo impossible avec un seul PCM54, il cherche un autre convertisseur ; le lien de la carte son n'est pas prioritaire ; il faudra sans doute une carte clavier/souris | D'accord : le son n'est pas prioritaire. Le clavier peut passer par l'hôte (12.4) |
| 6 | La B008 gère le DMA ; un pilote côté PC pourrait rediriger le son vers une Sound Blaster | Faisable, et Helios a déjà un modèle de programme côté PC (12.4) |
| 7 | Le coprocesseur de la GDS-II passera par son **port DMA, relié directement au bus de la VRAM** | Bien : la copie vers la VRAM ne prendra plus le bus du T801 |
| 8 | Outil **ISPY** ; arrondi possible ; d'autres versions seront essayées | Voir la remarque ci-dessous |
| 9 | Arborescence de Helios fournie ; les en-têtes sont dans les sources Helios-NG ; la version du compilateur suivra | Voir 12.4 |

**Remarque sur le 1,8 Mo/s (question 8) :** le maximum théorique d'un lien à 20 Mbit/s en sens unique est de 20×10⁶ / 11 bits ≈ **1,82×10⁶ octets/s**. Une valeur de 1,8 Mio/s (1,89×10⁶ octets/s) serait **au-dessus** de ce maximum. La mesure ISPY est donc forcément en **10⁶ octets** : un lien est saturé à 99 %. Nos calculs (en 10⁶) restent valables.

### 12.4 Ce qu'apporte l'arborescence de Helios (`helios.txt`)

**Compilateur et bibliothèques :**
- Commandes `bin/c`, `bin/cc` et `bin/clink`, assembleur `asm`, préprocesseur de macros `ampp`.
- Bibliothèques `lib/c.lib`, `Clib`, `Posix`, `FpLib.t8` / `flib.t8` (calcul flottant T800), `bsd.lib`, `vect.lib`, `farm.lib` (fermes de processeurs), `RmLib` (gestionnaire de ressources).
- Fichiers de démarrage `c0.o`, `cstart.o`, `s0.o`.
- `samath.t8`, `salib`, `sa0.o` et `bin/sarun` : un mode **« standalone »** qui fait tourner un programme sans le noyau Helios complet. **C'est intéressant pour les nœuds de rendu et la GDS-II :** plus de mémoire libre et pas d'ordonnanceur à partager.
- `local/lib/alloca.c` existe, mais notre code n'en dépend déjà plus.

**En-têtes utiles** (dans `include/`) :
- `link.h` et `linkio.h` : accès direct aux liens, pour les messages de bandes et de tics ;
- `posix.h`, `nonansi.h`, `thread.h`, `sem.h`, `process.h` ;
- `ioevents.h` (clavier) ; `graph.h` et `gsp.h` (graphisme).

**Clavier de l'hôte (question 4), réponse probable :** `include/ioevents.h` (vérifié dans les sources Helios-NG) définit :
- `Event_Keyboard` ;
- une structure `Keyboard_Event { WORD Key; WORD What; }` ;
- les valeurs `Keys_KeyUp` / `Keys_KeyDown`.

Le serveur clavier de Helios transmet donc des **appuis et relâchements séparés**, exactement ce dont DOOM a besoin. Il y a aussi les pilotes `lib/keyboard.d` et `b020_kbd.d`. Reste à vérifier sur la machine :
- si le serveur d'E/S du PC fournit ces événements (avec `keyboard.yes` / `keyboard.no` et `host.con`) ;
- si `Key` contient un code de touche brut.

**Graphisme et GDS-II :**
- Pilotes `lib/newgds2.d`, `newgds.d`, `newg300.d` et `newg332.d` : **Helios a déjà un pilote pour la GDS-II et le G300**.
- Et surtout, la **source C** `local/xsrc/devices/newg300.c` (avec `screen.c`, `screen.h`, `hardware.h`) du serveur X pour le G300. Elle contient presque certainement **l'initialisation du G300 et ses réglages vidéo**. C'est la meilleure référence pour programmer le 640×480 à 60 Hz et le CLUT : cela évite de tout tirer du manuel.

**Programme côté PC :** `pc_graph/` contient `msgserv`, `msgtsr` (des TSR DOS) et `msgbind.c` : un mécanisme où un programme Helios envoie des messages à un programme qui tourne sur le PC. **C'est le modèle à suivre pour le son via la Sound Blaster (question 6),** voire pour le clavier si `ioevents` ne suffit pas.

**Configuration réseau :** `etc/default.map`, `4x8.map`, `default.rm` et `4x8.rm` (cartes de ressources), `bin/startns`, `network`, `rboot`, `pa_rboot`, `pa_reset` et `lib/tfm`. Ce sont les outils Helios pour démarrer des programmes sur des nœuds précis : un fichier `.rm` décrivant juste B008 + T32-T35 + GDS-II suffira pour la version 1.

**Sources Helios-NG** (github.com/axelmuhr/Helios-NG, GPL v3) :
- le compilateur est dans `cmds/cc`, avec un générateur de code transputer dans `cmds/cc/TRAN` ;
- la compilation documentée de Helios-NG vise un hôte Sun4 ; **aucune chaîne croisée Linux** n'est documentée.
- **Pour plus tard :** lire `cmds/cc/TRAN` pour savoir comment sont compilés les accès aux `short` et aux champs non alignés, le risque signalé en section 11. Ce sera peut-être un jour la base d'un compilateur croisé sur le serveur Debian.

### 12.5 Le portage ansi-doom (lien de la v4)

github.com/GroundUpCoder/ansi-doom : « DOOM en un seul fichier C », en **C99** (pas C89), basé sur **doomgeneric / Chocolate Doom**. Il n'utilise ni flottants ni entiers 64 bits, a 7 fonctions à fournir par la plateforme et est sous licence GPL-2.0. C'est un banc d'essai pour petits compilateurs, avec 5 commits.

**Mon avis : on garde notre base linuxdoom-1.10 en C89 strict.**
- Le C99 ne passera pas avec le compilateur Perihelion (déclarations au milieu du code, commentaires `//`, etc.).
- Notre version est déjà vérifiée au bit près sur les 3 démos, avec le rendu en bandes intégré.
- Chocolate Doom a aussi un comportement de démos différent sur certains points.
- **Une idée à reprendre :** son `FixedDiv` sans flottant. Il serait utile si un T400 ou un T2xx, sans unité flottante, devait un jour exécuter la logique de jeu. Les T805 et le T801 ont une unité flottante, donc ce n'est pas urgent.

### 12.6 L'Annexe 3 (performances attendues) : mon analyse

Le tableau suppose que les nœuds envoient une image **déjà en 640×480** (307 200 octets), compressée ou non. Notre conception est différente, et ses chiffres sont trop pessimistes pour le 640×480 :
- les nœuds envoient **la moitié de l'image** : le 320×200 doublé en largeur, soit 128 000 octets par image. C'est 3,84 Mo/s à 30 fps, **71 % de chaque lien avec 3 T805**, mesuré dans le simulateur ;
- la GDS-II ne fait que **répéter des lignes** (×2,4) en VRAM : environ 9,2 Mo/s de copies de mots à 30 fps, sans aucune décompression ;
- **à confirmer** par un essai de débit mémoire sur la GDS-II (phase 1).

**La compression RLE est déconseillée** pour DOOM : l'image texturée a très peu de suites de pixels identiques. On ne gagnerait que sur le ciel et des sols unis, au prix de temps de calcul sur les nœuds *et* sur la GDS-II. Notre débit sans compression suffit déjà. Je la garde en option « si besoin », comme dans la v4.

**800×600 et 1024×768 :** l'écran LCD exige du 640×480 à 60 Hz (section 10.6), donc ces modes ne servent pas pour l'instant. Avec la même méthode, il suffirait d'agrandir l'image source et d'ajouter des nœuds. Le débit des 4 liens de la GDS-II deviendrait alors la limite, comme l'indique le tableau.

### 12.7 Plan mis à jour

- **Phase 1 (matériel) :**
  - « hello » en mode standalone (`sarun`) sur un T805 ;
  - mesurer le coût d'un pixel et de la géométrie ;
  - mesurer le débit de copie de la GDS-II ;
  - initialiser le G300 à partir de `newg300.c`.
- **Phase 2 :** le maître sur la B008 diffuse les tics par USER1 et USER2 vers la chaîne T32-T34 ; les T805 rendent leur bande et l'envoient à la GDS-II par L2. **Aucune configuration de la matrice.**
- **Phase 3 :** clavier par `ioevents` (appuis et relâchements) ; son plus tard par un programme côté PC, sur le modèle de `msgserv`, ou par la carte T225.

### 12.8 Nouvelles questions pour Duncan

1. **B008 :** quels emplacements TRAM et quels transputers sont reliés à **USER1** et **USER2** ? Peut-on y mettre une B417 comme maître ?
2. **Le câblage actuel est-il celui de l'Annexe 2 bis** (3 T805, L3 libres, USER2 sur T34) ?
3. **GDS-II : T800 ou T801 ?** La table v4 indique T801, ce qui changerait l'accès mémoire (bus non multiplexé, plus rapide). Pour le coprocesseur, quel lien de la GDS-II reste libre (`*` dans l'Annexe 2 bis) ?
4. **Envoyer quelques fichiers de sa machine Helios** pour que je les lise :
   - `local/xsrc/devices/newg300.c`, `screen.c`, `screen.h`, `local/xsrc/hardware.h` ;
   - `include/ioevents.h`, `link.h`, `linkio.h`, `graph.h`, `gsp.h` ;
   - `host.con` ;
   - `etc/default.rm` et `etc/default.map` ;
   - `pc_graph/pc/msgserv.c` et `pc_graph/xp/msgbind.c` ;
   - `examples/makefile` (options de compilation).
5. La version du compilateur (`c -v` ou équivalent), comme prévu.
6. **Clavier :** que contiennent `lib/keyboard.yes` et `keyboard.no` ? Le serveur d'E/S du PC est-il lancé avec le clavier « brut » ?

## 13. Pilotes GDS-II et en-têtes Helios 1.31 (reçus le 2026-12-10)

Fichiers fournis :
- `input/drivers gds2 /newg300.d` et `newgds2.d` (le nom du dossier se termine par une espace) ;
- `input/include.tar.gz` (477 fichiers d'en-tête).

Les pilotes sont des **modules Helios compilés** (code transputer), pas du code source. Je les ai lus avec un petit désassembleur transputer écrit pour l'occasion.

### 13.1 Les pilotes vidéo

| Pilote | Date | Rôle |
|---|---|---|
| `newg300.d` | 1990 | Pilote G300 générique. Prend **tous les registres du G300 tels quels** dans la configuration. |
| `newgds2.d` | 1991 | Pilote propre à la GDS-II. Calcule une partie des registres et affiche ses réglages. |

**Ce qu'ils révèlent :**
- **Les réglages vidéo ne sont pas codés en dur : ils sont lus dans une configuration de périphérique.** Il s'agit vraisemblablement de `etc/devinfo.net`, compilé avec `bin/gdi`, à vérifier.
- Mots-clés lus par `newg300.d` :
  - taille et horloge : `SCREEN_WIDTH`, `SCREEN_HEIGHT`, `VIDEO_CLOCK`, `REV_B`, `BOOT_VALUE`, `VRAM_START` ;
  - timings horizontaux : `LINE_TIME`, `HALF_SYNC`, `BACK_PORCH`, `DISPLAY`, `SHORT_DISPLAY`, `BROAD_PULSE` ;
  - timings verticaux : `V_SYNC`, `V_BLANK`, `V_DISPLAY` ;
  - mémoire et contrôle : `LINE_START`, `TRANSFER_DELAY`, `MEM_INIT`, `CONTROL_REGISTER`, `MONOCHROME`.
- Mots-clés lus par `newgds2.d` :
  - mode et démarrage : `SELECT_MODE`, `GDS2_MODE`, `BOOT_LOC`, `C_REG` ;
  - timings : `HALF_S`, `BACK_P`, `WIDTH_2`, `VSY`, `VBL`, `HEIGHT_2`, `L_TIME` ;
  - mémoire et registres : `MEM_INI`, `TR_DEL`, `M_REG`, `REV`, `RES0`, `RES1`, `VRAM_BASE` ;
  - clavier : `KBD_TYPE` (`UK` par défaut).
  - Il **calcule lui-même** le front porch, le short display et le broad pulse, et affiche chaque registre sous la forme « nouvelle valeur <-- ancienne ».
  - Il choisit l'adresse de début d'image (« top of screen ») selon deux formules, ou la fixe au début de la RAM.
- **Valeurs par défaut** trouvées dans `newgds2.d` : 1024 × 768, **60 Hz**, 8 bits par pixel. Avec `newg300.d`, la constante 25000 correspond probablement à l'horloge vidéo par défaut, en kHz (**25 MHz**).
- Le pilote GDS-II vérifie un « registre de configuration mémoire » et quitte avec une erreur si la valeur est inattendue.

**Conséquences pour le projet :**
1. **Le 640×480 à 60 Hz se règle probablement par configuration, sans écrire de pilote.** Il suffit de donner les bonnes valeurs dans la configuration lue par le pilote GDS-II. Duncan peut l'essayer **dès maintenant**, sans DOOM : si le bureau X ou un programme de test s'affiche correctement sur l'écran LCD, la question de la vidéo est réglée.
2. Pour DOOM, la GDS-II tournera probablement sans Helios (mode standalone), donc sans ce pilote. **On reprendra alors les mêmes valeurs de registres,** relevées sur une configuration qui marche.
3. Il faut la **configuration actuelle** : le fichier `etc/devinfo.net` et, si elle existe, sa source texte. On y verra les valeurs utilisées aujourd'hui pour la GDS-II et l'adresse des registres.

### 13.2 Les en-têtes : ce qui compte pour le portage

**Types de base** (`helios.h`, `limits.h`) :
- `int`, `long` et les pointeurs font 32 bits ; `short` fait 16 bits ;
- **`char` est NON SIGNÉ** (`CHAR_MIN 0`). C'est un risque majeur pour DOOM (voir 13.3).

**Accès direct aux liens** (pour les messages de bandes et de tics) :

| Niveau | Fonctions |
|---|---|
| Sous Helios (`link.h`) | `AllocLink`, `LinkIn(size, link, buf, timeout)`, `LinkOut(...)`, `FreeLink`, `Configure(LinkConf)`. Un lien passé en mode `Link_Mode_Dumb` peut être piloté directement. |
| Sans Helios (`chanio.h`) | `link_out_data(l,d,s)`, `link_in_data(l,d,s)`, `alt(timeout, n, chans)`. Ce sont des instructions `in` / `out` directes sur les canaux matériels, **sans aucun surcoût**. |

**Instructions transputer accessibles en C** (`asm.h`, `bytblt.h`) : `_operate(code, ...)` produit n'importe quelle instruction, par exemple `ldtimer_()`, `move_()` ou `tin_()`. Pour les copies, `bytblt.h` fournit :
- `bytbltall_(src, dst, srcstride, dststride, height, width)` (`move2dinit` + `move2dall`) : **copie 2D matérielle**. C'est exactement ce qu'il faut sur la GDS-II pour placer une bande de 200 lignes en VRAM et répéter les lignes pour l'agrandissement ×2,4 ;
- `bytbltnonzero_` et `bytbltzero_` : copies avec transparence.

**Temps :**
- `gettimeofday()` existe (`sys/time.h`) ;
- `clock()` compte en centièmes de seconde ;
- `ldtimer_()` donne le timer matériel (1 µs en priorité haute, 64 µs en priorité basse).
- Notre `I_GetTime` se porte donc tel quel.

**Clavier** (`ioevents.h`, `syslib.h`) :
- confirmé : `Keyboard_Event { WORD Key; WORD What; }` avec `Keys_KeyUp` / `Keys_KeyDown` ;
- activation par `EnableEvents(Stream *stream, word mask)` avec le masque `Event_Keyboard`.
- **Il reste à savoir sur quel flux** (probablement `/keyboard` ou la console du serveur d'E/S) et si `Key` est un code de touche brut.

**POSIX :** `posix.h`, `unistd.h`, `fcntl.h`, `dirent.h` et `sys/stat.h` sont présents. Nos E/S en `stdio` pur sont donc largement couvertes.

### 13.3 Bug trouvé grâce aux en-têtes : `char` non signé (corrigé et vérifié)

**Le problème :** sous Helios, `char` est **non signé** (comme sur ARM). Or linuxdoom range les déplacements du joueur dans des `char` signés : les champs `forwardmove` et `sidemove` de `ticcmd_t`.
- Sur transputer, reculer ou se déplacer vers la gauche serait devenu « +200 » au lieu de « −56 ».
- Les démos se seraient **désynchronisées dès la première seconde**.

**Le test :** on recompile avec `-funsigned-char` sur le PC, ce qui reproduit le comportement du compilateur Helios. Résultat avant correction : **5020 images différentes sur 5066** dans DEMO1, 3816 sur 3876 dans DEMO2 et 2073 sur 2174 dans DEMO3.

**La correction :** `signed char` explicite dans `d_ticcmd.h`.
- La version compilée avec `-funsigned-char` donne alors **0 image différente** sur les 3 démos, sur 1 nœud comme sur 3 nœuds.
- La recherche fichier par fichier ne trouve aucune autre dépendance au signe de `char`.

**Outillage ajouté :**
- `make check-uchar` rejoue les 3 démos avec `char` non signé et les compare image par image.
- Le Makefile suit désormais les dépendances aux en-têtes (`-MMD`). Sans ce suivi, un premier test avait utilisé des fichiers compilés périmés.
- `make check-c89` et `make test` restent sans erreur.

### 13.4 Nouvelles questions pour Duncan

1. **Configuration des périphériques :** peut-il envoyer `etc/devinfo.net` et sa source texte, si elle existe (chercher les fichiers contenant `GDS2_MODE` ou `HALF_S`) ? On y verra les valeurs actuelles de la GDS-II.
2. **Essai rapide sans DOOM :** l'écran LCD affiche-t-il quelque chose avec le pilote `newgds2` tel qu'il est configuré aujourd'hui ? Sinon, je peux calculer les valeurs pour le 640×480 à 60 Hz (horloge de 25 MHz) dans le format de ce fichier, dès que je connais ses valeurs actuelles.
3. **Clavier :** quel nom de flux faut-il ouvrir pour recevoir `Event_Keyboard` (`/keyboard`, `/console`, `/window/console`) ? Le fichier `host.con` suffira à le savoir.
4. La version du compilateur C (`c -v` ou équivalent), toujours en attente.

## 14. Nouveaux éléments du 2026-12-11 (réponses 3 et 4, ISPY, archive helios-ncm, demande NCM, avis de Gemini)

Fichiers dans `input/` :
- `réponse claude 3.txt` et `réponse claude 4.txt` ;
- `B008scsi.txt` (sortie d'ISPY) ;
- `helios-ncm.tar.gz` : l'arborescence Helios 1.31 complète de la machine hôte et le pack NCM/Multitool (`Ncm_mc2/`) ;
- `cahier des charges claude boot MC32 1.txt` et `… 2.txt` : demande d'outil pour le NCM ;
- `réponse gemini.txt`.

### 14.1 Réponses de Duncan

| Question | Réponse | Conséquence |
|---|---|---|
| Configuration GDS-II (13.4-1) | L'ancienne configuration qui marchait est **perdue** (disque dur mort). Le `devinfo.net` fourni n'est pas configuré. | On repart des formules : voir 14.3, **valeurs prêtes à essayer**. |
| Essai d'affichage (13.4-2) | Rien n'est affiché actuellement. | L'essai de 14.3 est la prochaine étape matérielle. |
| `host.con` (13.4-3) | Fourni dans l'archive | Voir 14.5 |
| Version du compilateur | **« Helios C version 2.08 » du « 32/07/1992 »** (date telle quelle, sans doute juillet 1992) | C'est le compilateur des en-têtes reçus, `char` non signé (13.3). |
| Unité ISPY (Q8) | ISPY 3.23 sans arrondi : voir 14.2 | — |

### 14.2 Sortie d'ISPY (`B008scsi.txt`) : la B008 réelle

```
 # Part     rate Link# [ Link0 Link1 Link2 Link3 ] RAM,cycle
 0 T805d-24 297k 0     [ HOST  ...   1:1   ...  ] 4K,1 4096K,3
 1 T800d-25 1.8M 1     [ ...   0:2   2:1   ...  ] 4K,1 4096K,3
 2 T801b-24 1.8M 1     [ ...   1:2   3:1   ...  ] 4K,1 2048K,2
 3 T800d-20 1.8M 1     [ ...   2:2   ...   ...  ] 4K,1 1024K,3
```

- **La B008 forme une chaîne** de 4 TRAM, chacun relié au suivant par son lien L2 vers le lien L1 du suivant :
  - n° 0 (lien vers le PC) : **T805, 4 Mo, 3 cycles d'attente mémoire** ;
  - n° 1 : T800-25 à 4 Mo (B417) ;
  - n° 2 : **T801** à 2 Mo, 2 cycles (la mémoire la plus rapide) ;
  - n° 3 : T800-20 à 1 Mo.
- ISPY n'affiche que les transputers « classiques » : il manque les deux T222 (SCSI B422 et Ethernet B407) qui figurent dans `etc/B008SCSI.RM`.
- La valeur « 1.8M » reste la même sans arrondi. Elle ne peut pas être en Mio/s : 1,8 Mio/s (1,89×10⁶ octets/s) dépasserait le maximum physique d'un lien (environ 1,82×10⁶ octets/s). **Elle est donc en millions d'octets par seconde, et les liens sont saturés, conformément à 12.3.**
- **Pour le maître de DOOM :** le n° 0 (T805, 4 Mo, relié au PC) est le candidat naturel. *Remplacé par 18.13 : le maître va sur le slot 1 (B417), le slot 0 garde la racine Helios et le boot Parsytec.* Il reste à savoir quels liens de quels TRAM vont vers USER1 et USER2 (question 12.8-1, toujours ouverte).

### 14.3 Affichage 640×480 à 60 Hz : valeurs calculées pour le G300

**Sources retrouvées dans l'archive** (`helios13/local/xsrc/devices/`) :
- `newg300.c` : le code **source** du pilote G300 du serveur X Perihelion ;
- `newxrc` : son fichier de réglages, avec des profils d'écran et les formules de calcul.

**Ce qu'on y apprend :**

| Élément | Valeur dans `newg300.c` | Remarque |
|---|---|---|
| Base des registres du G300 | `0x40000000` | **Faux pour la GDS-II** : le manuel donne `0x00400000` (voir section 16). |
| Base de la VRAM | `0xC0000000` | **Faux pour la GDS-II** : le manuel donne `0x80200000`. |
| Ordre d'initialisation | `BOOT_LOCATION`, `CONTROL_REGISTER` = 0, top of screen, timings, `MASK_REGISTER` = 255, puis `CONTROL_REGISTER` | — |
| Horloge vidéo (PLL du G300) | `BOOT_LOCATION` = horloge / 5 (`| 0x20` pour un G300 révision B) | **25 MHz donne la valeur 5.** C'est cohérent avec les pas de 5 MHz notés en section 10.6. |
| Registres calculés automatiquement | `DISPLAY` = largeur / 4, `SHORT_DISPLAY` = display − line_time / 2, `BROAD_PULSE` = 2 × half_sync + back_porch + short_display, `V_DISPLAY` = 2 × hauteur, `MEM_INIT` = 512 − transfer_delay | — |
| `TRANSFER_DELAY` | (7 × horloge + 39) / 40 + 12, limité à back_porch − 1 | — |

**Valeurs proposées pour le VESA 640×480** (25 MHz au lieu de 25,175 MHz, soit 59,5 Hz au lieu de 59,94 Hz), vérifiées par calcul :

```
screen_width   = 640
screen_height  = 480
video_clock    = 25      # MHz  -> BOOT_LOCATION = 5
line_time      = 200     # 800 pixels par ligne -> 31,25 kHz
half_sync      = 12      # synchro H = 96 px
back_porch     = 12      # 48 px   (front porch = 200-24-12-160 = 4 unités = 16 px)
v_sync         = 4       # 2 lignes
v_blank        = 78      # 45 lignes de blanking -> 525 lignes -> 59,52 Hz
transfer_delay = 11      # doit rester < back_porch (le calcul automatique donne 11)
# calculés : display 160, short_display 60, broad_pulse 96, v_display 960, mem_init 501
```

**Autre profil, déjà fourni par Perihelion** (« 640 x 480 (eg a VGA) » dans `newxrc`) : `line_time 202`, `half_sync 8`, `back_porch 15`, `v_sync 15`, `v_blank 26`.
- Il donne 60,0 Hz, mais avec des timings non VESA : synchro horizontale de 64 px, 515,5 lignes, et une synchro verticale de 7,5 lignes.
- **Je recommande d'essayer d'abord les valeurs VESA ci-dessus,** puis celui-ci si l'écran LCD refuse.

**Points non vérifiés :**
1. **Polarité des synchros.** Le VESA 640×480 attend des synchros négatives. *Résolu en section 16 :* un G300B sort des synchros toujours actives basses, et on ne peut pas changer la polarité.
2. **Révision du G300** (A ou B) : elle change `BOOT_LOCATION` et la valeur de démarrage du `CONTROL_REGISTER` (0x870001 en révision B).
3. **Où le pilote `newgds2.d` lit ses réglages.** Ses mots-clés (`HALF_S`, `BACK_P`, `L_TIME`, `VSY`, `VBL`…) ne sont pas ceux de `newxrc`. C'est probablement le fichier de ressources du serveur X (`xhelios`). Il faudra donc **traduire les mêmes valeurs** dans ses mots-clés : `L_TIME` = 200, `HALF_S` = 12, `BACK_P` = 12, `VSY` = 4, `VBL` = 78, `TR_DEL` = 11, `WIDTH_2` / `HEIGHT_2` = 640 / 480 (à confirmer en lançant `xhelios` sur la GDS-II, qui affiche ses registres).

**Essai proposé à Duncan :**
- lancer le serveur X sur la GDS-II (`remote -d gds2 run xhelios`, cf. `startx`) avec ces valeurs, avec l'Ethernet ou le X de la B008 ;
- ou, plus simplement, utiliser un petit programme standalone qui programme le G300 et dessine une mire. *Fait : voir section 16.*

### 14.4 Le problème du NCM : une piste sans rien développer

Contenu de `Ncm_mc2/` :
- NCM version 3.0 (901204), modifié en 2010 pour le MC 2/32 ;
- binaires NCM (`NCMIM32.BIN`, `NCM8M32.BIN`, tirés de Parix 1.2 d'après `boot_mc32.BAT`, et `NCM4M32.BIN` dans `config2/`) ;
- outils DOS `boot_ncm`, `saconfig`, `iserver` ; outils Helios `boot_ncm`, `hconfig` ;
- Multitool (occam : `.TSR`, `.CEX`) ;
- exemples de fichiers `.DSC` / `.MAP` et cartes Helios `.RM`.

**Ce que révèle `saconfig` (version 1.2 du 20/05/1992, chaînes de `SACONFIG.BTL`) :**

```
-l <number> link number of the root transputer to the NCM
-u <UserID> configure nets via ConfigIn (needs NCM 4.0 or later)
```

avec les messages d'erreur « The Network Configuration Manager is not responding … Have you got a link connected to the machine's user entry ? » et « This NCM-version does not support user-function via ConfigIn. »

**Conclusion :**
- **`saconfig` sait déjà envoyer une configuration entière par ConfigIn,** sans passer par l'entrée « user » (celle dont le « Ringing » échoue), à condition que le NCM chargé soit en version **4.0 ou plus**.
- Les binaires `NCMIM32.BIN` / `NCM8M32.BIN` viennent de Parix 1.2 (1992), donc sont probablement en version 4.x. **C'est à essayer avant d'écrire quoi que ce soit :**

```
boot_ncm -yes -l 3 -i ncmim32.bin -b ncm8m32.bin      (déjà fonctionnel chez lui)
saconfig -l 3 -u 1 -s -m mypipe32.dsc                  (même lien que ConfigIn, UserID 1 ou 2)
saconfig -l 3 -u 1 -a                                  (état du système)
```

- Si le message « does not support user-function via ConfigIn » apparaît, le NCM est trop ancien : il faudra chercher un NCM 4.x (Parix) ou passer au développement.
- **`hconfig` (Helios) n'a pas d'option `-u`.** Sous Helios, il faudrait donc soit lancer `saconfig` sous DOS, soit écrire l'outil demandé.
- **À vérifier aussi :** `NCM8M32` ou `NCM4M32` ? Le README du Multitool dit « Ensure that you have the NCM system software for the right NCU processor type (T414 or T800) ». Les noms en `4` et `8` désignent probablement un NCU à T414 ou à T800. **La demande mentionne `NCM4M32.bin`, alors que le script `boot_mc32.BAT` charge `ncm8m32.bin`** : quel processeur porte le NCU de son MC2 ?

**Sur la demande de nouvel outil (cahier des charges 1 et 2) :**
- **Faisable,** mais c'est un projet à part entière, séparé du portage de DOOM.
- Le protocole du NCM n'est **pas documenté** dans ces fichiers. Les sources occam (`.TSR`) sont au format « fold » du TDS, en partie binaire, et le moniteur interactif du NCM est piloté par des commandes d'une lettre (S, L, A, B, U, V, Q d'après `TOPLEVEL.TKT`). Il faudrait **désassembler** `NCMCTRLM.CEX` (le programme côté hôte), `SACONFIG.BTL` et éventuellement `NCM8M32.BIN`, avec le désassembleur transputer écrit pour les pilotes GDS-II.
- **Ordre proposé :**
  1. essayer `saconfig -u` (aucun développement) ;
  2. si cela marche, un simple script ou un utilitaire qui convertit le `.RM` Helios en `.DSC` suffit ;
  3. sinon, rétro-ingénierie du protocole ConfigIn, puis outil en C (DOS et Helios).
- Les manuels Parsytec cités (par-ncm.pdf, par-hel-*.pdf) décrivent peut-être les formats `.DSC` / `.MAP`. Ils restent à lire.

### 14.5 Autres trouvailles dans l'archive

- **`host.con`** : `box = b008`, `link_base = 0x150`, `Xsupport` activé (nécessaire pour que le serveur d'E/S transmette clavier et souris), `processor_memory = 0x400000`.
  - **Clavier pour DOOM :** avec `Xsupport`, le serveur d'E/S du PC envoie des événements clavier bruts. C'est le chemin à utiliser, via `EnableEvents` et `Event_Keyboard`.
- **Cartes réseau Helios existantes** dans `etc/` :
  - `B008-GDS.RM` (1998) : la GDS-II déclarée en `terminal gds2`, mémoire 2 Mo, type T800, reliée par 2 MTM ;
  - `B004-GDS.RM` ; `B008SCSI.RM` : B008 en chaîne 00-01-02-03, avec Ethernet sur 02 et SCSI sur 03.
- **`users/root/doom-transputer/`** : un projet daté du 18 octobre, généré par une autre IA, avec `network.rm`, `i_video_gds2.c`, `d_net_parsytec.c`, etc.
  - Il décrit une ancienne architecture (B004 comme hôte, maître sur un T800 de la grille, T225 avec 64 Ko, GDS-II sur T03).
  - Son `network.rm` utilise une syntaxe inventée (commentaires `//`, `subnet`, `CONTROL`…) qui ne correspond pas aux vraies cartes `.RM` de `etc/`.
  - **À ne pas reprendre tel quel.** Notre code (dépôt `doom-transputer`) le remplace.

### 14.6 L'avis de Gemini (`réponse gemini.txt`) : mon analyse

Gemini dit que mon diagnostic sur le 640×480 était « pessimiste » parce que j'aurais prévu d'envoyer l'image 640×480 complète. **C'est inexact :** depuis la section 10.6, la conception envoie le 320×200 doublé en largeur, environ 43 Ko par nœud et par image, et la GDS-II répète les lignes. Le calcul de Gemini (1,28 Mo/s par lien, 71 %) **est d'ailleurs le nôtre**, mesuré dans le simulateur (section 11). Le « 9,2 Mo/s » ne vient que du calcul théorique de départ, sans agrandissement par la GDS-II.

Sur ses deux propositions de code :
1. **Le « RLE géométrique » par colonnes, avec 0 comme couleur transparente, ne convient pas :**
   - l'index 0 de la palette est une **vraie couleur** (noir), présente partout dans DOOM ;
   - ne pas envoyer des pixels suppose que la GDS-II conserve ceux de l'image précédente, ce qui est faux avec un double tampon ;
   - le ciel dépend de l'angle de vue, donc la GDS-II ne peut pas le dessiner sans connaître la géométrie ;
   - `PutMsg` par segment (en-tête Helios de plusieurs mots pour quelques pixels) coûterait bien plus cher que d'envoyer la bande brute ;
   - surtout, le débit brut tient déjà dans les liens (71 %).
   - **Je ne retiens pas cette proposition.**
2. **Lecture octet par octet des structures du WAD :** c'est la même correction que j'avais signalée (section 11), à faire. Une réserve : sa structure d'exemple (`vpu_maptexture_t`) ne correspond pas à la vraie `maptexture_t` de DOOM, qui a un champ `masked` de 4 octets et un `columndirectory`. Je ferai la correction dans notre code, testée comme le reste au bit près.

### 14.7 Prochaines étapes

**Pour Duncan (essais sur la machine) :**
1. Essayer `saconfig -l 3 -u 1 -a` puis `-s -m <fichier>.dsc` (14.4), et me dire quel message il obtient.
2. Me dire si son NCU porte un T414 ou un T800 (`NCM4M32` ou `NCM8M32`).
3. Afficher sur la GDS-II avec les valeurs VESA de 14.3, ou me demander le programme de mire standalone.

**De mon côté :**
- lectures non alignées du WAD (`maptexture_t`, `mappatch_t`, etc.), testées au bit près ;
- le programme de mire G300 en C89 si Duncan le souhaite ;
- l'outil NCM, seulement si `saconfig -u` ne suffit pas.

## 15. Lectures du WAD sûres pour le T800 (2026-12-11) — fait et vérifié

**Le risque :** un T800 n'a ni lecture 16 bits, ni lecture non alignée. Un mot lu à une adresse qui n'est pas multiple de 4 renvoie **une autre valeur, sans erreur**. Le code d'origine plaque des structures C sur les données du WAD : cela marche sur x86, mais pas forcément sur transputer.

**Le recensement** a été fait avec UBSan (`-fsanitize=alignment`), qui signale sur PC chaque accès qu'un T800 lirait de travers. Les lumps eux-mêmes sont toujours chargés à une adresse alignée par `Z_Malloc`, donc seuls les accès **à l'intérieur** des lumps posaient problème.

| Endroit | Problème | Correction |
|---|---|---|
| `r_data.c`, lecture de TEXTURE1/2 | Les entrées `maptexture_t` (22 + 10 × n octets) commencent à des positions quelconques ; leurs champs `int` sont donc non alignés | Lecture octet par octet aux positions du format (`MAPTEX_*`, `MAPPATCH_*`) |
| `r_things.c`, noms des sprites | `*(int *)` sur une chaîne littérale, dont l'alignement n'est pas garanti | `memcpy` |
| `p_setup.c`, tous les chargeurs de cartes (sommets, segments, sous-secteurs, secteurs, nœuds BSP, objets, lignes, côtés) | Pas de problème d'alignement, mais un risque proche : ces lectures supposent que le compilateur ne rembourre pas les structures de `short`. Certains compilateurs Norcroft arrondissent la taille des structures à 4 octets (`mapthing_t` passerait de 10 à 12), ce qui décalerait toutes les cartes | Lecture des enregistrements octet par octet, avec leur taille réelle dans le fichier (`MAP*_SIZE` dans `doomdata.h`) |
| `w_wad.c` | Les structures encore plaquées sur le WAD (`wadinfo_t`, `filelump_t`, en-tête de `patch_t`, `post_t`) ont une disposition naturelle | **Vérification à la compilation** : si le compilateur Helios les dispose autrement, la compilation échoue avec un message clair au lieu de produire des données fausses |

Les fonctions `M_ReadShortLE` et `M_ReadLongLE` (`m_swap.c`) lisent les octets un à un, en petit-boutiste. Elles sont en C89 strict et ne dépendent d'aucun comportement propre au compilateur (extension de signe faite à la main).

**Vérifications** (sur le serveur) :
- **0 accès non aligné** avec UBSan sur les 3 démos et sur les 9 cartes de l'épisode 1 (`make check-align`, nouvelle cible).
- **Images identiques au bit près** à la version précédente : 3 démos (11 116 images) et 9 cartes (1500 images chacune, comparées avec une copie de l'ancienne version).
- Toujours sans erreur : `make check-c89`, `make check-uchar` (démos identiques avec `char` non signé) et `make test`.
- Nouvelle option PC `-quitafter n` : quitte après n images, utile pour les tests automatiques.

**Hypothèse restante** (raisonnable, à confirmer avec le compilateur) : un `short` situé à une adresse **paire** est lu correctement par Helios C. C'est le cas de tout tableau de `short` en C, donc c'est forcément géré. Seuls les accès de ce type subsistent : la table BLOCKMAP et les en-têtes des patches.

**Hors de la portée des tests :** l'écran de fin d'épisode, les menus et l'intermission ne sont pas joués automatiquement. Ils n'utilisent que des patches, alignés par construction.

**Bug d'origine repéré au passage, non corrigé :** dans `g_game.c:495`, `memset (mousebuttons, 0, sizeof(mousebuttons))` n'efface que 4 ou 8 octets, car `mousebuttons` est un pointeur. C'est sans effet sur les démos.

## 16. Mire G300 et carte mémoire de la GDS-II (2026-12-11) — écrite, testée en simulation

### 16.1 Ce que dit le manuel de la GDS-II

Le PDF du manuel (*GDS-II Graphic Display Subsystem V1.1 (G300 B02)*, 125 pages scannées, transputer.net) a été lu page par page.

**Carte mémoire (chapitres 3.3 et 9.7)**, en adresses octet :

| Élément | Adresse | Remarque |
|---|---|---|
| DRAM | `0x80000000`–`0x801FFFFF` | 2 Mo |
| VRAM | `0x80200000`–`0x803FFFFF` | 2 Mo, contiguë à la DRAM |
| Ident | `0x00000000` | Lecture seule. Bit 0 = 0 ; bit 8 = 1 pendant le VSYNC |
| Reset | `0x000000C0` | Écriture seule. Bits 0-3 = reset des liens, bit 4 = reset du G300 |
| G300 | `0x00400000` | Registre n à `0x00400000 + 4·n`. Mêmes index que `newg300.c` |

**Points importants :**
- **Boot Location** : bits 0-4 = multiplicateur de la PLL. La PLL part de 5 MHz (cavalier J5) et donne une horloge pixel de 5 à 110 MHz par pas de 5 MHz.
  - Le bit 5 active la PLL sur un G300B.
  - Le registre est en écriture seule et **ne s'écrit qu'une fois** après un reset. Pour le reprogrammer, il faut d'abord un reset par le bit 4 du registre Reset.
  - Avec l'horloge externe de 32 MHz (cavaliers J5 et J10), il vaut 0.
- **Sous 32 MHz d'horloge pixel**, les 4 premiers pixels de la VRAM peuvent ne pas s'afficher (3.4.1). C'est le cas du profil VESA à 25 MHz, d'où un profil de secours à 35 MHz.
- **Registre Control** (3.4.2) :
  - bit 0 : marche du VTG ;
  - bits 1 et 19 : entrelacé ;
  - bit 4 : HSYNC et VSYNC séparés ;
  - bit 5 : pas de sync composite sur les signaux RGB ;
  - bit 8 : mode 2 (24 bits par pixel) ;
  - bits 17-18 = 11 : 8 bits par pixel (G300B seulement).
  - Tous les autres bits restent à zéro. Plusieurs sont marqués « write zero for GDS-II », dont 16 (Blank I/O) et 23 (Blank function switch).
  - Conséquence : la valeur `0x870001` de `newg300.c` (bits 16 et 23 à 1) ne convient pas à la GDS-II. La mire utilise `0x00060031`.
- **Synchros** : actives basses sur un G300B, sans possibilité de changement. C'est la bonne polarité pour le VGA 640×480. Elles sont actives hautes sur un G300A.
- **Unités des registres** (chapitre 6) :
  - horizontal en mots de 4 pixels ; HalfSync = la moitié de la largeur HSYNC ;
  - vertical en **demi-lignes**. Le blanking vertical vaut 3 × VSync + VBlank.
  - Les valeurs VESA de la section 14.3 sont donc justes : 525 lignes, 59,52 Hz.
- **Contraintes** (p. 71) : ShortDisplay > TransferDelay, BackPorch > TransferDelay, 2·HalfSync + BackPorch + Display > LineTime/2.
- **TransferDelay** : un TransferDelay trop petit provoque des conflits de bus « qui peuvent endommager le matériel ». La table du manuel donne 9 au minimum pour 25-30 MHz avec un transputer à 17,5 MHz. La mire prend 11 ou 12.
- **Adressage linéaire** (3.2.2) : MemInit + TransferDelay = 512 en 8 bpp. Les lignes sont alors contiguës (pas de 640 octets pour du 640×480), ce qui convient à DOOM.
  - L'adressage par lignes impose un pas de 2048 octets, avec MemInit + TransferDelay = largeur / 4.
- **Top of Screen** :
  - en adressage linéaire, c'est le numéro de ligne VRAM (2048 octets) << 2 (équation 3.9) ;
  - pour un double buffer 640×480, la page 2 commence à la ligne 150, avec Top of Screen = 600 ;
  - un exemple de la page 32 utilise une autre unité. L'option `-d` de la mire tranchera.
- **Synchronisation** : le VBLANK arrive sur l'entrée Event du T800 (7.8). On peut aussi le lire, sans canal, au bit 8 d'Ident.
- **Branchement sur le MultiCluster** (9.4.1) : la sortie vidéo de la GDS-II est le « lien 6 » du fond de panier. Avec un fond de panier arrière passif, les étiquettes HSYNC et VSYNC des BNC sont inversées.
- **Mémoire** : sous MultiTool, il faut `MTOOL -s #200000` pour que l'outil ne prenne pas la VRAM (7.2). Sous Helios, il faut la même précaution : un nœud GDS-II limité à 2 Mo.

### 16.2 Le programme `tools/g300mire`

Dans le dépôt `doom-transputer` (commit d112125) : `tools/g300mire/g300mire.c`, avec son README, son Makefile et `make check-mire`.
- Il écrit les registres dans l'ordre du manuel (7.6) et de `newg300.c` :
  1. Boot Location, puis 50 ms d'attente ;
  2. Control avec le VTG arrêté ;
  3. Top of Screen et les registres datapath ;
  4. Mask à 0, puis la CLUT ;
  5. le dessin ;
  6. Control avec le VTG en marche ;
  7. 500 ms d'attente, puis Mask à 255.
- La mire contient :
  - une bordure de 1 pixel et quatre coins de couleur ;
  - 8 barres de couleur et des rampes gris, rouge, vert et bleu ;
  - un test d'ordre des octets ;
  - une grille avec un cercle ;
  - des motifs de 1 et 2 pixels et un damier ;
  - le profil et les registres écrits en texte.
- Il mesure ensuite la fréquence VSYNC par le bit 8 d'Ident. Sous Helios, il utilise le timer du transputer (`ldtimer_`, et `ldpri_` pour l'unité), pas `clock()`.
- **Profils :**
  - `vesa` : 25 MHz, 31,25 kHz, 59,5 Hz (défaut) ;
  - `vga35` : 35 MHz, même balayage ;
  - `eizo30`, `eizo35` et `ext32` : tables du manuel, 640×480 à 68,5, 80 et 70 Hz.
- **Options :** G300A, sync sur le vert, reset du G300, adressage par lignes, double buffering, clignotement de la CLUT au VBLANK.
- **Simulation sur PC :**
  - elle refuse l'écriture d'un registre avant Boot Location, et l'écriture des registres datapath quand le VTG tourne ;
  - elle vérifie la séquence des registres VESA par rapport à un fichier de référence ;
  - elle produit l'image `mire.ppm`, que j'ai contrôlée visuellement ;
  - les fréquences calculées retombent sur celles des tables du manuel (35,7 kHz / 68,5 Hz ; 41,2 kHz / 80 Hz ; 36,4 kHz / 70 Hz).
- **Pas encore vérifié** : la compilation par le vrai compilateur Helios C 2.08, et tout comportement sur la vraie carte.

### 16.3 À demander à Duncan

1. **Compiler et lancer :** `c -o g300mire g300mire.c`, puis `remote <processeur GDS-II> g300mire`, et noter la fréquence VSYNC affichée. Vérifier d'abord que Helios ne gère que 2 Mo sur ce nœud.
2. **Décrire l'écran :**
   - la bordure gauche est-elle visible ?
   - les coins sont-ils rouge en haut à gauche, vert en haut à droite, bleu en bas à gauche, jaune en bas à droite ?
   - la petite bande sous les rampes est-elle rouge, vert, bleu, blanc dans cet ordre ?
3. **Si la bordure gauche manque :** relancer avec `-r vga35`.
4. **Tester le double buffering :** lancer `g300mire -r -d 4`. La page 2, avec ses barres inversées et un carré rouge, doit apparaître entière et calée.
5. **Indiquer le G300 de la carte :** révision A ou B (inscription sur la puce, ou cavalier J8).


## 17. Retour de Duncan sur la mire et le NCM (2026-12-11)

- **`saconfig -u` / ConfigIn** : déjà essayé à l'époque, « ça ne donnait rien ». La piste de la section 14.4 est donc à considérer comme épuisée, sauf si l'on retrouve la commande exacte et la sortie obtenue.
- **Binaire NCM** : il confirme que `NCM4M32.BIN` (IM4M32) est le bon, et non `NCM8M32.BIN`. Il avait déjà changé les transputers des NCU pour voir si le problème venait de là.
- **Port DOOM de Gemini** : il pensait l'avoir retiré. On l'ignore.
- **« Pourquoi partir du pilote G300 et pas de newgds2 ? »**
  - Les adresses de la mire viennent du **manuel GDS-II** (section 16), pas de `newg300.c`.
  - `newg300.c` n'a servi qu'à l'ordre d'écriture des registres et au format de la CLUT : c'est le seul pilote dont on ait le **source**.
  - `newgds2.d` n'existe qu'en binaire. Le désassemblage montre :
    - aucune adresse matérielle en constante : elles viennent de sa configuration (mot-clé `VRAM_BASE`) ;
    - ses valeurs par défaut (1024×768, `MEM_INI` 494 + `TR_DEL` 18 = 512) sont en adressage linéaire, comme la mire.
  - Pour l'ordre des registres et la CLUT, il est donc cohérent avec la mire. Il ne contredit rien.

### 17.1 Suite (2026-12-12) : NCM 3.0 confirmé, 2 NCU de 96 canaux

- **`saconfig -l 3 -u 1 -f mypipe.dsc`** : déjà testé. Le NCM de Duncan est en **version 3.0** et répond que l'option n'est pas supportée (ConfigIn utilisateur = NCM ≥ 4.0). **Piste `saconfig -u` close.**
- Les binaires de l'archive ne permettent pas d'en trouver un plus récent :
  - tous portent « Copyright (C) 1990, Parsytec » ;
  - leur numéro de version est affiché à l'exécution, et n'apparaît donc pas dans les chaînes du binaire.
  - Il faudrait un NCM 4.x (Parix ≥ 1.2 d'origine ?) pour un NCU à T414 (`NCM4M32`).
- **MTOOL fonctionne et propose 2 × 96 UniLinks**, une série par NCU. C'est cohérent avec la section 2 : sur les machines de plus de 16 processeurs, une NCU gère les liens pairs et l'autre les liens impairs. Une configuration complète à la main, c'est donc jusqu'à **192 canaux** à saisir.
- **Nouvelle piste trouvée dans `NCM4M32.BIN`** : le moniteur interactif du NCM 3.0 a un menu
  - « Connect channels / Disconnect channels / Show NCU status / Reset all NCUs / Display channel usage … » (touches `CDSPRNUVXAFZYBGOQ`) ;
  - en connexion manuelle, il demande « Enter NCU number (-1 terminates) » puis les numéros de canaux ;
  - il signale ses erreurs : « Some channels are used », « Timeout at C004 hardware », « NCU pipe communication error », « Channel number invalid ».
  - **Conséquence :** au lieu de rétro-ingénierer le protocole ConfigIn, on peut **piloter ce menu automatiquement**. L'outil enverrait les frappes `C`, le numéro de NCU, puis les paires de canaux, depuis une description de topologie. C'est exactement ce que fait l'opérateur dans Multitool, mais scripté.
  - **Reste à établir :** comment Multitool (`NCMCTRLM.CEX`) parle au NCM sur le lien 3, en terminal brut ou en protocole iserver. Une capture ou un désassemblage de `NCMCTRLM.CEX` le dira.
- **À demander à Duncan :**
  1. Une copie d'écran, ou une description précise, de la saisie d'une connexion dans MTOOL : ce qu'on tape exactement pour un canal.
  2. Ce qu'affichent « Show NCU status » (`S`) et « Display channel usage » (`U`) après une configuration faite à la main.
  3. La correspondance entre les 2 × 96 numéros de MTOOL et les liens réels : quel numéro pour le lien 2 de T32, par exemple. Elle est peut-être dans les fichiers `.MAP`.

### 17.2 Désassemblage de `NCMCTRLM.CEX` (2026-12-12)

Fichiers : `~/ref/analyse/ncmctrlm/NCMCTRLM.dis` sur le serveur (désassemblage depuis 0x50, avec `tools/tdis/tdis.py`) et `NCMCTRLM.strings`. Le `.CEX` est un programme occam 2 compilé par le compilateur INMOS du 10 mars 1988 : un en-tête TDS de 0x50 octets, puis le code. Les copies MC16, MC32 et NCMMTOOL sont identiques.

**Ce qu'est le programme.** Ses chaînes le disent : « NCM.control (vers. 3.0) : Loader for the Network Configuration Manager » et « NCM.init : System Interface to the Network Configuration Manager ». Son menu :
- `<L>` Load Network Configuration Manager (via link …) ;
- `<M>` Start NCM monitor ;
- `<S>` Setup load link ;
- `<Q>` Quit.

**`L` : le chargement.** Il lit le code du NCM dans un *fold* TDS (« fold type is not CODE PROGRAM »…) et l'envoie par le lien choisi. Il fait ensuite un « startup handshake » et interroge le type de processeur des NCU (T414/T425/T800/T805, refus du code T4 sur T800). Il propose enfin un « processor check ». `boot_ncm` fait déjà ce travail chez Duncan : inutile de le refaire.

**`M` : le moniteur. C'est la partie utile.** Le moniteur interactif du NCM (menu `CDSPRNUVXAFZYBGOQ`) tourne **sur le NCU**. `NCMCTRLM` ne fait que relayer un terminal sur un lien physique : canal de sortie `mint + 4·n`, d'entrée `mint + 4·(n+4)`.
- **Contact** : il envoie une touche avec 1 s de délai (timer en basse priorité, 15625 ticks). En cas d'échec : « Cannot come into contact with the NCM via link ».
- **Clavier → NCM** : chaque touche part en **entier de 32 bits** (`outword`, petit-boutiste) sur le lien. Pour quitter, il envoie 15.
- **NCM → écran** : un **flux terminal INMOS** (protocole « screen stream » `tt.*` de TDS), décodé octet de tag par octet de tag :

| Tag | Suite | Sens probable (protocole tt.* INMOS) |
|---|---|---|
| 0-4, 7, 9-13, 16, 20-22 | rien | reset, curseur haut/bas/gauche/droite, effacements, bip… |
| 5 | 2 entiers (32 bits) | goto x, y |
| 8 | 1 entier n, puis n octets (n ≤ 1025) | chaîne de caractères |
| 18 | 1 octet | un caractère |
| 19 | 1 entier | un entier |
| 15 | rien | fin du flux (renvoyé sur un autre canal) |

**Dialogue de connexion dans le NCM** (chaînes de `NCM4M32.BIN`) :
- « Manual connection: Enter NCU number (-1 terminates) » ;
- puis, au choix, « Enter channel number » ou « Slot number / Processor number / Link number » ;
- réponses : « Connection at NCU n : completed. » ou « failed : Some channels are used / Timeout at C004 hardware / NCU pipe communication error / Channel number invalid » ;
- l'affichage des connexions physiques est de la forme « 1 <> 95 : Channel 1 is connected bidirectional to 95 », `->` pour un sens unique.

**Conséquence pour l'outil de configuration.** Pas besoin de ConfigIn ni de NCM 4.0. Un petit programme sur la B008 peut faire tout le travail :
1. ouvrir le lien 3 vers le NCU, comme `NCMCTRLM` ;
2. envoyer les touches en entiers de 32 bits : `C`, numéro de NCU, numéros de canaux…, `-1` ;
3. lire le flux `tt.*` et repérer « completed. » ou « failed : … » dans les chaînes (tag 8).

Ce programme peut être un outil Helios en C (`LinkIn`/`LinkOut` de `link.h`) ou un exécutable DOS sous iserver. Il génère les connexions depuis une description de la topologie, pour les 2 NCU × 96 canaux.

**Reste à confirmer avec Duncan ou par essai :**
- la séquence exacte de touches d'une connexion (validation par Entrée = 13 ? un ou deux numéros de canal ?) ;
- la correspondance canal ↔ (slot, processeur, lien) ;
- le délai de réponse.

Une capture de MTOOL pendant une connexion (question 1 de 17.1) suffit pour la séquence.

### 17.3 Correspondance canaux NCU ↔ nœuds (manuel MultiCluster-2, p. 44-54) (2026-12-12)

Duncan précise :
- `NCM4M32.BIN` (dans `config2`) a été récupéré de Parix, car il manquait dans ce MultiTool prévu pour un SuperCluster 64.
- La correspondance est dans les pages 44-54 du manuel « MultiCluster-2 Installation, expansion and maintenance » (Rev 1.1, mai 1990).

Ce `NCM4M32.BIN` porte les mêmes chaînes que `NCM8M32.BIN` et `NCM4S64.BIN`, dont le menu `CDSPRNUVXAFZYBGOQ` et le dialogue de connexion. Ce que 17.2 en a tiré reste donc valable.

**Deux modules de configuration = les 2 NCU** (§4.2, fig. 4.2) :
- Le **module pair** (*even level*) reçoit les liens **0 et 2** de chaque nœud.
- Le **module impair** (*odd level*) reçoit les liens **1 et 3**.
- Chaque module a 96 canaux : 0-63 pour les 32 nœuds (2 liens chacun), 64-95 pour l'extérieur.

**Canaux internes** (fig. 4.2). La figure donne :

| Nœud | N0 | N1 | N2 | N3 | … | N28 | N29 | N30 | N31 |
|---|---|---|---|---|---|---|---|---|---|
| canaux (pair : liens 0/2 ; impair : liens 1/3) | 0, 2 | 16, 18 | 32, 34 | 48, 50 | … | 13, 15 | 29, 31 | 45, 47 | 61, 63 |

Les mêmes numéros servent sur les deux modules ; le lien 0 ou 1 donne le premier canal, le lien 2 ou 3 le second (+2). Hypothèse cohérente avec ces dix valeurs, avec N = 4·slot + processeur (une carte de 4 T800 par slot, 8 slots) :

  canal = 16·processeur + g(slot) + 2·(lien div 2), avec g = 0, 1, 4, 5, 8, 9, 12, 13 pour les slots 0-7.

Seuls g(0) = 0 et g(7) = 13 sont lus sur la figure ; l'ordre des slots 1-6 est déduit, à vérifier. Le NCM accepte aussi « Slot number / Processor number / Link number » : il fait alors ce calcul lui-même, et on n'a pas besoin de la formule.

**Canaux externes** (table 4.1, modèle 32 entièrement reconfigurable) :

| Prise | Module pair | Prise | Module impair |
|---|---|---|---|
| StExE1 | 64-71 → panneau arrière, prises utilisateur (LNK-10, fig. 4.5) | StExO1 | 64-71 |
| StExE3 | 72-79 → carte basse, usages spéciaux | StExO3 | 72-79 |
| StExE2 | 80-87 | StExO2 | 80-87 → section d'extension haute |
| StExE4 | 88-95 | StExO4 | 88-95 → section d'extension basse |

Sur un modèle à reconfiguration partielle, StExE2/E4 et StExO2-O4 sont libres. Les 2 NCU de Duncan indiquent le modèle entièrement reconfigurable.

**Section d'extension** (fig. 4.6), via le module impair. Pour chaque section : L0-L3 → MSC L0-L3, L4-L7 → **GDS/TFG L0-L3**. Avec la table 4.1 :
- section haute : MSC = impair 80-83, **GDS-II = impair 84-87** ;
- section basse : MSC = impair 88-91, GDS/TFG = impair 92-95.

L'étiquette de la prise haute est corrigée à la main sur le scan (« StExE? → 2 ») et la basse porte « StExE4 », sans doute une coquille pour StExO4. **À confirmer** dans quelle section est la GDS-II de Duncan, avec l'écran « Display channel usage » (U).

**Conséquences pour DOOM :**
- Le lien hôte (B008 → racine) arrive par une prise utilisateur, donc **module pair, canaux 64-71**, sur un lien 0 ou 2 d'un nœud.
- La GDS-II est sur le **module impair** : un nœud ne peut lui être relié que par son **lien 1 ou 3**. Exemple : nœud N0, lien 1 (canal impair 0) ↔ GDS L0 (canal impair 84), connexion bidirectionnelle sur le NCU impair.
- Le pipeline « hôte → nœud de jeu → … → GDS » doit donc entrer par un lien pair et sortir vers la GDS par un lien impair. C'est compatible avec la topologie à 3 nœuds du port.
- Les connexions nœud ↔ nœud ne se font qu'à l'intérieur d'un même module : un lien pair avec un lien pair, un lien impair avec un lien impair. Un lien 0 ne peut pas joindre un lien 1. C'est une contrainte pour le générateur de configuration.

## 18. Manuels Parsytec de transputer.net : ce qui sert (2026-12-12)

*Source : la liste de PDF à la fin de « cahier des charges claude boot MC32 2.txt ». Téléchargés le 2026-12-12 dans `~/ref/manuels/` (hors dépôt). Les pages citées sont les numéros imprimés : pour le PDF, retrancher 1 à `par-ncm`.*

| Fichier | Contenu | Utilité |
|---|---|---|
| `par-ncm.pdf` | *Network Configuration Manager for MC2 and SC*, **V3.0**, déc. 1990, 196 p. | **Majeure** : protocoles ConfigIn et utilisateur, canaux, numérotation. Voir 18.1 à 18.6. |
| `par-hel-apg.pdf` | *Helios Application Guide* (Helios 1.15), janv. 1990 | Moyenne : liens en mode « dumb » (code), `pa_rboot` / `pa_reset`, règles des resource maps. Voir 18.7. |
| `par-hel-dlv.pdf` | *Helios 1.1 Delivery Manual*, SUN/VME | Faible : installation SUN, `host.con` (`box`, `site`). Rien sur les cartes PC. |
| `par-hel-eth.pdf` | *Parsytec Helios Ethernet* 1.2 | Aucune (pas de carte ETN). |
| `par-hel-hfs.pdf`, `par-hel-pfs.pdf` | Systèmes de fichiers Helios / Parsytec sur carte MSC | Aucune pour l'instant : la carte MSC n'est pas installée ; Duncan utilise la B422 de la B008. |
| `par-mc2.pdf`, `par-hel-mts.pdf` | — | Identiques (md5) aux manuels MultiCluster-2 et MultiTool Server déjà lus. |

### 18.1 Le NCM accepte des commandes « non interactives » sur ConfigIn (p. 71-73) — la réponse à la question de l'outil

Une fois le NCM démarré, on peut lui parler sur **ConfigIn** de deux façons :
- **Mode interactif** : on l'ouvre en envoyant l'entier 13 (retour chariot, sur 32 bits). C'est le moniteur à menus de `NCM.control`, décodé en section 17.2. Il se termine quand le NCM envoie l'octet 15 (`tt.terminate`).
- **Mode non interactif**, prévu « pour être piloté par des programmes ou un système d'exploitation ». Tous les échanges sont des **entiers de 32 bits** (`!` = envoyer, `?` = recevoir) :

```
Ouverture :  ! #54494E49        (octets 49 4E 49 54 = "INIT" en petit-boutiste)
             ? x   ? y          version du NCM = x.y  (donc 3.0 chez Duncan)
Commande :   ! code   ? ack     (0 = ok, -1 = commande invalide), puis protocole propre
Fermeture :  ! 99     ? ack     (= 0)
```

| Code | Fonction | Protocole après le code et l'ack |
|---|---|---|
| **11** | **connecter des canaux** | `! NCU`, puis tant que 0 ≤ NCU < MAX.NCU : `! canal.de`, `! canal.vers`, `! NCU suivant` ; `-1` termine |
| 12 | déconnecter des canaux | idem |
| 14 | reset de tous les NCU (toutes les connexions sautent) | rien |
| 17 / 18 | allouer / libérer des processeurs | `! n°` répété, `-1` termine |
| 20 / 21 | allouer / libérer tous les processeurs | `? n°` répété jusqu'à `-1` |
| 22 / 23 | allouer / libérer des processeurs spéciaux (1100-1800) | comme 17 |
| 30 | aléa du partitionnement | `! func` (0 = désactiver, puis `! graine`), `? graine utilisée` |
| 35 | rendre le réseau d'un utilisateur | `! user.id` (1..8, ou -1 = ressources « système ») |

**Conséquences pour l'outil demandé par Duncan (« envoyer toute la topologie par ConfigIn ») :**
1. **Pas besoin de NCM 4.0 ni de piloter le menu interactif :** la commande 11 fait exactement ce que Duncan fait à la main dans MTOOL, mais en lot. Un programme sur l'hôte (B004 sous DOS, ou B008 sous Helios) ouvre le mode non interactif, envoie toutes les paires de canaux NCU par NCU, puis ferme.
2. **Le mode non interactif n'a pas de requête « réseau complet »** (pas d'équivalent des codes utilisateur 1/5 de 18.4). L'outil doit donc **calculer lui-même** les connexions de canaux à partir du `.dsc` ou de la resource map. Cela comprend la renumérotation des liens pair/impair (18.3) et la correspondance processeur → canal (18.5).
3. **Le code 11 ne renvoie aucun compte rendu par connexion.** Un canal déjà pris est ignoré en silence (p. 52). Pour vérifier, on peut ensuite passer en mode interactif et lire l'écran « Show NCU status » (`S`), dont le format est connu : `12 <> 34` = bidirectionnel, `->` = sens unique, `==` = erreur (p. 54).
4. **Précautions du manuel :**
   - ne pas faire de « sur-commutation » (relier 0↔1 puis 1↔2), car l'état devient indéfini : faire d'abord un code 14, ou un 12 sur les canaux visés ;
   - allouer (code 17) les processeurs câblés à la main, sinon une requête utilisateur ultérieure peut échouer (erreur -1513) ;
   - la connexion se fait **au niveau lien et au niveau reset** (p. 52) : après configuration, le reset par lien de Parsytec (`pa_rboot`) suit la même topologie.
5. Un **outil DOS** et un **outil Helios** peuvent partager le même cœur C89 (analyse du `.dsc`, calcul des canaux, protocole). Seule la couche « envoyer / recevoir un mot sur un lien » change :
   - sous DOS : les registres de l'adaptateur de lien de la carte hôte, à l'adresse de la carte (B004 : `#150` en général) ;
   - sous Helios : un lien en mode dumb, avec `LinkIn` / `LinkOut` (18.7).
   - L'adresse d'E/S des cartes PC n'est **pas** dans ces manuels : à prendre dans la documentation INMOS des B004 / B008, ou dans `ISERVER` / `boot_ncm.exe`.

### 18.2 Démarrage du NCM par ConfigIn (p. 69-70)

C'est ce que font déjà `boot_ncm` et `boot_ncm.exe`. On le note pour un outil autonome.
- On fait **deux fois** la même chose : d'abord `ncmi?xxx.bin` (NCM.init), puis `ncm4?xxx.bin` ou `ncm8?xxx.bin`. Chaque fois : reset du transputer principal du NCU 0, envoi brut du binaire sur le lien, puis lecture d'un **code de démarrage** sur 32 bits :
  - `#12345678` : ok ;
  - 0-999 : le NCU *i* ne répond pas ;
  - 1000-1999 / 2000-2999 : délai dépassé en commutant le niveau lien / reset du NCU *i* ;
  - 3000-3999 : erreur de communication entre NCU ;
  - 4000-4999 : pas de réponse du NCU ;
  - 5000-5999 : code T414 chargé sur un réseau T800.
- **Après NCM.init :** `! 0`, puis `? type` (0 = mixte, 1 = T414, 2 = T425, 3 = T800, 4 = T805). Si le type vaut 2 ou moins, on charge `ncm4…`, sinon `ncm8…`.
  - Chez Duncan, `NCM4M32.BIN` marche (section 17), donc les NCU sont vraisemblablement des T414/T425. **Déduit, à confirmer par la valeur de `type`.**
- **Après le NCM :** `! code` (1 = test des processeurs, utile seulement sur SuperCluster ; sinon autre valeur), puis `? dummy` (= 0).
- **Attention :** recharger le NCM efface tous les réseaux configurés.
- Les binaires « pour MultiTool » ne conviennent pas, il faut ceux du répertoire `helios/ncm` (p. 69). Chez Duncan, ceux qui marchent sont `NCMIM32.BIN` et `NCM4M32.BIN`.
- Options de `boot_ncm` (p. 61-67) :
  - `-l <lien>` choisit le lien relié à ConfigIn ; c'est l'option qui répond à la question « via quel lien » ;
  - `-yes` recharge le NCM même s'il tourne ;
  - `-ap` / `-ad <liste>` allouent des processeurs / des processeurs spéciaux ;
  - `-rd <graine>` désactive l'aléa du partitionnement.

### 18.3 Le MC2/32-2 NCU : règle pair / impair (p. 16, 20-23, 128)

- Le MC2/32 est à **reconfiguration logique** et non physique. Les liens 0 et 2 de chaque processeur vont au **NCU 0 (niveau pair)**, les liens 1 et 3 au **NCU 1 (niveau impair)**. Sur la p. 128 du scan, « even » et « odd » sont même annotés à la main sous les colonnes NCU 0 et NCU 1.
- Chaque NCU porte 18 C004 : 9 pour les liens, 9 pour les fils de reset. Une connexion traverse au plus **un** C004 (p. 13).
- **On ne peut pas relier un lien pair à un lien impair.** Les numéros de liens écrits par l'utilisateur sont donc **logiques**. Le NCM (codes 5 et 1 de 18.4), `hconfig -f` ou le compilateur occam étendu les renumérotent avec un **circuit eulérien** à travers le graphe (fig. 2.1, p. 41) : la structure est conservée, les numéros changent.
  - C'est aussi pour cela que `hconfig -s` (configuration « exacte ») n'est pas la bonne commande sur un MC2/32. Il faut `hconfig -f … -o ncm_mod.rm`, puis `rmgen`, puis `startns ncm_mod.map` (p. 107-114 et 155).
- **Pour notre outil ConfigIn, il faut refaire cette renumérotation.** Méthode :
  - chaque nœud a au plus 4 liens utilisés, dont au plus 2 pairs et 2 impairs ;
  - on parcourt un circuit eulérien du graphe (après avoir apparié les sommets de degré impair) et on étiquette ses arêtes alternativement « pair » et « impair » ;
  - chaque nœud reçoit alors au plus 2 arêtes de chaque sorte.
  - C'est un algorithme classique et court.

### 18.4 Protocole des entrées utilisateur et cause probable de l'échec du « Ringing » (p. 37-38, 131-141)

**Sonnerie** (ce que font `hconfig`, `saconfig -u` et l'EXE Config and Boot) :
1. activer le **fil de reset** du lien de l'entrée utilisateur ;
2. **pendant ce reset**, recevoir 15 octets sur ce lien ;
3. les renvoyer à l'identique ;
4. recevoir le numéro de canal (32 bits) : 64 à 71 sur le NCU 0 pour les utilisateurs 1 à 8 d'un MC2 (p. 133) ;
5. relâcher le reset.
- Côté NCU, c'est le T212 qui détecte le reset, puis le transputer principal qui se branche sur ce lien par la matrice de communication (p. 38).
- Le manuel exige que « l'adaptateur de lien puisse **tirer le reset et communiquer sur le même lien en même temps** » (p. 134).

**Hypothèse (déduite, à vérifier) sur l'échec du Ringing chez Duncan.**
- Les cartes Parsytec ont un reset **par lien** : chaque câble de lien à 10 broches porte aussi reset et analyse (Application Guide, p. 68 : « reset every processor via each of the four links »). Le manuel du NCM rappelle aussi « les schémas de reset différents des cartes Parsytec et INMOS » (p. 69).
- Une B004 ou une B008 n'a qu'un reset de sous-système, et son lien sort sur un connecteur qui ne porte pas forcément ce reset.
- Si le fil de reset de l'entrée utilisateur n'est pas piloté par la carte hôte, ou s'il l'est mais réinitialise en même temps le transputer qui doit répondre aux 15 octets, la sonnerie ne peut pas aboutir.
  - Cela colle avec le symptôme : aucune réponse au Ringing, ligne de Reset soupçonnée.
  - Cela colle aussi avec le fait que ConfigIn marche : là, le reset sert seulement à démarrer le NCU, ce que la carte hôte sait faire.
- **Vérification proposée :** à l'oscilloscope, voir si le reset de la prise USER bouge quand `hconfig` sonne. On peut aussi essayer `hconfig` depuis un transputer Parsytec (BBK-PC, MTM-PC), s'il y en a un.
- **Cette hypothèse rend l'outil ConfigIn (18.1) encore plus intéressant :** il n'a besoin d'aucune sonnerie.

**Requête réseau** (après la sonnerie) :
- On envoie un code de fonction : 0 = rendre le réseau ; 1 = configurer tel quel ; 3 = état ; **5 = configurer avec renumérotation (Euler)** ; 7 = données utilisateur.
- On envoie ensuite le **descripteur** : une suite de lignes `INT longueur` + octets, terminée par une longueur 0.
- Retours :
  - code de disponibilité, puis code d'erreur du NCM (annexe C, p. 170-187) ;
  - si tout va bien, la carte des 96 canaux de chaque NCU (code 1), ou des **sextuplets** `(n° interne, n° logique, lien physique des liens logiques 0..3)` (code 5).

**Le format `.dsc` de Duncan est exactement ce descripteur** (p. 141). Exemple, `SPECIAL.DSC` :
- les deux premières lignes sont un commentaire (« standalone config version 1.1 (920414) … Parsytec Chemnitz ») ;
- puis viennent des lignes `PROCESSOR <n° interne> <n° logique>` et `LINK <proc> <lien>, <proc> <lien>` ;
- seul le début du mot-clé compte (`PROC…`, `LINK`) ;
- les numéros logiques 1-1023 sont des processeurs du MC2, 1100-1800 des processeurs spéciaux, et 10000 est hors machine (l'hôte).

`saconfig` (1992, Parsytec Chemnitz) envoie donc ce fichier tel quel, avec le code 1 ou 5, par une entrée utilisateur (ou par ConfigIn avec un NCM 4.x). Notre outil devra, lui, faire le calcul de 18.3 et 18.5 puis utiliser le code 11.

### 18.5 Numérotation des processeurs, des NCU et des processeurs spéciaux (annexe D, p. 128, 133, 189)

- **Processeurs du MC2/32** (fig. D.3, p. 189) : vus de face, le NCU 0 est à gauche et le NCU 1 au milieu.
  - Rangée du haut : 00-07, avec 08-15 juste en dessous.
  - Rangée du bas : 16-23, avec 24-31 en dessous.
  - Tous les processeurs sont dans le « cluster 0 ».
  - **À rapprocher de la formule de canaux de la section 17.3,** qui supposait N = 4·slot + processeur : la figure D.3 suggère plutôt une colonne = un emplacement avec 2 processeurs (k et k+8). **À vérifier** avant d'écrire le générateur.
  - Le NCM accepte aussi « slot / processor / link » en saisie interactive, ce qui évite la question pour un essai manuel.
- **Entrées utilisateur** d'un MC2 : NCU 0, canaux **64-71** pour les utilisateurs 1-8 (p. 133).
- **Processeurs spéciaux** d'un MC2/32-2 (p. 128). Ils suivent eux aussi la règle pair / impair :

| N° logique | lien 0 | lien 1 | lien 2 | lien 3 |
|---|---|---|---|---|
| 1100 | 0:72 | 1:72 | 0:73 | 1:73 |
| 1200 | 0:74 | 1:74 | 0:75 | 1:75 |
| 1300 | 0:76 | 1:76 | 0:77 | 1:77 |
| 1400 | 0:78 | 1:78 | 0:79 | 1:79 |
| 1500 | 0:80 | 1:80 | 0:81 | 1:81 |
| 1600 | 0:82 | 1:82 | 0:83 | 1:83 |
| 1700 | 0:84 | 1:84 | 0:85 | 1:85 |
| 1800 | 0:86 | 1:86 | 0:87 | 1:87 |

(NCU:canal ; 1700 et 1800 seulement depuis le NCM 3.0.)

- **Désaccord avec la section 17.3.** Là, on avait lu dans le manuel du MC2 (table 4.1, fig. 4.6) que les 4 liens de la GDS-II arrivaient sur le **seul NCU impair** (canaux 84-87). Pour le NCM, au contraire, un processeur spécial a ses liens 0/2 sur le NCU pair et 1/3 sur le NCU impair, avec 2 canaux de chaque côté.
  - Si la GDS-II est 1700 : liens 0/2 = NCU 0, canaux 84/85 ; liens 1/3 = NCU 1, canaux 84/85.
  - **À trancher par l'écran « V » du moniteur** (usage des processeurs spéciaux), ou par un essai de connexion.
  - **Sans effet pour la version 1 de DOOM,** dont les liens vers la GDS-II sont câblés en dur (section 12.2).
  - **Remarque de Duncan et explication (2026-12-16).** Duncan relève lui aussi l'incohérence et pense que le manuel NCM a raison. Le manuel NCM est cohérent avec lui-même : fig. 1.5 (p. 21), 16 UniLinks du sous-système d'E/S vers **chacun** des deux NCU, 8 canaux libres sur le NCU pair et 16 sur l'impair ; table p. 128, processeurs spéciaux sur les canaux 72-87 des deux NCU. Le manuel du MC2 ne l'est pas : la fig. 4.6 (p. 53) parle de « odd level » dans son texte, mais ses prises portent StExE2 (corrigé à la main) et StExE4.
    - **Explication (déduite) :** la fig. 4.6 correspond exactement à la table du **MC2/16-1** de la p. 128, où les 4 liens d'un processeur spécial sont sur l'unique NCU : prise E2 (80-87), MSC L0-3 = 80-83 (1400) et GDS/TFG L0-3 = 84-87 (1300) ; prise E4 (88-95), MSC = 88-91 (1200) et GDS/TFG = 92-95 (1100). C'est aussi la colonne « Model-16 » de la table 4.1 (E2 et E4 utilisées, prises impaires libres). Le manuel du MC2 décrit donc le câblage standard d'un modèle 16, et dit lui-même que la correspondance des prises d'extension dépend des modules d'E/S et se recâble dans les plans de connecteurs (p. 51 et 53).
    - **Pour un MC2/32-2, c'est la table p. 128 qui compte,** puisque c'est celle que le NCM applique : liens 0/2 d'un processeur spécial sur le NCU pair, liens 1/3 sur le NCU impair, canaux 72-87 (prises E3 + E2 et O3 + O2). Je suis d'accord avec Duncan. La conclusion du §17.3 (GDS-II sur le seul NCU impair, canaux 84-87) est donc à abandonner pour un /32-2.
    - **Reste à vérifier sur la machine :** quelles nappes vont vraiment à la section d'extension dans les plans de connecteurs de gauche (StExE2/E4 seules = câblage de modèle 16, peut-être une machine agrandie ; E2/E3 + O2/O3 = câblage /32-2). Si le câblage ne suit pas la p. 128, le NCM reliera les mauvais canaux pour 1100-1800.
  - **Câblage réel, d'après Duncan (2026-12-16) :** il n'y a que 4 répartiteurs physiques (une prise StEx de 64 broches → 8 UniLinks HE10 en nappe), sans place pour en ajouter. Ils reçoivent StExE1 (haut droit, les 8 entrées utilisateur), StExE3 (bas droit), StExO1 (haut gauche) et StExO3 (bas gauche). Les HE10 et les prises StEx peuvent se brancher n'importe où : seul compte le canal NCU auquel un lien arrive.
    - **Déduit :** E3 et O3 portent les canaux 72-79 des deux NCU, exactement ceux que la table p. 128 donne aux processeurs spéciaux 1100, 1200, 1300 et 1400 (4 cartes × 4 liens = 16 UniLinks). 1500-1800 demanderaient 80-87 (E2/O2), non sortis. O1 (canaux 64-71 du NCU impair) n'a pas d'usage connu : les entrées utilisateur sont sur le NCU 0 seulement (p. 133).
    - **Ce que le NCM fait des processeurs spéciaux (chaînes de `NCM4M32.BIN`) :** ce sont des « administrated devices » (`SPECIAL 1` à `SPECIAL 8`), avec leurs propres commandes du moniteur (allouer, libérer, écran « Display usage of administrated devices ») et l'erreur -804 « Device(s) not available ». Ce n'est donc pas qu'une convention de câblage : le NCM les gère comme une ressource réservée à un utilisateur à la fois. La table canal ↔ numéro n'a pas été trouvée telle quelle dans le binaire (ni en octets, ni en mots de 16 ou 32 bits) : elle est sans doute calculée dans le code. `NCM4M32.BIN` et `NCMIM32.BIN` n'ont **pas** été désassemblés ; aucune source du NCM n'est dans les fichiers de Duncan (les `.TSR` de MTOOL ne sont que des plis TDS de chargement autour du code compilé `.CPR`).
    - **Essai proposé (sans désassemblage) :** envoyer l'exemple Parsytec `CONFIG/EXAMPLES/SPECIAL.DSC` (hôte 10000, deux nœuds 0 et 1, `1100` relié par ses liens 0 et 1), avec `ncmcfg`, puis regarder l'écran « S » du moniteur (connexions physiques de chaque NCU) et l'écran « V » (usage des « administrated devices ») : ils montrent directement quels canaux le NCM a pris pour 1100. Si la demande échoue avec -804 (« administrated device » indisponible) ou -805 (« device does not exist »), le NCM ne connaît pas 1100 sur cette machine (manuel NCM, annexe C).
    - **Suite (2026-12-16) :** Duncan confirme 32 UniLinks sortis, 8 pour les utilisateurs, 24 libres. Les nappes de l'extension MC2/64 ne sont pas dans le châssis ; StExE2, E4, O2 et O4 sont disponibles. Il demande s'il vaut mieux recâbler le répartiteur de StExO1.
      - D'après la fig. 1.5 (p. 21), sur un /32-2 le NCU pair laisse 8 canaux inutilisés et l'impair 16 : par déduction 88-95 sur le pair (E4), 64-71 et 88-95 sur l'impair (O1, O4). Seules E2 et O2 (canaux 80-87) servent : liens 0/2 et 1/3 des spéciaux 1500-1800.
      - **Conseil (déduit) :** remplacer O1 par **E2**. 1500-1800 auront alors leurs liens 0 et 2 (2 liens chacun) ; leurs liens 1 et 3 (O2) resteront non sortis, il ne faudra pas les demander. E2 plutôt que O2 parce que le NCU pair porte aussi les entrées utilisateur (64-71) : c'est le côté qui peut relier le plus de choses.
      - **Avant de recâbler :** vérifier à l'écran « S » (connexions physiques), pendant une configuration, que le NCM n'utilise aucun canal 64-71 du NCU impair (connexions entre NCU ?).
- Dans une resource map Helios pour `hconfig` (p. 117, 122-126) :
  - le nœud hôte s'appelle `00` et n'est pas envoyé au NCM ;
  - les noms 1-1023 sont des processeurs du MC2 ;
  - le premier processeur du MC2 est relié à l'hôte par son **premier lien libre**, qui doit donc être celui que la resource map relie à `00`.

### 18.6 Autres points du manuel NCM

- **Menu du moniteur** (p. 51-59). On y retrouve la liste des touches `CDSPRNUVXAFZYBGOQ`. Points notables :
  - `X` affiche l'usage des 96 canaux de chaque NCU ;
  - `V` affiche l'usage des processeurs spéciaux ;
  - `A` / `B` allouent les emplacements vides : à faire si le MC2 n'est pas plein (p. 47, étape 9). **C'est le cas chez Duncan,** dont les emplacements spéciaux ne sont pas tous occupés.
- **Saisie de connexion** (p. 52-53) : numéro de NCU (-1 termine), puis deux numéros de canal (0-95). Un retour chariot seul vaut 0. Cela répond à la question de la séquence exacte de touches (section 17.2).
- **Codes de sortie de `hconfig`** (p. 121) : 44 = « ConfigIn link used for network request ». Une requête réseau par ConfigIn est donc détectée et refusée par le NCM 3.0, ce qui confirme la section 17.1.
- **Annexe C** (p. 170-187) : la liste des codes d'erreur du NCM (-1xx à -19xx), avec la cause et le remède. Utile pour afficher des messages lisibles dans l'outil.

### 18.7 Helios Application Guide : ce qui sert au port et à l'outil

- **Lien en mode dumb, avec du code** (p. 70-72, listing 13) :
  - lire la configuration du lien avec `LinkData(n, &linfo)` ;
  - si `linfo.State != Link_State_Running`, appeler `Configure()` avec `Mode = Link_Mode_Dumb` ;
  - échanger ensuite des octets bruts avec `LinkIn()` / `LinkOut()`.
  - C'est la couche « lien » de l'outil ConfigIn sous Helios. C'est aussi un moyen de parler à un nœud occam ou à la GDS-II sans le protocole Helios.
  - Ces appels sont à vérifier dans `link.h` (`~/ref/helios-include`).
- **Reset et boot par lien** (p. 67-69) :
  - Parsytec permet de réinitialiser **chaque processeur par n'importe lequel de ses liens** ;
  - `/helios/lib/pa_rboot <lien> /<voisin> /<subnet>/<cible>` réinitialise et démarre un nœud, même hors de la resource map ;
  - `remote <voisin> pa_reset <lien>` le réinitialise seulement.
  - À retenir pour relancer un T805 de rendu sans redémarrer tout Helios. Le chemin B008 → T805 ne sera concerné que si le câblage USER porte le reset (voir 18.4).
- **Resource maps** (p. 9-21) :
  - le boot se fait **en largeur d'abord** ; un nœud doit apparaître après un nœud déjà démarré qui le touche ;
  - le pilote de reset et d'analyse Parsytec s'appelle `pa_ra.d`, et il faut copier `pa_rboot` sur `rboot` ;
  - nœuds spéciaux (GDS, MSC) en `SYSTEM` ;
  - attributs `memory #400000` pour 4 Mo et `ptype T800` ;
  - liens externes `ext[n]`.
- **Graphique** (p. 8, 63-64) : sur une GDS, ne pas utiliser `steal`, et lancer le serveur X **après** `startns`.
- **Mémoire du nœud racine** (p. 62) : 2 Mo suffisent pour 32 processeurs dans le cas confortable.

### 18.8 À demander ou à faire essayer à Duncan

1. Sous DOS ou Helios, ouvrir le mode non interactif (`#54494E49`) et lire la version renvoyée (3.0 attendu). C'est le premier test de l'outil, sans aucun risque.
2. Avec le moniteur (`V`, `X`, `S`), relever l'usage des processeurs spéciaux et des canaux après une configuration faite à la main. Cela tranche le désaccord de 18.5 et la numérotation des emplacements.
3. Le type renvoyé par NCM.init (T414 / T425 / T800) s'il le voit. (Adresses des cartes hôtes : réglé, voir 18.9.)
4. Si possible, regarder à l'oscilloscope le fil de reset de la prise USER pendant un `hconfig` (hypothèse de 18.4).

### 18.9 Adresses d'E/S des cartes hôtes B004 et B008 (2026-12-13)

Duncan indique que l'adresse des deux cartes est réglable et que l'adresse de base est `0x150`. Il renvoie à deux manuels INMOS de transputer.net, rangés dans `~/ref/manuels/inmos-b008ug.pdf` et `inmos-b4mano.pdf`.

**IMS B008** (*User Guide and Reference Manual*, annexes A.3 et B, p. 29-31) :

| SW4 | SW5 | Adresse de base |
|---|---|---|
| ON | ON | carte absente du bus PC |
| OFF | ON | `0x150` (réglage d'usine, §3.1.1 p. 23) |
| ON | OFF | `0x200` |
| OFF | OFF | `0x300` |

Le titre de l'annexe A.3 dit « Switches 5,6 », mais le tableau 5 et les §2.4.3 et §2.5.2 parlent de SW4 et SW5 : je retiens **SW4/SW5**.

Registres (tableau 7, p. 30), à partir de `base` :

| Adresse | Registre |
|---|---|
| `base+0x00` | C012 : donnée reçue |
| `base+0x01` | C012 : donnée à émettre |
| `base+0x02` | C012 : état réception (bit 0 = octet présent) |
| `base+0x03` | C012 : état émission (bit 0 = prêt) |
| `base+0x10` | écriture : Reset (bit 0) ; lecture : Error (bit 0) |
| `base+0x11` | Analyse (bit 0, écriture seule) |
| `base+0x12` | requête DMA (0 = PC → B008, 1 = B008 → PC) |
| `base+0x13` | contrôle des interruptions (bit 0 fin DMA, 1 erreur, 2 prêt à recevoir, 3 prêt à émettre) |

Autres réglages : IRQ 3 (SW3 ON) ou 5 (OFF) ; DMA par SW1/SW2 (canal 0 par défaut, 1, 3 ou aucun). L'annexe C (p. 32-33) donne en Turbo Pascal l'accès par scrutation (`initC012`, `inByte`, `outByte`) et les séquences `doReset` et `doAnalyse`. C'est exactement ce qu'il faut pour l'outil DOS.

À noter pour la configuration : sur la B008, le C004 est piloté par un T212 qui reçoit les données sur son lien 1 (*ConfigUp*), relié en général au lien 1 du TRAM0 par la zone de brassage (§2.2.2, p. 9-12). Rien n'arrive au C004 directement depuis le bus PC.

**IMS B004** (*User manual: IMS B004 evaluation board*) :
- Le manuel ne donne **aucune adresse d'E/S ni aucun interrupteur d'adresse**. Le décodage est fait par un PAL 16L8 (IC22) à partir de AEN et A4-A9 (schéma p. 33). L'adresse est donc figée dans les équations du PAL, qui ne sont pas publiées.
- Ce même schéma montre que A0-A1 choisissent l'un des 4 registres du lien (C002) ou des registres système (reset, analyse, erreur), et que les interruptions sortent sur **IRQ 6 ou 7**.
- Le guide B008 (§2.5.1, p. 17) dit que son interface de scrutation est « complètement compatible » avec la B004. **Déduit :** même plan de registres (`0x150`-`0x153` pour le lien, `0x160` reset/erreur, `0x161` analyse), sans DMA ni registre d'interruption.
- **Réponse de Duncan (2026-12-13) :** il ne modifie pas l'adresse de sa B004, qui est à `0x150`, l'adresse par défaut de tout le matériel INMOS. Il pensait seulement qu'elle était configurable. Il ne change l'adresse que sur la B008. Cela confirme la déduction ci-dessus.

**Conséquence pour l'outil DOS :** une option `-b <adresse>` (défaut `0x150`), avec reset à `base+0x10` et analyse à `base+0x11`, comme `TDS2 -l #<adresse>` (§3.1.1). Pas de DMA ni d'interruption au début : la scrutation suffit pour la configuration.

### 18.10 L'outil `ncmcfg` (2026-12-13)

`tools/ncmcfg/` (licence MIT) lit un `.dsc` Parsytec et configure le réseau du MC2/32 en une fois par ConfigIn, en mode non interactif du NCM 3.0 (18.1) : ouverture et version, remise à zéro des NCU (14), connexions (11), réservation (17), fermeture (99). Il renumérote les liens selon la règle pair/impair (18.3), sauf avec `-x`. Il ne touche jamais au reset ni à l'analyse de la carte hôte.

- **DOS** : `build/ncmcfg/ncmcfg.exe` (OpenWatcom, `make -C tools/ncmcfg dos`), C012 par scrutation à l'adresse `-b` (défaut `0x150`, 18.9).
- **Helios** : `c -o ncmcfg main.c plan.c dsc.c route.c chan.c ncm.c link_hel.c`, lien `-l` en mode dumb (18.7).

Essais à faire faire à Duncan, dans l'ordre :
1. `ncmcfg -v` : version du NCM (3.0 attendu), sans risque.
2. `ncmcfg -n fichier.dsc` : plan affiché, rien envoyé.
3. `ncmcfg fichier.dsc`, puis `S` et `X` dans le moniteur de MTOOL pour comparer les canaux au plan.

Non vérifié : la table de canaux (`chan.c`), les canaux des processeurs spéciaux et de la GDS-II (désaccord 17.3 / 18.5), le code 22 (non utilisé), la valeur de retour de `LinkIn` / `LinkOut`.

### 18.11 `hconfig` est obsolète sous Helios 1.31 : le pilote `pa_c.d` le remplace (2026-12-13)

Source : `helios13/` extrait de `helios-ncm.tar.gz` dans `~/ref/helios13-extract/` (copie complète de l'Helios 1.31 de Duncan).

- **`hconfig` (identique à l'octet près dans `helios13/bin` et `Ncm_mc2/HELIOS/BIN`) vise Helios 1.1.** C'est un exécutable Helios valide (en-tête `0x12345678`, taille cohérente). Il demande les bibliothèques `Net_Supp` (id 23) et `Net_Ctrl` (id 24), absentes de toute l'installation 1.31 (recherche dans tous les fichiers). Le manuel NCM (p. 106) dit d'ailleurs qu'il faut le `rmgen` 1.1. Cela explique l'« exec format error » : le programme ne se charge jamais.
- **Helios 1.31 a son propre pilote de configuration Parsytec : `lib/pa_c.d`** (Perihelion, `pa_c.c` v1.6, 15/01/1992, version 1.01). Il demande `RmLib` (id 24, successeur de `Net_Ctrl`).
  - Il s'emploie dans la resource map, sans `hconfig` ni `ncm_mod.rm` : `Configure { driver; MC2/32-2; pa_c.d }`, à côté de `Reset { driver;; pa_ra.d }`. Voir `etc/4x8.rm` (exemple 32 nœuds + MSC + ETN) et `etc/temp.rm` (4 nœuds), tous deux déjà compilés en `.map` sur la machine de Duncan.
  - Options trouvées dans le binaire : `debug`, `inmos`, `MC2/32-2`, `MC2/64-4`, `MC2/16-1`, `SC16` … `SC320`.
  - Messages trouvés dans le binaire : « ringing the NCM », « allocating link %d to the NCM », « set link … into dumb mode », « channel to NCM is %d », « sending request code %d », chaînes `PROC` / `LINK`, « reading back actual connections », « NCM reply: pin %d, links %d %d %d %d », « connecting /%s link %d to /%s link %d ». Il relit donc la renumérotation faite par le NCM et la donne au serveur réseau à la volée.
  - Il refuse « external links » et lit un attribut `pin` par processeur (`attrib pin=1100` pour MSC dans 4x8.rm). **Précision (sources, 2026-12-16) :** il ne refuse pas la carte ; il signale « cannot yet cope with external links » et coupe ce lien (`RmBreakLink`), puis continue (§18.11.4).
  - Message « the root processor does not have a connection to the NCM » : voir plus bas comment le pilote trouve ce lien (désassemblage, 18.11.1).
  - Le lien 0 vide de `Multi00` dans les exemples n'y joue aucun rôle.
- **L'`initrc` actuel de Duncan** (`etc/initrc`) lance `startns -r /helios/etc/B008scsi.map` (B008, 4 nœuds en chaîne, ETH et SCSI). Ni `hconfig` ni `pa_c.d` n'y sont utilisés.
- **Conséquence :** sous Helios 1.31, la voie normale est `pa_c.d` dans le `.rm`, puis `rmgen`, puis `startns`. `ncmcfg` reste utile pour configurer depuis DOS, pour diagnostiquer, ou si `pa_c.d` échoue au « ringing » comme `saconfig` (§18.4).

#### 18.11.1 Désassemblage de `pa_c.d` (2026-12-13)

Fichiers hors dépôt : `~/ref/analyse/helios13/pa_c/` (index des désassemblages Helios : `~/ref/analyse/helios13/README.md`) (`pa_c.dis` annoté, `strings.txt`), produits par `tools/tdis/tdis.py`.
- Le code charge l'adresse de ses chaînes une fois par fonction (`ldc ; ldpi`), puis les atteint par `ldnlp n`, soit adresse + 4n.
- Les appels de bibliothèque passent par des souches `ldl 1; ldnl 0; ldnl <module>; ldnl <n>; gcall`. Le module 24 est `RmLib` : n° 71 = `RmCountLinks`, n° 72 = `RmFollowLink`. Le module 4 est `Util` : n° 18 est utilisé comme comparaison de chaînes.

**Choix du lien vers le NCM** (fonction en 0xc7b), sur le processeur racine de la map :
1. Pour chaque lien i (`RmCountLinks`, `RmFollowLink`) : si le voisin existe, n'est pas externe (`RmM_ExternalProcessor` = 1) et **s'appelle `NCM`**, alors lien NCM = i, et l'indicateur « lien dédié » (champ 14) vaut 1.
2. Sinon, lien NCM = **le premier lien de la racine qui mène à un processeur du bloc `Configure`**, avec champ 14 = 0. C'est le cas des exemples : `Multi00` lien 3 → `01`. C'est l'entrée utilisateur du MC2, qui sert d'abord à parler au NCM puis, une fois commutée, de lien vers le réseau.
3. Sinon : erreur « the root processor does not have a connection to the NCM ».

**Sonnerie** (fonction en 0x7eb). Elle confirme le protocole de 18.4 et l'hypothèse sur le reset.
- Avant tout : allocation du lien et passage en mode « dumb ».
- **Mode Parsytec** (par défaut, champ 13 = 1) : registre matériel à l'**adresse 0xC0** du processeur racine. Le pilote y écrit 0, 1, 2, 3, puis `1 << lien` (reset **du seul lien** NCM), attend 5000 (unité supposée µs), répète, fait l'échange, puis écrit 0. Ce registre n'existe que sur les cartes racines Parsytec (BBK-PC, MTM-PC…), **pas sur une B004 ou une B008**.
- **Mode `inmos`** (option `inmos` dans `Configure { driver; inmos MC2/32-2; pa_c.d }`, champ 13 = 0) : le pilote utilise le **port de sous-système INMOS** du processeur racine (reset à l'adresse 0, analyse à l'adresse 4), avec des attentes de 10000.
  - Séquence : analyse ← 0, analyse ← 1, reset ← 1, reset ← 0, analyse ← 0, puis **reset ← 1 maintenu** pendant l'échange ; reset ← 0 à la fin.
- **Échange, pendant le reset :** lire 15 octets, renvoyer ces 15 octets, lire 4 octets (« channel to NCM is %d »). Si le lien n'est pas dédié (champ 14 = 0), un appel supplémentaire suit (libération du lien, « failed to release link to the NCM »).
- **Conséquence pour Duncan (B008, T805 racine) :**
  - Il faut l'option `inmos`.
  - Il faut que le fil de reset de l'entrée utilisateur du MC2 soit relié au **port de sous-système de la B008**. D'après le guide B008 (§2.3.1, tableau 1), ce port sort sur le connecteur D 37 broches : notSubSystemReset broche 33, notSubSystemAnalyse broche 15, notSubSystemError broche 34. Le cavalier JP2 (« SUBSYS » / « DOWN ») décide si ce port pilote aussi les TRAM 1-9.
  - Si ce reset n'arrive pas au MC2, la sonnerie échoue comme celle de `saconfig`. `ncmcfg` par ConfigIn reste alors la voie qui ne dépend pas de ce fil.
- **Non vérifié :**
  - ~~le sens exact des valeurs écrites (1 = reset actif ?) et l'unité des attentes~~ **réglé par les sources (§18.11.4) :** 1 = reset actif, attentes en µs (5 ms et 10 ms) ;
  - si le reset du sous-système de la B008 atteint effectivement le T212 du NCU ;
  - ~~le rôle du « pin »~~ **réglé (§18.11.2 et §18.11.4) :** c'est le numéro logique envoyé au NCM dans les lignes `PROC`.

#### 18.11.2 Carte de test `tools/helios-rm/b008mc2.rm` (2026-12-13)

Sert à tester `pa_c.d` depuis la B008, avec l'option `inmos`. Copie envoyée à Duncan dans `~/sharing`.

**Ce qui fixe le contenu de la carte** (lu dans le désassemblage) :
- **Options :** `pa_c.d` sépare ses options par espace, tabulation, `,` ou `:`. L'option `debug` met le champ 16 à 1, `inmos` met le champ 13 à 0.
- **Numéro NCM (« pin ») de chaque processeur** (fonction en 0xe30) :
  - processeurs d'E/S exclus ;
  - racine = -1 ;
  - nom de 4 caractères finissant par `00` (`1100` …) → ce nombre (processeur spécial) ;
  - sinon, attribut `pin=` s'il existe ;
  - sinon, **compteur 1, 2, 3… dans l'ordre d'écriture**.

**Contenu de la carte :**
- La partie B008 reprend `B008SCSI.RM`. Les TRAM y sont renommés `b01`-`b03`, pour ne pas entrer en conflit avec les noms des processeurs du MC2.
- Un sous-bloc `Reset pa_ra.d` + `Configure { driver; debug inmos MC2/32-2; pa_c.d }` contient 4 nœuds `01`-`04`, en graphe complet comme dans `etc/temp.rm`.

**Hypothèses non vérifiées :**
- le lien 3 du T805 racine va à l'entrée utilisateur du MC2 ;
- `rmgen` accepte les espaces dans le champ d'options ;
- `pa_ra.d` sait démarrer `01` depuis une racine INMOS.

Le reset Parsytec par lien n'existe pas sur la B008. Si `pa_ra.d` en dépend pour `01`, ce sera le prochain point de blocage.

#### 18.11.3 Comment `pa_ra.d` démarre `01`, et le câblage de Duncan (2026-12-13)

**Ce que Duncan nous a appris :**
- Il a toujours essayé avec la **B004**, jamais avec la B008. Le reset partait de **DownNotReset**, comme l'indique l'annexe de la doc du MC2.
- Sur la B008, il pense passer par **SubSystemNotReset**, pour ne pas réinitialiser les autres TRAM.
- Il utilise un convertisseur lien INMOS → UniLink décrit dans `par-cable2.pdf` (LNK-CONV-4, p. 22-24). Ce boîtier transporte LinkIn, LinkOut, ResetIn et ResetOut, **pas Analyse**.
- `par-cable2.pdf` et son texte sont dans `~/ref/manuels/`. Les schémas sont illisibles en OCR.

**Désassemblage de `pa_ra.d`** (v1.02, `~/ref/analyse/helios13/pa_ra/`) :
- Aucun accès matériel : ni `0xC0`, ni le port de sous-système. Le pilote reçoit un code de demande, de 1 à 6, et appelle la fonction correspondante.
- **Reset d'un processeur P :**
  1. On parcourt les liens de P (`RmCountLinks` / `RmFollowLink`) pour trouver un voisin Q déjà actif (indicateur d'état 0x100) et autorisé (rappel du serveur réseau).
  2. On demande au serveur réseau d'exécuter l'action 10 sur le lien de Q, puis on note P comme « reset fait » (état | 0x20).
  3. Si aucun voisin ne convient, on renvoie une erreur.
- **Boot de P :** on suit le lien indiqué, puis on demande au serveur réseau l'action 3 par ce lien. En cas d'échec : « failed to boot /%s via link %d of /%s ».
- Pour `01`, le seul voisin actif est la racine `00`, le T805 de la B008. Le reset de `01` est donc demandé au T805, qui n'a pas de reset par lien. **Non établi :** ce que fait réellement l'action 10 sur une racine INMOS. `netagent` (`~/ref/analyse/helios13/netagent/`, table de demandes 1-14 en 0x324) n'utilise ni `0xC0` ni `SoftReset` ; l'action passe peut-être ailleurs.
  - **Correction (sources, 2026-12-16) :** c'était faux. L'action 10 est `NA_ParsytecReset` : `netagent` écrit bien dans le registre `0xC0` (0, 1, 2, 3, `1 << lien`, 5 ms, 0, 10 ms ; `Parsytec_Reset()` de `netagent.c`, en 0x1010 dans le binaire, que mon désassemblage avait manqué). L'action 3 (`NA_ParsytecBoot`) fait le même reset juste avant le boot par lien. Détails et conséquences pour la B008 : §18.11.4.
- `netserv` dit seulement « warning, trying to boot processor %P which has not been reset » : il **continue** quand même.

**Ce qui compense** (manuel NCM) :
- p. 132 : « ringing the NCM resets the first processor in the network connected to the user entry ». Après la sonnerie de `pa_c.d`, `01` est donc déjà réinitialisé et peut être démarré par lien depuis `00`. Les autres nœuds du MC2 sont des processeurs Parsytec : ils seront réinitialisés par leur voisin.
- p. 112 et 121 : sans `-r`, `startns` réinitialise tout le réseau avant le boot ; avec `-r`, il suppose le réseau déjà réinitialisé.

**Piège déduit, à vérifier :** si SubSystemNotReset de la B008 est câblé vers l'entrée utilisateur du MC2, le reset de `00` par `tram_ra.d` (`startns` **sans** `-r`) envoie aussi une impulsion sur ce fil. Le NCM peut la prendre pour une sonnerie, qui **déconnecte le réseau de l'utilisateur** (glossaire du manuel NCM, entrée « ringing » : « The actual network of the user is disconnected »).
- Conseil : garder `startns -r`, comme dans l'`initrc` actuel de Duncan.
- Revers : avec `-r`, `02`-`04` ne sont pas réinitialisés par Helios. Au premier démarrage après la mise sous tension, ils attendent un boot par lien, ce qui suffit.

**Câblage, B008 contre B004 :**
- L'option `inmos` de `pa_c.d` pilote le **port de sous-système** du processeur racine (reset à l'adresse 0, analyse à l'adresse 4). Sur la B008, ce port sort sur le connecteur D 37 broches : notSubSystemReset broche 33, notSubSystemAnalyse broche 15 (guide B008, tableau 1). **L'idée de Duncan est donc la bonne.**
- Avec JP2 sur « DOWN », les TRAM 1-9 ne dépendent pas de ce port : la sonnerie ne les réinitialise pas.
- L'absence d'Analyse sur l'UniLink ne gêne pas : `pa_c.d` l'actionne, mais seul le reset compte pour le NCM (18.4).
- **Correction (même jour) :** la B004 a bien un port de sous-système piloté par son transputer : la prise « Subsystem », broches a22-26 du connecteur de bord (manuel B004 §2.3, p. 17 : « Subsystem = Addressable Latch »). Son Down, lui, recopie le Up et réinitialise le transputer de la B004 (§2.2.4).
  - **Duncan confirme (2026-12-13) qu'il sortait bien par SubSystemNotReset**, pas par DownNotReset. Le câblage n'était donc pas en cause.
  - La vraie cause de l'échec de `saconfig` est dans son code : il ne sonne que par le registre Parsytec `0xC0` (voir 18.12).

#### 18.11.4 Relecture des §18.11 contre les sources originales (2026-12-16)

Sources : `pa_c.c` 1.6, `pa_ra.c` 1.6, `netagent.c` 1.39 et `netaux.h` du dépôt Helios-NG (§18.22), copiés dans `~/ref/helios-ng-src/parsytec/`. Les binaires `pa_c.d`, `pa_ra.d` et `lib/netagent` du dépôt sont identiques (md5) à ceux de Duncan : ces sources sont donc exactement celles de ses binaires. (`lib/netserv` diffère, il n'a pas été comparé plus loin.)

**Confirmé tel quel :**
- choix du lien vers le NCM (voisin nommé `NCM` → réseau « sensible », sinon premier lien de la racine vers un processeur du bloc `Configure`, sinon erreur) ;
- mode Parsytec par défaut (registre `0xC0`), option `inmos` (port de sous-système, reset à 0, analyse à 4), séquences d'écriture du §18.11.1 ;
- échange pendant le reset : lire 15 octets, les renvoyer, lire le numéro de canal (4 octets) ; si le réseau n'est pas « sensible », le lien est libéré ensuite ;
- numéros NCM (« pin ») du §18.11.2 : processeurs d'E/S exclus, racine −1, nom de 4 caractères finissant par `00`, sinon attribut `pin=` (0 = erreur fatale), sinon compteur 1, 2, 3… dans l'ordre de la liste des processeurs du bloc ;
- séparateurs d'options : espace, tabulation, `,`, `:`.

**Réglé par les commentaires du source :**
- **1 = reset actif.** En mode `inmos` : analyse ← 0, 10 ms, analyse ← 1, 10 ms, reset ← 1, 10 ms, reset ← 0, 10 ms, analyse ← 0, 10 ms, puis reset ← 1 (« Now ring up the NCM ») maintenu pendant l'échange, et reset ← 0 à la fin. Les durées viennent de `tr_reset.c`.
- **`Delay()` est en µs** : `Delay(5000)` est commenté « 5 Msec ».

**Nouveau :**
- **`pa_c.d` envoie toujours le code 5** (configuration avec renumérotation d'Euler). Le champ `Limited` vaut TRUE par défaut et aucune option ne le remet à FALSE : `MC2/16-1` et `SC16`…`SC320` sont acceptées mais ne changent rien. La branche du code 1 (96 canaux par NCU) n'est jamais prise.
- **Requête exacte** (chaque ligne précédée de sa longueur sur 4 octets) : `PROC 0 0` pour la racine, puis `PROC <rang+1> <pin>` pour chaque processeur du bloc, puis une ligne `LINK <pin> <lien>, <pin> <lien>` par connexion (chacune une seule fois ; la racine y a le pin 0), puis une longueur 0. Réponse : code de disponibilité (≠ 0 → « only %d are available »), code d'erreur NCM, nombre d'entrées, puis 6 entiers par entrée (inutilisé, pin, liens physiques des liens logiques 0-3). C'est le format du §18.4 et des `.dsc`.
- Tous les liens du bloc sont coupés avant l'envoi, puis refaits d'après la réponse du NCM (`RmMakeLink`).
- Un lien vers un processeur externe, ou vers un processeur hors du bloc `Configure` (sauf la racine), n'arrête rien : message « cannot yet cope with external links » ou « cannot connect internal and external links », et le lien est coupé. Dans `b008mc2.rm`, aucun nœud du MC2 n'est relié aux TRAM `b01`-`b03` : pas concerné.
- Chaque lecture ou écriture vers le NCM attend au plus **90 s**, puis erreur fatale (« failed to read %d bytes … »). Sans réponse à la sonnerie, `startns` s'arrête donc au bout de 90 s.
- `MakeLinks` et `TestLinks` répondent « called illegally » : `pa_c.d` refuse toute reconfiguration dynamique, « because the NCM is not up to it ». Cela confirme le §18.21 du côté du pilote.
- `FreeProcessors` (resonner puis envoyer le code 0, rendre le réseau) existe mais n'est pas appelé par le serveur réseau : le réseau n'est pas rendu au NCM à l'arrêt d'Helios.
- Défauts relevés (déduits du code, sans effet attendu) : la recherche dichotomique d'un pin renvoyé par le NCM boucle sans fin si ce pin est inconnu ; les options sont copiées dans un tampon de 64 octets.

**`pa_ra.d` et `netagent`** (corrige le §18.11.3) :
- Reset de P : premier voisin à l'état « running » sur lequel le serveur réseau arrive à lancer un `netagent` ; on lui envoie `NA_ParsytecReset` (10) avec le lien vers P, sans attendre de réponse. Si P est en cours de boot, le reset est sauté. Le commentaire précise que « the parsytec reset is actually an analyse ».
- Boot de P : `NA_ParsytecBoot` (3) au voisin, qui fait `Parsytec_Reset(lien)` puis le boot par lien normal.
- `Parsytec_Reset()` écrit 0, 1, 2, 3, `1 << lien` en `0xC0`, attend 5 ms, écrit 0, attend 10 ms.
- **Conséquence pour `01` démarré depuis le T805 de la B008 (déduit, à vérifier) :** `netagent` sur `00` écrit en mémoire à l'adresse `0x000000C0`. Sur un T805, c'est une adresse externe positive, hors de la RAM interne (`0x80000000`…). Si le décodage du TRAM ignore les bits de poids fort, elle tombe sur la copie externe de `0x800000C0`, cachée par la RAM interne et donc inutilisée : écriture sans effet. Aucun reset ne part sur le lien, et `01` doit déjà avoir été réinitialisé par la sonnerie (manuel NCM p. 132), comme prévu au §18.11.3.

### 18.12 Le livre Helios, `saconfig`, `startns -r` et `startns.64` (2026-12-13)

**Sources.**
- *The Helios Operating System*, Perihelion, mai 1991, 636 p., lien de Duncan. Rangé dans `~/ref/manuels/hel-hbk.pdf`, avec le texte en `.txt`. On l'appellera « le livre Helios ». Il décrit le serveur réseau de Helios 1.2, sans numéro de version.
- Désassemblages : `~/ref/analyse/saconfig/`, `~/ref/analyse/helios13/startns/` et `netserv/`.

**Pourquoi les docs se contredisent.** Il y a trois époques :
- Le manuel NCM Parsytec (déc. 1990) décrit l'outillage Helios **1.1** : `hconfig`, `ncm_mod.rm`, `rmgen` 1.1.
- Le livre Helios (mai 1991) décrit le serveur réseau **1.2** et ses pilotes : `tram_ra.d`, `pa_ra.d`, `telmat_c.d`, `rte_c.d`… Il ne connaît pas encore `pa_c.d`.
- Helios **1.31** (celui de Duncan) ajoute `pa_c.d` (janvier 1992), qui remplace `hconfig`.

Une consigne Parsytec peut donc être juste pour Helios 1.1 et fausse sous 1.31.

**`saconfig` ne sait sonner que par le registre Parsytec** [vérifié, `SACONFIG.BTL`] :
- Les trois endroits du code qui produisent la sonnerie (0x3ce, 0x40b, 0x2c7b) écrivent tous dans le registre à l'adresse `0xC0` : 0, 1, 2, 3, puis `1 << lien`. Le pilote `pa_c.d` fait exactement la même chose en mode Parsytec.
- Le reste du code est identique à `pa_c.d` : lecture des 15 octets, renvoi, codes -20 à -22 en cas d'erreur.
- Aucune option `inmos` dans l'aide (`-v -h -s -p -a -f -r -m -t -l -w -u`).
- **Conséquence :** depuis une B004 ou une B008 (cartes INMOS), `saconfig` n'a jamais pu activer de reset, quel que soit le câblage. Son échec est normal.
- **`pa_c.d` avec l'option `inmos` est le premier outil disponible qui sonne par le port de sous-système INMOS**, celui que Duncan a câblé.

**`startns -r` : le livre et Parsytec disent l'inverse.**
- Le livre Helios (p. 77) : « -r is used to inform the network server that it is running in a network that has not yet been booted… as soon as another Transputer is added it would be essential ». Tous les exemples du livre utilisent `-r`.
- Le manuel NCM (p. 112, 121) : « Without this option the startns command resets the processor network before booting » ; « With this option startns expects a processor network already reset ».
- **Dans le binaire** [vérifié] :
  - `startns` transmet `-r` au serveur réseau `netserv`, qui positionne un indicateur (mot 145 de ses données).
  - Pendant le premier démarrage, sans `-r`, le serveur réseau **interroge chaque processeur** pour savoir s'il tourne déjà : états 0x1000 pendant l'essai, 0x100 s'il répond. Avec `-r`, il saute cette interrogation et considère que tout reste à démarrer (état 0x400).
  - L'indicateur est remis à 0 après le démarrage initial.
- **[déduit]** `-r` veut donc dire « réseau neuf, rien ne tourne ». Les deux docs décrivent la même chose sous deux angles. On garde `-r`, comme dans le livre et dans l'`initrc` de Duncan.

**`startns` est limité à 20 processeurs** [vérifié] :
- `/helios/bin/startns` contient « Startns: this version is limited to 20 processors ».
- `/helios/bin/startns.64` est identique, mais limité à 64 processeurs.
- Pour le MC2/32 complet (32 nœuds + TRAM de la B008 + T222), il faut **`startns.64`**. Le test à 4 nœuds de `b008mc2.rm` tient dans 20.

**Reset du premier processeur du MC2 : la solution du livre** (p. 46 et 67-70) :
- Le livre traite exactement le cas de Duncan : une racine sur carte TRAM, puis un MultiCluster (fig. 2.21 et 2.31). Le reset de sous-système de la racine est transmis au premier processeur du MultiCluster, et le reste du réseau se réinitialise à la manière Parsytec.
- Il fournit une syntaxe de **reset supplémentaire** pour la resource map :
  ```
  Reset { ~01, ~02; ; run -e tr_reset tr_reset }   # tr_reset sur la racine réinitialise 01 et 02
  Reset { ~05; ~04; run -e pa_reset pa_reset 3 }   # pa_reset 3 sur 04 réinitialise 05
  ```
  avec un sous-bloc `{ Reset { driver; ; pa_ra.d } … }` pour la partie Parsytec.
- Le livre confirme aussi que `pa_ra.d` « supports an individual reset for all processors that currently have active Helios neighbours ». C'est ce que montre le désassemblage (18.11.3).
- **Application au MC2 [déduit, à essayer avec prudence] :** après la configuration, le NCM relie l'entrée USER à `01` au niveau des liens **et au niveau des resets** (manuel NCM p. 52). Une ligne `Reset { ~01; ; run -e tr_reset tr_reset }` permettrait donc à Helios de réinitialiser `01` par le port de sous-système de la B008.
  - **Risque :** le NCM reconnaît une sonnerie à la durée du reset, plus longue que celle d'un reset de boot (manuel NCM p. 134). Si l'impulsion de `tr_reset` est trop longue, elle sera prise pour une sonnerie, qui déconnecte le réseau.
  - À essayer seulement après un premier essai réussi de `pa_c.d`.

### 18.13 Rôle des TRAM de la B008 : slot 0 pour Helios et le boot, slot 1 pour le maître de DOOM (2026-12-13)

**Remarque de Duncan.** Le TRAM du slot 0 n'est pas le meilleur candidat pour le maître de DOOM : trois de ses liens sont pris en dur. Le slot 1 a deux liens libres vers le C004. Le slot 0 reste utile pour le boot Parsytec, car c'est le seul qui a accès au sous-système.

**Vérification dans le guide B008** [vérifié] :
- **Liens du slot 0 :**
  - lien 0 → C012, le PC (zone de brassage, §2.7) ;
  - lien 1 = *Pipehead*, relié par défaut à *ConfigUp*, c'est-à-dire au lien 1 du T212 qui programme le C004 (§2.2.2, p. 9) ;
  - lien 2 → lien 1 du slot 1 : le *pipeline*, câblé en dur (§2.1, p. 6) ;
  - lien 3 → C004 (§2.2.1). **C'est son seul lien libre.**
- **Liens des slots 1 à 9 :** liens 1 et 2 pris par le pipeline ; **liens 0 et 3 → C004** (§2.2.1). Le C004 envoie 8 liens vers le connecteur D 37 broches.
- **Port de sous-système :** seul le slot 0 en a un ; il pilote les TRAM 1-9 (JP2 « SUBSYS ») ou sort sur le D37 (§2.3.1, tableau 1).
- ISPY (14.2) : n° 0 = slot 0 (T805, 4 Mo), **n° 1 = slot 1 (T800-25, 4 Mo, B417)**, n° 2 = T801, n° 3 = T800-20.

**Conséquences :**
- **Slot 0 (T805) : racine Helios et configuration du MC2.** `pa_c.d` ne cherche le lien vers le NCM que parmi les liens du **processeur racine**, et ne sonne que par le **port de sous-système de la racine** (18.11.1). Le NCM doit donc être joint par le lien 3 du slot 0, via le C004 et le D37. C'est l'hypothèse de `b008mc2.rm` (`00` lien 3 → `01`).
- **Slot 1 (B417, T800-25, 4 Mo) : maître de DOOM.** Ses liens 0 et 3, via le C004 et le D37, vont aux deux bouts de la chaîne de T805 (USER1 et USER2). Son lien 1 le relie à la racine (clavier, fichiers du PC) et son lien 2 à la suite de la chaîne de la B008 (SCSI). C'est l'« option B » de 12.2 ; le choix du slot 0 en 14.2 est abandonné.
- Dans `b008mc2.rm`, `b01` (slot 1) a déjà ses liens 0 et 3 libres.

**Questions à Duncan :**
1. **Comment le C004 de la B008 est-il programmé aujourd'hui ?** Avec MMS2 sous DOS avant `hboot`, ou par un programme sous Helios ? `B008SCSI.RM` met l'Ethernet sur le lien 0 de `02`, qui passe forcément par le C004. Il faudra router le lien 3 du slot 0 et les liens 0 et 3 du slot 1 vers le D37.
2. **Quels liens du D37 vont à quelles prises du MC2 ?** Il faut savoir lesquels arrivent sur USER1, sur USER2, et sur l'entrée utilisateur prévue pour le NCM (avec son fil de reset).
3. **Le fil de reset de l'entrée du NCM** part-il bien du port de sous-système du slot 0 (D37 broche 33) ?

**Réponses de Duncan et schéma de la B008 (2026-12-13, suite)**

- **Programmation du C004 :** Duncan la fait avec **ISPY**, lancé sous DOS juste avant Helios. ISPY écrit directement dans le C004 un fichier de connexions. Duncan propose de l'intégrer au démarrage d'Helios pour supprimer cette étape.
- **Ce qui réinitialise quoi** [vérifié, schéma de la B008, annexe H] :
  - le **C004** n'a pour reset que `ResetDrv`, le reset du bus du PC (broche B2 du bus ISA, p. 49 et 53). Ses connexions survivent donc à tous les resets de transputers : démarrage d'Helios, `tram_ra.d`, sonnerie de `pa_c.d`. Elles ne se perdent qu'à la mise sous tension ou au reset matériel du PC. C'est pour cela que la méthode ISPY puis Helios fonctionne ;
  - le **T212** est réinitialisé avec les TRAM 1 à 9 (`Mod1to9Reset`, p. 50). Après chaque démarrage d'Helios, il attend d'être rechargé ; ses connexions déjà écrites dans le C004 restent ;
  - la **broche 33** du D37 (`notSubSystemReset`) suit toujours le port de sous-système du slot 0, quelle que soit la position de JP2 (p. 51).
- **Liens du C004 sur le D37** [vérifié, annexes D et G] : seulement **8**, `EdgeLink0` à `EdgeLink7` (liens 20 à 27 du C004). Les liens 28 et 29 (`EDGE 8` et `9`) arrivent sur la zone de brassage ; on ne peut les amener au D37 que par `PatchLink0`/`1`, en changeant le brassage. **Il n'y a pas de sortie 10.**

  | Lien du D37 | Lien du C004 | Sortie (LinkOut) | Entrée (LinkIn) |
  |---|---|---|---|
  | EdgeLink0 | 20 | 3 | 22 |
  | EdgeLink1 | 21 | 4 (le manuel écrit « EdgeLinkIn1 », sans doute une coquille) | 23 |
  | EdgeLink2 | 22 | 24 | 6 |
  | EdgeLink3 | 23 | 25 | 7 |
  | EdgeLink4 | 24 | 26 | 8 |
  | EdgeLink5 | 25 | 9 | 28 |
  | EdgeLink6 | 26 | 10 | 29 |
  | EdgeLink7 | 27 | 11 | 30 |

  Reset de sous-système : broche 33 ; Analyse : 15 ; Error : 34 ; masse : 1, 5, 12, 27.
- **Câblage proposé** (idée de Duncan, ramenée aux 8 liens) :
  - EdgeLink0 → USER1 du MC2 (un bout de la chaîne de T805) ;
  - EdgeLink1 → USER2 (l'autre bout) ;
  - EdgeLink2 → l'entrée USER du MC2 qui sert à la configuration (USER10 par exemple : le numéro côté MC2 est au choix de Duncan), avec son ResetIn relié à la broche 33.
- **Connexions à écrire dans le C004** (syntaxe HL1 de MMS, annexe D) :
  ```
  SLOT 0, LINK 3 TO EDGE 2     # C004 10 <-> 22 : racine -> NCM (pa_c.d)
  SLOT 1, LINK 0 TO EDGE 0     # C004  1 <-> 20 : maître DOOM -> USER1
  SLOT 1, LINK 3 TO EDGE 1     # C004 11 <-> 21 : maître DOOM -> USER2
  ```
  plus les connexions actuelles de Duncan (l'Ethernet de `b02`, lien 0, passe aussi par le C004). Il faut son fichier ISPY pour les reprendre.
- **Intégrer la configuration du C004 au démarrage d'Helios : trois façons** [déduit] :
  1. appeler ISPY dans le `.bat` qui lance le serveur Helios. Rien à écrire. Comme le C004 garde ses connexions jusqu'au prochain reset du PC, cela suffit ;
  2. un outil Helios (`c004cfg`) lancé par `initrc` avant `startns`, sur la racine. Il charge dans le T212, par le lien 1 de la racine (Pipehead → ConfigUp), un petit programme qui recopie les octets vers le C004, puis envoie les commandes du C004 lues dans un fichier de `/helios/etc`. Le lien 1 de `00` est libre dans la resource map. Cela reprend l'accès aux liens de la version Helios de `ncmcfg`. Plus besoin d'ISPY ;
  3. un pilote de configuration Helios (`*_c.d`) déclaré dans la resource map. C'est le plus intégré, mais l'interface des pilotes n'est pas documentée et il faudrait le compiler sur la machine. Trop coûteux.
- **Questions à Duncan :** envoyer le fichier qu'il donne à ISPY pour le C004, et la version d'ISPY utilisée (ISPY 3.23 d'après `B008scsi.txt` ; le site geekdot signale que la 3.23 gère mal les C004, la 2.33 mieux).

### 18.14 Voyants sur le convertisseur INMOS <-> UniLink (2026-12-14)

- **Demande de Duncan :** ajouter des LED sur les resets, le Link In et le Link Out de son convertisseur (« 26LM31 / 26LM32 » d'après lui ; cette référence n'existe pas, sans doute 26LS31 / 26LS32), et refaire un schéma complet.
- **Réponse :** `docs/convertisseur-unilink.md`, qui contient :
  - le schéma d'une voie redessiné d'après le LNK-CONV-4 (manuel Parsytec « Cables and Connectors » p. 23-24), avec les brochages vérifiés sur les fiches TI ;
  - les voyants : jamais de LED directement sur les lignes. Chaque lien a un monostable 74HCT123 (45 ms) ; chaque reset a un allongeur d'impulsion à 74HCT14 (allumé pendant le reset, puis 50 à 95 ms) ;
  - la liste du matériel et les essais. Les voyants montreront où s'arrête la sonnerie de `pa_c.d` : reset, 15 octets reçus, renvoi.
- **À vérifier par Duncan :** le marquage des circuits, la répartition des voies sur les sections des 26LS31/32, et la marge du 7805.
- **Précision de Duncan (même jour) :** son boîtier est fait maison. Les 4 liens passent par un couple 26LS31/32, les 4 resets par un autre (pas de mélange lien/reset par boîtier comme dans le LNK-CONV-4). Le document donne maintenant les broches de prélèvement pour cette répartition (section 3.1). Il signale deux points à contrôler :
  - la polarisation des paires LINKIN : le 26LS32A met sa sortie à l'état haut quand ses entrées sont en l'air, et un lien au repos doit être bas ;
  - le sens du reset vers le MC2.

### 18.15 Premier essai de `ncmcfg` : erreur d'entrée-sortie à l'ouverture (2026-12-14)

- **Essai de Duncan, sur la B004 sous DOS :** `boot_ncm` charge bien le NCM dans les 4 NCU. Ensuite, `ncmcfg -v` répond « ncmcfg : ouverture : erreur d'entree-sortie sur le lien ».
- **Cause [vérifié dans le code et dans les fichiers de Duncan] :**
  - Le `reset.bat` de Duncan dit « connect link 3 of B004 to Configuration IN on MC2 », et lance `boot_ncm -l 3`. `boot_ncm` est un programme hôte qui charge un code sur le **transputer de la B004** ; c'est ce code qui parle au NCM par le lien 3.
  - Le lien de l'adaptateur du PC (C002) aboutit, par le cavalier « Link », au **lien 0 de ce transputer** (manuel B004, §1.7, p. 10).
  - La couche DOS de `ncmcfg` (`link_dos.c`) écrit directement dans le C002. Les octets partent donc vers le lien 0 du transputer de la B004, où aucun programme ne lit. Le premier octet n'est jamais acquitté, l'état « prêt à émettre » reste à 0, et `dos_out` abandonne au bout de 5 s. C'est `NCM_EIO`, affiché « erreur d'entree-sortie ».
  - **Erreur de conception de ma part** (18.1, 18.10) : j'ai supposé que le lien de l'adaptateur allait à ConfigIn. Sur la B008, c'est pareil avec le réglage d'usine : le C012 est relié au lien 0 du TRAM du slot 0.
  - Rien n'a été envoyé au NCM : l'essai est sans conséquence.
- **Pistes :**
  1. `ncmcfg` DOS charge lui-même sur le transputer de la carte un **relais** de quelques dizaines d'octets, qui recopie le lien 0 vers le lien N et inversement, puis parle au NCM à travers lui. C'est ce que font `boot_ncm` et `saconfig`, qui tournent sur ce transputer. Il faut réinitialiser ce transputer (registre `base+0x10`). Sur la B004, ce reset ne touche pas le port de sous-système : c'est un verrou commandé par logiciel, inactif à la mise sous tension (manuel B004, §2.2.4). Le NCM ne devrait donc pas être réinitialisé [déduit]. La convention de démarrage par lien (adresse de chargement, pointeur d'espace de travail) est à vérifier dans la fiche INMOS du T414/T800.
  2. La version Helios de `ncmcfg` avec `-l 3`, si Helios tourne sur la B004 : elle utilise le lien du transputer, donc elle est correcte. Il faut la compiler sur la machine.
  3. Relier directement le connecteur PCLink de la B004 à ConfigIn, sans le cavalier « Link » : déconseillé. Il faudrait tirer NotLink (b6) à la masse, et `boot_ncm` ne marcherait plus avec ce câblage.
- **Choix (même jour) : piste 1, avec une option `-l <lien>` dans la version DOS.**
  - `relay.c` produit un paquet de démarrage de 70 octets. Le relais fait `ajw 8`, initialise les files de processus et les mots des liens, puis lance deux processus qui recopient le lien 0 vers le lien n et inversement, octet par octet.
  - `link_dos_relay` réinitialise le transputer de la carte (`doReset` de l'annexe C du guide B008), puis envoie le paquet. Le protocole du NCM passe ensuite par le relais.
  - Les tests (`tests/test_relay.c`) utilisent un mini-émulateur de transputer : démarrage par lien, mots de descripteur, mots des liens, ordonnancement de deux processus. Ils vérifient les deux sens, pour les liens 1 à 3 et MemStart T4/T8. Quatre mutations du relais (sans `ajw`, sans `stlf`, mots d'entrée non initialisés, mauvais lien de sortie) sont détectées.
  - Utilisation sur la B004 : `boot_ncm …`, puis `ncmcfg -l 3 -v`.
  - **À confirmer au premier essai :** que le reset du transputer de la B004 n'efface pas le NCM. D'après le manuel B004 (§2.2.4), le verrou de sous-système n'est pas relié au reset de la carte. Sur la B008, en revanche, le reset du slot 0 se propage à la broche 33 du D37 (guide §2.3.1) : préférer la version Helios.

### 18.16 `ncmcfg -l 3` fonctionne ; vérification dans MTOOL (2026-12-14)

**Fait (Duncan, B004 sous DOS, `PIPE16.DSC`) :** les trois essais conseillés passent avec `-l 3` : `ncmcfg -l 3 -v`, `-n`, puis l'envoi.
- Le relais de 18.15 fonctionne sur le vrai transputer de la B004.
- Le reset du transputer de la B004 **n'efface pas** le NCM : chaque appel de `ncmcfg -l 3` le fait, et le NCM répond toujours. Le point « à confirmer » de 18.15 est levé pour la B004. Il reste ouvert pour la B008.

**« 4 NCU » chargés par `boot_ncm` [déduit] :** chaque NCU a deux processeurs, un principal (commutateurs des liens) et un sous-processeur (niveau des resets) (manuel NCM p. 13). Les 4 processeurs chargés correspondent donc aux 2 NCU du MC2/32. C'est cohérent avec l'écran `S` du moniteur, qui montre un niveau « lien » et un niveau « reset » par NCU (p. 53-54).

**Étape suivante : vérifier dans le moniteur du NCM (MTOOL) que les canaux commutés sont ceux du plan.**
- Dans `NCM.control`, utiliser `M` (Start NCM monitor), **jamais `L`** : `L` recharge le NCM et efface la configuration (p. 47).
- Commandes du moniteur qui ne font que lire : `S`, `U`, `V`, `X` (p. 53-56). Les autres modifient l'état (`C`, `D`, `R`, `N`, `A`, `F`, `Z`, `Y`, `B`, `G`, `O`) ou vérifient puis libèrent des processeurs (`P`).
- Attendu pour `PIPE16.DSC` (sortie de `ncmcfg -n`) :
  - `S`, NCU 0, niveau lien : les 16 paires `64 <> 0`, `2 <> 16`, `18 <> 32`, `34 <> 48`, `50 <> 1`, `3 <> 17`, `19 <> 33`, `35 <> 49`, `51 <> 4`, `6 <> 20`, `22 <> 36`, `38 <> 52`, `54 <> 5`, `7 <> 21`, `23 <> 37`, `39 <> 53`. L'ordre des paires et le sens dans une paire ne comptent pas. Un `->` ou un `==` signale un problème (p. 54).
  - `S`, NCU 1 : aucune paire (le pipeline n'utilise que les liens 0 et 2, tous pairs).
  - `S`, niveau reset : les mêmes paires [déduit : la commande `C` connecte les deux niveaux (p. 52) ; on suppose que le code 11 fait de même].
  - `U` : processeurs 0 à 15 en `USR 1`, les autres en `--` (ou `syst.`).
  - `X` : les 32 canaux des paires de la NCU 0 marqués occupés. Le marquage exact (`USR 1` ou `syst.`) n'est pas documenté pour le mode non interactif : à relever.
- Si tout correspond, la table de canaux de `chan.c` (point non vérifié du README) est confirmée pour les liens 0 et 2.

**Correction de `ncmcfg` (même jour) :** 8 des 10 fichiers `.dsc` de Duncan (`MYPIPE32.DSC`…) commencent par une ligne vide. L'outil prenait cette ligne pour un des deux commentaires d'en-tête, et refusait ensuite la ligne « standalone config ». Les lignes vides avant l'en-tête ne comptent plus.

**Ce qu'il reste dans ces fichiers (pas encore traité) :**
- `MYPIPE32.DSC` : les deux dernières lignes `LINK 30 2, 31 0` et `LINK 31 2, 32 0` visent des processeurs non déclarés (les processeurs logiques vont de 0 à 30). Le NCM ignore une telle connexion sans rien dire (p. 141). `ncmcfg` la refuse.
- `Q.DSC` et `TWOPIPE.DSC` : l'hôte est numéroté 11000 et 20000, au lieu de 10000. `ncmcfg` ne connaît que 10000. Ces numéros désignent peut-être d'autres entrées USER (chapitre 3.3 du manuel, à lire).
- `TRY.DSC` : des lignes commentées par `#`. Le NCM saute une ligne sans mot-clé, mais il n'est pas sûr qu'il ignore une ligne `# PROCESSOR …`.
- `MYPIPE.DSC`, `PIPE60.DSC`, `PIPE64.DSC`, `PIPE68.DSC` : 61 à 65 processeurs, pour une machine plus grande que le MC2/32. Leur refus est normal.

### 18.17 Protocole d'écran du moniteur du NCM : la table officielle (2026-12-14)

Le manuel NCM (p. 71) dit que le mode interactif parle le « protocole du serveur MultiTool ». Le guide TDS d'INMOS, partie 2 (72 TDS 276 02, mars 1991, annexe C.2 p. 183, `streamio.inc`), définit le protocole `SS` comme « le même que le protocole d'écran du TDS d'INMOS ». C'est un `CASE` occam : les tags sont numérotés dans l'ordre, à partir de 0, sur un octet.

| Tag | Nom | Arguments |
|---|---|---|
| 0 | reset | — |
| 1-4 | up, down, left, right | — |
| 5 | goto | x, y (INT32 ; origine (0,0) en haut à gauche, d'après `ss.goto.xy`) |
| 6 | ins.char | 1 octet |
| 7 | del.char | — |
| 8 | out.string | longueur INT32, puis les octets |
| 9, 10 | clear.eol, clear.eos | — |
| 11, 12 | ins.line, del.line | — |
| 13 | beep | — |
| 14 | spare | — |
| 15 | terminate | — |
| 16, 17 | help, initialise | — |
| 18 | out.byte | 1 octet |
| 19 | out.int | INT32 |
| 20-24 | key.raw, key.cooked, release, claim, endstream | — |
| 25 | set.poll | INT32 |

- **Vérifié :** cette table correspond exactement à ce que décode `NCMCTRLM.CEX` (§17.2). Les sens « probables » de §17.2 sont donc confirmés.
- Côté clavier, d'après la note technique 28 d'INMOS (§2.1), les touches de fonction du TDS sont des entiers ≥ 200. Leur table n'a pas été trouvée.
- Copie du guide : `~/ref/manuels/inmos-tds-276-02-otdsug2.pdf` (hors dépôt).
- Usage : moniteur interactif de `ncmcfg` 2, voir `docs/superpowers/specs/2026-12-14-ncmcfg-moniteur-design.md`.

### 18.18 `ncmcfg` 2 : livraison 1, moniteur et version Windows (2026-12-14)

Première livraison de `ncmcfg` 2 à Duncan. Le moniteur interactif du NCM est écrit et testé contre un faux NCM ; jamais encore contre le vrai.

- **Fichiers livrés :**
  - `build/ncmcfg/ncmcfg.exe` : DOS 16 bits ;
  - `build/ncmcfg/ncmcfgw.exe` : console Windows 32 bits (nouvelle) ;
  - `tools/ncmcfg/README.md`, livré sous le nom `ncmcfg-README.md`. `ncmcfg-1.0.exe` reste à côté.
- **À essayer par Duncan (DOS)**, après `boot_ncm` :
  1. `SET NCMCFG=-l 3` (une fois pour toutes, B004 câblée pour `boot_ncm -l 3`) ;
  2. `ncmcfg -j s.txt` : le moniteur s'ouvre et affiche le menu du NCM ;
  3. `S`, puis les pages une à une ;
  4. `Q` pour rendre le NCM à son état normal (`F10` quitte `ncmcfg` seul) ;
  5. renvoyer `s.txt` : le journal contient l'écran du NCM octet par octet, ce qui permet de régler le décodeur (§18.17) sur un vrai écran.
- **Windows : jamais essayé.** `ncmcfgw.exe` n'a été que compilé (OpenWatcom `wcl386 -bt=nt`, PE32 console), sans machine Windows ni carte.
  - Sous NT, 2000 et XP, il faut `inpout32.dll` à côté de l'exécutable : sans elle, l'outil s'arrête avec un message qui le dit.
  - Sous 98 et Me, accès direct aux ports, sans DLL.
  - `windows.h` ne passe pas sous `-za` (champs de bits) : `port_win.c` et `con_win.c` sont compilés à part, sans `-za`.

### 18.19 `ncmcfg` 2 : livraison 2, `-c`, `-r` et `dsc2rm` (2026-12-14)

Deuxième livraison de `ncmcfg` 2 à Duncan : la vérification (`-c`), la relecture (`-r`) et le convertisseur `dsc2rm`. Rien de cela n'a été essayé sur le matériel : tout est testé contre le faux NCM, contre des journaux rejoués et par des tests unitaires.

- **Fichiers livrés :**
  - `ncmcfg.exe` (DOS) et `ncmcfgw.exe` (Windows), avec `-c` et `-r` ;
  - `dsc2rm.exe` (DOS) et `dsc2rmw.exe` (Windows) : `.dsc` vers carte de ressources Helios, avec la ligne `Configure` de `pa_c.d` (gabarit `#NCMCFG`, voir le README ; construits mais jamais lancés, ni sous DOS ni sous Windows) ;
  - `README.md`, livré sous le nom `ncmcfg-README.md`.
- **À régler sur le premier vrai journal de Duncan** (liste de « Points non vérifiés » de la conception, plus deux ajouts) :
  - le texte exact des écrans `S` : en-tête du niveau reset, légende, `Hit any key`, et la touche qui fait passer à la page suivante ;
  - la casse attendue par le menu (`S` ou `s`) ;
  - le code des touches non ASCII (retour arrière : 8 ou 127 ?) ;
  - le niveau reset doit avoir les mêmes paires que le niveau lien [déduit, p. 52] ;
  - le fonctionnement sous Windows 98 du code produit par OpenWatcom 2, et `inpout32.dll` sous NT et XP ;
  - l'ordre de numérotation des processeurs par `pa_c.d` [déduit du désassemblage] ;
  - (ajout) si les vraies pages `S` effacent l'écran (tag 0), et si `S` ou n'importe quelle touche les fait avancer ;
  - (ajout) le texte exact de l'écran du niveau reset.
  - (ajout) après une sortie par `F10`, le menu du NCM répond-il à 13 (sinon le moniteur dira « pas de contact » et `-c` ne pourra pas fermer le mode) ?

### 18.20 Question de Duncan : compiler avec l'ANSI C toolset d'INMOS (IMS D7314) ? (2026-12-14)

**Question de Duncan :** les fichiers à compiler sous Helios pourraient-ils l'être avec le compilateur C d'INMOS pour PC (ANSI C toolset IMS D7314, manuel de livraison 72-TDS-351-01 sur transputer.net, `prog/72-tds-351-01/ctds3dlv.pdf`) ? Et que deviendraient les en-têtes Helios ?

**Réponse : le C portable, oui ; un programme qui tourne sous Helios, non.** Le toolset INMOS fabrique des programmes qui démarrent à la place d'Helios, pas sous Helios.

- **Ce que produit le D7314** (manuel de livraison, décembre 1992) :
  - il tourne sous DOS 5 ou plus, sur un PC 386 avec au moins 4 Mo de mémoire, et demande une carte B004 ou B008 (§1.2) ; il est compatible objet avec le D7214 (§1.3) ;
  - la chaîne de l'exemple `hello` (chapitre 3) : `icc hello /t425` (objet `.tco`), `ilink hello.tco /f cstartup.lnk /t425` (démarrage et bibliothèques INMOS), `icconf hello.cfs` (placement sur le réseau décrit dans le `.cfs`), `icollect hello.cfb` (code de démarrage, fichier `.btl`), `iserver /sb hello.btl` (démarrage depuis la carte hôte ; le PC sert de serveur de fichiers et de console) ;
  - les en-têtes et les bibliothèques sont trouvés par la variable `ISEARCH` (§2.3.9) ;
  - sur une B008 sans le pilote S708b, `iserver` passe par la base de connexions de la B004 (§2.3.5) ;
  - le manuel ne parle jamais d'Helios.
- **Les en-têtes Helios ne serviraient à rien.** `icc` les trouverait si leur dossier était dans `ISEARCH`, mais :
  - ils sont écrits pour le compilateur Perihelion : `helios.h` teste `__TRAN`, et `icc` ne la définit pas [déduit, à vérifier] ;
  - surtout, l'édition de liens échouerait. `LinkIn`, `LinkOut`, `LinkData` et `Configure` sont des fonctions du noyau Helios, qu'un programme Helios atteint par la table des modules remplie au chargement (`module.h` : structures `Program`, `Module`, `ResRef` ; `Image_Magic` = `0x12345678`). Le lieur INMOS n'a ni ces fonctions ni ce format. On ne peut pas non plus mettre un objet `.tco` dans un programme Helios, ni l'inverse.
- **Ce qui se compilerait tel quel :** tout le C89 pur. C'est le cas du cœur de `ncmcfg` (tout sauf `link_hel.c`), et de `src/` et `gds/` pour DOOM (C89 strict, vérifié avec gcc et clang).
- **Seule la couche système serait à réécrire :**
  - `link_hel.c` (environ 100 lignes), avec les canaux de lien INMOS (`ChanIn` / `ChanOut` avec délai, `channel.h`) ;
  - le `ldtimer_` de l'`asm.h` d'Helios dans la mire G300 (`ProcTime` côté INMOS) ;
  - ces noms INMOS sont cités de mémoire : à vérifier dans le manuel de référence du C toolset.
- **Pour `ncmcfg`, aucun intérêt :** la version DOS parle déjà directement à la B004 et à la B008.
- **La vraie piste : DOOM sans Helios.** `icconf` placerait un processus par nœud, `iserver` donnerait l'accès au WAD et au clavier du PC, et la mémoire du noyau Helios serait libérée. C'est proche du mode « standalone » d'Helios (§12.4). À confirmer avant de s'y lancer :
  - le NCM doit être configuré avant le démarrage : `ncmcfg` sous DOS le fait déjà, mais le `.cfs` d'`icconf` devra décrire les mêmes liens que le `.dsc` ;
  - démarrer tout le réseau du MC2 par la B008 avec `iserver` n'a jamais été essayé : on ne sait pas comment se passe le reset des nœuds sans Helios ;
  - on perd la gestion des ressources et le système de fichiers partagé d'Helios.
- **À demander à Duncan :**
  - a-t-il le D7314 (ou un D7214), avec ses disquettes et sa licence ?
  - a-t-il le *C Toolset User Guide* et le *Reference Manual* ? Le manuel de livraison ne décrit ni les bibliothèques ni `icconf` ;
  - ce qui le pousse vers `icc`, est-ce surtout de compiler sur le PC plutôt que sous Helios ?

**Réponse de Duncan (2026-12-14) :**
- il cherchait surtout à compiler des binaires Helios sur un ordinateur moderne : la réponse est non avec le toolset INMOS ;
- les disquettes des toolsets INMOS ont été sauvegardées par la communauté et sont disponibles ;
- DOOM sans Helios n'est **pas** le but : la piste ci-dessus est abandonnée ;
- sa vision à très long terme : un MC2 totalement autonome, sans PC hôte (interfaces clavier, SCSI et vidéo, démarrage autonome). Hors sujet pour l'instant.

**Autres pistes pour compiler sur un ordinateur moderne** (recherche du 2026-12-14) :
- **Helios-NG** (github.com/axelmuhr/Helios-NG, sources d'Helios 1.31, GPL v3) : la compilation documentée vise toujours un hôte Sun4 (`HOWTO_MAKE.txt`, `makeinc/makesun4`) ; dernier commit sur `master` : décembre 2021.
- **Phase « Hati »** (geekdot.com/hati, 19 mars 2014) : compiler ces sources sous Linux, toujours pour le transputer. Le compilateur Norcroft `nc` compilait dans l'arbre modifié de l'auteur, mais ces modifications ne sont pas publiées ; la branche `hati` bloque sur les outils de l'hôte. Personne ne dit avoir fait tourner sous Helios un programme produit ainsi.
- **Émulateur :** aucun émulateur de transputer capable de faire tourner Helios sur un PC n'a été trouvé.
- **Bilan :** pas de compilateur croisé utilisable aujourd'hui. En construire un à partir de Helios-NG est un projet à part, avec une inconnue de taille : la compatibilité de ses objets avec les bibliothèques d'Helios 1.31 et le C 2.08 de Duncan.

**Question subsidiaire de Duncan : le compilateur C d'Helios répartit-il le travail sur le réseau ?** Compiler sur tout le MC2 est-il plus rapide que sur la B008 seule ?
- **Pas tout seul.** Le pilote `c` enchaîne le compilateur, l'assembleur et l'éditeur de liens, et `make` lance le pilote « one by one », un fichier après l'autre (*The Helios Operating System*, §3.1.4, p. 102-103).
- **Le shell peut répartir.** En mode Unix, les commandes tournent sur le processeur du shell. En mode CDL (`set cdl`), le shell envoie toutes les commandes au Task Force Manager, qui répartit la charge sur le réseau. Exemple du livre : dans `cc test.c | asm -p -o test.o`, le compilateur et l'assembleur tournent sur deux processeurs en parallèle (§4.2.1, p. 170).
- **Compilations parallèles :** le constructeur parallèle `^^` (p. 171) devrait permettre de lancer plusieurs compilations à la fois, chacune sur un nœud du domaine : `c -c a.c ^^ c -c b.c ^^ c -c c.c` [déduit, à essayer].
- **Conditions :**
  - les nœuds doivent être dans le domaine de l'utilisateur (`domain get`, p. 25-26) ;
  - le réseau doit être démarré et le NCM configuré.
- **Limites :**
  - tous les fichiers (sources, en-têtes, objets) passent par le serveur d'E/S et l'unique lien vers le disque du PC. Si la compilation attend surtout le disque, la répartition ne gagne presque rien ;
  - chaque nœud a 4 Mo, comme le TRAM du slot 0 de la B008 (T805, 4 Mo, §18.13) : aucun gain de mémoire par compilation.
- **Mesure proposée à Duncan :**
  - chronométrer `c -c` d'un gros fichier de DOOM (par exemple `p_enemy.c`) sur la B008 seule ;
  - chronométrer la copie d'un fichier de même taille ;
  - si la compilation est bien plus longue que la copie, la répartition vaut l'essai : quatre compilations avec `^^` sur le MC2 câblé, puis comparer.

**Nouvelle de Duncan sur Helios-NG (2026-12-14) :** Duncan connaît l'auteur du projet, qui tient aussi le site geekdot. Il y travaille encore, et lui a dit qu'une première version utilisable de « Helios-Sköll » devrait arriver bientôt, avec par exemple X11 passé de R4 à R5.
- **Précision de l'auteur** (échange transmis par Duncan, 2026-12-14) : il termine Sköll. Sköll compile Helios sur un Linux 64 bits moderne avec gcc, au lieu de SPARC/Solaris, et ajoute X11R5 (au lieu de R4) avec les bibliothèques nécessaires pour porter des applications X11 des années 90. Le plan de geekdot de 2014 parlait de Solaris : il est dépassé.
- **Ce que cela changerait pour nous :** la chaîne de compilation d'Helios tournerait sur un Linux 64 bits, comme ce serveur (Debian 13, x86-64). On pourrait enfin compiler et lier pour Helios ici, et envoyer à Duncan des binaires au lieu de sources [déduit, à confirmer à la sortie]. Il faudrait toujours le vrai matériel pour les faire tourner. La règle « personne ne peut compiler pour Helios ici » (CLAUDE.md) changerait alors.
- **À demander à l'auteur, par Duncan :**
  - ~~sur quel hôte tourne la chaîne de compilation de Sköll~~ : réglé, Linux 64 bits avec gcc ;
  - la version publiée contiendra-t-elle le compilateur C, l'assembleur et l'éditeur de liens pour cet hôte ?
  - les programmes produits tournent-ils sous l'Helios 1.31 d'origine, avec ses bibliothèques ? Ou faut-il passer tout le MC2 à Sköll ?
  - plus précisément : les bibliothèques résidentes (Kernel, SysLib, ServLib, Util, Posix, Clib, FpLib) gardent-elles les mêmes numéros de module et les mêmes versions qu'en 1.31 ? Un programme Helios les référence par nom, numéro dans la table des modules et version (`ResRef`, `module.h`) : si ces valeurs sont identiques, un programme lié par Sköll devrait se charger sur l'Helios 1.31 de Duncan [déduit] ;
  - si tout le MC2 doit passer à Sköll, les ajouts Parsytec (`pa_c.d`, `pa_rboot`, outils du NCM, pilotes de la GDS-II) marchent-ils encore ?
- **Décision de Duncan (2026-12-14) :** on reste sur le plan initial, avec Helios 1.31. Rien ne garantit que Sköll sortira bientôt, vu la charge de travail de l'auteur. Duncan lui transmet quand même les questions ci-dessus ; Sköll ne sera réexaminé qu'à sa sortie.

### 18.21 Question de Duncan : changer la topologie du MC2 pendant qu'Helios tourne ? (2026-12-15)

**Question :** peut-on, sous Helios, changer la topologie du MC2 pour une application donnée, en restant connecté à un Helios qui tourne, par exemple, sur les transputers de la B008 ? Parsytec l'avait-il prévu ?

- **Côté Parsytec, oui, par demande et par utilisateur.** Le NCM est conçu pour plusieurs utilisateurs : chaque entrée utilisateur demande un réseau au NCM (« ringing » puis requête), l'utilise, le rend (code 0), puis peut en demander un autre (manuel NCM, §1.3 p. 18, §2.1.1 p. 37, §3.6 p. 131-141). `hconfig` sous Helios et MultiTool font ces demandes ; `boot_ncm -ap` / `-fp` réserve et libère des processeurs (p. 66-67).
- **Mais ce n'est pas un recâblage à chaud.** Une nouvelle demande déconnecte le réseau actuel de l'utilisateur (glossaire, entrée « ringing ») et réinitialise le premier processeur du réseau (p. 132). Les nœuds du MC2 doivent donc être redémarrés.
- **Côté Helios, non.** La configuration des liens ne sert qu'au démarrage du serveur réseau ; Helios ne gère pas la reconfiguration dynamique et suppose un réseau statique, le routage automatique des messages la rendant rarement utile (*The Helios Operating System*, §2.3.7, p. 31). Changer la répartition demande d'arrêter les sessions, reconfigurer, changer les resource maps et redémarrer (§2.3.9, p. 32-33).
- **En pratique avec Helios 1.31 :** une topologie par application, choisie au démarrage par la resource map (`Configure … pa_c.d`, §18.11). En changer, c'est redémarrer la partie réseau avec une autre carte. Savoir si `startns` peut être relancé sans redémarrer Helios sur la racine de la B008 : **à essayer**.
- **Variante hors Helios (déduite, jamais essayée) :** Helios reste sur la B008 seule ; la version Helios de `ncmcfg` envoie une nouvelle configuration par ConfigIn, puis l'application démarre elle-même les nœuds du MC2 par lien. Le serveur réseau d'Helios ignorerait alors ces nœuds, qui ne doivent pas figurer dans sa resource map.
- **Pour DOOM, ce n'est pas nécessaire :** la topologie est choisie une fois (§12.2, §18.13) et une seule resource map suffit.

### 18.22 Sources des pilotes Parsytec d'Helios 1.31 (2026-12-16)

Question de Duncan : les sources de `pa_reset`, `pa_c.d` et `pa_ra.d` ne sont pas dans les sources d'Helios 1.31 qui servent à Sköll. Elles y sont, mais rangées à part dans le dépôt Helios-NG (github.com/axelmuhr/Helios-NG, GPL v3, commit 1fe8f65) :

- `network/parsytec/TRAN/pa_c.c` → `lib/pa_c.d` (RCS 1.6 du 1992-01-15, version 1.01, NCM 3.0) ;
- `network/TRAN/pa_ra.c` → `lib/pa_ra.d` (RCS 1.6 du 1992-05-08, version 1.02) ;
- `network/TRAN/pa_reset.c` → `bin/pa_reset` (RCS 1.2 du 1991-03-01) ;
- `network/TRAN/rboot.c` compilé avec `-DHANDBOOT -DPARSYTEC` → `bin/pa_rboot`.

Le dépôt contient aussi les binaires compilés : `pa_c.d`, `pa_ra.d`, `pa_reset` et `pa_rboot` sont identiques (md5) à ceux de l'arborescence de Duncan. Seul `lib/pa_rboot` de Duncan (4136 octets, daté de 2011) diffère de `bin/pa_rboot` (4116 octets) : autre compilation, d'origine inconnue. Il n'y a donc rien à réécrire à partir des désassemblages. Les conclusions des §18.11.1 et §18.11.3, tirées des désassemblages, ont été relues contre ces sources (§18.11.4). Relecture des §18.11 contre ces sources : §18.11.4. Copie locale : `~/ref/helios-ng-src/parsytec/` ; copie pour Duncan (CRLF) : `~/sharing/decompil helios/`.

### 18.23 Essai de Duncan : `ncmcfg` sur `SPECIAL.DSC`, captures du moniteur (2026-12-16)

Fichiers : `~/ref/ami-input/captures-2026-12-16-special/` (`.bmp` d'origine, `.png` convertis). Duncan a envoyé `config2/SPECIAL.DSC` (277 octets : hôte 10000, nœuds 0 et 1, spéciaux 1200 et 1300) avec `ncmcfg`, puis a photographié le moniteur. `specialM`, `specialS0` et `specialS1` sont identiques octet pour octet (même écran V) : les écrans S0/S1 attendus manquent sans doute.

**Lettres du moniteur, vérifiées sur les captures** (ordre du menu `CDSPRNUVXAFZYBGOQ`) : **S** = « Physical connections of NCU channels » (un écran par NCU), **U** = « Processor usage », **V** = « Usage of administrated devices », **X** = « Display channel usage » (pas photographié). J'avais écrit « U = usage des canaux » le même jour (§18.5 et deux fichiers pour Duncan) : corrigé en « S ».

**Ce que montrent les écrans :**
- S, NCU 0 : `0 <> 64`, `16 <> 74`, `75 <> 77` ; NCU 1 : `0 <> 16`, `2 <> 74`.
- Décodé avec la table de `ncmcfg` (`chan.c`) : utilisateur 1 ↔ nœud 0 lien 0 ; nœud 1 lien 0 ↔ 1200 lien 0 ; 1200 lien 2 ↔ 1300 lien 2 ; nœud 0 lien 1 ↔ nœud 1 lien 1 ; nœud 0 lien 3 ↔ 1200 lien 1.
- Les 5 liaisons demandées (hôte-0, 0-1, 0-1200, 1-1200, 1200-1300) sont toutes là, chacune dans le bon NCU (pair avec pair, impair avec impair), avec des numéros de liens renumérotés. Le NCM a donc accepté et exécuté exactement les connexions calculées par `ncmcfg`.
- U : processeurs 0-15 « syst. » (alloués par l'opérateur, peut-être par des essais précédents : `ncmcfg` n'alloue que les processeurs du `.dsc`), 16-31 libres.
- V : les 8 « administrated devices » (0-7) sont **libres**.

**Ce que ça ne montre pas :** quels canaux le NCM, lui, attribuerait à 1200 et 1300. `ncmcfg` ne lui demande pas de choisir : il branche les canaux en opérateur (commande « Connect »), d'après sa propre table (celle de la p. 128), et ne réserve pas les spéciaux (`plan.c` : « speciaux (non reserves) »). Le NCM n'a donc consulté ni sa table interne ni sa gestion des « administrated devices ». Ma proposition d'essai du §18.5 ne pouvait pas répondre à la question avec `ncmcfg` : c'est une erreur de raisonnement de ma part.

**Conséquence importante (déduite) :** tant que la configuration passe par `ncmcfg`, la table interne du NCM n'a **aucune importance** : c'est la table de `ncmcfg` qui décide, et le câblage doit correspondre à elle. Cette table est dans `chan.c` et peut être adaptée à n'importe quel câblage. La table interne du NCM ne compte que pour les demandes faites par une entrée utilisateur (sonnerie : `hconfig`, `saconfig`, `pa_c.d`), qui ne marche pas encore chez Duncan.

**Reste à vérifier :** que les nappes de 1200 et 1300 arrivent bien sur les canaux 74-77 (un essai de communication sur ces liens, pas seulement le moniteur, qui ne voit que les commutateurs) .

**Précisions de Duncan (même jour) :**
- Chaque NCU est fait de **deux cartes C004** : l'une ne commute que les liens, l'autre que les resets. Pour certaines options, MTOOL montre donc 4 écrans : liens NCU 0, liens NCU 1, reset NCU 0, reset NCU 1. C'est l'ordre déjà attendu par `ncmcfg -c` (README : « un écran par NCU et par niveau (lien, puis reset) »).
- **Correction de l'analyse ci-dessus :** « reset board. » désigne la carte de reset. Les captures `specialSR0` et `specialSR1` sont donc les pages **reset** des NCU 0 et 1, pas les pages liens ; les pages liens sont les captures manquantes (S0/S1). Le décodage reste juste pour le niveau reset, qui reçoit exactement les paires calculées par `ncmcfg` : cela confirme, sur cet essai, l'hypothèse « niveau reset = mêmes paires que le niveau lien » de `verif.c` (déduite du manuel p. 52). Les pages liens restent à voir.
- Avant `SPECIAL.DSC`, il avait envoyé `PIPE16.DSC` : c'est sans doute l'origine des processeurs 0-15 « syst. ».
  - **Connexions : tout est remplacé.** `ncmcfg` envoie d'abord la commande 14 (remise à zéro des NCU, sauf avec `-k`) ; aucune connexion du pipeline ne reste sur les pages reset.
  - **Réservations : elles s'accumulent.** `ncmcfg` réserve les processeurs du `.dsc` (commande 17) mais ne libère jamais rien, et la remise à zéro des NCU ne touche pas aux réservations. Sans effet sur la configuration par `ncmcfg` ; cela empêche seulement le NCM de donner ces processeurs à un utilisateur par la sonnerie. Pour nettoyer : `Y` (« Release all processors ») au moniteur, touche qui modifie l'état. **À décider :** faire libérer par `ncmcfg` avant de réserver ; le code de commande de libération par ConfigIn n'est pas connu.
- **Prochain essai utile :** `ncmcfg -c -j s.txt special.dsc`. Il lit lui-même les 4 pages et les compare au plan ; le journal `s.txt` est celui qu'on attend depuis la livraison 2.

**Premier journal réel (même jour) :** `ncmcfg -l 3 -u 1 -c -j s.txt special.dsc` (fichiers dans `~/ref/ami-input/journal-2026-12-16/`, rejoué par `tools/ncmcfg/tests/test_main.sh` s'il est présent, voir `NCMCFG_JOURNAUX`). Résultat chez Duncan : « page d'ecran non reconnue ».
- **Cause :** l'en-tête de page du vrai NCM est `N C U  0   link board.` (lettres espacées, puis tag caractère ` ` et l'entier en chaîne) ; `ncmcfg` cherchait `NCU` attaché. Mes captures du matin montraient déjà « N C U » : je ne l'avais pas relevé.
- **Comportement réel des touches, lu dans le journal :** après la première page, `ncmcfg` (en sortie d'erreur) a envoyé `Q` ; chaque `Q` a fait passer à la page suivante, et le `Q` de la 4ᵉ page a terminé le flux (tag 15) sans redessiner le menu. La touche de la dernière page est donc prise comme commande du menu (déduit : `S` y relancerait les pages).
- **Les 4 pages disent « No connections. »** (liens et reset des deux NCU). Les captures du matin montraient des connexions au niveau reset : entre les deux, tout a été effacé. **Question pour Duncan :** a-t-il relancé `boot_ncm`, éteint le MC2, ou utilisé `R` (« Reset all NCUs ») entre les captures et cet essai ? `-c` ne modifie rien, et `-l 3` est sans effet sur le NCM avec une B004 (constaté le 2026-12-14). **Réponse :** le MC2 avait été redémarré entre-temps, sans renvoyer de configuration. Les pages vides sont donc normales : un redémarrage efface les connexions des NCU.

**Deuxième essai, avec la livraison 2.1 (même jour) : premier succès complet sur le vrai matériel.** Fichiers dans `~/ref/ami-input/journal-2026-12-16-essai2/`, rejoués par les tests avec `special2.dsc` (même topologie que `SPECIAL.DSC`) s'ils sont présents. Les journaux de Duncan ne sont pas dans le dépôt (fichiers partagés, non publiés, décision du 2026-12-16).
- **Envoi** (`ncmcfg -l 3 -u 1 -j e.txt special.dsc`) : ouverture, le NCM répond version 3.0 ; remise à zéro (14), connexions (11) et réservation de 0 et 1 (17) acceptées (accusés 0) ; fermeture (99). Écran : « NCM 3.0 / configuration envoyee ».
- **Vérification** (`-c`) : « configuration conforme au plan (5 paires sur 2 NCU) », code 0.
- **Pages liens et reset identiques** : NCU 0 `0 <> 64`, `16 <> 74`, `75 <> 77` ; NCU 1 `0 <> 16`, `2 <> 74`, aux deux niveaux. L'hypothèse « niveau reset = mêmes paires » de `verif.c` est confirmée.
- **Écran X de MTOOL** (« Channel usage », NCU 0) : canaux 0, 16, 64, 74, 75 et 77 « syst. », les autres libres. Cohérent.
- **Lignes de légende des pages S** (texte réel) : « 1 <> 95 : Channel 1 is connected bidirectional to channel 95 », « 1 -> 95 : Output channel 1 is connected to channel 95 », « 1 == xx : Error xx while reading channel 1. ». `vf_parse_page` saute les lignes qui contiennent « channel », donc ces exemples ne sont pas pris pour des paires (la vérification conforme le confirme).
- Reste ouvert : si les nappes de 1200 et 1300 arrivent vraiment sur les canaux 74-77 (le NCM ne voit que ses commutateurs), et la réponse du menu à 13 après une sortie par `F10`.

**Après cet essai, `ispy` 2.33 ne montre rien du MC2 (Duncan, même jour).** L'hôte est bien dans `SPECIAL.DSC` (`LINK 10000 2, 0 0`) : la paire `0 <> 64` relie l'entrée utilisateur 1 au lien 0 du nœud 0. Le numéro de lien de l'hôte dans le `.dsc` ne sert à rien : ce qui compte, c'est le lien de la B004 câblé sur la prise USER 1. Pistes, dans l'ordre :
1. **Aucun lien de la B004 sur USER 1 ?** Le lien 3 va à ConfigIn (`-l 3`) et le lien 0 au PC. Il faut qu'un des liens 1 ou 2 soit câblé sur USER 1, sinon `ispy` ne peut pas atteindre le nœud 0. **À demander.**
2. **La remise à zéro d'`ispy` prise pour une sonnerie (déduit) :** si le fil de reset de USER 1 suit un reset que pilote `ispy`, le NCM peut y voir une sonnerie, qui déconnecte le réseau de l'utilisateur (glossaire NCM, « ringing ») et attend le protocole sur le canal 64. Test : après `ispy`, relancer `ncmcfg -c` : si `0 <> 64` a disparu, c'est cela.
3. **Vitesse des liens de la B004** (cavalier 10/20 Mbit/s) : le MC2 est à 20 Mbit/s.
4. `ispy` explore aussi le lien 3, donc ConfigIn : le NCM reçoit des octets de sonde. Le `-c` d'après dira s'il les supporte.
- **Réponse de Duncan :** le lien 2 de la B004 arrive sur USER 1 ; il débranche le lien 3 (ConfigIn) pour l'essai ; le reset de USER 1 est branché sur le port de sous-système de la B004, qu'`ispy` ne touche que si on le demande (`/r`). Les pistes 1, 2 et 4 tombent.
- **Piste principale, déduite :** personne ne remet le nœud 0 à zéro après la configuration. Dans l'usage Parsytec normal, c'est la sonnerie qui le fait : « ringing the NCM resets the first processor in the network connected to the user entry » (manuel NCM p. 131 ; la sonnerie est un reset tenu sur le fil de l'entrée utilisateur, p. 38 et 134). `ncmcfg` passe par ConfigIn : aucune sonnerie, donc aucun reset. Si le nœud 0 n'attend pas un boot par lien (programme de test chargé par le NCM au démarrage, état indéfini…), il ne répond pas aux sondes d'`ispy`.
- **Essai proposé :** `ispy /r`. Le reset du port de sous-système passe par USER 1, puis, par la paire `0 <> 64` du niveau reset, jusqu'au nœud 0. Ensuite rebrancher le lien 3 et lancer `ncmcfg -l 3 -u 1 -c special.dsc`. Trois issues possibles :
  - `ispy` voit le nœud 0 et `-c` reste conforme : il manquait seulement le reset ;
  - `ispy` ne voit rien et `-c` signale `0 <> 64` absente : le NCM a pris le reset pour une sonnerie (le manuel parle d'un reset « of a fixed length », la durée compte peut-être) ;
  - `ispy` ne voit rien et `-c` reste conforme : chercher ailleurs (vitesse des liens de la B004, câble).
- Le nœud 1 ne sera pas remis à zéro par ce reset : sur une machine Parsytec, un nœud remet ses voisins à zéro par son propre registre `0xC0`, qu'`ispy` ne connaît pas. S'il n'apparaît pas derrière le nœud 0, ce n'est pas forcément un défaut.
- **Corrigé sur la branche `ncmcfg-2` :** analyse de `N C U`, `Q` sur chaque page, fin du flux après des pages lues = succès ; faux NCM aligné ; le journal rejoué sert de test (`-c` → code 3, paires absentes ; `-r` → configuration vide).

### 18.24 `.dsc` pour DOOM : 3 blocs de 8, 3 maîtres et la GDS-II (2026-12-16)

**Demande de Duncan :** il n'a pas de `.dsc` qui utilise toute la machine. Il demande sa première proposition (annexe 2 de « description portage doom v3 » : 4 blocs de 8 nœuds, chacun relié à un concentrateur T805 et à la GDS-II), ramenée à 3 blocs et 3 maîtres.

Fichier : `tools/ncmcfg/exemples/doom3x8.dsc`, produit par `gen_doom3x8.py` (copie et explications dans `~/sharing` pour Duncan). Choix :
- nœuds 0-23 en 3 blocs ; 24-31 libres. Maîtres 1100, 1200, 1300 (T32, T33, T34 : Upper 0, Lower 0, Lower 1) ; GDS-II 1400 (Upper 1). **Ces numéros sont un choix** : c'est le canal NCU où arrive chaque nappe qui décide (table p. 128, §18.5) ;
- intérieur d'un bloc = le bloc 1 de l'annexe, tel quel : chaînes L2→L0 (0-1-2-3, 4-5-6-7) et anneau L3→L1 (0-4-3-7-2-6-1-5). Ce motif est déjà pair-pair / impair-impair ;
- hôte → nœud 0 L0 (le chemin validé par l'essai du §18.23) ; anneau des blocs par 4-8, 12-16, 20-7, plus 15-23 ; bloc → maître par le nœud 3 du bloc, lien 2 des deux côtés ; maîtres en anneau (1100 L1-1200 L1, 1200 L0-1300 L0, 1300 L3-1100 L3) ; maîtres → GDS : 1100 L0-GDS L0, 1200 L3-GDS L1, 1300 L1-GDS L3 ; GDS L2 libre ;
- **toutes les liaisons respectent la parité** : `ncmcfg -n -x` ne renumérote aucun lien, donc les numéros du fichier sont les liens physiques que le code de DOOM utilisera. Comme la GDS-II n'a que 2 liens pairs et 2 impairs, les 3 maîtres ne peuvent pas utiliser tous le même lien vers elle ;
- écart avec l'annexe : un seul lien par bloc vers son maître (au lieu de deux), pour garder l'anneau des maîtres ; le lien maître → GDS reste le goulot ;
- distances : maître → son bloc ≤ 3 sauts (2,4 en moyenne), → GDS 1 saut ; hôte → 1100 4 sauts, → 1200 et 1300 5 sauts.

Vérifié en simulation (tests `t_main_doom3x8_*`) : 56 paires, « conforme au plan ». **À vérifier sur la machine :** quelle nappe de quelle carte arrive sur quel HE10 de StExE3/StExO3 (ordre des HE10 non documenté) ; si les cartes spéciales reçoivent un reset par le NCU.

### 18.25 Variante : maîtres entre USER1 et USER2, grappes de 10 ; hôtes 10001-10008 dans `ncmcfg` (2026-12-16)

**Demande de Duncan :** mélanger le `.dsc` du §18.24 avec la proposition à 3 nœuds (annexe 2 bis, §12) : une entrée utilisateur à chaque bout de la chaîne des 3 maîtres, plus sur les grappes, et des grappes de 10.

Fichier : `tools/ncmcfg/exemples/doom3x10.dsc` (script `gen_doom3x10.py`) :
- USER1 (`10000`) – 1100 L0 ; 1100 L1 – 1200 L1 ; 1200 L3 – 1300 L1 ; 1300 L0 – USER2 (`10002`). Les deux entrées sur le lien 0, la chaîne sur les liens impairs ;
- chaque maître relié à sa grappe par L2 (nœud 4 de la grappe, L2) ; GDS : 1100 L3 – GDS L1, 1200 L0 – GDS L0, 1300 L3 – GDS L3 ; GDS L2 libre ;
- grappe de 10 (0-9, 10-19, 20-29) : tore tordu 2 × 5 privé d'une liaison paire. Haut en chaîne L2→L0 (0-1-2-3-4), bas en anneau L2→L0 (5-6-7-8-9), anneau impair L3→L1 de 10 (0-5-4-9-3-8-2-7-1-6), généralisation du bloc de 8 de l'annexe 2 ;
- nœuds 30 et 31 en pont : 0 L0 – 30 L0, 10 L0 – 30 L2, 20 L0 – 31 L0, 30 L1 – 31 L1. Les 32 nœuds sont réservés ;
- 71 liaisons, toutes paires-paires ou impaires-impaires : aucun lien renuméroté. Maître → sa grappe ≤ 4 sauts (2,7 en moyenne), → GDS 1 saut ; chaque entrée utilisateur est à 1 saut d'un maître.

**Extension de `ncmcfg`** (le format Parsytec ne prévoit qu'un hôte ; `ncmcfg` refusait un 2e lien d'hôte) : `10001`-`10008` = entrées utilisateur 1-8 explicites, `10000` garde son sens (entrée de `-u`). Plan, `-c`, `-r` et `dsc2rm` suivent ; même entrée deux fois refusée. **Limite connue :** sans `-x`, la renumérotation par alternance eulérienne ne rend paire qu'une liaison d'hôte par composante ; avec deux entrées dans le même réseau elle peut échouer alors qu'une solution existe (message explicite, test `deux_hotes_renum.dsc`). D'où les fichiers écrits avec des liens déjà compatibles. **Non vérifié :** que le NCM accepte en opérateur une connexion sur le canal 65 (entrée d'un autre utilisateur pour lui ; déduit : simple connexion de commutateur). Côté PC, USER2 suppose un 2e lien de la carte hôte câblé sur le 2e HE10 de StExE1 (canal 65, ordre des HE10 à confirmer).

**Souvenirs de Duncan (essais NCM d'il y a 15 ans, de mémoire) :**
- après une configuration par le NCM, un premier `ispy` voyait le réseau, une seule fois : les transputers étaient encore dans l'état d'après reset. Ensuite, seul le premier nœud répondait. Il ne sait plus s'il forçait le reset du sous-système ;
- il a fait tourner une fractale sur les 32 nœuds en pipeline, et en a encore la vidéo.

**Lecture (déduite) :** cohérent avec le §18.23. `ispy` charge un petit programme dans chaque transputer pour explorer : après son passage, les nœuds ne sont plus en attente de boot. Un nouveau reset par USER1 (`ispy /r`) n'atteint que le premier nœud, par la paire du niveau reset ; les suivants ne sont remis à zéro que par leur voisin (registre `0xC0` des nœuds Parsytec, §18.11), ce que fait le boot Parsytec (`pa_rboot`, `pa_reset`) et pas `ispy`. Le premier `ispy` réussit parce que le NCM laisse tous les nœuds remis à zéro au démarrage (à confirmer). La fractale sur 32 nœuds montre que la chaîne de resets marchait avec un outil Parsytec : savoir lequel (MultiTool, `iserver` + `.btl`, Helios ?) dirait comment.

### 18.26 `pspy` : un ispy qui sait remettre à zéro les nœuds Parsytec (2026-12-17)

**Demande de Duncan :** un outil DOS autonome « à la sauce `ispy | mtest` », compatible INMOS et Parsytec, qui donne la quantité de RAM et sa vitesse en cycles de chaque nœud. Choix validés le 2026-12-17 : deux exécutables utilisés en tube, comme `ispy | mtest`. Conception : `docs/superpowers/specs/2026-12-17-pspy-design.md`.

**Faits (sources dans `~/ref/ispy/`, `~/ref/manuels/inmos-tn24-exploring.*`) :**
- ispy et mtest sont d'Andy Rabagliati (INMOS). Sources C et occam publiques sur wotug.org (3.23, 1995). Licence : « freely used, provided above credits remain intact » ; mtest ajoute « Any modifications must be distributed in source ». La version la plus suivie est github.com/philpem/INMOS-ispy (Linux et RISC OS, corrections C004, ftest, ltest ; commit 1775a3c du 2026-10-15).
- Duncan utilise `ispy233.exe` ou `ispy323.exe` du kit de geekdot (`TTK.zip`). 233 et 323 sont des **numéros de version** (2.33 : version INMOS, « Copyright INMOS Limited 1989,1990 » dans `ISPY2331.EXE` ; 3.23 : Andy Rabagliati, 1995), pas des adresses de port. `ispy322.exe` et `ispy323.exe` du kit sont identiques (md5) à l'`ispy.exe` 3.23 de wotug.
- Vitesse des liens : 2.33 l'écrit avec `%4.2f` (Mo/s, 2 décimales), 3.23 avec `%3.1fM` ou `%3.0fk`. C'est ce qui explique que Duncan trouve la 2.33 « plus fine ». mtest relit ce champ par `sscanf("%fM")` : plus de décimales restent lisibles.
- `ispy | mtest` donne déjà la mémoire par plages avec leurs cycles : `4K,1 28K,3 2016K,5 4K,3` (`ispytest.txt`).
- ispy est piloté par le PC (protocole dans `protocol.txt`). Le programme laissé sur chaque nœud (`check32.occ`) est un routeur. Le PC peut lui donner un chemin, passer en mode brut (démarrer un voisin, poke et peek par lien) ou l'arrêter (`OPR #1FF`, retour à l'attente de boot). Chaque routeur sonde lui-même ses 3 autres liens au démarrage.
- La séquence de reset Parsytec est la même dans `pa_reset.c`, `netagent.c` et `rboot.c` : 0, 1, 2, 3 puis `1 << lien` écrits en mots à `0x000000C0`, attente de 10 ms, puis 0.
- Le toolset occam 2 INMOS D7305 est conservé sur transputer.classiccmp.org ; philpem le fait tourner sous DOSBox (`tools/occam-build.sh`). Il n'est pas nécessaire tant que l'hypothèse H1 ci-dessous tient.

**Idée (déduite, à essayer) :** obtenir le reset Parsytec sans toucher aux programmes des nœuds. Le PC arrête le nœud N, écrit la séquence dans le registre `0xC0` de N par des poke depuis son parent, puis redémarre N et lui fait refaire ses sondes. Hypothèses à confirmer sur le MC2 :
- H1 : un nœud arrêté accepte ce poke et il atteint le registre ;
- H2 : le reset du lien `l` atteint le voisin du lien `l` ;
- H3 : la séquence ne touche pas aux autres voisins (Helios l'utilise telle quelle).

**Précision (lecture de `check32.occ`, 2026-12-17) :** chaque routeur sonde ses liens en y envoyant un mini-programme de boot de 23 octets, pas un peek/poke. Un nœud resté avec le routeur d'un appel précédent répond lui-même à cette sonde, avec son ancien numéro. ispy le prend alors pour un nœud déjà trouvé, ou s'arrête sur « Check link connections ». C'est sans doute le symptôme vu par Duncan (déduit). *(Option `/z` remplacée par `/pa` plus bas, 2026-12-18.)* `pspy /z` marque donc les numéros envoyés aux routeurs avec un octet de session, pour reconnaître ces nœuds « périmés ». L'option `/p` étant déjà prise chez philpem (modèle lu sur l'entrée standard), le mode Parsytec s'appelle `/z`. S'y ajoute `/d fichier.dsc`, qui compare le réseau trouvé au plan d'un `.dsc`.

**Changements demandés par Duncan (2026-12-18) :**
- L'option du mode Parsytec devient `/pa` au lieu de `/z`. pspy reconnaît les deux lettres ; `/p` seul garde son sens (modèle lu sur l'entrée standard). Avec l'ispy d'origine, qui ne lit que la première lettre, `/pa` est compris comme `/p` et attend un modèle au clavier.
- En mode `/pa`, chaque ligne de nœud finit par une lettre, avant le résultat de mtest : `... ] p 2044K,4`. Le `lex()` de mtest ignore ce qui suit le `]` (vérifié dans les sources 3.23 et philpem).
- *(Le témoin `check32` décrit dans ce point est remplacé plus bas par un programme de 32 octets, correction du 2026-12-18.)* La lettre est mesurée (option A choisie) : Duncan ne connaît pas de registre lisible propre aux cartes Parsytec, et le registre `0xC0` est en écriture seule (§16). `p` = le reset par le registre de ce nœud a remis un voisin témoin en attente de boot ; `i` = le témoin tournait encore après le reset ; `-` = pas de témoin (racine, nœud sans voisin libre ni périmé). Le témoin est un voisin périmé, sinon un voisin en attente sur lequel pspy démarre `check32` avec un numéro réservé. Possible parce que la sonde d'ispy remet le voisin en attente de boot (`START` à la fin du programme de sonde, `check32.occ`). Si tous les nœuds du MC2 sortent `i`, c'est qu'une des hypothèses H1 à H3 est fausse.

**Correction (2026-12-18, relecture de `check32.occ` pendant l'écriture du faux MC2) :** un routeur ne reconnaît une sonde que sur ses 3 autres liens. Sur son lien de boot (canal `COMMAND`, ligne 28), la sonde est lue comme un paquet de longueur `$B117`, transmise vers son dernier chemin, et le routeur reste bloqué (lignes 77-140).
- *(Règle « on remet à zéro les liens muets » remplacée plus bas par la règle des relais : tous les liens non-boot, 2026-12-18.)* Au deuxième appel d'ispy, les nœuds périmés sont surtout sondés par leur ancien parent, donc sur leur lien de boot : ils paraissent muets. Le faux MC2 reproduit alors le symptôme de Duncan (2 lignes et « Check link connections »). `pspy /pa` les remet quand même à zéro, puisqu'il remet à zéro les liens muets.
- Le témoin de la lettre `i`/`p` ne peut donc pas être un routeur `check32`. C'est un programme de 32 octets écrit pour pspy : il lit les 24 octets de la sonde, répond 3 octets (son numéro réservé), puis se remet en attente de boot. Son début reprend celui du programme de sonde d'ispy ; que `rev` y donne le canal du lien de boot est déduit de ce programme, à confirmer par l'essai. Code dans la conception de pspy.
- Risque connu (déduit, existe déjà avec ispy) : un périmé sondé sur son lien de boot transmet les octets de la sonde sur son ancien chemin ; s'ils atteignent un nœud en attente, l'octet qui suit la sonde peut être pris pour un petit programme.

**Question pour Duncan :** une ligne de sortie d'`ispy233` et une d'`ispy323`, sur le même réseau. Elles diront si la 2.33 mesure la vitesse des liens plus finement, ou si elle l'affiche seulement avec plus de décimales.

**Réalisé le 2026-12-18, en attente d'essai.** `tools/pspy/` contient `pspy.exe` et `mtest.exe` (OpenWatcom, DOS, dans `build/pspy/`), le faux MC2 de test (`make check-pspy`, vert) et un `README.md` pour Duncan. Rien n'a tourné sur le vrai matériel. Décisions prises pendant l'exécution, détail dans la conception :
- **Programme témoin** de 32 octets écrit pour pspy (le routeur `check32` ne convenait pas : il ne répond pas sur son lien de boot). Son début vient du programme de sonde d'ispy ; que `rev` donne le canal du lien de boot est déduit, à confirmer par l'essai.
- **Relais.** Un nœud périmé sondé sur son lien de boot transmet la sonde vers son ancien chemin (mesuré sur le faux DOOM3X10). La règle de reset est révisée : tous les liens non-boot sont remis à zéro (T32, T16 et « moi-même » compris), sauf C004, lien à moitié et un de nos nœuds qui passe le contrôle de cohérence.
- **`NONVERIF`** (`-160`, `checklib.h`) : une réponse avec la bonne marque de session qui échoue au contrôle n'est ni reliée ni remise à zéro. Les liens de ce genre restent `...`, par prudence (réseau mixte INMOS et Parsytec).
- **Au plus deux séries de resets par nœud** : la seconde, seulement si la première n'a rien prouvé, sur le seul lien du témoin, démarré après la première série.
- **Chargement raté** en mode `/pa` : message `pspy : chargement rate du noeud N, relancer pspy` et code de sortie 1.
- **Horloge DOS :** `clock()` avance par pas de 55 ms ; une attente de 10 ms pouvait durer presque rien. Corrigé dans `delai.c`. **Même faiblesse dans `link_c012.c` de ncmcfg** (les attentes de 100 ms peuvent durer environ 55 ms) : noté, **non corrigé**, à traiter à part.
- **Correction de `lex()`** (mtest) : la vitesse est lue par son suffixe `k` ou `M`, et le jeton est borné à 5 caractères (`1.80M`), sinon `char bootspeed[6]` débordait.
- La marque de session vient de l'horloge : deux appels à un multiple de 255 s d'écart ont la même marque (rare, relancer). Au plus 254 transputers en `/pa`.

*(Liste « à renvoyer » ci-dessous remplacée par celle de la relecture finale, plus bas, 2026-12-18.)* **À renvoyer par Duncan après l'essai** (voir `tools/pspy/README.md`) : `a.txt`, `b.txt`, `m.txt`, la sortie de `/d`, les photos de la trace `/i` (sous DOS, `>` ne redirige pas la sortie d'erreur). Et toujours la question : une ligne d'`ispy233` et une d'`ispy323` sur le même réseau.

**Relecture finale de la branche `pspy` (2026-12-18).** Corrections avant l'essai unique :
- **Séquence `0xC0` en un seul paquet.** Helios (`pa_reset.c`, `netagent.c`, `rboot.c`) écrit 0, 1, 2, 3, `1 << l` coup sur coup (quelques instructions, déduit : de l'ordre de 0,1 à 0,3 µs entre deux écritures). pspy envoyait chaque poke dans son propre paquet iserver depuis le PC : chaque valeur intermédiaire restait des dizaines de µs dans le registre. Désormais les cinq poke partent dans un seul paquet. Lecture de `check32.occ` (lignes 11 et 36-58) : en mode brut, le routeur parent passe un paquet par segments de 32 octets (`size.segment`) et attend la suite entre deux segments. Un paquet de 45 octets serait coupé dans le poke de la valeur 3, la valeur 2 restant dans le registre pendant l'attente. pspy ajoute donc deux poke de bourrage (valeur 0) à `0x80000070` (`MemStart`, RAM interne, écrasée par le chargement suivant) : 63 octets, coupure pendant que le registre vaut 0, puis 1, 2, 3, `1 << l` à la vitesse du lien (quelques µs entre deux valeurs). Le 0 final part à part, après au moins 10 ms, puis 10 ms d'attente. Le faux MC2 journalise chaque écriture `0xC0` (paquet, segment, dates) et un test l'exige.
- **H3 reste une hypothèse (déduit, à confirmer)** : les écarts restent plus longs qu'avec Helios. Si le registre remet à zéro dès qu'un bit est à 1, les valeurs 1, 2, 3 pourraient remettre à zéro les voisins des liens 0 et 1 du nœud, parfois son parent. Symptôme pour Duncan : `pspy : chargement rate du noeud N, relancer pspy` juste après des lignes `# reset Parsytec : noeud N ...`, le parent de N étant perdu.
- **Journal `/j fichier`** : la trace `/i` (environ 240 lignes au deuxième appel) va sur la sortie d'erreur, que `COMMAND.COM` ne redirige pas ; `/j` l'écrit dans un fichier, à la place des photos.
- **Procédure d'essai** : un fichier par appel (`a1.txt`, `a2.txt`, `b1.txt`, `b2.txt`), et une étape 0 qui configure le NCM, pour que le premier appel soit fait sur un réseau neuf.
- `link_b004.c` ne lit plus `clock()` à chaque tour de scrutation (débit PC → C012 et vitesse de la racine sous-estimés) ; numéro de routeur construit en non signé en mode `/pa` (un `int` de 16 bits débordait pour une session ≥ 128) ; `# dsc en trop` nomme `pspy N` un nœud hors du plan ; `/m` cité dans l'aide (accepté, sans effet, comme dans ispy 3.23).
- README : version amont 3.25 (pas 3.23), `/r` et `/n` précisés et sourcés (§18.23), mtest recopie les lignes `#` en `##…` (il ne les ignore pas), mtest n'accepte que `-`, durée attendue (estimation), nuance des liens « moi-même ».

**À renvoyer par Duncan après l'essai** (voir `tools/pspy/README.md`) : `a1.txt`, `a2.txt`, `b1.txt`, `b2.txt`, `m.txt`, `d.txt` et les journaux `j1.txt`, `j2.txt`, `j3.txt` ; le message exact s'il y en a un, à quelle étape, et si le programme a rendu la main.

**Questions encore ouvertes pour Duncan :**
- une ligne de sortie d'`ispy233` et une d'`ispy323` sur le même réseau (la 2.33 mesure-t-elle la vitesse des liens plus finement, ou l'affiche-t-elle seulement avec plus de décimales ?) ;
- après l'essai : H1, H2 et H3 tiennent-elles ? Un « chargement rate » est-il apparu juste après des lignes « reset Parsytec » ?

### 18.27 Carte PC Parsytec MEGAFRAME/IBM et idée « C012 en direct sur l'entrée user » (2026-12-18)

**Source :** *MEGAFRAME/IBM Adapter, Technical Documentation* v1.5, Parsytec, septembre 1988 (`~/ref/manuels/par-ibmpc.pdf`, trouvé par Duncan). Scan ; numéros de page du document.

**Ce que dit le document :**
- C'est la carte PC de Parsytec pour relier un PC à un réseau MEGAFRAME. Elle n'a **pas de transputer** : un C012 parle directement sur le lien (p. 3).
- Adresse de base par défaut `$0150` (p. 7). Les registres du C012 sont aux **mêmes décalages que sur la B004** : données en entrée `+0`, en sortie `+1`, état en entrée `+2`, état en sortie `+3` (p. 7, 9).
- « Event port » (p. 7, 10) :
  - `+$10` en écriture, bit 0 (ROB) : met un reset sur le fil de reset qui accompagne le lien, et remet aussi le C012 à zéro. « A repeated write cycle in the same manner will cancel the link reset » ;
  - `+$10` en lecture, bit 0 (RIB, actif bas) : un reset arrive du réseau sur le lien ;
  - `+$12` en écriture, bit 0 : interruption (IRQ2) sur un reset reçu.
- « Avant de démarrer un transputer relié, le réseau est remis à zéro » par ce fil (p. 3).
- §6 (p. 10) : « selon le standard MEGAFRAME, chaque lien a un fil de reset bidirectionnel commandé par logiciel ; chaque transputer peut ainsi remettre à zéro ses quatre voisins ». Les brochages (p. 11-12) mettent RESET-IN et RESET-OUT à côté de LINK-IN et LINK-OUT sur chaque prise de lien. La prise 8 broches du lien externe 0 a aussi un câblage « compatible INMOS » (cavalier J2).
- Le document ne donne pas l'adresse du registre côté transputer (`0xC0`) : il parle de la carte PC, pas des modules.

**Conséquences (déduites) :**
- Le §6 confirme le principe de H1 et H2 du §18.26 : le reset Parsytec se fait lien par lien, et c'est chaque transputer qui remet ses voisins à zéro. Un reset envoyé par le PC n'atteint donc que le premier processeur. Même avec la carte Parsytec, le reste du réseau est remis à zéro nœud par nœud par logiciel (Helios : `pa_c.d`, `netagent`, §18.22).
- **Le conseil « retirer le transputer maître de la B004 » rapporté par Duncan** revient à faire de la B004 l'équivalent de cette carte : le C012 seul sur le lien de l'entrée user, et le reset du PC sur le fil de reset de ce même lien. C'est exactement ce que demande la sonnerie : « l'adaptateur de lien doit pouvoir tirer le reset et communiquer sur le même lien en même temps » (manuel NCM p. 134, §18.4). Avec la B004 actuelle, le PC remet à zéro la racine T800 elle-même (Up → transputer, manuel B004 §2.2.4). Le transputer qui devrait répondre aux 15 octets est donc en reset pendant la sonnerie. Cela renforce l'hypothèse du §18.4.
- **Sur la B004, inutile d'enlever le T800** (manuel B004 §1.7, §2.3) :
  - le cavalier « Link » (câble à 11 voies, fils jaunes) relie PCLink à Link 0 ;
  - le cavalier « Reset » (fils noirs) relie PCSystem à Up.
  Un câble fait maison pourrait relier :
  - PCLinkOut (b3) et PCLinkIn (b4) à l'entrée Link In / Link Out du convertisseur UniLink ;
  - PCNotReset (b22) à son entrée /Reset In.
  NotLink (b6) et NotSystem (b27) doivent alors être tenus à 0 V, sinon la carte ignore le PC (§2.3 : « when these signals are at logic 0, they select the functions … to respond to signals from the PC »). Un essai sans ces deux masses ne marcherait pas, ce qui pourrait expliquer un échec. **À confirmer** avant tout câblage.
- **ConfigIn n'est pas une entrée user :** c'est l'entrée de configuration du NCM (§18.1). On y parle au NCU, pas aux processeurs. Y brancher le C012 ne peut pas démarrer les nœuds (déduit). Cela explique sans doute l'échec de l'essai ancien de Duncan.
- **Ce que le montage changerait (déduit, à confirmer par un essai) :**
  - la sonnerie aurait une vraie chance de marcher (`hconfig`, `pa_c.d`, outils DOS Parsytec écrits pour la carte MEGAFRAME/IBM à `$150`) ;
  - le premier nœud du MC2 deviendrait la racine d'`ispy`/`pspy`, remise à zéro par le PC ;
  - `pspy` pourrait alors utiliser aussi le registre de la racine. Aujourd'hui il l'interdit, car la racine est le T800 de la B004.
- **Ce qu'il ne changerait pas :** les autres nœuds du MC2 ne sont toujours remis à zéro que par leurs voisins. Les vieux routeurs d'`ispy` resteront en place sans `pspy /pa` ou sans Helios.
- **Écart à vérifier :** sur la B004, `+$10` est un niveau (1 = reset, 0 = relâché ; `b004link.dos`). Sur la carte Parsytec, un « repeated write cycle in the same manner » annule le reset. Si un logiciel Parsytec écrit deux fois 1, la B004 resterait en reset. À vérifier avant d'utiliser un outil DOS Parsytec sur une B004.

### 18.28 Carte TIP-VPU : le T400 et les 2 Mo de VRAM des maîtres (2026-12-19)

**Question de Duncan :** les 3 maîtres T805 (1100, 1200, 1300) sont des TIP-VPU : 4 Mo de RAM, 2 Mo de VRAM « triple port », et un T400 avec 1 Mo. Le T400, sa RAM et la VRAM ne servent pas. De mémoire, la VRAM est partagée entre le T400 et le T805. Elle n'est pas contiguë aux 4 Mo du T805, donc ni `ispy` ni Helios ne la voient. Y a-t-il un intérêt à s'en servir ?

**Source :** *TIP-VPU Versatile Processing Unit, Hardware Overview*, Parsytec Industrie Systeme, M. Vyskozil, 14.4.92, en allemand (`~/ref/manuels/par-vpu.pdf`, transputer.net). Scan de 7 pages ; numéros de page du PDF.

**Ce que dit le document :**
- Deux processeurs (p. 3) : un **T400 de contrôle** (« Kontrollprozessor », CP) et un **T805 à 30 MHz de calcul** (« Rechenprozessor », RP).
- Le T400 a accès à tous les registres de commande, **mais pas à la VRAM** : « keinen Zugriff auf das VRAM, wo der zweite Prozessor seine Berechnungen durchführt » (p. 3). La VRAM n'est donc **pas partagée** avec le T400, contrairement au souvenir de Duncan. Le T400 a sa propre DRAM de 1 Mo, `$80000000`-`$800FFFFF` (p. 6).
- Carte mémoire du T805 (p. 6) :
  - DRAM 4 Mo en `$80000000`-`$803FFFFF` ;
  - **VRAM 2 Mo en `$90000000`-`$901FFFFF`**, soit 256 Mo plus haut que la fin de la DRAM ;
  - registre de reset `$000000C0` (comme les nœuds Parsytec, §18.11), registre d'analyse `$00000200` ;
  - registre du mode page `$00000800` (écriture seule) : bit 0 = 1 pour activer le mode page, 0 pour le couper (p. 7).
- Temps d'accès du T805 (p. 3) :

  | Accès | Cycles | Durée |
  |---|---|---|
  | DRAM | 4 | 133 ns |
  | VRAM dans la même page de 2 Ko | 3 | 100 ns |
  | VRAM avec changement de page | 7 | 233 ns |
  | VRAM sans mode page (*) | 5 | 166 ns |

  (*) Après un rafraîchissement, après un cycle du contrôleur de bus, ou quand le mode page est coupé.
- Le T805 voit aussi une partie des registres du TIP-BUS : « Parameter RAM » `$00040000`, « VRAM Address RAM » `$00060000` (p. 6).
- Côté T400 : « Event Rechenprozessor » `$00000700` (une écriture déclenche un Event sur le T805), « Reset Bus Interface » `$00000300`. La VPU n'a **ni contrôleur vidéo ni numériseur** : « kein Applikationsteil (Video-Controller, Digitizer, o.ä.) » (p. 7).
- Liens (p. 4) :
  - 6 liens et 2 canaux de synchronisation ;
  - fond de panier à 8 positions : liens 0-3 du T805, 2 positions de synchronisation, liens 0 et 1 du T400 ;
  - câblage conseillé : les T805 des VPU en chaîne, chaque T400 accroché par un lien à son T805.

**Déductions :**
- « Triple port » : un port aléatoire pour le T805, plus les ports série de la VRAM vers le TIP-BUS. Le TIP-BUS relie les modules de traitement d'image de Parsytec (cartes d'acquisition TIP-MFG, TIP-CFG). Dans le MC2, il n'y a aucun de ces modules : ces ports ne servent pas (déduit).
- `ispy`, `mtest` et Helios mesurent la mémoire en montant depuis `$80000000` et s'arrêtent à la fin de la DRAM. Ils ne peuvent donc pas trouver la VRAM (déduit).
- **Pas besoin d'indiquer le saut à Helios.** Un transputer n'a pas de protection mémoire : un programme Helios peut écrire directement en `$90000000` avec un pointeur (déduit, à essayer). Le gestionnaire de mémoire d'Helios n'en saura rien et ne la donnera à personne d'autre.
- Pour DOOM, c'est immédiat : toute la mémoire de jeu (cache du WAD, données du niveau) passe par une seule zone, réservée par `I_ZoneBase()` (`src/z_zone.c`). Sur une VPU, `I_ZoneBase()` peut rendre `0x90000000` et 2 Mo, sans `malloc`. Helios garde ses 4 Mo de DRAM pour lui, le code et les piles.
- **Mode page :** il faut l'activer en écrivant 1 en `$800`, sinon la VRAM est plus lente que la DRAM (166 ns contre 133 ns). Avec le mode page, l'accès séquentiel (copie, lecture de lumps, bandes horizontales) est plus rapide que la DRAM. L'accès au hasard (textures, colonnes avec un pas de 320 octets) est plus lent (233 ns). Elle convient donc mieux à un cache ou à des tampons qu'au rendu.

**Intérêt :**
- **La VRAM, oui, à terme.** Dans la topologie 3×10, les nœuds de rendu sont des T800 de 2 Mo, qui ne peuvent pas garder tout le WAD. Un maître a 4 + 2 = 6 Mo : il peut garder tout le WAD shareware (4 Mo) et servir les lumps à sa grappe sans repasser par l'hôte. Coût : quelques lignes, `I_ZoneBase` et l'écriture en `$800`. Ce n'est pas urgent : la v1 tient dans les 4 Mo (§10).
- **Le T400, peu d'intérêt pour DOOM.**
  - Il est seul (sans mémoire partagée), lent (20 MHz), avec 1 Mo, 2 liens et sans flottant. Ça fait un 36e processeur très modeste, du niveau d'un nœud de grille en plus faible.
  - Pour le joindre, il faut un lien : soit un lien du T805, mais les 4 sont pris dans `DOOM3X10.DSC`, soit un lien du T400 sorti sur le fond de panier du MC2. Le §12.2 indique « T36 non câblé » : à confirmer.
  - Usage possible plus tard : un nœud de service (son, entrées), si ses liens sont accessibles.

**À vérifier (questions pour Duncan) :**
- Les liens 0 et 1 du T400 sortent-ils sur le fond de panier de la section d'extension du MC2, vers le NCM ou un connecteur ?
- Le registre de reset du T400 remet-il à zéro le T805 de la même carte ? Le document renvoie à la notice de la TIP-MFG, que nous n'avons pas.
- Premier essai sans risque : lire et écrire la VRAM depuis le T805 (`peek`/`poke` en `$90000000`), puis la tester en entier. Il faudrait ajouter à `mtest`/`pspy` une option pour une fenêtre d'adresses.

**Suite (2026-12-19) : remplacer le T400 par un T800 ?** Duncan a des T800 ; le T400 de la VPU tourne à 20 MHz.

Sources : fiches INMOS/SGS-Thomson *IMS T400* et *IMS T805* (transputer.net, `ibooks/dsheets/t400.pdf`, `t805.pdf`, copies non gardées).
- **Brochage :** le T400 est « pin compatible with IMS T805, IMS T800, IMS T425 » (fiche T400 p. 1). Ses boîtiers : PGA 84, PLCC 84, PQFP/TQFP 100. Le T805 n'existe qu'en PGA 84 et CQFP 100 (fiche T805 p. 1).
- **Liens 2 et 3 :** à leurs emplacements, le T400 a des broches « HoldToGND » (aux places des LinkIn) et « DoNotWire » (aux places des LinkOut) (fiche T400, fig. 9.3). Sur une carte faite pour un T400, les entrées des liens 2 et 3 d'un T800 seraient donc à la masse (déduit), donc pas de faux boot. Ces liens resteraient en revanche inutilisables : la carte ne sort que 2 liens du processeur de contrôle (notice VPU p. 4).
- **Vitesse :** elle ne se règle ni par logiciel ni par le quartz. ClockIn reste à 5 MHz ; trois broches ProcSpeedSelect0-2, reliées au + ou à la masse sur la carte, choisissent le multiplicateur : 000 = 20 MHz, 010 = 25 MHz, 011 = 30 MHz (fiche T400 tableau 3.2 ; fiche T805 tableau 4.2). Le T400 n'accepte que 000 (« only the 20 MHz speed select combination is available »). La VPU les a donc sans doute reliées directement à la masse (déduit). D'après la fig. 9.3 (PLCC, numéros à vérifier) : ProcSpeedSelect0 = broche 14, ProcSpeedSelect2 = 17, ProcSpeedSelect1 = 22.
- **Risques en montant la vitesse :**
  - La puce doit être prévue pour cette vitesse : chiffre après le tiret (T800-20, -25, -30).
  - La configuration mémoire (MemConfig) est comptée en cycles du processeur. Réglée pour 20 MHz, elle peut être trop rapide pour la DRAM de 1 Mo à 25 ou 30 MHz (déduit). Le rafraîchissement, lui, est compté en cycles de ClockIn et ne change pas.
- **Intérêt pour DOOM :** faible. Il reste 1 Mo, 2 liens et toujours pas d'accès à la VRAM. Le flottant du T800 ne sert presque pas, DOOM étant en virgule fixe. Seuls avantages : un seul binaire T8 pour tous les nœuds, et +25/+50 % en vitesse si la carte le permet. **Préalable :** que les liens du processeur de contrôle soient joignables (question ci-dessus).

**Réponses de Duncan (2026-12-19) :**
- Les T400 de ses VPU et ses T800 sont en **PGA** : échange direct possible.
- Les 2 liens du T400 sortent de la carte. Ils pourraient être câblés au fond de panier : il reste, lui semble-t-il, **8 liens libres** sur les répartiteurs/intégrateurs.
- Il ne modifiera pas la carte. Le processeur de contrôle reste donc à 20 MHz, et la DRAM limite de toute façon la vitesse.
- Les **2 Mo de VRAM sont des cartes d'extension** : 2 sont utilisables, la 3e a des broches cassées (à réparer).
- De mémoire, le 3e port de la VRAM sert au **TIP-Bus**, câblé en parallèle de la RAM. Il relie deux cartes TIP directement par la RAM, à environ 100 Mbit/s.

**Notice TIP-MFG** (`~/ref/manuels/par-mfg.pdf`, transputer.net, V0.9, allemand ; la notice VPU y renvoie pour les registres) :
- confirme la VRAM de 2 Mo « auf einer Aufsteckplatine », en `$90000000`-`$901FFFFF`, accessible au transputer et à l'interface TIP-Bus, cette dernière étant prioritaire (p. 4, 21) ;
- 2 connecteurs TIP-Bus (Metral) **en façade** (p. 2, vue du module) ; une « 50 MHz Bus-Clock » (p. 11) ;
- registres du TIP-Bus : Go `$1000`, Channel RAM `$20000`, Parameter RAM `$30000`, VRAM Address RAM `$40000` (p. 22 ; adresses différentes sur la VPU, notice VPU p. 6). **Leur fonctionnement n'est pas décrit** dans ces deux notices.
- La notice GDS-II ne parle pas de TIP-Bus : la GDS-II n'en a pas (déduit de `gds2.txt`).

**Conséquences (déduites) :**
- **Un maître sur trois n'aura pas de VRAM** tant que la 3e carte n'est pas réparée. Le code ne doit pas la supposer présente : `I_ZoneBase()` doit la tester au démarrage (écrire puis relire un motif) et, sinon, se contenter de la DRAM.
- **À vérifier d'abord avec `pspy`/`mtest` :** sur une VPU sans carte fille, une lecture en `$90000000` rend-elle n'importe quoi, ou bloque-t-elle le T805 ? Un transputer ne connaît pas d'erreur de bus, mais la logique de la carte pourrait retenir MemWait.
- **Processeurs de contrôle joignables :** 3 × 2 liens = 6 ≤ 8 liens libres. Une fois câblés sur des canaux libres du NCM, ils deviennent de petits nœuds configurables (20 MHz, 1 Mo, 2 liens). Il faudra savoir sur quels canaux ils arrivent, et comment `ncmcfg` et le NCM les nomment : ce ne sont ni des nœuds de grille ni des spéciaux `1100`-`1400` connus.
- **TIP-Bus :** il ne relie que des cartes TIP, par un câble en façade, et ni la GDS-II ni les nœuds de grille n'en ont. Pour DOOM, le trafic entre maîtres est minime (les tics) ; ce qui limite, ce sont les pixels vers la GDS-II. Le TIP-Bus n'est donc pas sur le chemin critique. Il faudrait en plus retrouver son protocole : une notice TIP-Bus ou les bibliothèques TIP de Parsytec.

**Suite (2026-12-19) : `pspy /t`.** Pour vérifier la VRAM des VPU (et voir ce que fait une VPU sans carte fille), `pspy` a une option `/t <n> <adresse> <taille>`. Elle teste une plage d'adresses d'un nœud depuis le PC, par les poke et peek du protocole de boot, sans charger de programme. Mode d'emploi : `tools/pspy/README.md`, « Tester une plage d'adresses ». Testée sur le faux MC2 seulement.

### 18.29 Question de Duncan : Helios sur la B008 seule, puis le MC2 en cours de route ? (2026-12-19)

**Question :** démarrer Helios sur la B008 (4 TRAM + SCSI), puis ajouter le MC2 plus tard si besoin. Duncan a vu une commande « connect » et pense qu'elle sert à cela.

**Démarrer sur la B008 seule : oui.** C'est ce que fait déjà l'`initrc` de Duncan (`startns -r /helios/etc/B008scsi.map`, §18.11).

**Les commandes d'Helios 1.31 pour relier des réseaux** (*The Helios Operating System* §2.3.12-13 p. 35-37, §2.5 p. 64, §2.7.11-12 p. 89-94 ; *Helios Application Guide* §5.5 p. 73-76 ; usages relevés dans les binaires de Duncan) :
- `elink`, `dlink`, `plink`, `clink <lien> <-e|-d|-p>` (« connect link ») :
  - elles activent, coupent ou mettent en attente un lien entre **deux réseaux Helios qui tournent déjà chacun de leur côté**, chacun avec son serveur réseau et son nom (`/jonNet`, `/maryNet`). Le lien est déclaré `ext` dans les deux cartes ;
  - on partage alors des fichiers et des serveurs, et l'on peut lancer à la main avec `remote /autreNet/02 ...` si la protection des processeurs est coupée. Mais « the user cannot run an application distributed over processors in more than one network » (p. 36), et le serveur réseau ne place jamais un programme dans l'autre réseau (p. 90).
- `joinnet <processeur> <lien>` agrandit vraiment un réseau, **mais dans l'autre sens** :
  - un petit réseau **déjà démarré par son propre processeur d'E/S**, avec son serveur réseau, rejoint un grand réseau qui tourne. Son serveur réseau cède ses processeurs au serveur du grand réseau, puis s'arrête ;
  - les processeurs ainsi ajoutés ne servent qu'aux sessions ouvertes depuis le petit réseau (p. 37, p. 94).
- `network` ne fait qu'afficher (`list`, `show`, `showall`, `owners`, `info`, `monitor`).

**Conséquences pour le PC de Duncan** (déduit) :
- **`joinnet` ne convient pas.** Le MC2 n'a pas de ROM de boot. Pour qu'il ait son propre serveur réseau, il faudrait un 2e serveur d'E/S Helios sur un autre hôte (la B004 sur un 2e PC), car sous DOS un seul serveur d'E/S tourne à la fois. Et ses nœuds ne serviraient qu'aux sessions de ce 2e PC.
- **`elink`/`clink` non plus**, pour la même raison (2 réseaux démarrés séparément), et parce qu'une application ne peut pas s'étaler sur les deux.
- **Démarrer à la main depuis la B008** (`remote 00 pa_rboot ...`, comme le §2.7.4 p. 78-79) est possible en principe. Les nœuds ne seraient alors pas dans la carte du serveur réseau : le gestionnaire de task forces ne les utiliserait pas, seul `remote` le pourrait (non essayé).

**Ce qui marche sûrement :** deux cartes, et un redémarrage d'Helios pour changer :
- `B008scsi.map` au quotidien ;
- une carte B008 + MC2 (produite par `dsc2rm`, comme `b008mc2.rm`) quand on veut le MC2.

Le redémarrage ne coûte qu'environ une minute ; le disque SCSI n'est pas touché. Relancer `startns` sans redémarrer la racine reste **à essayer** (§18.21).

**À essayer, pour un vrai « en cours de route »** (déduit, rien de documenté) :
- une seule carte B008 + MC2, lancée MC2 éteint, puis allumage du MC2 et configuration du NCM par la version Helios de `ncmcfg` ;
- reste à voir si le serveur réseau redémarre de lui-même les nœuds qu'il a trouvés morts (il sait relancer un processeur planté, p. 22 et 40).

Deux risques :
- le `Configure { ...; pa_c.d }` de la carte échouera, NCM éteint, et peut faire échouer `startns`. Il faudrait l'enlever et configurer le NCM par `ncmcfg` ;
- tant que le MC2 est éteint, ses nœuds sont « crashed ».

**Avantage du démarrage en deux temps** (B008 d'abord, NCM configuré ensuite) : il évite le piège du §18.11.3. Le reset du slot 0 au démarrage d'Helios sort sur la broche 33 du D37, et s'il atteint le NCM, il déconnecte le réseau de l'utilisateur. Configurer le NCM après le démarrage d'Helios contourne cela.

**Pour DOOM :** la variante « hors Helios » du §18.21 va dans le même sens. Helios reste sur la B008, et le maître démarre lui-même les nœuds du MC2 par ses liens en mode dumb.

### 18.30 Question de Duncan : grappes en tore 3 × 3 plutôt que 2 × 5 ? (2026-12-20)

**Proposition :**
- 3 grappes en tore 3 × 3 (27 nœuds), dont 5 transputers restent libres ;
- l'un d'eux relie les 3 grappes, et son dernier lien sert d'entrée utilisateur 3 ou va au bloc des 4 restants ;
- ce bloc irait au lien libre de la GDS-II (L2).

**Sauts depuis le maître** (calcul par plus courts chemins, maître relié à un nœud de la grappe) :

| Grappe | Nœuds | Sauts max | Moyenne | Répartition (sauts : nœuds) | Lien interne le plus chargé |
|---|---|---|---|---|---|
| 2 × 5 actuelle (§18.25) | 10 | 4 | 2,70 | 1:1, 2:3, 3:4, 4:2 | 3,9 bandes |
| tore 3 × 3 moins une liaison | 9 | 3 | 2,44 | 1:1, 2:3, 3:5 | 3,0 bandes |

Le tore 3 × 3 utilise les 4 liens de chaque nœud. Pour y brancher le maître, il faut donc couper une liaison, comme pour le 2 × 5.

**Lecture (déduit) :**
- **Moins de sauts, mais pas plus de débit.** Toutes les bandes d'une grappe passent par l'unique lien grappe → maître, puis par le lien maître → GDS. C'est environ 43 Ko par image et par grappe, soit à 35 images/s environ 1,5 Mo/s, 83 % d'un lien à 1,8 Mo/s. Ce goulot est le même avec 9 ou 10 nœuds. Les sauts en plus n'ajoutent que de la latence. Les liens internes portent au plus 4 bandes, loin du lien vers le maître.
- **27 nœuds au lieu de 30 :** 10 % de calcul de rendu en moins. Ce n'est pas le facteur limitant : au-delà de 8 à 12 nœuds, c'est la partie répliquée (parcours du BSP, logique de jeu) qui domine (§4.1, et les mesures sur PC du 2026-12-10).
- **Le gain réel de la proposition : une 4e entrée dans la GDS-II.** Un bloc qui rend directement vers GDS L2 fait passer l'image par 4 liens au lieu de 3. On passerait d'environ 83 % à environ 62 % de charge par lien à 35 images/s. C'est indépendant de la forme des grappes. En contrepartie :
  - le programme de la GDS-II doit lire 4 entrées ;
  - le bloc reçoit les tics par le pont ;
  - un bloc de 4 nœuds T800-25 calcule moins vite qu'une grappe : il faut lui donner une part d'image plus petite.

**Contraintes de parité (NCM, §18.5) :**
- un pont n'a que 2 liens pairs. Relié aux 3 grappes, il y en a une qui doit lui offrir un lien impair, donc perdre aussi une liaison de colonne ;
- son dernier lien est alors impair, et ne peut **pas** servir d'entrée utilisateur, puisque les entrées arrivent sur L0 ou L2. L'entrée 3 doit aller sur le bloc de 4, qui garde des liens pairs libres ;
- GDS L2 est pair : il se relie au L0 ou L2 d'un nœud du bloc.

**Non fait :** le `.dsc` de cette variante. Il est faisable avec un générateur comme `gen_doom3x10.py`, et ses vérifications de parité.

### 18.31 Questions de Duncan : câblage d'une grappe de DOOM3X10, et un T805-30 sur une MTM-2 (2026-12-20)

**1. Dans une grappe, T9 L2 → T0 L0 au lieu de T5 L0, et le pont (T30) sur T5 L0.**

Les liaisons paires deviennent une seule chaîne 5-6-7-8-9-0-1-2-3-4 au lieu de « chaîne 0-4 + anneau 5-9 ». Parité respectée (pair-pair).

Calcul, maître sur T4 L2 comme aujourd'hui :

| Câblage | Sauts max | Moyenne | Lien interne le plus chargé | Pont → maître |
|---|---|---|---|---|
| actuel (9-5, pont sur 0) | 4 | 2,70 | 3,9 bandes | 4 sauts |
| Duncan (9-0, pont sur 5) | 4 | 2,70 | 3,25 bandes | 3 sauts |

Lecture :
- les distances au maître ne changent pas ;
- la charge se répartit un peu mieux (−17 % sur le lien interne le plus chargé) ;
- le pont est un saut plus près du maître.

C'est un petit mieux, sans inconvénient trouvé. Le débit reste limité par le lien grappe → maître (§18.30).

**2. Échanger le T805-30 de la carte de configuration avec le T800-25 d'un nœud de la grille.**
- **Faisable sans modifier la carte** [vérifié, notice MTM-2 v1.4 §2.2.3, PDF p. 15-16]. Chaque section de la MTM-2 a un bloc de cavaliers (J11, J21) :
  - colonnes 4-6 = horloge : 25 MHz = 4B 5A 6B, **30 MHz = 4A 5A 6B** ;
  - colonnes 7-8 = temps d'accès de la DRAM. À 30 MHz : 70 ns = 7B, 80 ns = 8A, 100 ns = 8B. Le réglage dépend des boîtiers de DRAM de la section (marquage -7, -8 ou -10) ;
  - le scan porte des annotations à la main : coche sur « 30 MHz / 70 ns = 7B », et « kompatibel mit älteren Boards? » à côté du 30 MHz.
- **Gain pour DOOM (déduit) : quasi nul.** Les bandes sont réparties à parts égales, et l'image attend le nœud le plus lent. Un nœud 20 % plus rapide parmi 30 ne change rien, sauf à lui donner une bande plus large. La RAM reste de 2 Mo.
- **Risques côté carte de configuration** (pas de notice de cette carte ici, à confirmer) :
  - le T800-25 qui la rejoint doit y être réglé à 25 MHz au plus, si elle a un réglage d'horloge ;
  - le programme du NCM doit tourner sur un T800 et pas seulement sur un T805 (déduit : probable, les T805 n'ajoutent que des instructions de mise au point). À vérifier tout de suite après l'échange, avec `ncmcfg -c` ou MTOOL.

**Suite (2026-12-20) : le câblage de Duncan est adopté.**
- `doom3x10.dsc` et `gen_doom3x10.py` sont refaits :
  - dans chaque grappe, `9 L2 – 0 L0` remplace `9 L2 – 5 L0` ;
  - les ponts passent par les nœuds 5, 15 et 25 (`5 L0 – 30 L0`, `15 L0 – 30 L2`, `25 L0 – 31 L0`) ;
  - toujours 71 liaisons, parité respectée ; `ncmcfg -x -c` en simulation : conforme.
- Le schéma `tools/topologie/doom3x10_topo.py` suit.
- Les tests `/pa` de `pspy` gardent l'ancien fichier, figé dans `tools/pspy/tests/data/doom3x10-20261216.dsc`, car leurs scénarios dépendent de la numérotation qu'il donne. Un test `/pa /d` vérifie aussi le nouveau.

**Information de Duncan (2026-12-20) : les cartes spéciales peuvent se passer des NCU.** Les liens des maîtres (1100-1300) et de la GDS-II arrivent sur des HE10, par câble plat. On peut donc les câbler en direct entre ces cartes, sans passer par les C004 des NCU, et la parité ne compte plus pour ces liaisons.

Conséquences (déduit) :
- **`doom3x10.dsc` reste valable tel quel.** Ses 5 liaisons entre maîtres et vers la GDS-II respectent déjà la parité.
  - Câblées en direct, elles sont simplement en dehors du NCM : il commute leurs canaux vers des HE10 débranchés, sans effet.
  - `pspy /d` et `dsc2rm` voient le même réseau.
  - Il ne faut alors rien d'autre de branché sur ces canaux.
- **À vérifier avant un câble direct :** un UniLink porte pour chaque lien LinkIn/LinkOut **et** ResetIn/ResetOut (§18.11.3, `docs/convertisseur-unilink.md`).
  - Entre deux cartes, il faut croiser chaque sortie vers l'entrée d'en face, comme un câble null-modem. Une nappe droite relierait sortie à sortie.
  - Le reset doit suivre : 1200 est remis à zéro par 1100 sur son lien 1 (registre `0xC0`), et 1300 par 1200.
- La liberté de parité ne sert à rien dans DOOM3X10 aujourd'hui. Elle servirait à relier deux cartes spéciales par des liens de parités différentes (par exemple un maître L1 vers GDS L2).

### 18.32 Remarque de Duncan : un pont entre le NCU pair et le NCU impair (2026-12-20)

**Remarque :** des prises StEx paires et impaires sont libres. On pourrait donc relier le NCU pair au NCU impair, comme Parsytec le fait entre deux MC2/32 pour faire un MC2/64.

**Ce que dit le manuel NCM** [vérifié] :
- §1.3.2, p. 20 : sur un /32-2, chaque transputer a ses liens 0/2 sur le NCU pair et 1/3 sur l'impair. Le manuel note que seule une **interconnexion des NCU** lèverait les limites du découpage, au prix de canaux libres.
- Fig. 1.5, p. 21 : les canaux restants servent aux processeurs spéciaux, aux entrées utilisateur **et aux connexions entre NCU**.
- Fig. 1.7, p. 24 (MC2/64-4 NCU, deux /32-2 reliés, 80 canaux) :
  - 12 UniLinks entre les deux NCU pairs, 12 entre les deux impairs ;
  - **8 UniLinks pair (A) ↔ impair (B) et 8 impair (A) ↔ pair (B).**
  - Le croisement des niveaux existe donc bien dans la gamme Parsytec. Dans un /32-2 seul, il n'y en a pas.

**Pour le MC2/32 de Duncan (déduit, à confirmer)** :
- **Canaux libres (§18.5) :** NCU pair 88-95 (StExE4) ; NCU impair 64-71 (StExO1, qui a un répartiteur) et 88-95 (StExO4).
- **Un pont = un canal pair relié par câble à un canal impair.** Une liaison L0/L2 ↔ L1/L3 passe alors :
  - par le NCU pair (canal du nœud → canal du pont) ;
  - par le câble ;
  - puis par le NCU impair (canal du pont → canal du nœud).
  - Chaque liaison de parités croisées prend un pont. Elle traverse 2 commutateurs au lieu d'un, ce que le MC2/64 fait déjà.
- **Deux façons :**
  1. StExE4 ↔ StExO4 : 8 ponts. Il faut un câble StEx 64 broches (ceux du MC2/64, ou fait maison), qui croise chaque sortie vers l'entrée d'en face (liens et resets).
  2. Sans nouveau répartiteur : nappes HE10 croisées entre des entrées utilisateur libres de StExE1 (canaux 66-71 du NCU pair, 6 au plus) et StExO1 (canaux 64-71 du NCU impair).
     - **Risque :** le NCM surveille le reset des entrées utilisateur du NCU pair (sonnerie, §18.11.3). Un reset qui arriverait par le pont serait pris pour une demande d'utilisateur, ce qui déconnecte le réseau.
     - Il faudrait couper les fils de reset dans ces nappes. Le nœud au bout d'un pont devrait alors être remis à zéro par un autre voisin.
- **Le NCM ne connaît pas ces ponts.** Ce qui le décrit est dans sa propre configuration, celle d'un /32-2 : il ne s'en servirait pas pour ses propres demandes (`hconfig`, MultiTool).
  - `ncmcfg` envoie lui-même les paires de canaux, NCU par NCU (commande 11, §18.1), donc il pourrait les utiliser.
  - À vérifier : que le NCM accepte des paires sur les canaux 88-95 (et 64-71 du NCU impair) en mode non interactif.
- **Il faudrait étendre `ncmcfg`** :
  - une option pour décrire les ponts (canal pair ↔ canal impair) ;
  - le plan qui y fait passer les liaisons de parités croisées ;
  - `-c` qui les vérifie ;
  - et la renumérotation qui les utilise au lieu d'échouer (limite du §18.25).
- **Pour DOOM3X10 : pas nécessaire.** Toutes les liaisons respectent déjà la parité, et les cartes spéciales peuvent être câblées en direct (§18.31). Un pont servirait à :
  - une variante qui en a besoin (tore 3 × 3 du §18.30 avec une entrée utilisateur sur le pont) ;
  - ou à envoyer tel quel un `.dsc` écrit sans souci de parité.

### 18.33 Option des ponts dans `ncmcfg` (`-p`) et essai prévu StExE4 ↔ StExO4 (2026-12-20)

**Information de Duncan :** il a des connecteurs et de la nappe 64 conducteurs torsadée. Il essaiera plus tard un câble **croisé** entre StExE4 et StExO4.

**Ce qui est fait** (`tools/ncmcfg`, README « Ponts entre les NCU ») :
- `-p` décrit les ponts : `-p 88-95` pour un câble où le canal 88 du NCU pair arrive sur le canal 88 de l'impair ; `-p 88-95:95-88` si l'ordre est retourné ; ou une liste `e:o`. 16 ponts au plus.
- Avec `-x`, chaque liaison pair - impair et chaque lien d'hôte impair prend le pont suivant. Il en sort deux paires : NCU pair `canal pair <> e`, NCU impair `o <> canal impair`.
- Sans `-x`, les ponts ne servent qu'à une liaison d'hôte restée impaire. Cela lève la limite de renumérotation du §18.25.
- `-c` compare aussi les paires des ponts. `-r -p` recolle les deux moitiés en une ligne `LINK`.
- Refus : canaux des processeurs 0-31, canal d'une entrée utilisateur ou d'un spécial du fichier. Avertissement pour les canaux 64-71 du NCU pair (sonnerie, §18.4, §18.11.3).
- `dsc2rm` avertit qu'une liaison pair - impair ne peut pas être commutée par `pa_c.d` : le NCM ne connaît pas les ponts (déduit).
- `pspy /d` accepte les liaisons pair - impair (il ne voit que les liens physiques).
- `exemples/pont8.dsc` : une chaîne hôte – 0 – … – 8 dont les 8 liaisons L2 → L1 prennent les 8 ponts, dans l'ordre 88 à 95.
- Vérifié en simulation seulement : `make check-ncmcfg`, `make check-pspy` (`t_d_pont8` : 9/9 liaisons conformes).

**Essai proposé à Duncan** (README de `ncmcfg`) :
1. `ncmcfg -n -x -p 88-95 PONT8.DSC`, puis l'envoi, puis `-c` : 17 paires, conforme. Un refus de la commande 11 (code 2) voudrait dire que le NCM n'accepte pas les canaux 88-95.
2. `pspy /r /pa /d PONT8.DSC /e` : si le câble est droit, 9/9 liaisons conformes. Si le nœud 0 trouve le nœud 8 sur son lien 2, l'ordre est retourné : renvoyer avec `-p 88-95:95-88` et refaire `/d`. Si rien ne répond au-delà du nœud 0, le câble ne croise pas, ou les resets ne passent pas.

**À confirmer :**
- le brochage des prises StEx (64 broches, 8 UniLinks), qui n'est pas dans nos documents. Le relever au testeur sur un répartiteur existant (StEx → 8 HE10) ;
- que le câble croise bien chaque sortie (lien et reset) vers l'entrée d'en face. Deux sorties face à face ne passent rien et risquent d'en souffrir (déduit) : vérifier le câble à l'ohmmètre avant de le brancher ;
- que le NCM accepte les paires sur les canaux 88-95 en mode non interactif ;
- qu'un reset passe le pont : le nœud au bout d'une liaison pontée est remis à zéro par son voisin, à travers deux commutateurs C004 et le câble.

### 18.34 Premier essai parallèle sur les 3 VPU seules, depuis la B004 : `doom3vpu1.dsc` et `doom3vpu2.dsc` (2026-12-22)

**Question de Duncan :** faire les premiers essais parallèles de DOOM sur les 3 T805-30 des VPU (1100, 1200, 1300), sans aucun nœud de la B008, en organisant le découpage autrement. But : essayer d'abord depuis la B004, plus simple à brancher au MC2.

**Réponse : oui, et le découpage ne change presque pas** (déduit du code et de la simulation) :
- Chaque nœud de rendu fait déjà tourner tout le jeu, en même temps que les autres, et ne dessine que sa bande (§11). Le rendu à 3 bandes (106/108/106) est vérifié identique au bit près à la référence : 0 image différente sur 11 119 ; `gds_sim` part de ces 3 bandes.
- Le maître du schéma complet (§5) ne rend rien : il donne les tics (indispensables pour les fondus, §11), les commandes du joueur, le WAD et le son. Pour l'essai, ce rôle se réduit à un relais tenu par **1100** : il reçoit les tics et les touches de l'hôte, rend sa bande, et relaie à 1200, qui relaie à 1300. Avec une démo, il n'y a que les tics.
- 1100 peut recevoir une bande un peu plus étroite pour compenser le relais ; l'équilibrage dynamique (§5) le fera de toute façon.
- Mémoire : 4 Mo de DRAM par VPU, plus 2 Mo de VRAM sur 2 des 3 cartes (§18.28). C'est plus que les nœuds de grille (2 Mo).
- **La B004** (T800-20, 2 Mo, §1) ne calcule rien : racine Helios et accès aux fichiers du PC. Son lien 3 reste sur ConfigIn, comme pour `ncmcfg -l 3` (§18.16). Un de ses liens 1 ou 2 va à USER1, par le convertisseur UniLink, avec le reset.
- Estimation (non mesurée) : de l'ordre de 10 à 20 images/s avec 3 VPU (§4.1 : 15-30 avec 4 nœuds). À 15 images/s, chaque VPU envoie environ 43 Ko × 15 ≈ 0,65 Mo/s sur son lien vers la GDS-II, soit 36 % d'un lien à 1,8 Mo/s : le lien ne limite pas.

**Deux essais, deux fichiers.** Ils sont dans le dépôt des outils Parsytec : `tools/ncmcfg/exemples/doom3vpu1.dsc` et `doom3vpu2.dsc`, produits par `gen_doom3vpu.py 1|2`. Les liaisons sont celles des cartes spéciales de `doom3x10.dsc` (§18.25), sans les grappes ni USER2 : pour passer ensuite aux 30 nœuds, rien n'est à recâbler.

| Essai | Liaisons | Ce qu'il prouve |
|---|---|---|
| 1, sans GDS-II | USER1 (`10000`) – 1100 L0 ; 1100 L1 – 1200 L1 ; 1200 L3 – 1300 L1 | Chaque VPU renvoie à l'hôte, par la chaîne, l'empreinte (CRC) de sa bande à chaque image. Le PC les compare à `-framelog` du rendu de référence : rendu réparti exact sur le vrai matériel, sans rien afficher. |
| 2, avec GDS-II | les mêmes, plus 1100 L3 – 1400 L1, 1200 L0 – 1400 L0, 1300 L3 – 1400 L3 | Chaque VPU envoie sa bande à la GDS-II par son propre lien ; la GDS-II assemble les 3 bandes et affiche. GDS L2 reste libre. |

- Toutes les liaisons sont paire-paire ou impaire-impaire : avec `-x`, aucun lien n'est renuméroté.
- Vérifié en simulation : `ncmcfg -n -x` donne `NCU 0 : 64 <> 72`, `NCU 1 : 72 <> 74  75 <> 76` (essai 1) ; `ncmcfg -x -c` sur le faux NCM : « conforme au plan », 3 paires (essai 1) et 6 paires (essai 2), sur 2 NCU.
- `dsc2rm` produit la carte Helios. Comme le lien 3 de la B004 est pris par ConfigIn, il faut lui donner le lien vers USER1, par exemple `dsc2rm -h 00:2 doom3vpu1.dsc doom3vpu1.rm`.
- Les liaisons entre VPU et vers la GDS-II peuvent aussi être câblées en direct, HE10 à HE10, liens et resets croisés (§18.31).

**Schémas** : `doom3vpu1.png` et `doom3vpu2.png`, à côté des `.dsc` dans le dépôt des outils Parsytec, dessinés par `tools/topologie/doom3vpu.py` de ce dépôt. Le script vérifie que les fils dessinés sont exactement les `LINK` du `.dsc`. Le PC, la B004 et ConfigIn sont dessinés en plus.

**Suite (2026-12-22) : un schéma pour chaque exemple.** Le dépôt des outils a maintenant `tools/topologie` : un schéma PNG à côté de chaque exemple `.dsc` de `ncmcfg` (`doom3x8`, `doom3x10`, `doom3vpu1`, `doom3vpu2`, `pont8`), chacun vérifié contre son fichier par `make check-topo`. Les scripts de schéma ne sont plus dans ce dépôt.

**Démarrage proposé** (déduit, à essayer dans cet ordre) :
1. `ncmcfg -l 3 doom3vpu1.dsc`, puis `-c` pour vérifier.
2. `pspy /r /pa /d doom3vpu1.dsc` : les 3 VPU doivent répondre, liaisons conformes au plan. `pspy` remet 1200 et 1300 à zéro par leur voisin (registre `0xC0`, §18.26), et 1100 par le reset de l'entrée utilisateur.
3. Helios sur la B004 avec la carte de `dsc2rm`, **sans** la ligne `Configure { ...; pa_c.d }` : `pa_c.d` ne sonne que par le registre `0xC0`, que la B004 n'a pas (§18.11.1, §18.12). Le NCM est déjà configuré par l'étape 1. Garder `startns -r` (§18.11.3).

**À confirmer :**
- que le reset de la B004 (prise Subsystem) atteint bien 1100 par USER1, et qu'il ne déconnecte pas le réseau, comme le craint le §18.11.3 ;
- que le serveur réseau d'Helios démarre 1100, puis 1200 et 1300, depuis une racine B004 avec `startns -r` ;
- le lien de la B004 choisi pour USER1 (1 ou 2), et la place du convertisseur.

**Ce qui reste à écrire, pour cet essai comme pour la machine complète :** la couche plateforme Helios de DOOM (liens, envoi des bandes ou des empreintes, tics venus du relais au lieu de l'horloge) et, pour l'essai 2, le programme de la GDS-II qui lit 3 entrées. Rien de cela n'est propre aux VPU : DOOM3X10 ajoutera seulement les grappes derrière chaque maître.

### 18.35 Notes INMOS TN46 et TN37, et un 2e lien de 1300 vers la GDS-II : `doom3vpu3.dsc` et `doom3x10b.dsc` (2026-12-22)

**Lectures de Duncan :**
- **TN46**, « A transputer based distributed graphics display » (INMOS, 72-TCH-046) : <https://www.transputer.net/tn/46/tn46.pdf>
- **TN37**, « High performance graphics with the IMS T800 », P. Atkin et J. Packer, mars 1988 (72-TCH-037-00) : <https://www.transputer.net/tn/37/tn37.pdf>

Les deux PDF ne vont pas dans git : leur licence interdit de les modifier et de les utiliser commercialement.

**TN46 : le découpage R/G/B.**
- La mémoire d'image y est répartie sur plusieurs « serial port TRAM » : chacune a un T800 et 1,25 Mo de VRAM (§4). Une carte d'affichage mélange leurs sorties en vidéo, par 3 canaux de pixels de 8 bits (§5.2.1).
- Le découpage R/G/B est le mode « High resolution 24 bit » (§6.2, fig. 31) : 3 systèmes 8 bits, un par couleur primaire, chacun avec son processeur, sa VRAM et ses 4 liens. Le gain vient de ce que chaque couleur a ses propres entrées de liens (§7 : « distributing the frame store »).
- **Pour DOOM, ça n'apporte rien** (avis de Duncan, confirmé) :
  - DOOM est en 8 bits palettisé, et c'est la table de couleurs du G300 qui produit le R/G/B. 3 plans de couleur feraient 3 octets par pixel au lieu d'un ;
  - la GDS-II n'a qu'un T800, une VRAM et un G300 : on ne peut pas la couper en 3 mémoires d'image.
- **Ce que la TN46 confirme :** un T800 peut recevoir les pixels par ses liens « directly into the frame store » (§3.2.2). C'est notre réception en VRAM par le DMA des liens, le mode « Data sink » de la §6.1.

**Débit d'un lien : correction.**
- TN46 §3.2.2 et TN37 §3.1 donnent, pour le T800 : **1,7 Mo/s** dans un sens, 2,35 Mo/s en bidirectionnel, et 6,8 Mo/s au plus pour 4 liens entrant dans un T800.
- Le §10.6 et le §12.6 comptaient 1,8 Mo/s. Avec 1,7 Mo/s, le 320×200 doublé en largeur (128 000 octets par image) sur 3 liens donne **75 %** de chaque lien à 30 images/s (et non 71 %), et **88 %** à 35 images/s (et non 83 %). Le 36 % du §18.34 devient 38 %.

**TN37 : ce qui sert.**
- §5.3 : les liens de commandes et les liens de pixels sont séparés. Une image finie part vers la carte graphique pendant que la suivante se calcule. C'est notre conception : la chaîne porte les tics, chaque VPU a son lien vers la GDS-II.
- §6.4 : leur simulateur de vol plafonne à **17 images/s au lieu de 27** possibles, parce que la carte n'a que 2 tampons et doit attendre le retour de trame pour les échanger. Ils concluent qu'il faut plus de tampons. Ça confirme notre triple tampon (3 images de 640×480 en VRAM, §10.6).
- §6.3 : le processeur de la carte graphique resterait inoccupé, ils lui font dessiner le tableau de bord. Chez nous, il fait l'agrandissement vertical.
- §6.1 : ils visent un retard de 2 à 3 images au plus entre la commande et l'écran.

**Question de Duncan : relier le lien 2 de la GDS-II, libre dans `doom3vpu2.dsc` et `doom3x10.dsc`, à une VPU à la place d'USER2.**
- La seule VPU possible est **1300**, par son L0 : 1100 L0 reste sur USER1, et 1200 a ses 4 liens pris. 1300 a alors 2 liens vers la GDS-II (L0 et L3), et la GDS-II ses 4 entrées prises.
- 1300 L0 et GDS L2 sont pairs, donc sur le NCU 0 (§18.3). Vérifié en simulation : `NCU 0 : 64 <> 72  74 <> 78  76 <> 79` pour l'essai 3 ; 71 paires conformes pour DOOM3X10B.
- Ce qu'on perd : le maître de la B008 n'entre plus que par USER1. Les tics vers 1300 font 2 sauts au lieu de 1 (environ 8 octets par tic, négligeable) ; le WAD descend par un seul bout de la chaîne.

**Qui limite, le calcul ou les liens ?** (estimations, à remplacer par les mesures `-timedemo` de la phase 1)
- À 15 images/s avec 3 VPU (§18.34), une VPU rend environ 21 300 pixels en 67 ms : de l'ordre de **3 µs par pixel**, logique de jeu comprise. Un lien transporte 2 octets par pixel rendu (doublement en largeur) en **1,2 µs**. Une VPU produit donc ses pixels **2 à 3 fois plus lentement** qu'un lien ne les transporte.
- **3 VPU seules, ou 2 VPU avec 2 liens chacune :** le calcul limite. Les liens sont à 20-40 %. Le 2e lien de 1300 ne fait rien gagner dans l'essai 3.
- **4 VPU avec 1 lien chacune** (hypothèse : il n'y a que 3 VPU, T35 est réservé à la TIP-CFG) : encore le calcul, avec des liens vers 40-50 %. Les liens ne limitent que si on envoie plus d'octets par pixel calculé, par exemple une image déjà agrandie en 640×480 (307 Ko) : 3 liens plafonnent alors vers 16 images/s.
- **DOOM3X10, environ 11 processeurs par lien vers la GDS-II :**
  - en 320×200 doublé, 3 liens plafonnent vers **40 images/s**, juste au-dessus du plafond du moteur (35 tics/s, §4.1) : à 35 images/s, chaque lien est à 88 %. Les liens ne limitent pas encore, mais sans marge. Avec 4 entrées, on descend à 66 % (le §18.30 donnait 83 % → 62 % avec 1,8 Mo/s) ;
  - en rendu natif 640×400 (256 000 octets par image), 3 liens plafonnent vers **20 images/s**, et 4 liens vers **26 images/s**. C'est là que le calcul de 33 nœuds peut dépasser les liens, et que le 2e lien de 1300 sert (+33 %).
- **Par rapport au §18.30**, qui proposait la 4e entrée par un bloc de 4 nœuds T800-25 relié à GDS L2 : ici la 4e entrée vient d'une VPU déjà en place, sans toucher aux grappes ni à la parité des ponts. Le bloc de 4 n'est pas nécessaire.
- Pour équilibrer les 4 entrées, 1200 peut confier une partie de ses pixels à 1300 par le lien de chaîne 1200 L3 → 1300 L1, qui ne porte presque que les tics ; 1300 les renvoie sur son 2e lien. Le coût est un relais sur 1300 (DMA de lien et bande passante mémoire), à mesurer.

**Fichiers** (dépôt des outils Parsytec, `tools/ncmcfg/exemples/`, avec leur schéma PNG) :

| Fichier | Script | Liaisons |
|---|---|---|
| `doom3vpu3.dsc` | `gen_doom3vpu.py 3` | celles de l'essai 2, plus 1300 L0 – 1400 L2 |
| `doom3x10b.dsc` | `gen_doom3x10.py b` | celles de `doom3x10.dsc`, sans USER2, plus 1300 L0 – 1400 L2 |

- `ncmcfg -x -c` sur le faux NCM : conforme au plan, 7 paires (essai 3) et 71 paires (DOOM3X10B) ; `dsc2rm` les accepte. Tests ajoutés à `make check`.
- L'essai 3 se démarre comme les essais 1 et 2 (§18.34). Le programme de la GDS-II doit alors lire 4 entrées, dont 2 venant de 1300.
- **Choix à faire après les mesures de la phase 1 :** garder USER2 (`doom3x10.dsc`) ou donner le lien à 1300 (`doom3x10b.dsc`). Les deux se changent par le NCM, sans recâbler.

### 18.36 Débit d'un lien à travers un C004 : remarque de Duncan, et câblage direct VPU ↔ GDS-II par les HE10 (2026-12-22)

**Remarque de Duncan :** le C004 réduit le débit d'un lien. Le sujet revient souvent sur les forums. Duncan a en mémoire environ **1,3 Mo/s** à travers un C004, contre environ 1,7 Mo/s en direct. Il va le mesurer sous ISPY sur sa B008. Il propose donc de câbler les VPU et la GDS-II **en direct**, par les HE10 à l'arrière des cartes, sans passer par les NCU.

**Ce que disent les sources :**
- **INMOS TN19**, « Designs and applications for the IMS C004 », G. Hill, septembre 1988 (72-TCH-019) : <https://www.transputer.net/tn/19/tn19.pdf>.
  - §1 et §2 : le C004 resynchronise chaque signal sur son horloge interne, ce qui introduit **1,6 à 2 bits de retard**, 1,75 en moyenne.
  - §3 : chaque octet demande un paquet de données et un paquet d'acquittement, donc **« the communication bandwidth is reduced by each IMS C004 »**. La note ne chiffre pas la perte.
- **Simulateur de vol reconstruit** (<https://www.transputer.net/fs/fs.asp>) : avec un C004 entre les processeurs de remplissage et la carte graphique, l'auteur compte 1380 Ko/s par lien. Son relevé `rspy -L` donne 1381 à 1436 Ko/s pour la plupart des liens de T800. La page ne dit pas, lien par lien, lesquels passent par le C004.
- **Pourquoi la perte est réelle** (déduit) : l'émetteur n'envoie l'octet suivant qu'après avoir reçu l'acquittement. Le C004 retarde à la fois l'octet (aller) et l'acquittement (retour), soit environ 3,5 bits par octet. Un octet sur le lien occupe environ 11,5 bits à 20 Mbit/s, d'où les 1,7 Mo/s. Il passe à environ 14 à 15 bits, soit **1,35 à 1,4 Mo/s**. C'est cohérent avec les 1,38 Mo/s de fs.asp et les 1,3 Mo/s dont Duncan se souvient.
- **Dans le MC2**, une connexion de NCU traverse **un seul** C004 (§18.3, p. 13). Les liaisons de `doom3x10.dsc` passent toutes par les NCU, donc chacune est limitée de cette façon.

**Mesure proposée sur la B008** (pour Duncan, avec ISPY) : sur une même carte, comparer un lien câblé en dur (liens 1 et 2 du pipeline) avec un lien qui passe par le C004 (liens 0 et 3, §18.13). C'est le même transputer et le même câble, donc seul le C004 change. Le résultat remplacera les 1,3 à 1,4 Mo/s estimés ici.

**Conséquence pour DOOM** : plafond d'images/s pour le 320×200 doublé en largeur (128 000 octets par image).

| Entrées de la GDS-II | Direct (1,7 Mo/s) | Par un C004 (1,38 Mo/s) | Par un C004 (1,3 Mo/s) |
|---|---|---|---|
| 3 liens (`doom3vpu2`, `doom3x10`) | 39,8 | 32,3 | 30,5 |
| 4 liens (`doom3vpu3`, `doom3x10b`) | 53,1 | 43,1 | 40,6 |

- **Par les NCU, avec 3 entrées, 30 images/s fixes passent juste**, et 35 images/s sont impossibles. Les 75 % et 88 % du §18.35 deviennent environ 93 % et 108 %.
- **La proposition de Duncan est donc la bonne pour les VPU.** Câblées en direct, les liaisons VPU ↔ GDS-II retrouvent les 1,7 Mo/s, et 30 images/s passent avec 25 % de marge. Le §18.31 l'avait déjà prévu, sans changer les `.dsc` : le NCM commute alors des canaux vers des HE10 débranchés, sans effet.
  - Pour l'essai sur les 3 VPU, toutes les liaisons sont entre cartes spéciales. On peut tout câbler en direct, y compris la chaîne 1100 – 1200 – 1300, et le NCM ne sert plus que pour USER1.
  - Il faut croiser les sorties vers les entrées d'en face, liens et resets, comme un câble null-modem (§18.31).
- **Pour DOOM3X10, ça ne suffit pas.** Les grappes, des nœuds de grille, n'ont pas de HE10 : le lien grappe → VPU passe forcément par un NCU. Ce lien porte environ 10/11 d'un tiers de l'image (la VPU rend aussi sa part), ce qui donne un plafond de **33,5 à 35,6 images/s**. Avec les liaisons VPU ↔ GDS-II en direct, c'est ce lien qui limite, à peu près au niveau du plafond du moteur (35 tics/s). Pour viser plus haut ou une résolution plus grande :
  - donner aux VPU une part plus grande, puisque leurs pixels ne passent pas par la grappe ;
  - ou faire entrer une grappe par 2 liens, en libérant un lien de VPU. C'est à étudier avec `doom3x10b.dsc`.
- **Les tics, le WAD et l'hôte** passent eux aussi par des C004 (celui de la B008, puis celui d'un NCU). C'est sans gêne : les tics font quelques octets, et le WAD ne compte qu'au chargement.

**Points à confirmer :**
- le débit mesuré par Duncan à travers le C004 de sa B008, et celui d'un lien direct ;
- que les HE10 à l'arrière des VPU et de la GDS-II portent bien les mêmes liens que ceux qui vont aux NCU (§18.31), et ce qui se passe si le NCM connecte aussi ces canaux.
