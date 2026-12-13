# ncmcfg : envoyer une topologie au NCM du MultiCluster-2 par ConfigIn — conception

Date : 2026-12-13. Statut : approuvé par l'utilisateur (« ça me va »), avec en plus la demande de produire les binaires.
Sources : notes de portage §17 et §18 ; cahier des charges de l'ami (point 1°) ; manuel *Network Configuration Manager V3.0* (`~/ref/manuels/par-ncm.pdf`) ; guide IMS B008 (`inmos-b008ug.pdf`).

## Intention

L'ami ne parvient pas à configurer le réseau de son MC2/32 avec `saconfig` (DOS) ni `hconfig` (Helios) : ces outils passent par la « sonnerie » d'une entrée utilisateur, qui échoue chez lui (hypothèse §18.4). En revanche, ConfigIn marche : `boot_ncm` démarre le NCM 3.0, et MTOOL connecte les canaux un par un.

`ncmcfg` lit un fichier `.dsc` (format Parsytec de `saconfig`) et configure tout le réseau en une fois par ConfigIn, avec le mode non interactif du NCM 3.0 (§18.1). But final : configurer le MC2 de façon fiable et sans dépendre de `saconfig` ni de `hconfig`, puis lancer DOOM sur la topologie voulue.

## Buts

1. `ncmcfg -v` : ouvrir le mode non interactif, afficher la version du NCM, fermer. Premier test sans risque.
2. `ncmcfg -n fichier.dsc` : calculer et afficher les connexions (`NCU:canal <> canal`), la renumérotation des liens et les processeurs réservés, **sans rien envoyer**.
3. `ncmcfg [-u n] fichier.dsc` : remettre les NCU à zéro (14), connecter (11), réserver les processeurs (17 et 22), fermer (99).
4. Deux versions, même cœur C89 :
   - **DOS** : parle directement à l'adaptateur de lien C012/C002 de la carte hôte (`-b <adresse>`, défaut `0x150`).
   - **Helios** : lien en mode brut, `-l <lien>` (défaut à choisir avec l'ami).
5. **Binaires** : l'exécutable DOS est produit ici avec OpenWatcom v2 (compilateur croisé libre, exécutable 16 bits réel). Le binaire Helios ne peut pas être produit ici (aucun compilateur Helios C hors d'un transputer) : on fournit la commande de compilation pour l'ami.

## Hors champ (pour cette version)

- Le format `.map` / `.rm` de Helios (plus tard).
- Le remplaçant complet de MultiTool (point 2° du cahier des charges) : menus, choix interactif du lien.
- Le démarrage du NCM (`boot_ncm` marche déjà).
- La sonnerie et les requêtes utilisateur (codes 1/5).

## Anti-buts

- Envoyer en silence une configuration fausse. Tout ce qui est douteux (table de canaux non vérifiée) est affiché, et `-n` permet de tout relire avant envoi.
- La « sur-commutation » (relier un canal déjà relié) : on commence toujours par le code 14, sauf option explicite.
- Bloquer indéfiniment si le NCM ne répond pas : toute attente a un délai et un message clair.

## Approches envisagées

| Approche | Pour | Contre |
|---|---|---|
| **A. Commande 11 du mode non interactif, connexions calculées par l'outil** (retenue) | Protocole documenté (p. 71-73), en lot, pas de sonnerie, marche avec NCM 3.0 | L'outil doit refaire la renumérotation pair/impair et connaître la table processeur → canal |
| B. Simuler les touches du moniteur interactif (`C`, NCU, canaux…) | Ce que fait l'ami à la main | Fragile (texte d'écran à analyser), lent, aucun gain sur A |
| C. Requête réseau (code 1/5) par ConfigIn | Le NCM ferait le calcul | Refusée par le NCM 3.0 (code 44 de `hconfig`, §18.6) |

## Constantes et faits utilisés (avec source)

