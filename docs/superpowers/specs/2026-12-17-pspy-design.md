# pspy : ispy pour le MultiCluster-2 (reset Parsytec) — conception

Date : 2026-12-17. Statut : approuvé le 2026-12-17 (« oui, écris le plan »), avec un ajout : la comparaison avec un `.dsc`.

Demande de Duncan, relayée le 2026-12-17 : « un utilitaire à la sauce ispy | mtest compatible INMOS/Parsytec », qui donne la quantité et la vitesse (en cycles) de la RAM de chaque nœud. Il veut un exécutable DOS autonome, sans Helios.

Choix validés le 2026-12-17 :
- deux exécutables, utilisés comme `ispy | mtest` ;
- pas de compilateur occam pour l'instant.

Sources :
- INMOS TN24 (`~/ref/manuels/inmos-tn24-exploring.*`) ;
- archives ispy/mtest 3.23 d'Andy Rabagliati (`~/ref/ispy/wotug/`), dont `protocol.txt` et `ispytest.txt` ;
- dépôt philpem/INMOS-ispy (`~/ref/ispy/zhilpem-INMOS-ispy/`, commit 1775a3c du 2026-10-15) ;
- kit de geekdot (`~/ref/ispy/geekdot/TTK/`) : `ispy233.exe` (2.33), `ispy323.exe` (3.23), `MTEST.EXE` ;
- sources Parsytec d'Helios-NG (`~/ref/helios-ng-src/zarsytec/` : `pa_reset.c`, `netagent.c`, `rboot.c`) ;
- notes de portage §18.11, §18.23, §18.25.

## Pourquoi

Sur le MC2, ispy ne marche qu'au premier appel après une configuration du NCM. Ensuite, seul le premier nœud répond (souvenir de Duncan, §18.25).

Explication (déduite, §18.23) :
- ispy suppose que tout le réseau est remis à zéro par la broche « subsystem reset » de la B004.
- Sur le MC2, cette broche n'atteint que le premier nœud, par l'entrée utilisateur du NCM.
- Chaque nœud Parsytec remet ses voisins à zéro par son registre matériel à l'adresse `0x000000C0`. Il y écrit 0, 1, 2, 3 puis `1 << lien`, attend 10 ms, puis écrit 0 (`pa_reset.c`, `netagent.c`, `rboot.c`).
- ispy ne fait jamais cette opération. Après un premier passage, les nœuds suivants exécutent encore le routeur de l'appel précédent et ne se laissent plus démarrer.

## Buts

1. **`pspy.exe`** (DOS, mode réel) : ispy, plus un mode Parsytec `/z` qui remet à zéro chaque voisin muet ou périmé par le registre `0xC0` du nœud déjà démarré, puis le sonde de nouveau.
   - Sans `/z`, il se comporte comme ispy.
   - Il trouve les 32 nœuds du MC2 **à chaque appel**, après `/r`, sans repasser par le NCM.
2. **Sortie au format ispy 3.23**, lisible par le `mtest.exe` 3.23 d'origine. `pspy /r /z | mtest` donne la mémoire et ses cycles par nœud, par exemple `4K,1 2044K,4` (lire « 4 Ko à 1 cycle, puis 2044 Ko à 4 cycles »).
3. **`mtest.exe` recompilé** depuis les mêmes sources que `pspy`, pour DOS. Il garde les options d'origine. On le livre pour que les deux programmes viennent de la même version, mais l'`MTEST.EXE` du kit de geekdot doit continuer à marcher.
4. **Vitesse des liens plus précise.** Duncan trouve qu'`ispy233` donne la vitesse des liens plus finement que la 3.23 :
   - 2.33 écrit `%4.2f` (2 décimales) ;
   - 3.23 écrit `%3.1fM` ou `%3.0fk`.
   
   `pspy` écrira `%4.2fM` (et `%4.0fk` sous 1 Mo/s). mtest lit ce champ avec `sscanf("%fM")` (`cklib.c`), donc le format reste compatible.
   
   **À vérifier :** en 3.23, la vitesse vaut `256e6 / N`, où N est un compteur sur 16 bits renvoyé par `type32` (`check.c`, `linkspeed()`). Si la 2.33 mesure autrement, les décimales en plus ne seront pas plus justes. On demande à Duncan une ligne d'`ispy233` et une d'`ispy323` sur le même réseau. En attendant, seul le format change.
