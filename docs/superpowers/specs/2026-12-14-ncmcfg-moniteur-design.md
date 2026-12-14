# ncmcfg 2 : moniteur interactif, vérification, Windows et `dsc2rm` — conception

Date : 2026-12-14. Statut : choix approuvés par l'utilisateur (« oui, on garde par contre la version ncmcfg de côté »), document en attente d'approbation.
Demandes de Duncan, relayées le 2026-12-14. Sources : notes de portage §17.2, §18.1, §18.16 ; manuel *Network Configuration Manager V3.0* (`~/ref/manuels/par-ncm.pdf`) ; guide TDS d'INMOS, partie 2 (`~/ref/manuels/inmos-tds-276-02-otdsug2.pdf`) ; `docs/manuel-outils-MC2-helios131.md` §3 ; `tools/helios-rm/b008mc2.rm`.

## Intention

`ncmcfg` 1.0 configure le réseau du MC2/32 par ConfigIn, depuis un `.dsc`. Duncan l'a essayé avec succès sur la B004 (`-l 3`, `PIPE16.DSC`). Il demande maintenant :

1. Que `ncmcfg` lancé **sans argument** ouvre le **moniteur interactif du NCM**, comme `M` dans `NCM.control` sous MTOOL. Le but est de ne plus avoir besoin de MTOOL au quotidien.
2. De **vérifier** ce que le NCM a réellement commuté, sans comparer les écrans à la main. Le `.dsc` relu sert « surtout à vérifier ».
3. Que `ncmcfg` puisse être compilé **pour Windows 98, NT et XP**, en plus de DOS et Helios.
4. Un utilitaire qui convertit un `.dsc` en **resource map Helios (`.rm`)** en gardant le bloc `Configure`. Helios configure alors lui-même le réseau avec `pa_c.d`.

## Version 1.0 mise de côté

- L'étiquette git locale `ncmcfg-1.0` (sur `2c244fe`) marque la version essayée par Duncan, plus le correctif des lignes vides des `.dsc`. Une copie de l'exécutable et de son README est dans `~/sharing/ncmcfg-1.0.exe` et `ncmcfg-1.0-README.md`.
- Le travail se fait sur une branche. `main` reste à la version 1.0 jusqu'à ce que Duncan valide la nouvelle.
- **Tout ce que fait la version 1.0 avec un fichier `.dsc` ou `-v` reste identique** : options, sorties, codes de sortie. Seuls deux comportements changent :
  - sans fichier, l'outil ouvre le moniteur au lieu d'afficher l'aide ;
  - l'aide s'affiche avec `-h` (ou `-?`).

## Buts

1. **Moniteur** : `ncmcfg [-b adr] [-l n] [-j journal]`, sans fichier. C'est un terminal transparent : les touches partent vers le NCM, et ses écrans s'affichent.
2. **Vérification** : `ncmcfg -c fichier.dsc` pilote seul le moniteur et lit les écrans `S`. Il compare les paires de canaux commutées au plan du fichier, puis affiche les différences.
3. **Relecture** : `ncmcfg -r sortie.dsc` écrit, dans un `.dsc`, ce que le NCM a commuté. Peut s'ajouter à `-c`.
4. **Journal** : `-j fichier` enregistre tout ce qui passe sur le lien, en texte, en mode moniteur comme avec `-c` ou `-r`. La première capture réelle d'un écran `S` servira à ajuster la lecture.
5. **Options par défaut** : la variable d'environnement `NCMCFG` (ex. `SET NCMCFG=-l 3`) est lue avant la ligne de commande. `ncmcfg` tout seul suffit alors sur la B004.
6. **Windows** : un exécutable console 32 bits `ncmcfgw.exe` (OpenWatcom, cible `nt`), compilé à chaque `make check-ncmcfg`. Il fait tout ce que fait la version DOS.
7. **`dsc2rm`** : `dsc2rm [-h nom:lien] [-o options] [-t gabarit.rm] fichier.dsc sortie.rm`. Il est compilé pour PC, DOS, Windows, et Helios (commande fournie à Duncan).

## Hors champ

