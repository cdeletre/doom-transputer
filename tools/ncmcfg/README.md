# ncmcfg : configurer le réseau d'un MultiCluster-2 par ConfigIn

`ncmcfg` lit un fichier `.dsc` Parsytec et configure en une fois le réseau d'un MC2/32 par le gestionnaire de réseau (NCM 3.0). Il passe par le lien **Config In**, en mode « non interactif » du NCM (manuel NCM p. 71-73, notes §18.1). C'est l'équivalent de ce que l'on fait à la main dans MTOOL, canal par canal, mais sans la « sonnerie » d'une entrée utilisateur, qui échoue avec `saconfig` / `hconfig` (notes §18.4).

Séquence envoyée : ouverture (`#54494E49`, le NCM renvoie sa version), remise à zéro des NCU (14, sauf `-k`), connexions (11), réservation des processeurs (17), fermeture (99). Sous DOS, l'outil ne touche au reset de la carte hôte qu'avec `-l` (relais, voir plus bas), et jamais à l'analyse.

Licence MIT (voir `LICENSE`).

## Options

```
ncmcfg [-v] [-n] [-c] [-r sortie.dsc] [-u n] [-x] [-p ponts] [-k] [-q] [-t ms] [-b adresse] [-l lien] [-j journal] [-h] [fichier.dsc]
  (sans fichier : moniteur interactif du NCM)
  -v      version du NCM seulement (aucune configuration)
  -n      afficher le plan sans rien envoyer (demande un fichier .dsc)
  -c      comparer la configuration du NCM au .dsc (lecture seule, voir plus bas)
  -r f    relire la configuration du NCM et l'écrire en .dsc (voir plus bas)
  -u n    utilisateur 1..8 (1)
  -x      garder les liens exacts du fichier (sinon renumérotation pair/impair)
  -p l    ponts câblés entre le NCU pair et le NCU impair, ex. 88-95 (voir plus bas)
  -k      pas de remise à zéro (14)
  -q      silencieux
  -t ms   délai d'attente d'une réponse (5000)
  -b adr  DOS : adresse d'E/S de la carte hôte B004/B008 (0x150)
  -j f    journal du trafic du lien (tous les modes qui ouvrent le lien)
  -h, -?  cette aide
  -l n    lien du transputer relié à ConfigIn :
            Helios : lien du transputer qui exécute ncmcfg, 0..3 (0)
            DOS : lien du transputer de la carte hôte, 1..3 ; charge un relais
            (B004 câblée pour boot_ncm -l 3 : -l 3). Sans -l, l'adaptateur
            du PC doit être relié directement à ConfigIn.
```

Codes de sortie : 0 réussite, 1 fichier, plan ou options, 2 lien ou NCM (carte absente, pas de réponse, refus, version invalide), 3 écarts trouvés par `-c`.

Le fichier `.dsc` commence par deux lignes de commentaire ; les lignes vides avant elles ne comptent pas (8 des 10 fichiers de Duncan en ont une).

**Plusieurs entrées utilisateur (ajout de `ncmcfg`, absent des outils Parsytec).** L'hôte `10000` est relié à l'entrée donnée par `-u`. Les numéros `10001` à `10008` désignent explicitement les entrées 1 à 8 (NCU 0, canaux 64 à 71), chacune avec sa ligne `PROCESSOR` et un seul lien. Exemple, une chaîne USER1 – 0 – 1 – USER2 :

```
PROCESSOR 0 10000
PROCESSOR 1 10002
...
LINK 10000 0, 0 0
LINK 1 0, 10002 0
```