5. **Accès au lien comme ispy DOS** :
   - le C012 de la B004 par ports d'E/S, à l'adresse `#150` par défaut ;
   - elle se change par la variable `TRANSPUTER` (`#hex` ou `hex`), comme dans `b004link.dos`, pour que les habitudes de Duncan restent valables ;
   - les entrées et sorties d'octets reprennent `link_c012.c` de `ncmcfg`, déjà essayé sur sa B004 ;
   - on ajoute ce que `ncmcfg` n'a pas : reset et analyse de la racine (base + 0x10 et + 0x11) et lecture du drapeau d'erreur, d'après `b004link.dos`.
6. **Montage de Duncan pour ispy** (§18.23) :
   - la racine est le T800 de la B004 ;
   - son lien 2 va sur USER1 du NCM, donc sur le premier nœud du MC2 ;
   - le reset du sous-système de la B004 est câblé sur la paire reset de USER1, donc `/r` remet à zéro ce premier nœud ;
   - la même commande marche avec la B008, en donnant son adresse.

## Hors sujet

- Modifier les programmes chargés sur les nœuds (`check32`, `type32`, `mtest32`…). Ils restent les tableaux d'octets d'origine.
- ftest, ltest et netcfg de philpem : pas pour cette version.
- Windows, Helios et Linux comme hôtes : seulement DOS. Le faux réseau de test tourne sous Linux.
- Configurer le NCM : c'est le travail de `ncmcfg`.

## Le mode Parsytec

### Ce qu'ispy fait déjà, nœud par nœud (`check()` dans `check.c`)

1. Charger `type32` pour lire le type et la version du processeur.
2. Mesurer la vitesse du lien de boot.
3. Charger `check32`, le routeur, et lui envoyer son numéro. Le routeur sonde lui-même ses 3 autres liens et renvoie 3 résultats au PC :
   - transputer 32 ou 16 bits en attente de boot ;
   - C004 ;
   - un de nos nœuds déjà démarrés (le message de sonde revient au PC par le routage) ;
   - rien (`qTXXX` de longueur 2) ;
   - lien à moitié connecté (`qHALF`).
4. Le PC choisit le prochain lien de type T32/T16 (`nextcandidate`) et démarre ce voisin en « mode brut » à travers le chemin.

**Lettre d'option :** `/p` existe déjà dans la version de philpem (modèle lu sur l'entrée standard). Le mode Parsytec prend donc `/z` (remise à zéro).

**Correction importante (lecture de `check32.occ`, 2026-12-17) :** la sonde n'est pas un peek/poke. Le routeur envoie sur chaque lien un mini-programme de boot de 23 octets. Un nœud qui exécute encore un routeur d'un appel précédent (« périmé ») ne reste pas muet : son routeur répond lui-même avec **son ancien numéro**, comme un de nos nœuds. ispy prend alors ce nœud pour un nœud déjà trouvé, ou s'arrête sur « Check link connections ». C'est sans doute le symptôme vu par Duncan.