- Le chargement du NCM (`L` de `NCM.control`) : `boot_ncm` le fait déjà. Sur la B004, il faudrait en plus piloter depuis le relais le reset de ConfigIn.
- Le moniteur sous Helios : il viendra plus tard. Sous Helios, `-c` et `-r` marchent quand même, car ils n'affichent rien à l'écran.
- La lecture des écrans `U`, `V`, `X` (processeurs réservés, usage des canaux).
- Un essai sous Windows : il n'y a ici ni Windows ni carte. Seule la compilation est vérifiée.
- Python : il n'y en a pas sur les machines de Duncan.

## Anti-buts

- **`-c` et `-r` ne doivent jamais modifier l'état du NCM.** Le pilote automatique n'envoie que des touches d'une liste blanche : `13` (ouverture), `S` (afficher, et page suivante) et `Q` (quitter). Les touches `C`, `D`, `R`, `N`, `A`, `F`, `Z`, `Y`, `B`, `G`, `O` et `P` modifient l'état (manuel p. 47, 51-59).
- **Ne jamais bloquer.** Toute attente a un délai. En mode moniteur, `F10` quitte localement, même si le NCM ne répond plus.
- Ne rien changer au comportement 1.0 avec un `.dsc` (voir plus haut).
- Sous DOS, ne demander ni `ANSI.SYS` ni aucun autre pilote.
- Ne pas présenter comme vérifié ce qui est déduit. Les attentes sur le niveau reset et le format de l'écran `S` sont marquées comme déduites jusqu'à la première capture.

## Faits sur lesquels on s'appuie

- **Mode interactif** (manuel NCM p. 71) :
  - on l'ouvre en envoyant l'entier 13 sur 32 bits ;
  - le NCM produit tous les menus ;
  - chaque touche part en entier de 32 bits petit-boutiste (notes §17.2) ;
  - le mode se termine quand le NCM envoie l'octet 15 (`tt.terminate`) ;
  - on peut changer de mode (interactif ↔ non interactif) une fois le protocole en cours terminé.
- **Protocole d'écran** : c'est le protocole `SS` d'INMOS (« the same as the inmos TDS screen stream protocol ») du guide TDS, annexe C.2 p. 183 (`streamio.inc`). Chaque message est un octet de tag, suivi de ses arguments. Les entiers sont sur 32 bits, petit-boutistes.

  | Tag | Nom | Arguments |
  |---|---|---|
  | 0 | reset | — |
  | 1, 2, 3, 4 | up, down, left, right | — |
  | 5 | goto | x, y (INT32 chacun ; origine (0,0) en haut à gauche) |
  | 6 | ins.char | 1 octet |
  | 7 | del.char | — |
  | 8 | out.string | longueur (INT32), puis les octets |
  | 9, 10 | clear.eol, clear.eos | — |
  | 11, 12 | ins.line, del.line | — |
  | 13 | beep | — |
  | 14 | spare | — |
  | 15 | terminate | — (fin du mode interactif) |
  | 16, 17 | help, initialise | — |
  | 18 | out.byte | 1 octet |
  | 19 | out.int | INT32 (affiché en décimal) |
  | 20 à 24 | key.raw, key.cooked, release, claim, endstream | — |
  | 25 | set.poll | INT32 |

  - Cette table correspond exactement à ce que décode `NCMCTRLM.CEX` (notes §17.2) : tags sans argument 0-4, 7, 9-13, 16, 20-22 ; 5 avec 2 entiers ; 8 avec une chaîne ; 18 avec un octet ; 19 avec un entier ; 15 pour la fin.
  - L'origine de `goto` vient de `ss.goto.xy` (bibliothèque streamio d'INMOS).
- **Commandes du moniteur** : `S`, `U`, `V`, `X` lisent sans rien changer (p. 53-56). Chaque NCU et chaque niveau (lien, reset) a son propre écran `S`. Ils sont rangés par numéro physique de NCU (p. 53).
- **Format de l'écran `S`**, d'après l'exemple de la fig. 2.4 p. 54 :
  - un en-tête `NCU 0 link board` ;
  - des paires `12 <> 34` (bidirectionnel), `12 -> 34` (sens unique) et `12 == xx` (erreur) ;
  - une légende de trois lignes qui contiennent le mot `channel` ;
  - `Hit any key` en bas.
  - Le texte exact du niveau reset n'est pas connu.
