# pspy : ispy et mtest pour DOS, avec un mode Parsytec

Pour Duncan. Dernière mise à jour : 2026-12-19 (option `/t`). Le programme est écrit et passe ses tests sur un faux MC2 sous Linux. **Il n'a jamais tourné sur le vrai matériel.** Ce fichier dit quoi essayer et quoi renvoyer.

## À quoi ça sert

`pspy.exe` est l'`ispy` de philpem (version 3.25, `VERSION_NUMBER` de son `check.c` au commit `1775a3c`), compilé pour DOS, avec trois ajouts. Il s'annonce `pspy 1.0 (December 2026)` ; la date amont de la 3.25 est « January 2016 ».

- **Le mode `/pa`.** Sur le MultiCluster-2, `ispy` ne marche qu'au premier appel après une configuration du NCM. Ensuite, seul le premier nœud répond. Notre explication (déduite, notes §18.23) : les nœuds suivants font encore tourner le routeur de l'appel précédent. Avec `/pa`, `pspy` remet à zéro ces nœuds par leur registre Parsytec `0xC0` et trouve le réseau à chaque appel, sans repasser par le NCM.
- **Une lettre en fin de ligne** (`p`, `i` ou `-`) qui dit si ce reset a marché.
- **`/d`** qui compare le réseau trouvé à un fichier `.dsc`.
- **`/t`** qui teste une plage d'adresses d'un nœud, par exemple les 2 Mo de VRAM d'une TIP-VPU, qu'`ispy` et `mtest` ne voient pas.

`mtest.exe` est le `mtest` du même dépôt (version 3.22), recompilé. Il lit la sortie de `pspy` comme celle d'`ispy`. Le `MTEST.EXE` du kit de geekdot devrait la lire aussi : c'est **déduit** des sources 3.23 de wotug (même `lex()`), la version exacte du `MTEST.EXE` du kit n'est pas connue.

Le lien vers le réseau est celui d'`ispy` sous DOS : le C012 de la B004 par ports d'E/S, à l'adresse `#150` par défaut. La variable `TRANSPUTER` (`#hex` ou `hex`) ou l'option `/l` la changent, comme avant.

## Options

Sous DOS, `pspy` accepte `-` et `/` comme préfixe d'option. L'aide imprime `-`. Les exemples ci-dessous utilisent `/`. **`mtest` n'accepte que `-`**, même sous DOS (`SWITCHAR` de `mtest.c`) : `mtest -q`, pas `mtest /q`.

Options d'ispy, inchangées (aucune ne change de sens) :

| Option | Effet |
|---|---|
| `/n` | ne remet pas la racine à zéro (par défaut, la racine, le T800 de la B004, est remise à zéro par le C012 à chaque appel) |
| `/r` | remet à zéro le sous-système de la racine (port de sous-système de la B004). Sur le montage de Duncan, ce fil arrive sur le reset de USER 1 (réponse de Duncan, notes §18.23) ; il remet donc à zéro le premier nœud du MC2, par la paire du niveau reset du NCM qui relie USER 1 à ce nœud (**déduit**, notes §18.23) |
| `/c4`, `/cl`, `/cr`, `/cs` | lecture, lecture longue, reset, réglage des C004 |
| `/l <nom>` | lien à utiliser |
| `/f <fichier>` | modèle de réseau lu dans ce fichier |
| `/p` | modèle de réseau lu sur l'entrée standard |
| `/x` | ignore tout modèle |
| `/m <fichier>` | accepté, sans effet : le nom est lu puis jamais utilisé (déjà ainsi dans ispy 3.23 et chez philpem) |
| `/i` | informations : le détail de l'exploration |
| `/h`, `/?` | aide |

Options ajoutées :