Une même entrée ne peut servir deux fois (`10000` avec `-u 2` et `10002` : refusé). Avec plusieurs entrées, écrire des liens déjà compatibles (pair-pair, impair-impair, liens d'hôte pairs) et utiliser `-x` : la renumérotation automatique ne sait rendre paire qu'une liaison d'hôte par réseau et peut échouer. Avec un pont (`-p`), la liaison d'hôte restée impaire passe par le pont au lieu d'échouer. `-r` écrit la plus petite entrée relue en `10000` et les autres en `1000n`. `dsc2rm` ne relie à la racine Helios que le premier lien d'hôte du fichier. **Non vérifié sur la machine** : que le NCM accepte en opérateur une connexion sur l'entrée d'un autre utilisateur (déduit : c'est une connexion de commutateur comme une autre).

Exemples pour DOOM dans `exemples/` (notes §18.24, §18.25) : `doom3x8.dsc` (3 blocs de 8, hôte sur le nœud 0) et `doom3x10.dsc` (USER1 – 1100 – 1200 – 1300 – USER2, 3 grappes de 10, nœuds 30-31 en pont, GDS-II en 1400), chacun produit par son script `gen_*.py`. `pont8.dsc` sert à essayer les ponts entre NCU (voir plus bas).

Une version invalide (octets `0xFF`, majeure hors de 1..9) est fatale. Une version plausible autre que 3 donne seulement un avertissement.

## Moniteur interactif

`ncmcfg` sans fichier `.dsc` ouvre le moniteur du NCM (mot 13, comme `M` sous MTOOL) : l'écran du NCM, 80 × 25, est décodé puis recopié sur la console, et les touches sont transmises au NCM. Le menu du NCM s'affiche (`S` état des NCU, `U` processeurs, `X` canaux, `Q` quitter). `Q` rend le NCM à son état normal. **`F10`** quitte `ncmcfg` seul, sans `Q` : le NCM reste alors en mode interactif ; relancer `ncmcfg` puis taper `Q`. `Ctrl-C` fait de même.

**Le moniteur n'a jamais été essayé sur un vrai NCM (livraison 2) ; pour les premiers essais, continuer à vérifier dans MTOOL (`M`, jamais `L` ; `S`, pages, `Q`).**

Sous Helios, le moniteur n'existe pas (code 1).

Sans contact au bout de 3 s : « pas de contact avec le NCM », code 2. Sous DOS, sur une B004 câblée pour `boot_ncm -l 3`, il faut le relais : `ncmcfg -l 3`, ou une fois pour toutes `SET NCMCFG=-l 3`.

**Variable `NCMCFG`** : ses mots (séparés par des blancs ou des tabulations, 32 au plus, 255 caractères au plus) sont placés avant ceux de la ligne de commande, qui l'emportent. Un nom de fichier y est refusé. Vide ou faite de blancs, elle est ignorée.

**`-j fichier`** : journal du trafic du lien, une ligne par mot envoyé (`ms > mot`) et par groupe d'octets reçus (`ms < octets`), complet après `Q`, `F10` ou `Ctrl-C` ; sous DOS il est validé sur le disque à chaque touche envoyée (fonction 68h du DOS), ailleurs il est seulement vidé à chaque ligne. Le fichier du journal ne peut être ni le `.dsc` ni la sortie `-r` (code 1).

## Les essais conseillés, dans l'ordre

Sur une B004 câblée comme pour `boot_ncm -l 3`, sous DOS, après `boot_ncm` : ajouter `-l 3` à chaque commande.

Essai du moniteur : `ncmcfg -j s.txt`, puis `S`, une page, puis `Q`, et renvoyer `s.txt` (le journal contient l'écran du NCM octet par octet).

1. `ncmcfg -v` (B004 : `ncmcfg -l 3 -v`) : ouvre le mode non interactif et affiche la version. `NCM 3.0` est attendu. Rien n'est configuré. Si rien ne répond, vérifier le câble ConfigIn, que le NCM est démarré (`boot_ncm`), l'adresse `-b` et le lien `-l`.
   - Sans `-l`, sur une B004 câblée pour `boot_ncm -l 3`, l'outil répond « ouverture : erreur d'entree-sortie sur le lien » au bout de 5 s (premier essai de Duncan, 2026-12-14) : les octets partent vers le lien 0 du transputer de la carte, que personne ne lit. Rien n'est envoyé au NCM.
   - Avec `-l`, l'outil affiche d'abord « relais charge : lien 0 <-> lien 3 du transputer de la carte ». Si le NCM ne répond plus ensuite, alors qu'il répondait avant : le reset du transputer de la carte l'a peut-être réinitialisé (voir « Relais »). Relancer `boot_ncm` et le signaler.
2. `ncmcfg -n fichier.dsc` : affiche la renumérotation des liens, les connexions par NCU et les processeurs réservés, sans rien envoyer. À relire.
3. `ncmcfg fichier.dsc` : envoie la configuration. Ensuite, vérifier dans le moniteur du NCM, sous MTOOL, que les canaux sont ceux affichés à l'étape 2 :
   - lancer MTOOL et `NCM.control` comme d'habitude, puis taper **`M`** (Start NCM monitor). **Jamais `L`** : `L` recharge le NCM et efface la configuration ;
   - `S` (Show NCU status) : un écran par NCU et par niveau (lien, puis reset). Les paires `a <> b` doivent être celles des lignes `NCU 0 :` et `NCU 1 :` de l'étape 2, dans n'importe quel ordre et dans n'importe quel sens. Un `->` ou un `==` signale un problème ;
   - `U` (processeurs) : ceux de la ligne `reserves :` en `USR 1` (ou l'utilisateur de `-u`) ;
   - `X` (canaux) : les canaux des paires marqués occupés ;
   - `Q` pour quitter. Seules `S`, `U`, `V`, `X` et `Q` sont sans effet sur la configuration.
   - Charger MTOOL réinitialise le transputer de la B004 : c'est sans effet sur le NCM (constaté avec `-l 3`).

## Version DOS

L'exécutable `ncmcfg.exe` (DOS 16 bits, modèle large) est produit ici avec OpenWatcom v2 :

```
make -C tools/ncmcfg dos     # -> build/ncmcfg/ncmcfg.exe
```

`WATCOM` (défaut `~/opt/openwatcom`) désigne l'installation. Le code est compilé en C89 strict (`-za`), avertissements bloquants.

La couche C012 (`link_c012.c`, accès aux ports par `port_*`) parle au C012 de la carte hôte par scrutation (notes §18.9, guide IMS B008 tableau 7 p. 30) : données en `base+0` / `base+1`, état en `base+2` / `base+3` (bit 0). Au démarrage, elle écrit 0 dans `base+2` et `base+3` (interruptions coupées, comme `initC012`). Les délais sont mesurés avec `clock()` (pas de 55 ms). Si les deux registres d'état lisent `0xFF` (bus sans carte), l'outil s'arrête : « aucune carte a l'adresse 0x... », code 2.

### Relais (`-l`)

Sur la B004, l'adaptateur du PC (C002) n'atteint que le lien 0 du transputer de la carte (cavalier « Link », manuel B004 §1.7). Quand ConfigIn est sur un autre lien de ce transputer, `ncmcfg -l n` fait comme `boot_ncm` : il passe par ce transputer.
1. Il réinitialise le transputer de la carte (`doReset` du guide B008, annexe C : analyse à 0, reset à 1 puis à 0 ; registres `base+0x11` et `base+0x10`). Sur la B008, le C012 est réinitialisé en même temps (signal `Mod0Reset`, schéma p. 49).
2. Il lui envoie par le lien 0 un paquet de démarrage de 70 octets (`relay.c`) : deux processus qui recopient octet par octet le lien 0 vers le lien n et le lien n vers le lien 0.
3. Le protocole du NCM passe ensuite à travers ce relais, sans autre changement.

Le relais suit la convention de démarrage par lien du transputer (premier octet = longueur, code chargé à MemStart, Wptr = premier mot libre après le code, priorité basse ; annexe du jeu d'instructions et note technique 34 d'INMOS sur transputer.net). Il commence par déplacer son espace de travail (`ajw`), puis initialise les files de processus et les mots des liens, comme le programme de démarrage de la note 34. Il ne dépend ni de MemStart (T4 ou T8) ni de la taille du mot.

**Effet du reset sur le NCM :**
- **B004 : sans effet, constaté par Duncan le 2026-12-14** (`PIPE16.DSC`, les trois essais avec `-l 3`). Le port de sous-système est un verrou commandé par logiciel, qui n'est pas relié au reset de la carte (manuel B004 §2.2.4). En revanche, le **Down** recopie le reset de la carte : rien de ce qui doit survivre ne doit y être branché.
- **B008 :** un TRAM qui possède un port de sous-système doit réinitialiser ce port quand il est lui-même réinitialisé (guide B008 §2.3.1). La broche 33 du D37 suit donc le reset du slot 0. Si le reset de ConfigIn est câblé sur cette broche, `-l` effacera le NCM. Sur la B008, préférer la version Helios.

**Test sur PC :** `tests/test_relay.c` contient un petit émulateur de transputer. Il démarre le paquet comme après un reset (mémoire, files et mots de liens remplis d'octets quelconques), fait passer des octets dans les deux sens, et vérifie qu'aucun mot de descripteur n'écrase le code. Il est essayé pour les liens 1, 2, 3 et pour MemStart `#80000048` (T4) et `#80000070` (T8).

### Essai en émulateur

Sous DOSBox 0.74 (sans carte), `ncmcfg.exe -n pipe3.dsc` donne exactement la même sortie que la version simulée. `-v` y détecte l'absence de carte et sort avec le code 2.

## Version Windows

L'exécutable `ncmcfgw.exe` (programme console 32 bits pour Windows 98, NT et XP) partage avec la version DOS le code du lien C012 : seuls l'accès aux ports (`port_win.c`) et la console (`con_win.c`) changent. Il est produit avec OpenWatcom v2 :

```
make -C tools/ncmcfg win     # -> build/ncmcfg/ncmcfgw.exe
```

`port_win.c` et `con_win.c` incluent `windows.h`, que `-za` refuse : ces deux fichiers sont compilés à part, sans `-za`. Le reste est en C89 strict.

- **Windows NT, XP (2000 : déduit)** : l'accès direct aux ports est interdit. Il faut `inpout32.dll` (fonctions `Inp32` et `Out32`), à placer à côté de `ncmcfgw.exe`, et probablement des droits d'administrateur pour son pilote. Sans elle, l'outil s'arrête avec « acces aux ports impossible sans inpout32.dll ».
- **Windows 98 (95 et Me : déduit)** : accès direct aux ports (`inp`/`outp`), sans DLL ; `inpout32.dll` est utilisée si elle est présente.
- Même ligne de commande que sous DOS (`-b`, `-l`, `NCMCFG`). Le moniteur occupe les 25 premières lignes de la console ; `F10` le quitte.
- **Jamais essayée** : cette version n'a été que compilée (PE32 console), sur le PC de développement sous Linux, sans machine Windows ni carte. À essayer par Duncan.

## Vérifier avec -c

```
ncmcfg -c [-u n] [-x] [-t ms] [-j journal] fichier.dsc
```

Compare la configuration commutée du NCM au plan du `.dsc` (mêmes `-u` et `-x` qu'à l'envoi), en lecture seule. Le pilote automatique n'envoie au NCM que 13 (ouverture du moniteur), `S` (pages d'état des NCU) et `Q` (retour à l'état normal) : rien ne modifie la configuration. `Ctrl-C` : l'outil tente de quitter le moniteur du NCM (`Q`) ; sous DOS, le code de sortie n'est pas garanti. Le délai de lecture est `-t` (5000 ms par défaut). Sous Helios aussi, sans console. Incompatible avec `-n` ; sans fichier `.dsc`, l'aide s'affiche (code 1).

Codes de sortie : 0 conforme au plan, 3 différences au niveau lien (paire absente, en trop, à sens unique ou en erreur), 2 erreur de lien, pas de réponse du NCM, page d'écran non reconnue (voir le journal `-j`) ou interruption, 1 fichier, plan ou options.

Les lignes « attention : ... » concernent le niveau reset : l'attente y est déduite (manuel p. 52, à confirmer) et ces écarts ne changent pas le code de sortie.

**`-c` n'a jamais été essayé sur un vrai NCM (livraison 2) ; pour les premiers essais, continuer à vérifier dans MTOOL (`M`, jamais `L` ; `S`, pages, `Q`).** La vérification à la main sous MTOOL reste la référence : `M`, puis `S`, parcourir les pages, puis `Q`.

## Relire la configuration (-r)

```
ncmcfg -r sortie.dsc [-t ms] [-j journal]
ncmcfg -r sortie.dsc -c [-u n] [-x] fichier.dsc
```

Lit la configuration commutée du NCM par les écrans `S` du moniteur (lecture seule, même pilote automatique que `-c` : 13, `S`, `Q`) et l'écrit en `.dsc` avec les numéros physiques de processeur et de lien. Ce fichier se rejoue avec `ncmcfg -x sortie.dsc`. Le but est surtout de vérifier une configuration : on relit ce qui est réellement commuté et on le compare à l'œil, ou avec `-n -x`.

- Seules les paires `<>` du niveau lien sont écrites. Une entrée utilisateur devient `PROCESSOR 0 10000`, lien 0 ; pour un utilisateur autre que 1, un commentaire indique le `-u` à employer au rejeu.
- Ce qui ne se traduit pas (canal inconnu, paire à sens unique `->`, paire en erreur `==`, deuxième utilisateur) devient une ligne de commentaire `-- NCU ... non traduite`, et `ncmcfg` le signale sur `stderr` avec le nombre de paires. Les lignes `--` sont ignorées à la lecture (manuel NCM p. 115) ; les deux premières lignes non vides d'un `.dsc` restent des commentaires quoi qu'elles contiennent.
- Avec un `.dsc` et `-c`, le fichier est écrit puis la configuration est comparée au plan (code de sortie de `-c`). Un `.dsc` sans `-c` est refusé (code 1) ; `-r` est incompatible avec `-n`.
- La sortie est ouverte avant le lien (échec : code 1). Un fichier existant n'est remplacé qu'après une lecture réussie, et le `.dsc` lu par `-c` ne peut pas être la sortie (code 1). Si la lecture échoue, un fichier créé par `-r` est effacé et un fichier préexistant reste intact : jamais de `.dsc` tronqué. Mêmes codes de sortie 2 que `-c`. Sous Helios aussi.

**`-r` n'a jamais été essayé sur un vrai NCM (livraison 2) ; pour les premiers essais, continuer à vérifier dans MTOOL (`M`, jamais `L` ; `S`, pages, `Q`).**

## Ponts entre les NCU (-p)

```
ncmcfg -x -p 88-95 fichier.dsc
ncmcfg -c -x -p 88-95 fichier.dsc
ncmcfg -r sortie.dsc -p 88-95
```

Sur un MC2/32, les liens 0 et 2 de chaque processeur arrivent au NCU pair, les liens 1 et 3 au NCU impair : une liaison L0/L2 ↔ L1/L3 est impossible. Un **pont** est un câble entre un canal libre du NCU pair et un canal libre du NCU impair. Parsytec fait de même entre deux MC2/32 pour construire un MC2/64 (manuel NCM, fig. 1.7 p. 24 ; notes §18.32). Une liaison de parités croisées prend un pont et devient deux paires :

- sur le NCU pair : canal du lien pair `<>` canal pair du pont ;
- sur le NCU impair : canal impair du pont `<>` canal du lien impair.

Un lien d'hôte sur un lien impair passe de même (l'entrée utilisateur est sur le NCU pair). Le NCM ne sait rien de ces câbles : `ncmcfg` envoie lui-même les paires des deux NCU (commande 11). Le pilote Helios `pa_c.d`, qui demande ses liaisons au NCM, ne peut donc pas les commuter (déduit). `dsc2rm` avertit quand un `.dsc` contient une liaison pair - impair.

**Syntaxe de `-p`.** Des éléments séparés par des virgules, chacun `e[-e2][:o[-o2]]` en décimal. `e..e2` sont des canaux du NCU pair, `o..o2` les canaux du NCU impair qui leur font face, dans l'ordre ; sans `:o`, mêmes numéros. Une plage peut descendre. Exemples :

| `-p` | ponts |
|---|---|
| `88-95` | 88↔88, 89↔89 … 95↔95 (StExE4 ↔ StExO4, câble droit) |
| `88-95:95-88` | 88↔95, 89↔94 … 95↔88 (même câble, ordre retourné) |
| `88:90,89:91` | deux ponts, numéros quelconques |

Refusés (code 1) : un canal hors de 0..95 ; un canal des processeurs 0 à 31 (0 à 63, toujours câblés) ; un canal pris deux fois ; plus de 16 ponts ; un canal pris par le fichier (entrée utilisateur utilisée, ou l'un des deux canaux d'un processeur spécial présent, sur chacun des NCU). Un pont sur les canaux 64 à 71 du NCU pair (entrées utilisateur) donne un avertissement : voir les risques ci-dessous. `-p` peut aussi venir de la variable `NCMCFG`.

**Usage des ponts.**
- Avec `-x` : chaque liaison pair - impair, et chaque lien d'hôte impair, prend le pont suivant, dans l'ordre des lignes `LINK`. Plus de liaisons croisées que de ponts : refus (code 1, « plus de pont libre »).
- Sans `-x` : un fichier déjà compatible est gardé tel quel, sans pont ; sinon les liens sont renumérotés, sans pont. Un pont ne sert alors qu'à une liaison d'hôte restée impaire (plusieurs entrées utilisateur). Pour se servir des ponts, écrire les liens voulus et utiliser `-x`.
- `-n` ajoute une ligne `ponts (2 sur 8) : 0 L2 - 1 L1 par 88:88 ; ...` au plan (absente sans pont utilisé).
- `-c` : mêmes `-x` et `-p` qu'à l'envoi. Il compare les paires des deux NCU, y compris celles des ponts. **Il ne voit que les commutateurs, pas le câble** : seul un essai de la chaîne (ci-dessous) vérifie le câble.
- `-r` avec `-p` : une paire du NCU pair qui touche le canal `e` d'un pont et une paire du NCU impair qui touche son canal `o` redeviennent une seule ligne `LINK`. Ces lignes sont écrites en dernier, dans l'ordre des ponts, et l'en-tête rappelle `-- ponts entre NCU : rejouer avec -p 88:95,...` (forme développée). Le fichier se rejoue avec `-x` et ce `-p`. Une moitié de pont sans l'autre reste en commentaire (`-- pont e:o : seule la moitie du NCU n`). Sans `-p`, les paires des canaux d'un pont ne sont pas traduites.

**Câblage StExE4 ↔ StExO4 (essai prévu par Duncan, 2026-12-20).** Duncan a des connecteurs et de la nappe 64 conducteurs à paires torsadées.
- StExE4 porte les canaux 88-95 du NCU pair, StExO4 les canaux 88-95 du NCU impair (notes §17.3). Toutes deux sont libres chez Duncan : les nappes de l'extension MC2/64 ne sont pas dans le châssis (Duncan, 2026-12-16, notes §18.5). Cela fait 8 ponts : `-p 88-95`.
- **Le câble doit croiser** : chaque sortie de lien (et de reset) d'un côté va à l'entrée correspondante de l'autre. Un câble droit entre deux prises identiques mettrait les sorties face à face : rien ne passerait, et deux sorties qui se court-circuitent risquent d'en souffrir (déduit). Vérifier le câble à l'ohmmètre avant de le brancher.
- **Le brochage des prises StEx (64 broches, 8 UniLinks) n'est pas dans nos documents : à confirmer**, par exemple en suivant au testeur les fils d'un répartiteur existant (StEx → 8 HE10).
- L'ordre des canaux à l'arrivée dépend de la façon de croiser. Si le canal 88 arrive sur le 88 : `-p 88-95`. Si le câble retourne l'ordre : `-p 88-95:95-88`. Sinon, une liste `e:o`. L'essai ci-dessous le dit.
- Une liaison pontée traverse deux commutateurs C004 et un câble de plus, comme les liaisons entre les deux moitiés d'un MC2/64.

**Risques.**
- Pont sur les entrées utilisateur (canaux 64-71 du NCU pair, par exemple des nappes HE10 entre StExE1 et StExO1) : le NCM surveille le reset de ces entrées (sonnerie, notes §18.4 et §18.11.3). Un reset qui arrive par le pont passe pour une demande d'utilisateur et déconnecte le réseau. Il faut alors couper les fils de reset de ces nappes. StExE4 ↔ StExO4 n'a pas ce problème.
- **Non vérifié** : que le NCM accepte en mode non interactif des paires sur les canaux 88-95 (et 64-71 du NCU impair). S'il les refuse, l'envoi s'arrête sur un refus de la commande 11 (code 2).

**Essai : `exemples/pont8.dsc`.** C'est une chaîne hôte – 0 – 1 – … – 8 : le lien 2 de chaque nœud est relié au lien 1 du suivant. Chacune des 8 liaisons prend un pont, dans l'ordre 88 à 95.
1. `ncmcfg -n -x -p 88-95 PONT8.DSC` : le plan, 17 paires ; la ligne `ponts (8 sur 8)`.
2. `ncmcfg -x -p 88-95 PONT8.DSC` : l'envoi. Un refus (code 2) dit que le NCM n'accepte pas ces canaux.
3. `ncmcfg -c -x -p 88-95 PONT8.DSC` : « conforme au plan (17 paires sur 2 NCU) ». Dans MTOOL (`M`, puis `S`), on voit `2 <> 88` sur le NCU pair et `88 <> 16` sur l'impair.
4. Démarrer la chaîne, ou l'explorer depuis l'hôte. Si le nœud 0 trouve le nœud 1 sur son lien 2, et ainsi de suite, le câble est droit. S'il trouve le nœud 8, l'ordre est retourné : recommencer avec `-p 88-95:95-88`. Si rien ne répond, le câble ne croise pas, ou les resets ne passent pas.

## Version Helios

À compiler sur la machine, avec le compilateur C d'Helios :

```
c -o ncmcfg main.c plan.c dsc.c route.c chan.c pont.c ncm.c relay.c vscr.c tt.c journal.c intr.c verif.c path.c link_hel.c
```

La couche Helios (`link_hel.c`) suit le listing 13 du *Helios Application Guide* (p. 70-72, notes §18.7) : `LinkData`, puis `Configure` en `Link_Mode_Dumb` si besoin, puis `LinkIn` / `LinkOut` avec délai (en microsecondes). Elle refuse un lien qui porte le réseau Helios. À la fin, le lien reste en mode dumb (il est relié à ConfigIn).

Le dossier `fake_helios/` contient des en-têtes minimaux écrits ici, qui servent seulement à vérifier la syntaxe sur PC (`make check`).

## dsc2rm : du .dsc à la carte de ressources Helios

`dsc2rm` est un programme à part, qui convertit un `.dsc` en carte de ressources Helios (`.rm`) dont le bloc intérieur porte la ligne `Configure { driver; ...; pa_c.d }`. Le MC2 décrit par le `.dsc` peut alors être démarré depuis Helios.

```
dsc2rm [-h nom:lien] [-o options] [-t gabarit.rm] fichier.dsc sortie.rm
```

- `-h nom:lien` : nom du processeur racine (1 à 8 caractères alphanumériques) et son lien vers le MC2 (1 à 3). Défaut `00:3`. Le lien 0 est refusé : il va au serveur d'E/S.
- `-o options` : options de `pa_c.d`. Défaut `inmos MC2/32-2`.
- `-t gabarit.rm` : carte existante, recopiée telle quelle (octet pour octet) sauf la ligne qui, sans blancs, vaut `#NCMCFG` : elle est remplacée par le bloc, de `\t{` à `\t}`. Il faut exactement une telle ligne (sinon erreur). Sans gabarit, une carte minimale est écrite.
- Les processeurs du MC2 s'appellent `01`, `02`... dans l'ordre des lignes `PROCESSOR` ; un processeur spécial (1100 à 1800) porte son numéro logique. Le premier processeur relié à l'hôte 10000 est celui que la racine doit déclarer (`~01` par défaut) : la racine reçoit `~01` sur son lien, et ce processeur reçoit `~<racine>` sur son lien vers l'hôte. Avec un gabarit, `dsc2rm` rappelle sur `stderr` ce que la racine doit déclarer, et avertit si `~01` n'apparaît nulle part dans le gabarit.
- Une liaison pair - impair (ou un lien d'hôte impair) du `.dsc` donne un avertissement : `pa_c.d` ne sait pas la commuter, seul `ncmcfg -x -p` le peut (voir les ponts). La carte est écrite quand même.
- Le fichier est écrit en CRLF, sur toutes les plateformes. Un `.dsc` écrit par `ncmcfg -r` est accepté. Codes de sortie : 0 ou 1.

Lien avec `tools/helios-rm/b008mc2.rm` : cette carte est celle d'un essai de `pa_c.d` depuis une B008. Pour la générer, remplacer dans `b008mc2.rm` les lignes intérieures `Reset`, `Configure` et `processor 01` à `04` (le bloc `\t{` ... `\t}` qui suit `processor IO`) par une seule ligne `#NCMCFG`, et passer ce fichier avec `-t`. Le bloc produit pour le `.dsc` à 4 nœuds est celui de `b008mc2.rm`, aux lignes de commentaire près (avec `-o "debug inmos MC2/32-2"` pour la ligne `Configure` de cette carte).

Exécutables : `dsc2rm.exe` (DOS) et `dsc2rmw.exe` (Windows), dans `build/ncmcfg/` (`make dos`, `make win`). Ils ont été construits mais jamais lancés, ni sous DOS ni sous Windows. Le gabarit est lu en deux passes, sans tampon ni limite de taille ; tout est vérifié avant d'ouvrir la sortie, donc un échec de validation ne touche pas à une carte existante. La sortie ne peut être ni le gabarit ni le `.dsc` (code 1) ; un fichier de sortie préexistant n'est jamais effacé par `dsc2rm` (seul un fichier qu'il a créé l'est, après un échec d'écriture).

Sous Helios : `c -o dsc2rm dsc2rm.c rm.c dsc.c path.c`.

## Tests sur PC

```
make -C tools/ncmcfg check   # tests du coeur, faux NCM, syntaxe Helios, exes DOS et Windows si OpenWatcom est là
```

## Points non vérifiés

- **Table de canaux** (`chan.c`) : déduite du manuel NCM (p. 128, 133), jamais comparée à une configuration réelle. L'essai 3 (`S` / `X`) la tranche.
- **GDS-II et processeurs spéciaux** (1100-1800) : la table de la p. 128 est en désaccord avec notes §17.3. On suit §18.5.
- **Code 22** du protocole : non utilisé ; seul le code 17 réserve les processeurs.
- Valeur de retour de `LinkIn` / `LinkOut` (0 = réussite) : déduite du listing 13, à confirmer sous Helios.
- Relais (`-l 3`) : confirmé par Duncan le 2026-12-14 sur sa B004 (notes §18.16). Les liens 1 et 2 n'ont pas été essayés ; l'émulateur de `tests/test_relay.c` suit la convention de démarrage publiée par INMOS, mais pas le détail du matériel des liens.
- Moniteur, `-c` et `-r` (livraison 2) : premier journal réel de Duncan le 2026-12-16 (notes §18.23 ; les journaux réels restent hors du dépôt, et `tests/test_main.sh` les rejoue s'ils sont dans `NCMCFG_JOURNAUX`). Il a montré deux écarts, corrigés depuis :
  - l'en-tête de page s'écrit `N C U  0   link board.` (lettres espacées ; `reset board.` pour le niveau reset) : la livraison 2 ne le reconnaissait pas (« page d'ecran non reconnue ») ;
  - toute touche fait passer à la page suivante, et la touche de la dernière page est prise comme commande du menu : `-c` et `-r` envoient donc `Q` sur chaque page, et le `Q` de la dernière (page 4) fait quitter le moniteur.
  - Une page sans connexion affiche `No connections.`.
  - Deuxième essai du même jour (livraison 2.1) : envoi accepté, puis `-c` « conforme au plan (5 paires sur 2 NCU) » ; pages liens et reset identiques.
  - Reste à voir : si le menu du NCM répond à 13 après une sortie par `F10`.
- Ponts (`-p`, 2026-12-20) : vérifiés en simulation seulement (faux NCM). Ni le câble StExE4 ↔ StExO4, ni l'acceptation par le NCM de paires sur les canaux 88-95, ni le passage des resets n'ont été essayés.
- Bits 1-7 des registres d'état du C012 : non documentés ; la détection « carte absente » suppose qu'ils lisent 0 sur une vraie carte.
- Sous Helios, délai et erreur de `LinkIn` ne se distinguent pas : en cas de « pas de reponse » douteux, réessayer avec un `-t` plus grand.

## Sources

- *MultiCluster-2 Network Configuration Manager* (Parsytec), p. 16-23, 69-73, 128-141 : notes §18.1-18.6.
- *Helios Application Guide* (Helios 1.15), p. 70-72 : notes §18.7 ; en-têtes `link.h`, `config.h`, `helios.h` d'Helios.
- *IMS B008 User Guide and Reference Manual*, tableau 7 p. 30, annexe C p. 32-33 : notes §18.9 ; schéma p. 49 (reset du C012).
- *IMS B004 user manual*, §1.7 (cavalier Link) et §2.2.4 (verrou de sous-système).
- INMOS, note technique 34 et annexe du jeu d'instructions (transputer.net) : démarrage par lien.