- **Resource maps** :
  - forme et règles dans `docs/manuel-outils-MC2-helios131.md` §3 ;
  - exemple réel : `tools/helios-rm/b008mc2.rm` ;
  - dans le bloc `Configure`, les liens sont **logiques**, et c'est `pa_c.d` qui relit les vrais numéros ;
  - `pa_c.d` numérote les processeurs 1, 2, 3… dans l'ordre d'écriture. Les processeurs spéciaux portent un nom de 4 caractères finissant par `00` (`1100` … `1800`).

## Approches (choisies le 2026-12-14)

| Question | Retenu | Écarté, et pourquoi |
|---|---|---|
| Mode interactif | **Terminal transparent** : le NCM produit les menus ; `-c` pilote ce même moniteur | Refaire les menus dans `ncmcfg` avec le mode non interactif : ce mode ne sait rien lire (pas de `S`, `U`, `X`) |
| Affichage | **Une petite couche console par système** (DOS, Windows ; un écran virtuel pour les tests) | Codes ANSI partout : `ANSI.SYS` nécessaire sous DOS ; les consoles NT et XP ne les comprennent pas |
| Convertisseur | **Programme C89 `dsc2rm`** qui reprend la lecture des `.dsc` de `ncmcfg` | Python : absent des machines de Duncan |
| Liens de la `.rm` | **Liens logiques du `.dsc`, avec un bloc `Configure`** (demande de Duncan) | Carte figée avec les liens physiques de `ncmcfg` : pas demandée |

## Architecture

Le cœur reste en C89 strict, sans hypothèse sur le signe de `char`. Les nouveaux modules :

- **Écran virtuel** (`vscr`) : 80 × 25 caractères, plus le curseur. Il marque les lignes modifiées. Il gère le retour chariot (13), le saut de ligne (10, avec défilement en bas), le retour arrière (8) et la tabulation (9) dans les chaînes.
- **Décodeur du flux d'écran** (`tt`) : une machine à états qu'on nourrit octet par octet, pour supporter les coupures de lecture au milieu d'un message.
  - Il applique la table ci-dessus à l'écran virtuel.
  - Il signale `beep` et `terminate`.
  - Un tag inconnu (au-delà de 25) est compté et signalé. Le décodeur se resynchronise sur l'octet suivant.
- **Moniteur** (`moni`) : la boucle du terminal.
  - Il interroge le lien sans bloquer et passe ses octets au décodeur, puis recopie les lignes modifiées sur la console.
  - Il interroge le clavier et envoie chaque touche en entier de 32 bits.
  - `F10` et `Ctrl-C` (intercepté par `signal(SIGINT)`, C89) quittent localement.
  - Touches envoyées : les caractères 32 à 126, Entrée (13), retour arrière (8) et Échap (27). Les autres touches de contrôle et les touches étendues (flèches, touches de fonction sauf `F10`) ne sont pas envoyées. *(Choix du concepteur.)*
- **Vérification** (`verif`) :
  - le pilote automatique, avec sa liste blanche de touches ;
  - la lecture des écrans `S` en paires, par NCU et par niveau ;
  - la comparaison au plan (`ncm_plan` de `plan.c`) ;
  - l'écriture du `.dsc` relu, avec la table de canaux inverse tirée de `chan.c`.
- **Journal** (`journal`) : l'écriture, et la relecture dans la version simulée.
- **Couche console** (`con.h`) :
  - `con_dos.c` : BIOS ou mémoire vidéo, au choix du constructeur, mais sans `ANSI.SYS` ;
  - `con_win.c` : API console Win32 ;
  - `con_sim.c` : pour les tests, rien ou une copie de l'écran virtuel.
- **Accès aux ports du C012** : `link_dos.c` passe par `port_in()` / `port_out()`. Il sert alors aux versions DOS et Windows, relais compris.
  - `port_dos.c` : `inp` / `outp`.
  - `port_win.c` : d'abord `inpout32.dll` s'il est présent (`LoadLibrary`, fonctions `Inp32` / `Out32`). Sinon, sous Windows 9x, accès direct aux ports. Sinon (NT, XP), un message explique d'installer `inpout32.dll` à côté de l'exe, puis l'outil sort avec le code 2.