| Option | Effet |
|---|---|
| `/pa` | mode Parsytec. Reconnu en entier, majuscules ou minuscules (`/PA`). `/p` seul garde son sens ; `/p` suivi d'autre chose que `a` affiche l'aide. |
| `/d <fichier.dsc>` | compare le réseau trouvé à ce plan, après l'exploration |
| `/u <n>` | entrée utilisateur du plan, de 1 à 8 (1 par défaut). Sert seulement avec `/d`. |
| `/e` | garde les liens du `.dsc` tels quels, comme `ncmcfg -x`. Sert seulement avec `/d`. |
| `/t <n> <adresse> <taille>` | teste la plage d'adresses du nœud `n` (numéro de la carte de `pspy`), adresse et taille en hexadécimal (`90000000`, `#90000000` ou `0x90000000`). Voir « Tester une plage d'adresses ». **Le nœud reste arrêté** : relancer `pspy /r /pa` ensuite. |
| `/j <fichier>` | journal : les lignes de trace de `pspy` (`# session Parsytec`, `# reset Parsytec`, `# lien`, `# temoin`, `# lettre`, et le message « chargement rate ») vont dans ce fichier, avec ou sans `/i`. Avec `/i`, elles restent aussi sur la sortie d'erreur. La sortie standard ne change pas. Si le fichier ne peut pas être ouvert : `pspy : journal FICHIER impossible a ouvrir`, code de sortie 1, rien n'est exploré. |

**Attention : avec l'`ispy` d'origine, `/pa` est lu comme `/p`.** Il attend alors un modèle de réseau au clavier et paraît bloqué. Ctrl-C pour sortir. C'est pour cela qu'il faut lancer `pspy.exe`, pas `ispy.exe`.

En mode `/pa`, il y a au plus **254 transputers**. Le numéro 255 est réservé au programme témoin (plus bas). Au-delà, `pspy` s'arrête avec `pspy : plus de 254 transputers, /pa impossible`.

## Exemples

```
pspy /r /pa | mtest
pspy /r /pa /d doom3x10.dsc > b.txt
pspy /r /pa /i /j j.txt > b.txt
```

Le premier donne la RAM et sa vitesse pour chaque nœud. Le deuxième écrit le réseau trouvé, puis le rapport du `.dsc`, dans `b.txt`. Le troisième écrit le réseau dans `b.txt` et la trace du mode `/pa` dans `j.txt`.

