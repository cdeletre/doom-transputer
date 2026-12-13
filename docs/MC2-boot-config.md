# MultiCluster-2/32 : pistes de boot et de configuration

Fichier de travail séparé, consacré au démarrage du NCM et à la configuration du réseau du MC2/32. Il résume et ordonne ce qui est dispersé dans les notes du portage (`DOOM-transputer-port-notes.md`, §14.4, §17, §18). Le détail et les sources sont là-bas ; ce fichier dit **où on en est** et **quoi essayer**.

État au 2026-12-13.

Convention :
- **[vérifié]** : lu dans un manuel, un binaire ou un fichier de l'ami ;
- **[déduit]** : raisonnement non encore confirmé sur la machine ;
- **[à essayer]** : action à faire sur la machine.

## 1. Le matériel concerné

- **MultiCluster-2/32**, modèle à 2 NCU :
  - le **NCU 0** porte les liens pairs (0 et 2) de chaque processeur, le **NCU 1** les liens impairs (1 et 3) [vérifié, manuel NCM p. 16-23, 128] ;
  - chaque NCU a 96 canaux : 0-63 pour les 32 nœuds, 64-95 pour l'extérieur ;
  - les entrées utilisateur (« USER ») sont les canaux **64-71 du NCU 0** [vérifié, p. 133].
- **NCM 3.0** sur les NCU (`NCMIM32.BIN` puis `NCM4M32.BIN`) [vérifié, réponse de l'ami].
- **Hôtes :**
  - **B004**, adresse `0x150` fixe, un seul transputer ;
  - **B008**, adresse réglable (SW4/SW5), avec une chaîne de TRAM : T805 racine, B417, T801, T800, plus les T222 Ethernet et SCSI.
- **Câbles :** convertisseur lien INMOS → UniLink, de type LNK-CONV-4 (`par-cable2.pdf`, p. 22-24). Il transporte LinkIn, LinkOut, ResetIn et ResetOut, **pas Analyse** [vérifié, ami + doc].

## 2. Ce qui marche, ce qui ne marche pas

| Action | Résultat | Source |
|---|---|---|
| Démarrer le NCM par ConfigIn (`boot_ncm` DOS ou Helios) | **marche** | ami |
| MTOOL interactif, connexion des canaux un par un par ConfigIn | **marche** | ami |
| `saconfig` (DOS) par une entrée USER | échoue : pas de réponse à la sonnerie | ami, notes §14.4 |
| `saconfig -u` (DOS) par ConfigIn | refusé : il faut un NCM ≥ 4.0 | ami, notes §17.1 |
| `hconfig` (Helios 1.31) | « exec format error » : le programme ne se charge pas | ami, notes §18.11 |

## 3. Pourquoi `hconfig` ne marche pas sous Helios 1.31 [vérifié]

- `hconfig` a été écrit pour **Helios 1.1**. Il demande les bibliothèques `Net_Supp` et `Net_Ctrl`, qui n'existent plus en 1.31. Le manuel NCM (p. 106) précise même qu'il faut le `rmgen` de la 1.1.
- **Sous Helios 1.31, son rôle est tenu par le pilote `lib/pa_c.d`**, déclaré directement dans la resource map. Il n'y a donc plus besoin de `hconfig`, ni de `ncm_mod.rm`.

## 4. Les pistes, de la plus directe à la plus sûre

### Piste A : `pa_c.d` dans la resource map, sous Helios 1.31, depuis la B008

C'est la voie prévue par Helios 1.31.

**Comment ça marche** (désassemblage, notes §18.11.1) [vérifié] :
1. **Choix du lien vers le NCM :** le pilote prend le lien de la racine qui mène à un processeur nommé `NCM` ; sinon, le premier lien de la racine qui mène à un processeur du bloc `Configure`.
2. **Sonnerie :** il active le reset de ce lien, lit 15 octets, les renvoie, puis lit le numéro de canal.
   - Par défaut, il active ce reset par le **registre Parsytec à l'adresse `0xC0`**. Ce registre n'existe que sur les cartes Parsytec, donc **pas sur une B004 ni sur une B008**.
   - Avec l'option **`inmos`**, il passe par le **port de sous-système** du transputer racine (reset à l'adresse 0, analyse à l'adresse 4).
3. **Configuration :** il envoie la demande au NCM, puis relit les liens réellement attribués après renumérotation.

**Ce qu'il faut sur la B008** :
- **Câblage :** le reset de sous-système de la B008 (connecteur D 37 broches, **notSubSystemReset broche 33**) doit être relié au ResetIn de l'entrée USER, à travers le convertisseur.
  - JP2 sur « DOWN » : les TRAM 1-9 ne sont pas touchés par la sonnerie.
  - JP2 sur « SUBSYS » : la sonnerie les réinitialise aussi.
  - L'absence d'Analyse ne gêne pas, car le NCM ne regarde que le reset [déduit].
- **Carte :** `tools/helios-rm/b008mc2.rm`. Elle contient `Configure { driver; debug inmos MC2/32-2; pa_c.d }` et suppose que **le lien 3 du T805 racine va à l'entrée USER** [à vérifier].
- **Lancement :** `rmgen -ob008mc2.map b008mc2.rm`, puis **`startns -r b008mc2.map`**.
  - Il faut garder `-r`. Sans lui, `startns` réinitialise la racine par `tram_ra.d`. Cette impulsion passerait aussi par le fil relié à l'entrée USER, et le NCM la prendrait pour une sonnerie, qui déconnecte le réseau de l'utilisateur [déduit].
- **Démarrage de `01` :** `pa_ra.d` demande le reset de `01` à son voisin, c'est-à-dire le T805 de la B008, qui n'a pas de reset par lien. Mais **la sonnerie réinitialise elle-même le premier processeur relié à l'entrée USER** (manuel NCM p. 132). Et `startns` ne fait qu'afficher un avertissement s'il démarre un processeur non réinitialisé [vérifié dans `netserv`]. Les nœuds suivants sont des processeurs Parsytec, que leur voisin sait réinitialiser.

**Pourquoi ça n'a jamais marché avec la B004** [déduit, d'après le manuel B004 §2.2.4 et §2.3, p. 17] :
- Sur la B004, **Down = Up = reset du transputer de la carte**, piloté par le PC. En sortant par DownNotReset, la sonnerie réinitialise donc aussi le transputer qui doit répondre aux 15 octets. Elle ne peut pas aboutir.
- La B004 a pourtant une prise **Subsystem** (connecteur de bord, broches a22-26), commandée par le **logiciel du transputer** (verrou adressable). C'est elle qu'utilisent `pa_c.d` en mode `inmos` et, probablement, `saconfig`.
- **[à essayer]** Recâbler le ResetIn de l'entrée USER sur la prise **Subsystem** de la B004, puis refaire un essai avec `saconfig`. Si la sonnerie répond enfin, le diagnostic est confirmé, et cela vaut aussi pour la B008.