Pour distinguer nos nœuds des périmés, en mode `/z`, le numéro envoyé à chaque routeur porte une **marque de session** : octet haut = session (1 à 255, tirée de l'heure à chaque appel), octet bas = numéro ispy. Une réponse dont la marque n'est pas celle de la session vient d'un nœud périmé. La sortie garde les numéros ispy habituels. Sans `/z`, les numéros envoyés sont ceux d'ispy, sans marque.

### Ce que `pspy /z` ajoute

Une fois les 3 résultats reçus pour un nœud N, si au moins un lien est muet (« rien », `qTXXX` de longueur 2) ou mène à un nœud périmé (marque de session différente), et que N n'est pas la racine B004 (`routelen ≥ 1`), `pspy` fait **une seule fois par nœud** :

1. **Arrêter N** : commande « halt » du protocole (`$FF $FF` puis chemin vide et `TAG.HALT`, comme `stop()` de mtest). N remet ses liens à zéro, sauf le lien de boot, et exécute `OPR #1FF`. Il attend alors un boot sur n'importe quel lien.
2. **Écrire dans le registre de N**, depuis son parent, en mode brut. Pour chaque lien `l` muet ou périmé de N, par des « poke » de boot par lien (octet `0`, adresse sur 4 octets, valeur sur 4 octets) à l'adresse `0x000000C0` : 0, 1, 2, 3, `1 << l`, puis au moins 10 ms d'attente côté PC, puis 0, puis 10 ms d'attente.
3. **Redémarrer N avec `check32`** et lui renvoyer le même numéro. Il refait ses 3 sondes. Les liens qui menaient à nos nœuds répondent comme avant ; les voisins remis à zéro répondent T32.
4. Reprendre ispy normalement.

**Pourquoi tout de suite, et pas dans une deuxième passe :** à ce moment, N n'a encore démarré aucun voisin. ispy ne démarre les voisins d'un nœud qu'après ses sondes (`nextcandidate`). L'arrêt de N ne peut donc couper aucun descendant. Les nœuds reliés à N par une boucle n'ont aucun état qui passe par N.

**En sortie :** comme ispy, `pspy` laisse les routeurs tourner sur tous les nœuds, sinon `mtest` ne pourrait pas recharger les nœuds par eux. Pour relancer `mtest`, on relance d'abord `pspy`.

**Règles de sécurité :**
- **Jamais de reset `0xC0` sur la racine** (le T800 de la B004). Ce n'est pas une carte Parsytec : son adresse `0xC0` serait de la mémoire. Le premier nœud du MC2 est remis à zéro par `/r`, comme avec ispy.
- **Jamais de reset sur un lien qui mène à un de nos nœuds** (bonne marque de session) ni sur un lien qui répond T32, T16, C004, à moitié, ou « moi-même ». Une boucle du réseau n'est donc jamais coupée.
- Les nœuds déjà trouvés derrière N ne sont pas touchés. Leur lien de boot reste N, et le routeur de N est sans état en dehors de son numéro et de son lien de boot.
- Sur une carte non Parsytec (les T805 spéciales ?), l'écriture à `0xC0` touche au pire la mémoire externe de N, qui va de toute façon être rechargé : sans risque.
- La GDS-II a le même registre `0xC0` : bits 0 à 3 pour le reset des liens, bit 4 pour le reset du G300 (notes §16). La séquence ne met jamais le bit 4 : sans risque.

**Hypothèses à vérifier sur le MC2** (déduites, à confirmer par Duncan) :
- H1 : un nœud arrêté par `OPR #1FF` accepte un poke de son parent à l'adresse `0xC0`, et ce poke atteint bien le registre matériel.
- H2 : le reset du lien `l` atteint le voisin relié par le lien `l` (le NCM câble le niveau reset comme le niveau lien, manuel NCM p. 52).
- H3 : la séquence 0, 1, 2, 3, `1 << l` ne remet pas à zéro les voisins des liens 0 et 1 au passage. Helios l'utilise telle quelle sans tuer le parent ; on la reproduit donc à l'identique.

Pas d'étape d'essai séparée : l'essai réel décrit plus bas, avec `/i`, montre directement si H1 tient.

Si H1 est fausse, ce sera une nouvelle demande, hors de cette version : il faudra modifier `check32` pour qu'il fasse le reset lui-même. On aura alors besoin du toolset occam 2 D7305 sous DOSBox : philpem l'automatise (`tools/occam-build.sh`), et l'archive est conservée sur transputer.classiccmp.org.

### Diagnostic

- Avec `/i` (informations), `pspy` écrit chaque reset Parsytec sur la sortie d'erreur, sous la forme `# reset Parsytec : nœud 5 lien 2`, et dit ce que le lien est devenu.
- Un lien toujours muet après le reset garde `...` dans la carte, comme dans ispy.

## Comparaison avec un `.dsc` (ajout du 2026-12-17)

`pspy /d fichier.dsc [/u n] [/e]` compare le réseau trouvé au plan du `.dsc`, après l'exploration.

- **Plan attendu :** lecture par `dsc.c` de `ncmcfg`, puis liens physiques par `route.c`, comme les commute `ncmcfg` (renumérotation pair/impair). Avec `/e`, on garde les liens du fichier, comme `ncmcfg -x`.
- **Entrée utilisateur :** `/u n` (1 par défaut). L'hôte `10000` du fichier est l'entrée `n` ; `1000k` est l'entrée `k`. Le voisin de la racine B004 doit être le processeur relié à l'entrée `n`, par le lien physique prévu. Les autres entrées ne sont pas vues par `pspy` : elles sont signalées « non vérifiées ».
- **Appariement :** on part du voisin de la racine et on suit les liens. Un lien `l` du nœud trouvé correspond au lien `l` du processeur prévu. Comme les numéros de lien sont physiques, le parcours est déterministe. Si la racine a plusieurs voisins transputers, on essaie chacun comme point de départ et on garde celui qui donne le plus de liaisons conformes.
- **Rapport :** des lignes `#` à la fin de la sortie standard. mtest les ignore (vérifié dans le `lex()` d'origine et dans celui de philpem), et elles restent dans le fichier quand Duncan redirige la sortie. On y trouve :
  - la correspondance « nœud pspy = processeur du `.dsc` » ;
  - les liaisons manquantes, en trop ou vers un autre lien, nommées avec les numéros du `.dsc` (`17 L3 - 18 L1`) ;
  - les processeurs non atteints ;
  - un bilan, par exemple `# dsc : 33/33 processeurs, 71/71 liaisons conformes`.
- **Code de sortie :** 1 s'il y a une différence, comme ispy avec un modèle.

## Base de code et licence

- On part de **philpem/INMOS-ispy**, pris directement sur GitHub au commit `1775a3c` (pas depuis `~/ref/`), la version la plus récente : corrections C004, modèles d'entrée corrigés, tests. On n'en prend que `check.c`, `cklib.c`, `mtest.c`, leurs en-têtes et les tableaux d'octets.
- Couche hôte DOS : on remplace `b004link.c` et `b004asm.asm` par un adaptateur vers `link_c012.c` de `ncmcfg`.
- Licence d'origine : « freely used, provided above credits remain intact », et pour mtest « Any modifications must be distributed in source ».
  - On garde tous les crédits.
  - Le code vit dans `tools/zspy/`, avec un fichier `NOTICE` qui cite Andy Rabagliati, Jeremy Thorp, Christoph Niemann et philpem.
  - Ce dossier n'est pas sous la licence MIT du dépôt.
  - Le dépôt public satisfait la condition de diffusion des sources.

## Où et comment

- Dossier `tools/zspy/` ; exécutables dans `build/zspy/` (`pspy.exe`, `mtest.exe`).
- Compilation DOS avec OpenWatcom (`wcl -bt=dos -ml`), comme `ncmcfg`.
- Compilation Linux des mêmes sources avec un faux lien, pour les tests.
- Cible `make check-pspy`.
- Branche `pspy`, partie de `ncmcfg-2` pour reprendre `link_c012.c`. Rien n'est poussé sans accord.

## Tests

**Faux MC2 en C** (`fakemc2.c`), au niveau du protocole, sans émuler le jeu d'instructions :
- Des nœuds T800 reliés selon un `.dsc` (DOOM3X10, SPECIAL).
- États : en attente de boot, avec réponse aux peek et poke ; démarré « type » ; démarré « check32 », qui route selon `protocol.txt` et sonde ses liens ; ou « périmé », c'est-à-dire démarré par un appel précédent et muet.
- Le registre `0xC0` remet à zéro le voisin du lien `l`.
- La reconnaissance du code chargé se fait par taille et somme de contrôle des tableaux d'octets connus.

**Cas à couvrir :**
- premier appel, tout est remis à zéro : `pspy` et `pspy /z` trouvent tout ;
- deuxième appel sans `/z` : seul le premier nœud est trouvé, ce qui reproduit le symptôme de Duncan ;
- deuxième appel avec `/z` : tout est retrouvé, y compris quand les nœuds périmés répondent avec leur ancien numéro ;
- `/d` : conforme sur DOOM3X10 et SPECIAL ; une liaison coupée dans le faux MC2 est signalée avec les numéros du `.dsc` ;
- boucles (tore DOOM3X10) : aucun nœud démarré n'est remis à zéro ;
- lien vraiment vide ;
- jamais de poke `0xC0` vers la racine ;
- la sortie est relue par le `lex()` de mtest ;
- format de vitesse `%4.2fM`.

**Essai réel par Duncan :**
1. `pspy /r /i > a.txt`, deux fois de suite, sans `/z` : on doit voir le symptôme.
2. Puis `pspy /r /z /i > b.txt`, deux fois de suite.
3. Puis `pspy /r /z | mtest`.

Il renvoie `a.txt`, `b.txt` et le résultat de mtest.

## Laissé au constructeur

- Noms internes, découpage des fichiers de l'adaptateur, format exact des lignes `/i`.
- Délais d'attente des sondes : ceux d'ispy, sans les modifier sauf besoin mesuré.
