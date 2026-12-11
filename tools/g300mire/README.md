# Mire G300 pour la GDS-II

`g300mire` programme le G300 de la carte Parsytec GDS-II en 640×480, 8 bits par pixel, puis affiche une mire. Il mesure ensuite la fréquence de VSYNC par le registre Ident de la carte. Cette mesure dit si le G300 tourne, et avec quel timing, même sans moniteur branché.

C'est le premier test d'affichage avant DOOM. Il vérifie l'horloge pixel, le timing, l'adressage linéaire de la VRAM (640 octets par ligne, ce que DOOM utilisera), l'ordre des octets, la palette et le double buffering par Top of Screen.

## Sources

Toutes les adresses viennent du manuel *GDS-II Graphic Display Subsystem V1.1 (G300 B02)*, Parsytec 1990. L'ordre d'écriture des registres et le format de la CLUT viennent de `newg300.c` (pilote X de Perihelion).

| Élément | Adresse (octet) | Manuel |
|---|---|---|
| DRAM | `0x80000000`–`0x801FFFFF` | 3.3 |
| VRAM | `0x80200000`–`0x803FFFFF` | 3.3 |
| Registre Ident (lecture) : bit 8 = VSYNC | `0x00000000` | 3.3 |
| Registre Reset (écriture) : bit 4 = reset du G300 | `0x000000C0` | 3.3 |
| Base du G300 (registre n à base + 4·n) | `0x00400000` | 3.3 |
| CLUT (256 mots : R bits 0-7, G 8-15, B 16-23) | `0x00400000` | 3.3 |
| Datapath (HalfSync … TransferDelay) | `0x00400484`–`0x004004B0` | 3.4.5 |
| Mask | `0x00400500` | 3.4.3 |
| Control | `0x00400580` | 3.4.2 |
| Top of Screen | `0x00400600` | 3.4.4 |
| Boot Location (écriture seule, une fois) | `0x00400680` | 3.4.1 |

Le pilote générique `newg300.c` utilise `0x40000000` pour le G300 et `0xC0000000` pour la VRAM. Ces adresses ne sont **pas** celles de la GDS-II. Les index des registres, eux, sont les mêmes.

## Compilation et lancement sous Helios

```
c -o g300mire g300mire.c
remote <processeur GDS-II> g300mire
```

`<processeur GDS-II>` est le nom du processeur de la GDS-II dans la carte des ressources (par exemple `/Gds`). Le programme n'utilise que la bibliothèque C standard et `<asm.h>` pour le timer du transputer.

**Avant de lancer : la mémoire du nœud.** Le T800 de la GDS-II voit DRAM et VRAM comme une seule mémoire de 4 Mo. Si Helios gère les 4 Mo, la mire écrase tout ce qu'Helios a placé en VRAM. Le manuel demande la même précaution sous MultiTool (`MTOOL -s #200000`, chapitre 7.2).
- Le programme refuse de tourner si sa pile ou son tas est en VRAM.
- Il ne peut pas voir le reste de la mémoire Helios. Il faut donc vérifier que le nœud GDS-II est démarré avec 2 Mo seulement.

## Profils

| Profil | Horloge | Ligne | Trame | Usage |
|---|---|---|---|---|
| `vesa` (défaut) | 25 MHz (PLL 5) | 31,25 kHz | 59,5 Hz | Moniteur VGA ou LCD |
| `vga35` | 35 MHz (PLL 7) | 31,25 kHz | 59,5 Hz | Même balayage, horloge ≥ 32 MHz |
| `eizo30` | 30 MHz (PLL 6) | 35,7 kHz | 68,5 Hz | Manuel 9.2.1, multisync |
| `eizo35` | 35 MHz (PLL 7) | 41,2 kHz | 80 Hz | Manuel 9.2.3, multisync |
| `ext32` | 32 MHz externe | 36,4 kHz | 70 Hz | Manuel 9.2.2, cavaliers J5/J10 changés |

`g300mire -l` affiche le détail de tous les profils (porches, registres, contraintes du manuel) sans rien écrire.

Le manuel (3.4.1) prévient que sous 32 MHz les 4 premiers pixels de la VRAM peuvent ne pas s'afficher. Si la bordure gauche manque en `vesa`, essayer `vga35`. Ce profil a la même fréquence de ligne, mais l'image est moins large : il faut l'élargir avec le réglage horizontal du moniteur.

## Options