- Protocole non interactif : §18.1 (p. 71-73). Tous les mots sont des entiers 32 bits petit-boutistes sur le lien.
- Une connexion `a <> b` du NCM est bidirectionnelle ; `->` signale une sur-commutation (p. 53-54).
- NCU 0 = liens 0 et 2 (pair), NCU 1 = liens 1 et 3 (impair) ; un lien pair ne rejoint jamais un lien impair (§18.3).
- Canaux des processeurs 0-31 : table de la fig. 4.2 du manuel MC2 (§17.3), **partiellement déduite** : processeur N, lien l → NCU `l mod 2`, canal `c0(N) + 2·(l div 2)`.
- Entrées utilisateur (hôte, `10000` dans le `.dsc`) : NCU 0, canaux 64-71 pour les utilisateurs 1-8 (p. 133).
- Processeurs spéciaux 1100-1800 : table de la p. 128 (§18.5). **En désaccord** avec §17.3 pour la GDS-II.
- Carte hôte DOS : registres C012 à `base+0..3`, reset `base+0x10`, analyse `base+0x11` (§18.9). L'outil **ne touche pas** au reset : le NCM tourne déjà.
- Helios : `LinkData`, `Configure` (mode dumb), `LinkIn` / `LinkOut` avec délai (§18.7, `link.h`).

**Toutes les tables de canaux sont dans un seul fichier source** (`chan.c`), commentées avec leur source et leur degré de certitude, pour être corrigées facilement après l'essai `S` / `X` / `V` du moniteur.

## Conception

Arborescence `tools/ncmcfg/` (licence MIT, comme la mire : outil indépendant de DOOM) :

| Fichier | Rôle |
|---|---|
| `dsc.c/.h` | Lecture du `.dsc` : saute les 2 lignes de commentaire, `PROC…`, `LINK a la, b lb` (numéros **logiques**), validation |
| `route.c/.h` | Renumérotation : donne à chaque extrémité de lien un lien physique (0-3) avec la règle de parité ; le lien vers l'hôte est forcé pair. Graphe minuscule (≤ 40 nœuds, ≤ 80 arêtes) : recherche par retour arrière, simple et exacte ; option `-x` pour garder les numéros du fichier (et seulement vérifier la parité) |
| `chan.c/.h` | (processeur logique, lien physique) → (NCU, canal) ; utilisateur → canal |
| `ncm.c/.h` | Protocole non interactif sur une interface « lien » abstraite (`send_word`, `recv_word` avec délai) ; messages lisibles pour les acquittements et erreurs |
| `link_dos.c` | C012 par scrutation, `inp`/`outp` d'OpenWatcom, délai par compteur |
| `link_hel.c` | Lien Helios en mode dumb |
| `link_sim.c` + `fakencm.c` | Faux NCM pour les tests sur ce serveur : vérifie le protocole et enregistre les connexions |
| `main.c` | Options : `-v`, `-n`, `-u n`, `-b addr` (DOS), `-l lien` (Helios), `-x`, `-k` (ne pas faire le reset 14), `-q` |
| `Makefile` | `make` (version simulée PC), `make check` (tests + C89 gcc/clang), `make dos` (OpenWatcom → `ncmcfg.exe`) |

Sortie de `-n` (et de l'envoi), par exemple :
```
renumérotation : proc 0 : L0->L0  L2->L1 ...
NCU 0 :  64 <> 0   2 <> 16 ...
NCU 1 :  ...
réservés : 0 1 2 ... ; spéciaux : 1200
```

Les tests sur ce serveur couvrent : lecture de tous les `.dsc` de l'ami, la renumérotation (parité, au plus 2+2 par nœud, refus des cas impossibles), la table de canaux, et le dialogue complet avec le faux NCM. `make check-c89` du dépôt doit aussi couvrir `tools/ncmcfg` (sauf `link_dos.c` / `link_hel.c`, compilés seulement par leur compilateur).

## Laissé au constructeur

- Le délai exact des attentes (quelques secondes par défaut).
- Le texte exact des messages.
- Le lien Helios par défaut (à demander à l'ami ; d'ici là, `-l` obligatoire).
- L'essai de `ncmcfg.exe` sous un émulateur DOS si disponible sans droits root (sinon, seulement la compilation).

## Questions ouvertes (ne bloquent pas la construction)

- Table processeur → canal : à vérifier avec `S` / `X` après une connexion manuelle (§18.8-2).
- Canaux de la GDS-II : `V` du moniteur.
