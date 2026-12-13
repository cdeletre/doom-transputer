# Manuel d'utilisation : outils Parsytec du MultiCluster-2 sous Helios 1.31

Version du 2026-12-13, rédigée pour le MC2/32 (2 NCU, NCM 3.0) de Duncan, hébergé par une B008 ou une B004.

Ce manuel décrit les outils **réellement présents** dans l'installation Helios 1.31 de Duncan (`/helios`) et dans l'archive NCM. Pour chacun, il précise s'il fonctionne sous Helios 1.31. Sources :
- les manuels Parsytec (NCM 3.0, Helios Application Guide) et INMOS (B004, B008) ;
- les textes d'aide contenus dans les binaires ;
- le désassemblage des pilotes (`pa_c.d`, `pa_ra.d`).

Les pistes de travail et l'état des essais sont dans `MC2-boot-config.md`.

Repères :
- **[vérifié]** : lu dans un manuel ou dans le binaire ;
- **[déduit]** : raisonnement, à confirmer sur la machine.

## 1. Vue d'ensemble

Mettre en route Helios sur le MC2 se fait en trois étapes :

1. **Démarrer le NCM** sur les NCU, par le lien ConfigIn : `boot_ncm`.
2. **Configurer le réseau** (relier les liens des processeurs par les NCU), par l'une de ces voies :
   - le pilote `pa_c.d`, déclaré dans la resource map : la voie normale sous Helios 1.31 ;
   - `ncmcfg`, par ConfigIn : l'outil de ce dépôt ;
   - MTOOL à la main, sous DOS.
3. **Démarrer Helios sur le réseau** : compiler la carte avec `rmgen`, puis lancer `startns`.

| Outil | Rôle | Helios 1.31 |
|---|---|---|
| `boot_ncm` | démarrer le NCM, allouer des processeurs | **oui** (bibliothèques standard) [vérifié] |
| `rmgen` | compiler une resource map `.rm` → `.map` | oui |
| `startns`, `startns.64` | démarrer le serveur réseau et le réseau | oui ; `startns` limité à **20** processeurs, `startns.64` à 64 [vérifié] |
| `pa_c.d` | pilote de configuration NCM (dans la carte) | oui, livré avec la 1.31 |
| `pa_ra.d` | pilote de reset et boot Parsytec (dans la carte) | oui |
| `tram_ra.d`, `tr_reset` | reset INMOS par port de sous-système | oui |
| `pa_reset`, `pa_rboot` | reset / boot d'un voisin par lien | oui, **depuis un processeur Parsytec seulement** |
| `network`, `remote` | état du réseau, commande à distance | oui |
| `ncmcfg` | configuration par ConfigIn depuis un `.dsc` | oui (à compiler sur place) ; aussi sous DOS |
| `hconfig` | ancien outil de configuration | **non** : Helios 1.1 seulement |

## 2. `boot_ncm` : démarrer le NCM

Programme Helios (`Ncm_mc2/HELIOS/NCM/BOOT_NCM`), qui utilise seulement Kernel, SysLib, Util, Posix et Clib [vérifié]. Il envoie aux NCU deux programmes : d'abord `ncm_init`, qui prépare les commutateurs, puis le NCM lui-même.

```
boot_ncm [-i fichier] [-b [fichier]] [-l lien] [-yes] [-no]
         [-ap liste] [-ad liste] [-fp liste] [-fd liste] [-re] [-rd n] [-h]
```

