# pspy : ispy et mtest pour DOS, avec un mode Parsytec

Pour Duncan. Dernière mise à jour : 2026-12-18. Le programme est écrit et passe ses tests sur un faux MC2 sous Linux. **Il n'a jamais tourné sur le vrai matériel.** Ce fichier dit quoi essayer et quoi renvoyer.

## À quoi ça sert

`pspy.exe` est l'`ispy` de philpem (version 3.23), compilé pour DOS, avec trois ajouts :

- **Le mode `/pa`.** Sur le MultiCluster-2, `ispy` ne marche qu'au premier appel après une configuration du NCM. Ensuite, seul le premier nœud répond. Notre explication (déduite, notes §18.23) : les nœuds suivants font encore tourner le routeur de l'appel précédent. Avec `/pa`, `pspy` remet à zéro ces nœuds par leur registre Parsytec `0xC0` et trouve le réseau à chaque appel, sans repasser par le NCM.
- **Une lettre en fin de ligne** (`p`, `i` ou `-`) qui dit si ce reset a marché.
- **`/d`** qui compare le réseau trouvé à un fichier `.dsc`.

`mtest.exe` est le `mtest` du même dépôt, recompilé. Il lit la sortie de `pspy` comme celle d'`ispy`. Le `MTEST.EXE` d'origine du kit de geekdot la lit aussi.

Le lien vers le réseau est celui d'`ispy` sous DOS : le C012 de la B004 par ports d'E/S, à l'adresse `#150` par défaut. La variable `TRANSPUTER` (`#hex` ou `hex`) ou l'option `/l` la changent, comme avant.

## Options

Sous DOS, `-` et `/` marchent tous les deux comme préfixe d'option. L'aide imprime `-`. Les exemples ci-dessous utilisent `/`.

Options d'ispy, inchangées (aucune ne change de sens) :

| Option | Effet |
|---|---|
| `/n` | ne remet pas la racine à zéro |
| `/r` | remet à zéro la racine et son sous-système (sur le montage de Duncan, cela remet à zéro le premier nœud du MC2) |
| `/c4`, `/cl`, `/cr`, `/cs` | lecture, lecture longue, reset, réglage des C004 |
| `/l <nom>` | lien à utiliser |
| `/f <fichier>` | modèle de réseau lu dans ce fichier |
| `/p` | modèle de réseau lu sur l'entrée standard |
| `/x` | ignore tout modèle |
| `/m <fichier>` | fichier de carte |
| `/i` | informations : le détail de l'exploration |
| `/h`, `/?` | aide |

Options ajoutées :

| Option | Effet |
|---|---|
| `/pa` | mode Parsytec. Reconnu en entier, majuscules ou minuscules (`/PA`). `/p` seul garde son sens ; `/p` suivi d'autre chose que `a` affiche l'aide. |
| `/d <fichier.dsc>` | compare le réseau trouvé à ce plan, après l'exploration |
| `/u <n>` | entrée utilisateur du plan, de 1 à 8 (1 par défaut). Sert seulement avec `/d`. |
| `/e` | garde les liens du `.dsc` tels quels, comme `ncmcfg -x`. Sert seulement avec `/d`. |

**Attention : avec l'`ispy` d'origine, `/pa` est lu comme `/p`.** Il attend alors un modèle de réseau au clavier et paraît bloqué. Ctrl-C pour sortir. C'est pour cela qu'il faut lancer `pspy.exe`, pas `ispy.exe`.

En mode `/pa`, il y a au plus **254 transputers**. Le numéro 255 est réservé au programme témoin (plus bas). Au-delà, `pspy` s'arrête avec `pspy : plus de 254 transputers, /pa impossible`.

## Exemples

```
pspy /r /pa | mtest
pspy /r /pa /d doom3x10.dsc > b.txt
pspy /r /pa /i > b.txt
```

Le premier donne la RAM et sa vitesse pour chaque nœud. Le deuxième écrit le réseau trouvé, puis le rapport du `.dsc`, dans `b.txt`.

## La sortie

Une ligne par transputer, comme `ispy`. En mode `/pa`, elle finit par une lettre, juste avant le résultat de mtest :

```
... ] p 2044K,4
```

Le format `RAM,cycle` se lit « taille de la plage, cycles par accès ». `4K,1 2044K,4` veut dire 4 Ko à 1 cycle, puis 2044 Ko à 4 cycles.

Les lignes qui commencent par `#` sur la sortie standard sont des messages de `pspy`. `mtest` les ignore.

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

### Le programme témoin