| Option | Effet |
|---|---|
| `-l` | Liste les profils et leurs registres, sans toucher au matériel |
| `-a` | G300 révision A : bits 16-23 du registre Control et bit PLL à zéro |
| `-g` | Ajoute la sync composite sur le vert en plus de HSYNC/VSYNC |
| `-r` | Remet le G300 à zéro d'abord, par le bit 4 du registre Reset |
| `-R` | Adressage par lignes (pas de 2048 octets) au lieu de linéaire |
| `-d n` | Double buffering : alterne n fois entre deux pages, une par seconde |
| `-c n` | Inverse la palette n fois pendant le VBLANK |
| `-f` | Force le lancement même si la pile ou le tas est en VRAM |

**Boot Location ne s'écrit qu'une fois après un reset** (manuel 3.4.1). Pour changer de profil sans redémarrer la carte, il faut `-r`. Le registre Reset est en écriture seule. Le programme écrit `0x10`, puis `0x00`, ce qui laisse à 0 les bits 0-3 de reset des liens.

## Ce qu'il faut regarder sur l'écran

![mire simulée](mire_vesa.png)

| Zone | Ce qu'elle vérifie |
|---|---|
| Bordure blanche de 1 pixel sur les 4 côtés | Image complète ; bordure gauche absente = 4 premiers pixels perdus |
| Coins rouge (haut gauche), vert (haut droit), bleu (bas gauche), jaune (bas droit) | Orientation de l'image |
| Barres blanc, jaune, cyan, vert, magenta, rouge, bleu, noir | CLUT et câblage R, G, B |
| Rampes gris, rouge, vert, bleu | Linéarité des CNA, 60 niveaux |
| Bande rouge, vert, bleu, blanc sous les rampes (gauche) | Ordre des octets : le pixel 4n est dans l'octet 0. Inversé, on verrait blanc, bleu, vert, rouge |
| Cercle et grille | Rapport d'aspect : le cercle doit être rond |
| Motifs de 1 et 2 pixels, damier, lignes | Netteté et réglage de phase sur un LCD |
| Texte en bas | Profil et valeurs des registres réellement écrits |

Sur la console, le programme affiche la fréquence VSYNC mesurée. Elle doit être proche de la valeur calculée, par exemple 59,52 Hz en `vesa`.
- **Si elle est correcte** mais que l'écran reste noir, le G300 fonctionne. Il faut alors chercher du côté du câble, de la sync ou du moniteur.
- **Si elle vaut 0**, le VTG ne tourne pas, ou le bit 8 d'Ident ne se comporte pas comme le décrit le manuel.

Liste de pannes du manuel (chapitre 6) :
- **Écran noir** : le moniteur ne se synchronise pas, Mask vaut 0, TransferDelay est plus grand que BackPorch, ou le front porch est négatif.
- **Bord gauche flou** : back porch horizontal trop court.
- **Haut de l'image instable** : VSYNC, VBLANK ou HSYNC trop courts.

## Branchement

- **Polarité.** Sur un G300B, HSYNC et VSYNC sont actifs bas (manuel 3.4.2). C'est la polarité du mode VGA 640×480. Sur un G300A, elles sont actives hautes, ce que la plupart des moniteurs acceptent.
- **Fond de panier passif.** Avec un fond de panier arrière passif du MultiCluster, les étiquettes HSYNC et VSYNC des BNC sont inversées (manuel 9.4.1).
- **Sync composite.** Par défaut, la mire ne met pas de sync sur les signaux RGB. Si le moniteur n'accroche que sur le vert, utiliser `-g`.

## Double buffering pour DOOM

Avec `-d 4`, la mire dessine une deuxième page juste après la première : ligne VRAM 150, soit l'octet 307200. Les barres de cette page sont inversées et un carré rouge est au centre. Le programme alterne ensuite les deux pages.

Top of Screen vaut `ligne VRAM << 2` : c'est l'équation 3.9 du manuel. Une ligne VRAM fait 2048 octets en 8 bpp. Le manuel donne aussi, page 32, un exemple dans une autre unité. Ce test tranche :
- si la page 2 s'affiche entière et calée, l'unité est la bonne pour DOOM ;
- si l'image saute ailleurs, il faut noter ce qu'on voit.

## Test sur PC

```
make check
```

Cette commande :
- compile la version simulée (`-DG300_SIM`) ;
- vérifie que la version matérielle compile en C89 avec `char` non signé, y compris la branche transputer ;
- contrôle les contraintes du manuel pour tous les profils ;
- compare la séquence d'écriture des registres en `vesa` à `vesa_regs.expected` ;
- exécute toutes les options.

Le simulateur refuse :
- l'écriture d'un registre avant Boot Location ;
- l'écriture des registres datapath quand le VTG tourne.

Il écrit `build/mire.ppm` (l'image telle que le G300 la lirait en VRAM) et `build/g300_regs.log`.

## Licence

MIT (fichier [LICENSE](LICENSE)). Ce programme ne contient aucun code de DOOM.