- **Exigence sur les couches de lien** : `in(l, b, 1, 0)` rend -2 **tout de suite** si aucun octet n'attend. Sous DOS aujourd'hui, une attente de 0 ms peut durer un tic de `clock()` (55 ms) : à corriger.
- **Faux NCM** (`fakencm`), étendu d'un mode interactif :
  - `13` reçu : il envoie un écran de menu qui contient `Enter command` ;
  - `S` reçu : il envoie une page par NCU et par niveau, au format de la fig. 2.4, construite à partir des connexions qu'il a reçues. Chaque page se termine par `Hit any key` ; après la dernière, il renvoie le menu ;
  - `Q` reçu : il envoie le tag 15.
  - Les tests peuvent lui injecter une paire `->`, une paire `==` et une différence entre niveaux.
- **`main.c`** :
  - lecture de `NCMCFG`, puis des options `-h`, `-c`, `-r`, `-j` ;
  - choix du mode : sans fichier ni `-v`, `-c` ou `-r`, c'est le moniteur ;
  - dans la version simulée seulement, une option qui rejoue un journal.
- **`dsc2rm.c`** : un programme à part, qui n'utilise que `dsc.c`.

## Comportements détaillés

### Moniteur (sans fichier)

1. Ouverture du lien (et du relais avec `-l`), comme aujourd'hui.
2. Envoi de 13.
   - Si rien n'arrive en 3 s : « pas de contact avec le NCM ». Le message ajoute le conseil `-l` / `NCMCFG` si `-l` n'est pas donné, et l'outil sort avec le code 2.
3. Boucle jusqu'au tag 15 (sortie 0), ou jusqu'à `F10` ou `Ctrl-C` (sortie 0, avec le message « moniteur quitté sans Q : le NCM reste en mode interactif ; relancer ncmcfg puis Q »).
4. À la sortie : curseur sous l'écran, console rendue dans son état normal.

### Vérification `-c fichier.dsc`

1. Lire le `.dsc` et construire le plan, comme avec `-n` (mêmes options `-u`, `-x`).
2. Ouvrir le lien, envoyer 13, attendre `Enter command` à l'écran (délai `-t`, 5 s par défaut).
3. Envoyer `S`. À chaque `Hit any key` suivi d'un silence de 300 ms : copier l'écran, lire la page, puis envoyer `S` pour passer à la suivante (`S` ne change rien, que ce soit dans un écran de pages ou au menu). Quand le menu (`Enter command`) revient, la lecture est finie.
4. Envoyer `Q`, attendre le tag 15.
5. Lecture d'une page :
   - l'en-tête donne le NCU (`NCU` suivi d'un nombre) et le niveau (`link` ou `reset`) ;
   - les lignes qui contiennent `channel` (la légende) sont ignorées ;
   - chaque `a <> b`, `a -> b` et `a == x` est relevé ;
   - une page sans en-tête reconnu produit « page d'écran non reconnue, voir le journal » et le code 2.
