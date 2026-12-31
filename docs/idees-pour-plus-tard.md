# Idées pour plus tard

Projets possibles sur le MultiCluster-2 une fois DOOM en place. Ce ne sont que des pistes : rien n'est commencé, et les chiffres sont des ordres de grandeur déduits, pas des mesures.

## 1. Reprendre le simulateur de vol INMOS (2026-12-22)

**Sources :**
- INMOS TN36, « A transputer based multi-user flight simulator », P. Atkin et S. Ghee, mars 1988 (72-TCH-036-01) : <https://www.transputer.net/tn/36/tn36.pdf>
- INMOS TN37, « High performance graphics with the IMS T800 », §6 (même simulateur) : <https://www.transputer.net/tn/37/tn37.pdf>
- Reconstruction de 2016 sur 17 transputers : <https://www.transputer.net/fs/fs.asp>

**Ce qu'était le simulateur :**
- Un joueur occupe 10 T800. Chaque transputer fait une étape :
  - le parcours d'arbre BSP et la transformation 3D ;
  - le découpage en z, en y et en x ;
  - 4 processeurs de remplissage, qui se partagent les lignes de l'écran une sur quatre ;
  - une carte graphique B007 en 512×512, 8 bits.
- Environ 200 polygones par image, en couleur unie.
- **17 images/s** (TN36 §1), 20 à 21 dans la reconstruction de 2016.

**Ce qui le limitait (TN36 §1 et §4.5, fs.asp) :**
- **La carte graphique.** La B007 n'a que 2 tampons et attend le retour de trame avant d'échanger. Les liens restent alors bloqués jusqu'à une trame (1/50 s). Sans cette attente, on passe à environ 22 images/s (TN36 §1).
- **Les pixels envoyés bruts.** Chaque ligne part en entier : 512 octets par ligne, 262 Ko par image, sur les 4 liens de la carte graphique.
  - Avec un C004 entre les processeurs de remplissage et la carte graphique, fs.asp compte 1380 Ko/s par lien, soit un plafond de 21,6 images/s.
- **Le calcul était presque inoccupé.** 4 T414-20 remplissent 64 millions de pixels/s (TN36 §4.5). 17 images de 512×512 n'en demandent que 4,5 millions par seconde, soit environ 7 % de cette capacité, ou 14 % en comptant le recouvrement des polygones.

**Pistes d'amélioration :**
1. **Au moins 3 tampons d'image**, pour ne plus bloquer les liens pendant le retour de trame. La GDS-II en a la place : 3 images de 640×480 tiennent en VRAM (notes §10.6). C'était déjà la conclusion d'INMOS.
2. **Envoyer des segments plutôt que des pixels.** C'est le gros gain.
   - En couleur unie, une ligne n'est qu'une suite de segments (début, longueur, couleur), soit environ 5 octets par segment au lieu de 512 octets par ligne.
   - Avec une quinzaine de segments par ligne, on transmet environ 7 fois moins de données.
   - Le processeur de la carte graphique remplit lui-même la VRAM, par copie de bloc depuis la RAM interne, comme les processeurs de remplissage de la TN36. Un T800 remplit 262 000 pixels en environ 16 ms. **40 à 60 images/s** deviennent possibles, en ne comptant que le remplissage (déduit).
   - C'est l'inverse de DOOM, où les textures cassent les segments et où cette compression ne gagne rien (notes §12.6).
3. **Ombrage de Gouraud** (couleur qui varie le long du polygone) avec des segments toujours compacts. On envoie la couleur de départ et son pas, environ 7 octets par segment. Il faut une rampe de couleurs dans la table du G300.
4. **Sur le MC2 :**
   - la GDS-II (T800-30) en 640×480 reçoit les segments ;
   - les 30 nœuds de la grille et les 3 VPU font la géométrie et le découpage en segments ;
   - on vise des milliers de polygones par image au lieu de 200, du relief (le « 3D terrain mapping » annoncé dans la conclusion de la TN36), à 30 images/s ou plus.
   - Les liaisons VPU ↔ GDS-II se câblent en direct, sans C004 (notes §18.36).
5. **Plusieurs joueurs :** l'anneau de simulateurs de la TN36 (§4.1) pourrait relier le MC2 à d'autres machines à transputers, par les entrées utilisateur.

**À savoir avant de commencer :**
- Le code d'origine est en occam (environnement D7205A d'après fs.asp). La page de 2016 ne propose ni sources ni binaires.
- Les notes INMOS interdisent la modification et l'usage commercial des documents eux-mêmes. Une réécriture à partir des principes décrits n'est pas concernée, mais on ne copie pas leur texte.