**Durée (estimation, déduite du faux MC2) :** sans `/i`, `pspy` n'écrit rien avant la fin. Sur DOOM3X10, un appel `/pa` devrait prendre de l'ordre d'une demi-minute à une minute ou deux, soit 2 à 4 fois un `ispy` ordinaire : le faux MC2 compte environ 10 s d'attentes pour un appel sans `/pa` et 25 s avec `/pa` (environ 90 resets de liens), et sous DOS chaque attente de 10 ms dure en fait 55 à 110 ms (pas de 55 ms de l'horloge). Le journal `/j` se remplit au fur et à mesure : s'il ne bouge plus pendant plusieurs minutes, `pspy` est bloqué (Ctrl-C, et garder le journal).

## Tester une plage d'adresses (`/t`)

`pspy /r /pa /t 4 90000000 200000 /j t.txt > t4.txt`

Teste les 2 Mo à partir de `$90000000` sur le nœud 4 de la carte. C'est l'adresse de la VRAM des TIP-VPU, d'après la notice Parsytec de la carte, p. 6 (notes §18.28). L'exploration se fait d'abord, comme d'habitude : la carte sort en entier, puis viennent les lignes `# memoire`. Le numéro du nœud est celui de la carte de `pspy`. Avec `/d`, la ligne `# dsc : noeud pspy N = processeur 1100` le donne pour un maître.

**Comment ça marche.** Aucun programme n'est chargé sur le nœud.
- `pspy` arrête le nœud, qui se remet en attente de boot (comme pour le reset `/pa`).
- Son parent lui passe les octets tels quels. `pspy` écrit et lit alors la mémoire du nœud avec les commandes du protocole de boot (poke et peek).
- Un nœud en attente de boot répond à un peek par le mot lu, sans longueur devant. Le routeur du parent prend les 2 premiers octets reçus pour la longueur d'un paquet. `pspy` écrit donc d'abord, en `$80000070`, un mot d'en-tête qui contient cette longueur, puis lit cet en-tête suivi des mots voulus. Le parent renvoie le tout au PC en un seul paquet.

Tout cela est **déduit** des sources d'`ispy` (`check32.occ`) et vérifié sur le faux MC2 seulement. Le premier essai dira si ça marche sur la vraie machine.

**Le test.** D'abord une lecture du premier mot. Ensuite deux passes : écriture de toute la plage, puis relecture. La 2e passe écrit le complément de la 1re, pour que chaque bit passe par 0 et par 1. Le motif dépend de l'adresse et il est brouillé : un repliement se reconnaît (la plage est plus grande que la mémoire réelle, la fin de la plage retombe sur le début), et un bit collé ne se confond pas avec un repliement. La plage est effacée.

**Durée (estimation) :** 2 Mo font environ 20 Mo d'échanges sur le lien de la B004, soit une à quelques minutes sous DOS. Un point s'affiche à l'écran tous les 64 Ko.

**Les lignes `# memoire`** (sortie standard, et journal `/j` s'il est donné) :

```
# memoire : noeud 4, 90000000 a 901FFFFC (2048 Ko), 2 passes
# memoire : bon (524288 mots, 2 passes)
# memoire : noeud 4 arrete ; relancer pspy /r /pa avant tout autre essai
```

En cas de problème, à la place de la ligne `bon` :
- `# memoire faux : ADR lu X attendu Y (passe P) : bits faux B` : mot faux (16 lignes au plus) ;
- `... : valeur ecrite en ADR2, repliement ?` : on relit en ADR ce qui a été écrit en ADR2. La mémoire réelle est sans doute plus petite que la plage ;
- `# memoire : N lectures fausses sur M (...), bits faux B`, puis `dont K repliements` le cas échéant ;
- `# memoire : pas de reponse a la lecture de ADR (bus bloque ? carte absente ?)` : le nœud ne répond plus. Sur une VPU **sans carte fille VRAM**, c'est peut-être ce qui arrive (déduit) ;
- `# memoire : ecriture bloquee vers le noeud N, paquet de ADR a ADR2` : même chose, pendant l'écriture.

Après une absence de réponse, le nœud et le chemin vers lui sont bloqués. Il faut tout remettre à zéro (`pspy /r /pa`, ou le NCM).

**Refusé d'avance :**
- une adresse sous `$80000074`. Les adresses `$00000000` à `$7FFFFFFF` sont des registres (le reset `0xC0` en fait partie), et le bas de la RAM interne tient les mots des liens et l'en-tête de `pspy` ;
- la racine (le T800 de la B004), un C004, un transputer 16 bits.

Code de sortie 1 si le test n'est pas bon, impossible, ou s'il s'est arrêté faute de réponse.

**Un nœud par appel.** Le nœud testé reste arrêté, et les nœuds placés derrière lui ne sont plus joignables. Pour tester les 3 maîtres, faire 3 appels, chacun précédé d'un `pspy /r /pa` si besoin. Ne pas utiliser `/t` avec `| mtest`.

## La sortie

Une ligne par transputer, comme `ispy`. En mode `/pa`, elle finit par une lettre, juste avant le résultat de mtest :

```
... ] p 2044K,4
```

Le format `RAM,cycle` se lit « taille de la plage, cycles par accès ». `4K,1 2044K,4` veut dire 4 Ko à 1 cycle, puis 2044 Ko à 4 cycles.

Les lignes qui commencent par `#` sur la sortie standard sont des messages de `pspy`. `mtest` ne les prend pas pour des transputers, mais il les recopie dans sa propre sortie avec un `#` de plus devant (`## dsc : ...`) : c'est ce que fait le `lex()` des sources 3.23 de wotug et de philpem.

La vitesse du lien de boot s'écrit avec 2 décimales : `1.80M`, ou `850k` sous 1 Mo/s. `mtest` la relit sans problème. **On ne sait pas encore si l'`ispy` 2.33 mesure vraiment plus finement** ou s'il affiche seulement plus de décimales (voir « Questions pour Duncan »).

### Les lettres

Elles sont **mesurées** : un transputer ne dit pas qui a fait sa carte, et le registre `0xC0` ne se lit pas. `pspy` essaie donc le reset et regarde si le voisin a été remis à zéro.

- `p` : le reset par le registre de ce nœud a remis un voisin à zéro pendant cet appel. C'est une preuve que le registre `0xC0` marche (carte Parsytec).
- `i` : un reset a été essayé et le voisin tourne toujours (un périmé répond encore par un numéro, ou le programme témoin répond encore). Carte INMOS, ou reset Parsytec qui ne marche pas comme prévu.
- `-` : non testé. C'est toujours le cas de la racine (la B004). C'est aussi le cas d'un nœud qui n'avait, au moment de ses sondes, ni voisin périmé ni voisin en attente de boot.

Les lignes de C004 n'ont pas de lettre. Sans `/pa`, il n'y a pas de lettre non plus.

**Si presque tous les nœuds du MC2 sortent `i`**, le reset `0xC0` ne marche pas comme on l'a supposé. L'une des trois hypothèses est fausse :

- H1 : un nœud arrêté accepte un poke de son parent à l'adresse `0xC0`, et ce poke atteint le registre matériel ;
- H2 : le reset du lien `l` atteint le voisin relié par le lien `l` ;
- H3 : la séquence 0, 1, 2, 3, `1 << l` ne remet pas à zéro les voisins des autres liens au passage.

Tout est déduit des sources d'Helios et du manuel du NCM, rien n'est confirmé. C'est justement ce que l'essai doit montrer.

**Sur H3, une différence avec Helios (déduit, à confirmer).** Helios écrit les cinq valeurs coup sur coup, en quelques dixièmes de µs. `pspy` les envoie par le lien, depuis le parent du nœud, dans un seul paquet : entre deux valeurs il s'écoule quelques µs (9 octets à la vitesse du lien). Le routeur du parent passe ce paquet en deux morceaux de 32 octets au plus ; `pspy` s'arrange pour que la pause entre les deux morceaux (quelques dizaines de µs) tombe pendant que le registre vaut 0. Si le registre remet à zéro dès qu'un bit est à 1, même quelques µs, les valeurs 1, 2 et 3 pourraient remettre à zéro les voisins des liens 0 et 1 du nœud, dont parfois son parent. **Symptôme à surveiller :** `pspy : chargement rate du noeud N, relancer pspy` juste après des lignes `# reset Parsytec : noeud N ...` dans le journal `/j`, et une carte qui s'arrête au parent de N. Dans ce cas, H3 est fausse pour `pspy` : le signaler, ne pas insister.

### Le programme témoin

Pour savoir si un reset a marché, il faut un voisin qui tourne avant le reset. Quand un nœud n'en a pas, `pspy` en crée un : un petit programme de 32 octets, écrit pour `pspy` et démarré sur un voisin en attente de boot. Il répond à la sonde d'un routeur par un numéro réservé (255), puis se remet en attente de boot. Le début du code reprend le programme de sonde d'`ispy` ; que l'instruction `rev` y donne bien le canal du lien de boot est **déduit** de ce programme, **à confirmer par l'essai**.

## Comparer avec un `.dsc` (`/d`)

`pspy /r /pa /d doom3x10.dsc [/u n] [/e]` compare le réseau trouvé au plan du fichier. Le plan est lu et routé comme le fait `ncmcfg`. L'hôte `10000` du fichier est l'entrée `n` (`/u`, 1 par défaut). Le voisin de la racine B004 doit être le processeur relié à cette entrée, par le lien physique prévu. Les autres entrées ne sont pas vues par `pspy`.

Le rapport tient en lignes `# dsc` à la fin de la sortie standard. Les numéros sont ceux du `.dsc` ; un nœud trouvé qui ne correspond à aucun processeur du plan est nommé `pspy N` (son numéro dans la carte de `pspy`). Exemple (numéros inventés pour l'exemple) :

```
# dsc : noeud pspy 1 = processeur 17
# dsc manque : 17 L3 - 18 L1
# dsc autre lien : 4 L2 - 5 L0 (prevu L1)
# dsc en trop : 6 L3 - 9 L2
# dsc en trop : 9 L1 - pspy 33 L0
# dsc absent : processeur 22
# dsc non verifie : entree utilisateur 2 (processeur 3 L0)
# dsc : 32/33 processeurs, 68/71 liaisons conformes
```

- `# dsc : noeud pspy N = processeur M` : correspondance trouvée.
- `# dsc manque` : une liaison prévue n'est pas là (la ligne `hote - 17 L0` concerne le lien de la racine).
- `# dsc autre lien` : la liaison existe, mais sur un autre lien que prévu.
- `# dsc en trop` : une liaison trouvée n'est pas dans le plan (`pspy N` : nœud trouvé hors du plan).
- `# dsc absent` : un processeur du plan n'a pas été atteint.
- `# dsc non verifie` : une autre entrée utilisateur du plan, que `pspy` ne peut pas voir.
- La dernière ligne est le bilan.

Le code de sortie est **1** s'il y a une différence, ou si le `.dsc` est illisible ou n'a pas l'entrée `/u` demandée (message `# dsc : ...`). Sinon 0. L'exploration reste affichée dans tous les cas.

## Messages et code de sortie 1

- `pspy : chargement rate du noeud N, relancer pspy` (sur la sortie d'erreur), code de sortie **1**. Un chargement a raté pendant le mode `/pa`. Les nœuds trouvés jusque-là sont écrits. Il suffit de relancer `pspy /r /pa`.
- `pspy : plus de 254 transputers, /pa impossible` : voir plus haut.
- La marque de session vient de l'horloge. Deux appels séparés d'exactement un multiple de 255 secondes ont la même marque et peuvent se confondre. C'est rare ; relancer règle le problème.

### Risques connus (déduits, à surveiller)

- Avant d'être remis à zéro, un nœud périmé sondé sur son lien de boot **relaie** les octets de la sonde vers son ancien chemin. S'ils atteignent un nœud en attente de boot, celui-ci peut se retrouver au milieu d'une commande de boot. Rarement, cela laisse un nœud à moitié démarré. Le message « chargement rate » apparaît alors, et relancer `pspy` règle le problème. Ce risque existe déjà avec `ispy`.
- Réseau mixte : un nœud sans registre `0xC0` (carte INMOS) à côté de nœuds périmés. Les liens que `pspy` ne peut pas vérifier restent non reliés (`...` dans la carte). Il ne les remet jamais à zéro, par prudence. La carte peut alors être incomplète sans que ce soit une panne.

### Ce que `pspy` ne fait jamais

- Il n'envoie jamais le reset `0xC0` à la racine (le T800 de la B004).
- Il ne remet jamais à zéro un lien qui mène à un de nos nœuds vérifié, ni un lien C004 ou à moitié connecté. Une boucle du réseau (le tore de DOOM3X10) n'est donc pas coupée.
- Nuance : un lien « moi-même » (le nœud se voit sur un autre de ses liens) **est** remis à zéro, car ce peut être un relais (un nœud périmé qui renvoie la sonde). Si c'est vraiment un câble qui relie deux liens du même nœud, ce nœud se remet peut-être lui-même à zéro ; il est alors arrêté et va être rechargé, donc sans dommage (déduit).
- Il ne met jamais le bit 4 du registre (reset du G300).

## L'essai à faire

Chaque appel écrit dans **son propre fichier** (`>` écrase le fichier précédent).

0. **Configurer le NCM d'abord**, comme d'habitude : `ncmcfg doom3x10.dsc` (avec `-l 3` ou `SET NCMCFG=-l 3` sur la B004, et le câble ConfigIn remis si besoin). Le premier appel qui suit est alors vraiment un premier appel, sur un réseau neuf.
1. Sans `/pa`, deux fois de suite : `pspy /r /i > a1.txt`, puis `pspy /r /i > a2.txt`. On doit voir le symptôme : `a1.txt` complet, et dans `a2.txt` seul le premier nœud répond.
2. Avec `/pa`, deux fois de suite : `pspy /r /pa /i /j j1.txt > b1.txt`, puis `pspy /r /pa /i /j j2.txt > b2.txt`. Les lettres de `b1.txt` et `b2.txt` disent si le reset marche ; `j1.txt` et `j2.txt` gardent la trace.
3. `pspy /r /pa | mtest > m.txt`
4. `pspy /r /pa /d doom3x10.dsc /j j3.txt > d.txt` (le NCM est déjà configuré par l'étape 0 : inutile de refaire `ncmcfg`).
5. VRAM des maîtres, un appel par maître. Le numéro N vient de `d.txt` (`# dsc : noeud pspy N = processeur 1100`, puis 1200, 1300) :
   - `pspy /r /pa /t N 90000000 200000 /j t1.txt > v1.txt` pour 1100, puis la même chose avec `t2.txt`/`v2.txt` et `t3.txt`/`v3.txt` pour 1200 et 1300 ;
   - commencer par une VPU **qui a sa carte VRAM**, et faire celle sans carte en dernier, puisqu'elle risque de tout bloquer ;
   - si une ligne `pas de reponse` sort, noter quelle VPU c'était.

**Sous DOS, `>` ne redirige pas la sortie d'erreur.** Avec `/i`, la trace (`# reset Parsytec : noeud 5 lien 2`, `# lien ...`, `# temoin ...`, `# lettre noeud ...`) défile aussi à l'écran ; c'est `/j` qui la garde dans un fichier. Plus besoin de photos, sauf pour un message qui ne serait pas dans les fichiers.

### Ce qu'il faut renvoyer

- `a1.txt`, `a2.txt`, `b1.txt`, `b2.txt`, `m.txt` et `d.txt` ;
- les journaux `j1.txt`, `j2.txt` et `j3.txt` ;
- `v1.txt` à `v3.txt` et `t1.txt` à `t3.txt` (étape 5), avec, pour chaque maître, s'il a sa carte VRAM ;
- le message d'erreur exact, s'il y en a un, à quelle étape, et si le programme a rendu la main ou non (une photo suffit pour ce qui ne serait pas dans les fichiers).

### Questions pour Duncan

- Une ligne de sortie d'`ispy233` et une d'`ispy323` **sur le même réseau**. Elles diront si la 2.33 mesure la vitesse des liens plus finement, ou si elle l'affiche seulement avec plus de décimales. Le 3.23 calcule `256e6 / N`, avec N un compteur de 16 bits ; si la 2.33 mesure autrement, les décimales de `pspy` ne sont pas plus justes. En attendant, seul le format a changé.
- Le résultat de l'essai : H1, H2 et H3 tiennent-elles ? En particulier, y a-t-il un « chargement rate » juste après des lignes « reset Parsytec » (H3, plus haut) ?

## Compilation

`make check-pspy` à la racine du dépôt lance les tests sous Linux (faux MC2). Les exécutables DOS sont construits avec OpenWatcom et rangés dans `build/pspy/` (`pspy.exe`, `mtest.exe`).

## Licence

Ce dossier n'est **pas** sous la licence MIT du dépôt. Les fichiers importés gardent leurs conditions d'origine : usage libre tant que les crédits restent intacts, et toute modification d'`mtest` doit être diffusée avec ses sources. Voir `NOTICE`.

Crédits : Andy Rabagliati (INMOS), auteur d'ispy et mtest ; Jeremy Thorp ; Christoph Niemann ; INMOS Limited ; John Snowdon, adaptation à Linux 3.x ; Philip Pemberton (philpem), dépôt https://github.com/philpem/INMOS-ispy au commit `1775a3c`. Seuls les fichiers ajoutés qui portent la ligne « Licence MIT (voir ../ncmcfg/LICENSE) » sont sous licence MIT.