| Option | Effet (texte d'aide du binaire) |
|---|---|
| `-i fichier` | programme `ncm_init` (défaut `/helios/ncm/ncm_init.bin`) |
| `-b [fichier]` | démarrer le NCM ; fichier du NCM (défaut `/helios/ncm/ncmt4.bin` ou `ncmt8.bin` selon le type de NCU) |
| `-l lien` | lien du transputer relié à **ConfigIn** |
| `-yes` | redémarrer même si le NCM tourne : **tous les réseaux utilisateur sont perdus** |
| `-no` | sauter le test initial des processeurs |
| `-ap liste` / `-fp liste` | allouer / libérer des processeurs (`liste` = `n[,n | -n]…`) |
| `-ad liste` / `-fd liste` | allouer / libérer des processeurs spéciaux (1100-1800) |
| `-re` / `-rd n` | activer / désactiver (graine `n`) l'aléa du partitionnement |

**Fichiers par défaut.** Le script `SETDEF` copie `ncmi<M><32>.bin`, `ncm4<M><32>.bin` et `ncm8<M><32>.bin` sous les noms par défaut. Pour le MC2/32 de Duncan, les bons binaires sont **`NCMIM32.BIN`** (init) et **`NCM4M32.BIN`** (NCU à T414/T425) [vérifié par Duncan].

**Exemple** (NCM relié au lien 3 du transputer racine) :

```
boot_ncm -yes -l 3 -i /helios/ncm/ncmim32.bin -b /helios/ncm/ncm4m32.bin
```

**Codes de démarrage** (manuel NCM p. 69-70) :

| Code | Sens |
|---|---|
| `#12345678` | ok |
| 0-999 | le NCU *i* ne répond pas |
| 1000-2999 | délai dépassé en commutant le niveau lien / reset |
| 3000-3999 | erreur de communication entre NCU |
| 4000-4999 | pas de réponse du NCU |
| 5000-5999 | code T414 chargé sur un réseau T800 |

Recharger le NCM efface tous les réseaux configurés.

## 3. Resource map pour le MC2

### 3.1 Forme générale

```
network /Cluster {
    reset { driver; ~00; tram_ra.d }          # reset des TRAM de l'hôte
    processor 00  { ~IO, , ~b01, ~01; }       # racine (T805 de la B008)
    processor IO  { ~00 ; IO; }
    ...                                       # autres TRAM de l'hôte
    {
        Reset     { driver; ; pa_ra.d }
        Configure { driver; inmos MC2/32-2; pa_c.d }
        processor 01 { ~00, ~02, ~03, ~04; }
        processor 02 {    , ~03, ~01, ~04; }
        ...
    }
}
```

Exemples réels : `/helios/etc/4x8.rm` (32 nœuds + MSC + ETN, hôte Parsytec) et `/helios/etc/temp.rm` (4 nœuds). Pour la B008 : `tools/helios-rm/b008mc2.rm`.

### 3.2 Règles

- **Liens :** 4 champs par processeur (liens 0 à 3), `~nom` pour un voisin, vide si le lien est libre. Chaque lien doit être déclaré des deux côtés.
- **Liens logiques :** dans le bloc `Configure`, les numéros de liens sont **logiques**. Le NCM les renumérote selon la règle pair/impair (un lien pair ne peut joindre qu'un lien pair), et `pa_c.d` relit les vrais numéros [vérifié].
- **Numéro NCM (« pin ») de chaque processeur** (désassemblage de `pa_c.d`) :
  - processeur spécial : un nom de 4 caractères finissant par `00` (`1100` … `1800`) → ce numéro ;
  - sinon, l'attribut `attrib pin=n` s'il est présent ;
  - sinon, **1, 2, 3… dans l'ordre d'écriture**. L'ordre des processeurs dans le bloc compte donc, pas leur nom.
- **Lien vers le NCM :** c'est le premier lien de la racine qui mène à un processeur nommé `NCM` ; à défaut, le premier qui mène à un processeur du bloc `Configure`. C'est le lien branché sur l'entrée USER du MC2.
- **Ordre de boot :** en largeur d'abord ; un processeur doit être relié à un processeur déjà démarré (Application Guide p. 9-21).
- **Liens externes :** `pa_c.d` les refuse (« cannot yet cope with external links ») [vérifié].
- **Processeurs non Helios** (T222…) : `native; ptype T222`.
- **Reset supplémentaire** (livre Helios, p. 68-70). Quand un pilote ne peut pas réinitialiser un processeur, on indique la commande qui le fait :
  ```
  Reset { ~01, ~02; ; run -e tr_reset tr_reset }    # sur la racine
  Reset { ~05; ~04; run -e pa_reset pa_reset 3 }    # pa_reset 3 lancé sur 04
  ```
  Premier argument : les processeurs réinitialisés. Deuxième : le processeur qui exécute la commande (vide = la racine). Troisième : la commande, avec la syntaxe d'`initrc`.
  - Le livre l'utilise justement pour une racine TRAM suivie d'un MultiCluster.
  - Sur le MC2 avec le NCM, une impulsion trop longue serait prise pour une sonnerie [déduit]. À n'essayer qu'après un premier essai réussi de `pa_c.d`.

## 4. `pa_c.d` : pilote de configuration NCM

Fichier `/helios/lib/pa_c.d`, version 1.01 (Perihelion, 1992). Il remplace `hconfig` sous Helios 1.31.

**Options** : séparées par une espace, une tabulation, `,` ou `:` [vérifié].

| Option | Effet |
|---|---|
| `MC2/32-2`, `MC2/64-4`, `MC2/16-1`, `SC16` … `SC320` | type de machine |
| `inmos` | sonnerie par le **port de sous-système INMOS** du transputer racine (reset à l'adresse 0, analyse à l'adresse 4). **Obligatoire avec une B004 ou une B008.** |
| `debug` | messages détaillés |

Sans `inmos`, la sonnerie passe par le registre Parsytec à l'adresse `0xC0`, qui n'existe que sur les cartes hôtes Parsytec (BBK-PC, MTM-PC…).

**Déroulement :**
1. Allocation du lien vers le NCM et passage en mode « dumb ».
2. **Sonnerie :** reset de l'entrée USER, lecture de 15 octets, renvoi à l'identique, puis lecture du numéro de canal.
3. Envoi de la description du réseau (`PROC`, `LINK`), lecture du code de disponibilité et du code d'erreur.
4. Relecture des connexions réelles, une par processeur.

**Câblage nécessaire avec une carte INMOS** [déduit] :
- Le **reset de sous-système** de la carte hôte doit aller au ResetIn de l'entrée USER du MC2.
  - B008 : connecteur D 37 broches, notSubSystemReset **broche 33** (guide B008, tableau 1).
  - B004 : prise **Subsystem**, broches a22-26 du connecteur de bord (manuel B004 §2.3).
- Le Down de la B004 ne convient pas : il recopie le Up et réinitialise le transputer de la B004 lui-même (manuel B004 §2.2.4). Duncan utilise bien le Subsystem.
- L'Analyse n'est pas nécessaire.

**Messages utiles** (avec `debug`) : « ringing the NCM », « asserting subsystem reset », « attempting initial interaction with the NCM », « channel to NCM is *n* », « sending request code *n* », « reading back actual connections », « connecting /a link i to /b link j ».

**Erreurs :**

| Message | Cause probable |
|---|---|
| the root processor does not have a connection to the NCM | aucun lien de la racine ne mène au bloc `Configure` |
| failed to read *n* bytes of data from link *i* to the NCM | pas de réponse à la sonnerie (reset non câblé, mauvais lien) |
| failed to allocate processors, only *n* are available | trop de processeurs demandés, ou processeurs déjà pris |
| failed to configure network, fault *n* | code d'erreur du NCM (manuel NCM, annexe C, p. 170-187) |
| cannot yet cope with external links | lien externe dans le bloc `Configure` |

## 5. `pa_ra.d` : pilote de reset et de boot Parsytec

Fichier `/helios/lib/pa_ra.d`, version 1.02. Il ne touche pas lui-même le matériel : pour réinitialiser ou démarrer un processeur, il passe par un **voisin déjà démarré** (reset et boot par lien Parsytec) [vérifié].

- Dans le MC2, chaque processeur est réinitialisé par son voisin.
- Pour le premier processeur après une carte INMOS, le voisin (la carte hôte) n'a pas de reset par lien. Mais la **sonnerie du NCM réinitialise elle-même le premier processeur relié à l'entrée USER** (manuel NCM p. 132), et `startns` démarre quand même un processeur non réinitialisé, en affichant un simple avertissement [vérifié].

## 6. `rmgen` : compiler une resource map

```
rmgen <base>                      # base.rm -> base.map
rmgen -o<sortie> <entrée>         # ex. rmgen -o b008mc2.map b008mc2.rm
```

Le champ d'options d'un pilote est limité en longueur (« driver option too long ») et doit se terminer par `;`.

## 7. `startns` : démarrer le réseau

```
startns [-r] [-q] [-d[abeilmprc]] [-nons] [-nosm] [nsrc=fichier] [carte.map]
```

| Option | Effet |
|---|---|
| `-r` | réseau neuf : ne pas chercher des processeurs qui tourneraient déjà, tout démarrer (voir ci-dessous) |
| `-q` | silencieux |
| `-d…` | traces de mise au point (lettres) |
| `-nons` / `-nosm` | sans serveur réseau / sans gestionnaire de sessions |
| `nsrc=fichier` | fichier d'options du serveur réseau (défaut `/helios/etc/nsrc`) |

**Sens de `-r`.** Les docs se contredisent.
- Le livre Helios (p. 77) dit que `-r` signale un réseau « not yet booted », et qu'il est indispensable dès qu'il y a plus d'un transputer.
- Le manuel NCM (p. 112, 121) dit au contraire qu'**avec** `-r`, le réseau est supposé déjà réinitialisé.
- Dans le binaire, `-r` fait seulement sauter l'interrogation initiale des processeurs : sans `-r`, le serveur réseau vérifie d'abord lesquels tournent déjà [vérifié].
- Tous les exemples du livre, et l'`initrc` de Duncan, utilisent `-r`.

**Nombre de processeurs.** `startns` refuse plus de 20 processeurs ; `startns.64` accepte jusqu'à 64 (même programme, autre limite) [vérifié]. Pour le MC2/32 complet, lancer `startns.64`.

**Avec une carte INMOS hôte et le reset de sous-système câblé vers le MC2 :** utiliser **`-r`** [déduit]. Sans `-r`, le reset de la racine par `tram_ra.d` passerait aussi sur le fil de l'entrée USER. Le NCM le prendrait pour une sonnerie, qui déconnecte le réseau de l'utilisateur.

Mise en route automatique (`/helios/etc/initrc`) :

```
run -e /helios/bin/startns startns -r /helios/etc/b008mc2.map
# MC2 complet : run -e /helios/bin/startns.64 startns -r /helios/etc/<carte>.map
waitfor /sm
```

## 8. Outils de reset et de boot par lien

| Outil | Usage | Remarque |
|---|---|---|
| `pa_reset` | `pa_reset <lien> [lien…]` : réinitialise le voisin sur ces liens | écrit dans le registre `0xC0` : **seulement sur un processeur Parsytec** (`remote 01 pa_reset 2`) [vérifié] |
| `pa_rboot` | `pa_rboot [-l<lien>] <lien> <mon_nom> <son_nom> [modes mémoire]` : réinitialise et démarre un voisin | même remarque ; voir Application Guide p. 67-69 |
| `tr_reset` | reset INMOS par port de sous-système | appelé par `tram_ra.d` |
| `rboot` | démarre un voisin par lien | sans reset |

## 9. Surveillance

- `network show /01 /02`, `network showall`, `network info`, `network monitor 20`, `network availability`, `network owners`, `network help`.
- `remote [-d] <processeur> <commande> [args]` : lance une commande sur un autre processeur.

## 10. `ncmcfg` : configuration par ConfigIn (outil de ce dépôt)

Il passe par le mode non interactif du NCM 3.0 sur ConfigIn, sans sonnerie. Voir `tools/ncmcfg/README.md`.

```
ncmcfg [-v] [-n] [-u n] [-x] [-k] [-q] [-t ms] [-b adresse | -l lien] fichier.dsc
```

Essais, dans l'ordre :
1. `ncmcfg -v` (version du NCM) ;
2. `ncmcfg -n fichier.dsc` (plan seulement) ;
3. `ncmcfg fichier.dsc`, puis vérification avec `S` et `X` dans MTOOL.

**Helios :** à compiler sur place avec `c -o ncmcfg main.c plan.c dsc.c route.c chan.c ncm.c link_hel.c`. **DOS :** `ncmcfg.exe`.

## 11. Outils non compatibles avec Helios 1.31

- **`hconfig`** : il demande les bibliothèques `Net_Supp` et `Net_Ctrl` de Helios 1.1, d'où l'« exec format error ». Il est remplacé par `pa_c.d` (§4).
- **Outils DOS** (avec `iserver`, hors Helios) :
  - `boot_ncm.exe` : démarre le NCM ;
  - `saconfig` : envoie un `.dsc` par une entrée USER. Il ne sait sonner que par le registre Parsytec `0xC0`, donc **pas depuis une B004 ou une B008** [vérifié dans le code]. L'option `-u` (par ConfigIn) demande un NCM ≥ 4.0 ;
  - MTOOL : moniteur interactif du NCM ; écrans `S` (état), `X` (canaux), `V` (processeurs spéciaux).

## 12. Sources

- *Network Configuration Manager for MC2 and SC*, V3.0, Parsytec, 1990 : p. 16-23, 61-73, 106-141, 170-187.
- *Helios Application Guide* (1.15), Parsytec : p. 9-21, 67-72.
- *The Helios Operating System*, Perihelion, mai 1991 : p. 22, 45-46, 67-71, 77-79 (serveur réseau 1.2, pilotes, resets supplémentaires).
- *IMS B008 User Guide*, INMOS : §2.3.1, tableau 1, annexes A-B. *IMS B004 User Manual*, INMOS : §2.2.4, §2.3.
- *Cables and Connectors* (`par-cable2.pdf`), Parsytec : LNK-CONV-4, p. 22-24.
- Binaires Helios 1.31 de Duncan : textes d'aide, désassemblages (notes de portage §18.11).