**[à essayer]** Copier `b008mc2.rm` dans `/helios/etc`, le compiler, lancer `startns -r`, et relever les messages de `pa_c.d` : « asserting subsystem reset », « channel to NCM is … », ou l'erreur.

### Piste B : `ncmcfg` par ConfigIn (sans sonnerie)

- `ncmcfg` (`tools/ncmcfg/`) parle au NCM **par ConfigIn**, en mode non interactif du NCM 3.0 (manuel p. 71-73). C'est le même chemin que MTOOL, qui marche.
- Il n'y a **aucune sonnerie**, donc aucun fil de reset à câbler.
- Il lit un `.dsc`, renumérote lui-même les liens (règle pair/impair), puis envoie les connexions de canaux.
- **DOS :** `ncmcfg.exe` (B004 ou B008, option `-b adresse`). **Helios :** à compiler sur place (option `-l lien`).
- **Limite :** sous Helios, le réseau ainsi configuré doit ensuite être décrit à `startns` par une resource map **sans** bloc `Configure`, avec les numéros de liens **après** renumérotation. Il faudrait que `ncmcfg` sache écrire cette carte (pas encore fait).
- **[à essayer]**, dans l'ordre :
  1. `ncmcfg -v` (version du NCM, sans risque) ;
  2. `ncmcfg -n fichier.dsc` (plan seulement) ;
  3. `ncmcfg fichier.dsc`, puis contrôle avec `S` et `X` dans MTOOL.

### Piste C : MTOOL à la main

Elle marche, mais demande jusqu'à 192 canaux à saisir. On la garde pour vérifier les autres pistes (écrans `S`, `X`, `V`, `U` du moniteur).

### Pistes abandonnées

- **`saconfig -u` :** NCM 3.0 trop ancien.
- **`hconfig` :** Helios 1.1 seulement.
- **Récupérer `Net_Supp` et `Net_Ctrl` dans une installation Helios 1.0 ou 1.1 :** possible en théorie, mais `hconfig` lirait alors un `.map` au format 1.1. C'est fragile, et `pa_c.d` rend cette piste inutile.

## 5. Ce que la DOOM version 1 demande réellement

La chaîne de T805 (T32-T33-T34), les liens vers la GDS-II et les liens vers la B008 (USER1, USER2) sont **câblés en dur** (notes §12.2). **Aucune configuration du NCM n'est nécessaire pour la version 1.** Les pistes ci-dessus servent à utiliser la grille T00-T31.

## 6. Questions ouvertes et vérifications

1. **Quel lien de quel TRAM de la B008** va à USER1 ? Et à USER2 ?
2. **Le câble B008 → USER transporte-t-il le reset ?** Depuis quelle broche du D37 ?
3. **Oscilloscope :** voir si le ResetIn de l'entrée USER bouge pendant une sonnerie (`pa_c.d inmos`, ou `saconfig` depuis la B004).
4. **Table des canaux** de `ncmcfg` (`chan.c`) : à comparer avec `S` et `X` après une configuration.
5. **Processeurs spéciaux et GDS-II :** canaux 84-87 sur le NCU impair seul (manuel MC2), ou répartis pair/impair (manuel NCM p. 128) ? À trancher avec l'écran `V`.
6. **`rmgen` accepte-t-il des espaces** dans le champ d'options d'un pilote ? Sinon, écrire `debug:inmos:MC2/32-2`.

## 7. Fichiers utiles

| Fichier | Rôle |
|---|---|
| `tools/helios-rm/b008mc2.rm` | carte de test de `pa_c.d` depuis la B008 |
| `tools/ncmcfg/` | outil ConfigIn (DOS et Helios) |
| `docs/manuel-outils-MC2-helios131.md` (et `.pdf`) | manuel d'utilisation des outils |
| notes §17-18 | détails, sources, désassemblages |