6. Comparaison (paires non orientées, par NCU). *Choix du concepteur :*
   - ce qu'on attend est **exactement** la liste des connexions que `ncmcfg` enverrait par le code 11 (`ncm_plan.conn`), y compris les canaux des entrées utilisateur et des processeurs spéciaux ;
   - toute autre paire présente dans le NCM (reste d'une session précédente, autre utilisateur) est une paire en trop.
   - **niveau lien** : paires du plan absentes, paires en trop, paires `->` et `==`. Toute différence donne le **code de sortie 3** ;
   - **niveau reset** : mêmes contrôles, mais affichés comme « attention », sans changer le code de sortie, car l'attente est déduite (manuel p. 52).
7. Sortie : la liste des différences, ou « configuration conforme au plan (n paires sur m NCU) ».
8. Sur une erreur au milieu de `-c` ou `-r` (délai, page non reconnue, `Ctrl-C`), l'outil tente quand même de sortir proprement. Il envoie `Q` et attend le tag 15 pendant 1 s au plus, puis sort avec le code 2. Ainsi, le NCM ne reste pas en mode interactif. *(Choix du concepteur.)*

### Relecture `-r sortie.dsc`

- Mêmes étapes 2 à 5 que `-c`, sans plan nécessaire.
- Le fichier écrit :
  - deux lignes de commentaire (« relu du NCM par ncmcfg », date si disponible) ;
  - une ligne `PROCESSOR n n` par processeur relié ;
  - une ligne `LINK` par paire du niveau lien, avec les liens physiques (table de canaux inverse) ;
  - les canaux d'entrée utilisateur (64-71) deviennent l'hôte 10000, les canaux des processeurs spéciaux deviennent 1100-1800 ;
  - une paire qu'on ne sait pas traduire est écrite en commentaire `--`, avec un avertissement.
- `ncmcfg -x sortie.dsc` doit redonner les mêmes paires (testé).

### Journal `-j fichier`

Un fichier texte, une ligne par événement, que la version simulée sait relire. Chaque ligne commence par le temps écoulé depuis l'ouverture, en millisecondes (précision de `clock()`) :
```
1520 > 13              touche ou mot envoye (decimal)
1580 < 05 00 00 00 ... octets recus (hexadecimal, 16 au plus par ligne)
```
**Relecture** *(choix du concepteur)* : le temps sert seulement à la lecture humaine.
- Le faux lien rend les octets reçus jusqu'à la prochaine ligne `>`.
- Ensuite, il répond « délai écoulé » (le silence) jusqu'à ce que le programme envoie un mot.
- Ce mot doit être celui du journal. Sinon, la relecture s'arrête sur « divergence avec le journal ».

C'est bien ce qui se passe en vrai : après `Hit any key` ou le menu, le NCM se tait jusqu'à la prochaine touche.

### Variable `NCMCFG`

- Ses mots, séparés par des blancs, sont lus comme des options placées avant celles de la ligne de commande. La ligne de commande l'emporte donc.
- Un nom de fichier dans `NCMCFG` est refusé (code 1).

### Windows

- `ncmcfgw.exe`, console 32 bits : `wcl386 -bt=nt`, mêmes avertissements bloquants que la version DOS.
- Options et comportements identiques à la version DOS (`-b`, `-l`, relais compris).
- Clavier : `kbhit` / `getch`, avec `F10` comme sous DOS.

### `dsc2rm`

- Il lit le `.dsc` avec `dsc.c` et ses contrôles.
  - Il exige exactement une liaison avec l'hôte 10000.
  - Il refuse `-h x:0`, car le lien 0 de la racine va au serveur d'E/S.
  - `-h` est facultatif ; il vaut `00:3` par défaut, comme dans `b008mc2.rm`. *(Choix du concepteur.)*
- Un `.dsc` relu par `-r` (liens physiques) est accepté. Ses liens respectent déjà la règle pair/impair, et `pa_c.d` les renumérote de toute façon : la structure du réseau est la même.
- Noms des processeurs :
  - processeurs du MC2 : `01`, `02`… dans l'ordre des lignes `PROCESSOR` (hors hôte), donc les numéros `pa_c.d` 1, 2, 3… ;
  - processeurs spéciaux : leur numéro (`1100` … `1800`).
  - Un commentaire `#` rappelle le numéro logique du `.dsc`. Le numéro interne (premier nombre de `PROCESSOR`) n'est pas utilisé.
- Liens : les liens logiques du `.dsc`.
  - Le processeur relié à l'hôte 10000 dans le `.dsc` reçoit `~<racine>` sur son lien, quel que soit son rang.
  - La racine reçoit ce même processeur sur le lien de `-h`. *(Choix du concepteur : on suit le `.dsc`.)*
- Bloc généré :
  ```
  	{
  		Reset     { driver; ; pa_ra.d }
  		Configure { driver; <options>; pa_c.d }
  		processor 01	{ ~00, ~02, , ; }
  		...
  	}
  ```
  `<options>` vaut par défaut `inmos MC2/32-2` ; `-o` le remplace.
- **Sans `-t`**, carte complète minimale, sur le modèle de `b008mc2.rm` :
  ```
  network /Cluster {
  	reset { driver; ~00; tram_ra.d }
  	processor 00	{ ~IO, , , ~<processeur relié à l'hôte>; }
  	processor IO	{ ~00 ; IO; }
  	<bloc généré>
  }
  ```
- **Avec `-t gabarit.rm`**, le gabarit est recopié tel quel, et l'unique ligne `#NCMCFG` est remplacée par le bloc généré. Un gabarit sans marque, ou avec deux marques, est refusé (code 1). *Choix du concepteur :*
  - le nom de la racine vient de `-h` (`00` par défaut) ; le numéro de lien de `-h` n'est pas utilisé, car le gabarit déclare déjà les liens de la racine ;
  - `dsc2rm` affiche ce que la racine doit déclarer (ex. « la racine 00 doit declarer ~01 vers le MC2 »). Il avertit si le texte `~01` n'apparaît nulle part dans le gabarit.
- Fins de ligne CRLF sur toutes les plateformes (comme `b008mc2.rm`).
- Codes de sortie : 0 réussite, 1 fichier ou options.

## Codes de sortie de `ncmcfg`

| Code | Sens |
|---|---|
| 0 | réussite (configuration envoyée, moniteur quitté, configuration conforme) |
| 1 | fichier, plan ou options |
| 2 | lien ou NCM (carte absente, pas de contact, page d'écran non reconnue…) |
| 3 | `-c` : différences au niveau lien (nouveau) |

## Tests (sur PC, `make check-ncmcfg`)

- **Décodeur** : chaque tag de la table, messages coupés à n'importe quel octet, tag inconnu, chaînes avec CR/LF, défilement.
- **Moniteur** : avec le faux NCM et une console simulée (clavier scripté), il ouvre, affiche le menu, envoie `S` et quitte sur `Q`. `F10` quitte sans attendre.
- **Vérification** :
  - conforme ;
  - paire manquante ;
  - paire en trop ;
  - `->` et `==` ;
  - différence au seul niveau reset (attention, code 0) ;
  - page non reconnue (code 2) ;
  - NCM muet (code 2) ;
  - la liste blanche : le faux NCM compte toute touche hors liste comme un écart ;
  - une erreur au milieu de la lecture envoie quand même `Q` ;
  - des paires laissées par une session précédente sont signalées en trop (code 3).
- **Relecture** : aller-retour `.dsc` → plan → faux NCM → `-r` → `-x` → mêmes paires, pour `PIPE16`, un anneau et un `.dsc` avec processeur spécial.
- **Journal** : écrit puis rejoué, il donne le même résultat. Un mot envoyé différent de celui du journal est signalé comme divergence. **Le premier journal réel de Duncan devient un test.**
- **`NCMCFG`** : options par défaut, priorité de la ligne de commande, fichier refusé.
- **Non-régression 1.0** : tous les tests actuels passent sans changement, sauf l'appel sans argument.
- **`dsc2rm`** :
  - un `.dsc` dont l'hôte est relié au troisième processeur : la racine pointe bien vers celui-là ;
  - le bloc à 4 nœuds de `b008mc2.rm` régénéré depuis un `.dsc` équivalent est identique au texte attendu ;
  - pour `PIPE16`, chaque lien est déclaré des deux côtés ;
  - gabarit avec 0, 1 et 2 marques ; avertissement si le gabarit ne mentionne pas le processeur relié à l'hôte ;
  - CRLF ;
  - `-h x:0` refusé.
- **Compilation** :
  - gcc et clang en `-std=c89 -pedantic -Werror` ;
  - syntaxe Helios (`fake_helios`) pour `ncmcfg` et `dsc2rm` ;
  - exe DOS et exe Windows produits sans avertissement (OpenWatcom), plus `dsc2rm.exe` DOS.

## Livraison, dans l'ordre

Chaque étape passe `make check-ncmcfg`, puis va dans `~/sharing` pour que Duncan l'essaie. La version 1.0 y reste sous le nom `ncmcfg-1.0.exe`.
1. **Moniteur** : `NCMCFG`, `-h`, `-j`, couche ports, exe Windows. À essayer par Duncan : `ncmcfg -j s.txt`, puis `S`, une page, et `Q`. Il nous renvoie `s.txt`.
2. **`-c` et `-r`**, ajustés sur ce journal, qui devient un test.
3. **`dsc2rm`**.

## Laissé au constructeur

- Sous DOS : affichage par le BIOS ou par la mémoire vidéo.
- Les noms internes, et le découpage des fichiers au-delà de ce qui est fixé ici.
- Les messages, en français sans accents (comme aujourd'hui, pour la console DOS).

## Points non vérifiés (à lever avec le premier journal)

- Le texte exact des écrans `S` : en-tête du niveau reset, légende, `Hit any key`, et la touche qui fait passer à la page suivante.
- La casse attendue par le menu (`S` ou `s`).
- Le code des touches non ASCII (retour arrière : 8 ou 127 ?).
- Le niveau reset doit avoir les mêmes paires que le niveau lien [déduit, p. 52].
- Le fonctionnement sous Windows 98 du code produit par OpenWatcom 2, et `inpout32.dll` sous NT et XP.
- L'ordre de numérotation des processeurs par `pa_c.d` [déduit du désassemblage].
