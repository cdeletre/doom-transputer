# DOOM pour réseau de transputers (Helios) — base de développement PC

Base : `linuxdoom-1.10` d'id Software (GPL v2, voir `upstream/LICENSE.TXT`), convertie en **C89 strict** pour le compilateur C Perihelion sous Helios 1.31.

## Arborescence

| Dossier | Contenu |
|---|---|
| `upstream/` | Source d'origine intacte, pour comparer |
| `src/` | Cœur de DOOM en C89 strict (sera compilé sous Helios) |
| `gds/` | Code côté carte graphique GDS-II, en C89 : agrandissement 320×200 → 640×480, format des messages des bandes, CRC |
| `platform/pc/` | Couche plateforme PC sans affichage : vidéo vers empreintes et images PPM, son muet, réseau mono-poste |
| `sim/` | `gds_sim` : simulateur PC du rendu réparti (N nœuds + GDS-II) |
| `tests/` | Tests unitaires |
| `tools/` | Outils de conversion (commentaires `//` → `/* */`) |

## Compilation

```bash
make            # build/doom_pc et build/gds_sim
make test       # FixedMul C89 identique au bit près à la version long long
make check-c89  # cœur + gds en -std=c89 -pedantic avec gcc ET clang
make M32=1      # compilation 32 bits (comme le transputer), nécessite gcc-multilib
```

## Utilisation (il faut DOOM1.WAD v1.9 shareware dans `wad/`, avec un lien `doom1.wad` : linuxdoom cherche ce nom en minuscules et n'a pas d'option `-iwad`)

Rendu de référence sur un seul nœud, avec une empreinte (CRC) par image :

```bash
cd wad && ../build/doom_pc -vtime -timedemo demo1 -framelog ref.log
```

Rendu réparti simulé sur 3 nœuds, avec le même journal d'empreintes :

```bash
cd wad && ../build/gds_sim -framelog sim.log -strips 0:106,106:214,214:320 \
    -- ../build/doom_pc -vtime -timedemo demo1
diff ref.log sim.log   # aucune différence = identique au pixel près
```

Options de `doom_pc` :

| Option | Effet |
|---|---|
| `-framelog f` | Écrit une ligne par image : `image crc320x200 crc640x480` (palette incluse) |
| `-dumpdir d` | Enregistre des images PPM en 640×480 |
| `-dumpevery n` | Une image sur `n` est enregistrée |
| `-strip x0 x1` | Ne dessine que les colonnes d'écran [x0, x1) (bornes paires) |
| `-stripfd fd` | Envoie la bande sur le descripteur `fd` (remplace un lien transputer) |
| `-mb n` / `-zonekb n` | Taille de la zone mémoire de DOOM (pour émuler des nœuds de 2 ou 4 Mo) |

## Principe du rendu réparti

- Chaque nœud joue la même démo, donc exécute le jeu **en lockstep**.
- Chaque nœud calcule **toute** la géométrie (BSP, découpage des murs, plans de sol et de plafond). Il ne **dessine** que les pixels de sa bande verticale.
- Le pas de texture est avancé exactement comme sur une image entière : chaque bande est donc **identique au bit près** au rendu sur un seul nœud.
- **Seul écart avec le DOOM d'origine :** l'effet « fuzz » (spectres, invisibilité) est rendu déterministe par colonne et par image.
- Le nœud double chaque pixel en largeur. La GDS-II répète les lignes selon le motif 2-2-3-2-3, ce qui donne 640×480 aux proportions 4:3 d'origine.

## Résultats (2026-12-10, DOOM1.WAD v1.9 shareware)