Pour savoir si un reset a marché, il faut un voisin qui tourne avant le reset. Quand un nœud n'en a pas, `pspy` en crée un : un petit programme de 32 octets, écrit pour `pspy` et démarré sur un voisin en attente de boot. Il répond à la sonde d'un routeur par un numéro réservé (255), puis se remet en attente de boot. Le début du code reprend le programme de sonde d'`ispy` ; que l'instruction `rev` y donne bien le canal du lien de boot est **déduit** de ce programme, **à confirmer par l'essai**.

## Comparer avec un `.dsc` (`/d`)

`pspy /r /pa /d doom3x10.dsc [/u n] [/e]` compare le réseau trouvé au plan du fichier. Le plan est lu et routé comme le fait `ncmcfg`. L'hôte `10000` du fichier est l'entrée `n` (`/u`, 1 par défaut). Le voisin de la racine B004 doit être le processeur relié à cette entrée, par le lien physique prévu. Les autres entrées ne sont pas vues par `pspy`.

Le rapport tient en lignes `# dsc` à la fin de la sortie standard. Les numéros sont ceux du `.dsc`. Exemple :

```
# dsc : noeud pspy 1 = processeur 17
# dsc manque : 17 L3 - 18 L1
# dsc autre lien : 4 L2 - 5 L0 (prevu L1)
# dsc en trop : 6 L3 - 9 L2
# dsc absent : processeur 22
# dsc non verifie : entree utilisateur 2 (processeur 3 L0)
# dsc : 32/33 processeurs, 68/71 liaisons conformes
```

- `# dsc : noeud pspy N = processeur M` : correspondance trouvée.
- `# dsc manque` : une liaison prévue n'est pas là (la ligne `hote - 17 L0` concerne le lien de la racine).
- `# dsc autre lien` : la liaison existe, mais sur un autre lien que prévu.
- `# dsc en trop` : une liaison trouvée n'est pas dans le plan.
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
- Il ne met jamais le bit 4 du registre (reset du G300).

## L'essai à faire

1. `pspy /r /i > a.txt`, **deux fois de suite**, sans `/pa`. On doit voir le symptôme : au deuxième appel, seul le premier nœud répond.
2. `pspy /r /pa /i > b.txt`, **deux fois de suite**. Les lettres de `b.txt` disent si le reset marche.
3. `pspy /r /pa | mtest > m.txt`
4. Faire `ncmcfg doom3x10.dsc`, puis `pspy /r /pa /d doom3x10.dsc` et noter ce qui s'affiche. Garder aussi la sortie dans un fichier.

**Sous DOS, `>` ne redirige pas la sortie d'erreur.** La trace de `/i` (`# reset Parsytec : noeud 5 lien 2`, `# lien ...`, `# temoin ...`, `# lettre noeud ...`) s'affiche donc à l'écran et n'arrive pas dans `a.txt` ni `b.txt`. Il faut en prendre une **photo ou une copie d'écran**, surtout pour le deuxième appel de l'étape 2.

### Ce qu'il faut renvoyer

- `a.txt`, `b.txt` et `m.txt` ;
- la sortie de `/d` (fichier ou photo) ;
- les photos de la trace `/i` ;
- le message d'erreur exact, s'il y en a un, et si le programme a rendu la main ou non.

### Questions pour Duncan

- Une ligne de sortie d'`ispy233` et une d'`ispy323` **sur le même réseau**. Elles diront si la 2.33 mesure la vitesse des liens plus finement, ou si elle l'affiche seulement avec plus de décimales. Le 3.23 calcule `256e6 / N`, avec N un compteur de 16 bits ; si la 2.33 mesure autrement, les décimales de `pspy` ne sont pas plus justes. En attendant, seul le format a changé.
- Le résultat de l'essai : H1, H2 et H3 tiennent-elles ?

## Compilation

`make check-pspy` à la racine du dépôt lance les tests sous Linux (faux MC2). Les exécutables DOS sont construits avec OpenWatcom et rangés dans `build/pspy/` (`pspy.exe`, `mtest.exe`).

## Licence

Ce dossier n'est **pas** sous la licence MIT du dépôt. Les fichiers importés gardent leurs conditions d'origine : usage libre tant que les crédits restent intacts, et toute modification d'`mtest` doit être diffusée avec ses sources. Voir `NOTICE`.

Crédits : Andy Rabagliati (INMOS), auteur d'ispy et mtest ; Jeremy Thorp ; Christoph Niemann ; INMOS Limited ; Philip Pemberton (philpem), dépôt https://github.com/philpem/INMOS-ispy au commit `1775a3c`. Seuls les fichiers ajoutés qui portent la ligne « Licence MIT (voir ../ncmcfg/LICENSE) » sont sous licence MIT.