- Les 3 démos jouent jusqu'au bout. Le rendu réparti est **identique au bit près** à la référence : 0 image différente sur 11 119, avec 2, 3, 4, 8 et 16 nœuds et des bandes inégales.
- Avec 3 nœuds, chaque lien transporte environ 43 Ko par image, soit 1,27 Mo/s à 30 fps (71 % d'un lien à 1,8 Mo/s).
- La zone mémoire minimale qui fait passer les 3 démos est de 896 Ko (build PC 64 bits).
- Projets possibles une fois DOOM en place (simulateur de vol INMOS…) : `docs/idees-pour-plus-tard.md`.

Options ajoutées depuis :

| Option | Effet |
|---|---|
| `-vtime` | Horloge virtuelle : fondus déterministes, pas d'attente active |
| `DOOM_PROFILE` | Défini par défaut sur PC : compteurs de pixels et temps CPU, affichés à la fin sur stderr (ligne `PROF`) |

## Portabilité vers le transputer (2026-12-11)

| Commande | Ce qu'elle vérifie |
|---|---|
| `make check-c89` | Le code portable compile en C89 strict avec gcc et clang |
| `make check-uchar` | Les 3 démos sont identiques image par image avec `char` non signé (comme sous Helios C 2.08) |
| `make check-align` | Aucun accès mémoire non aligné (UBSan) sur les 3 démos et les 9 cartes de l'épisode 1. Un T800 lirait une valeur fausse sans erreur. |
| `make test` | `FixedMul` est exact au bit près |

Les lumps du WAD dont la disposition n'est pas garantie sont lus octet par octet (`M_ReadShortLE` / `M_ReadLongLE`) : TEXTURE1/2 et toutes les données de carte. Les structures encore plaquées sur le WAD sont vérifiées à la compilation (`w_wad.c`).

Option PC `-quitafter n` : quitter après n images (tests automatiques, avec `-warp`).

## Nœud de logique central (prototype PC)

Un nœud LOGIC joue seul la partie. Chaque image de jeu ordinaire est dessinée par un nœud « rendu seul » qui n'exécute aucune logique. Il reçoit un instantané du monde, qui ne contient aucun pointeur (`src/r_snap.h`) : de 7 à 10,7 Ko par image dans les 3 démos. LOGIC dessine lui-même les fondus, les écrans hors jeu, la carte automatique, le menu et la pause.

```bash
cd wad && ../build/gds_sim -logic 4 -framelog logic.log -- ../build/doom_pc -vtime -timedemo demo1
diff ref_1.log logic.log   # aucune différence attendue
```

| Option | Effet |
|---|---|
| `gds_sim -logic N` | Lance LOGIC (`doom_pc … -logic N`) et N nœuds de rendu (`doom_pc … -renderonly`), reliés par des tubes |
| `-logic N` | Ce nœud joue la partie et délègue les images aux N nœuds de rendu (`src/d_logic.c`) |
| `-renderonly` | Nœud de rendu seul : charge la géométrie, applique les instantanés, renvoie les lignes vues |
| `-logicevery k` | Test : LOGIC dessine aussi une image sur k |
| `-mappedlog f` | En fin de `-timedemo`, écrit les lignes de la carte automatique déjà vues |
| `-snapstats` | Mesure la taille des instantanés (ligne `SNAP` en fin de démo) |

`make check-logic` vérifie que les 3 démos et la boucle de démonstration (12 500 images) sont identiques au mono-nœud, avec 1 à 11 nœuds de rendu.

## Outils Parsytec

Les outils écrits pour le MultiCluster-2 pendant ce portage sont dans le dépôt des outils Parsytec, [RetroTransputers/Parsytec-Transputers-Tools](https://github.com/RetroTransputers/Parsytec-Transputers-Tools) (licence MIT, sauf pspy) :
- `ncmcfg` : configure le réseau du MC2/32 par le lien Config In du NCM depuis un fichier `.dsc`, vérifie et relit la configuration ; `dsc2rm` : du `.dsc` à la carte de ressources Helios ;
- `pspy` : `ispy` / `mtest` pour DOS, avec un mode Parsytec qui remet à zéro les nœuds du MC2 ;
- `g300mire` : mire de test du G300 de la GDS-II, premier test d'affichage avant DOOM ;
- `tdis` (désassembleur transputer), une carte de ressources Helios de test, et les docs sur le démarrage du NCM, les outils Parsytec sous Helios 1.31 et le convertisseur INMOS ↔ UniLink.

## Contributeurs

- **Damien Carlier** : propriétaire du matériel (MultiCluster-2/32, GDS-II, cartes hôtes B004 et B008). Il a écrit le cahier des charges, fournit les archives Helios et NCM ainsi que la documentation Parsytec, et fait tous les essais sur la machine.

## Licence

Ce projet est distribué sous la **GNU General Public License version 2** (fichier [LICENSE](LICENSE)).
- Le code de `src/` dérive de `linuxdoom-1.10` d'id Software, publié sous GPL v2 en 1999. Les en-têtes des fichiers citent encore l'ancienne « DOOM Source Code License » de 1997 : c'est la réédition sous GPL v2 qui s'applique.
- Tout le dépôt suit donc la GPL v2.
- Les fichiers WAD ne sont pas fournis. `DOOM1.WAD` (shareware) reste la propriété d'id Software.

