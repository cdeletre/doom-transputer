# pspy : ispy pour le MultiCluster-2 (reset Parsytec) — conception

Date : 2026-12-17. Statut : approuvé le 2026-12-17 (« oui, écris le plan »), avec un ajout : la comparaison avec un `.dsc`. Modifié le 2026-12-18 à la demande de Duncan : option `/pa` au lieu de `/z`, et lettre INMOS / Parsytec mesurée en fin de ligne (option A choisie).

Demande de Duncan, relayée le 2026-12-17 : « un utilitaire à la sauce ispy | mtest compatible INMOS/Parsytec », qui donne la quantité et la vitesse (en cycles) de la RAM de chaque nœud. Il veut un exécutable DOS autonome, sans Helios.

Choix validés le 2026-12-17 :
- deux exécutables, utilisés comme `ispy | mtest` ;
- pas de compilateur occam pour l'instant.

Sources :
- INMOS TN24 (`~/ref/manuels/inmos-tn24-exploring.*`) ;
- archives ispy/mtest 3.23 d'Andy Rabagliati (`~/ref/ispy/wotug/`), dont `protocol.txt` et `ispytest.txt` ;
- dépôt philpem/INMOS-ispy (`~/ref/ispy/philpem-INMOS-ispy/`, commit 1775a3c du 2026-10-15) ;
- kit de geekdot (`~/ref/ispy/geekdot/TTK/`) : `ispy233.exe` (2.33), `ispy323.exe` (3.23), `MTEST.EXE` ;
- sources Parsytec d'Helios-NG (`~/ref/helios-ng-src/parsytec/` : `pa_reset.c`, `netagent.c`, `rboot.c`) ;
- notes de portage §18.11, §18.23, §18.25.

## Pourquoi

Sur le MC2, ispy ne marche qu'au premier appel après une configuration du NCM. Ensuite, seul le premier nœud répond (souvenir de Duncan, §18.25).

Explication (déduite, §18.23) :
- ispy suppose que tout le réseau est remis à zéro par la broche « subsystem reset » de la B004.
- Sur le MC2, cette broche n'atteint que le premier nœud, par l'entrée utilisateur du NCM.
- Chaque nœud Parsytec remet ses voisins à zéro par son registre matériel à l'adresse `0x000000C0`. Il y écrit 0, 1, 2, 3 puis `1 << lien`, attend 10 ms, puis écrit 0 (`pa_reset.c`, `netagent.c`, `rboot.c`).
- ispy ne fait jamais cette opération. Après un premier passage, les nœuds suivants exécutent encore le routeur de l'appel précédent et ne se laissent plus démarrer.

## Buts

1. **`pspy.exe`** (DOS, mode réel) : ispy, plus un mode Parsytec `/pa` qui remet à zéro chaque voisin muet ou périmé par le registre `0xC0` du nœud déjà démarré, puis le sonde de nouveau.
   - Sans `/pa`, il se comporte comme ispy.
   - En mode `/pa`, chaque ligne de transputer finit par une lettre : `p` (Parsytec), `i` (INMOS) ou `-` (non testé). Voir « Lettre INMOS / Parsytec ».
   - Il trouve les 32 nœuds du MC2 **à chaque appel**, après `/r`, sans repasser par le NCM.
2. **Sortie au format ispy 3.23**, lisible par le `mtest.exe` 3.23 d'origine. `pspy /r /pa | mtest` donne la mémoire et ses cycles par nœud, par exemple `4K,1 2044K,4` (lire « 4 Ko à 1 cycle, puis 2044 Ko à 4 cycles »).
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

- Modifier les programmes chargés sur les nœuds (`check32`, `type32`, `mtest32`…). Ils restent les tableaux d'octets d'origine. Seul ajout : le programme témoin de 32 octets (voir « Lettre INMOS / Parsytec »).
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

**Nom de l'option :** `/pa`, demandé par Duncan le 2026-12-18 (plus parlant que `/z`, le premier choix).
- Le `getparams()` d'origine ne regarde que la première lettre après `/` : `/pa` y serait lu comme `/p` (modèle lu sur l'entrée standard). pspy reconnaît `/pa` en entier, sans tenir compte des majuscules ; `/p` seul garde son sens ; toute autre suite après `/p` affiche l'aide.
- Avec l'ispy d'origine, `/pa` attend un modèle au clavier et semble bloqué (Ctrl-C). À dire dans le README.

**Correction importante (lecture de `check32.occ`, 2026-12-17) :** la sonde n'est pas un peek/poke. Le routeur envoie sur chaque lien un mini-programme de boot de 23 octets. Un nœud qui exécute encore un routeur d'un appel précédent (« périmé ») ne reste pas muet : son routeur répond lui-même avec **son ancien numéro**, comme un de nos nœuds. ispy prend alors ce nœud pour un nœud déjà trouvé, ou s'arrête sur « Check link connections ». C'est sans doute le symptôme vu par Duncan.

Pour distinguer nos nœuds des périmés, en mode `/pa`, le numéro envoyé à chaque routeur porte une **marque de session** : octet haut = session (1 à 255, tirée de l'heure à chaque appel), octet bas = numéro ispy. Une réponse dont la marque n'est pas celle de la session vient d'un nœud périmé. La sortie garde les numéros ispy habituels. Sans `/pa`, les numéros envoyés sont ceux d'ispy, sans marque.

### Ce que `pspy /pa` ajoute

Une fois les 3 résultats reçus pour un nœud N, si au moins un lien est **à remettre à zéro** (règle révisée le 2026-12-18, voir « Relais » plus bas : tout lien non-boot sauf ceux qui mènent à un de nos nœuds **vérifié**, et sauf C004 et lien à moitié), et que N n'est pas la racine B004 (`routelen ≥ 1`), `pspy` fait **une seule fois par nœud** :

1. **Arrêter N** : commande « halt » du protocole (`$FF $FF` puis chemin vide et `TAG.HALT`, comme `stop()` de mtest). N remet ses liens à zéro, sauf le lien de boot, et exécute `OPR #1FF`. Il attend alors un boot sur n'importe quel lien.
2. **Écrire dans le registre de N**, depuis son parent, en mode brut. Pour chaque lien `l` muet ou périmé de N, par des « poke » de boot par lien (octet `0`, adresse sur 4 octets, valeur sur 4 octets) à l'adresse `0x000000C0` : 0, 1, 2, 3, `1 << l`, puis au moins 10 ms d'attente côté PC, puis 0, puis 10 ms d'attente.
   **Précision (2026-12-18, relecture finale) :** les cinq premiers poke partent dans **un seul** paquet iserver, précédés de deux poke de bourrage (valeur 0) à `0x80000070` (`MemStart` du T800/T805, en RAM interne — déduit de la carte mémoire T800 et de ispy, qui charge son code à cette adresse ; à confirmer sur la fiche technique — que le chargement suivant de N écrase) : 63 octets. Le routeur parent passe un paquet en mode brut par segments de 32 octets (`pass.packet`, `size.segment`, `check32.occ` lignes 11 et 36-58) et attend la suite du paquet entre deux segments. Sans bourrage, un paquet de 45 octets serait coupé au milieu du poke de la valeur 3, et la valeur 2 resterait dans le registre pendant cette attente. Avec le bourrage, la coupure tombe pendant que le registre vaut 0, et 1, 2, 3, `1 << l` arrivent coup sur coup, à la vitesse du lien. Le 0 final part dans un paquet séparé, après au moins 10 ms.
3. **Redémarrer N avec `check32`** et lui renvoyer le même numéro. Il refait ses 3 sondes. Les liens qui menaient à nos nœuds répondent comme avant ; les voisins remis à zéro répondent T32.
4. Reprendre ispy normalement.

**Pourquoi tout de suite, et pas dans une deuxième passe :** à ce moment, N n'a encore démarré aucun voisin. ispy ne démarre les voisins d'un nœud qu'après ses sondes (`nextcandidate`). L'arrêt de N ne peut donc couper aucun descendant. Les nœuds reliés à N par une boucle n'ont aucun état qui passe par N.

### Lettre INMOS / Parsytec (ajout du 2026-12-18, option A)

Demande de Duncan : savoir, pour chaque nœud, s'il est INMOS ou Parsytec, par une lettre en fin de ligne, juste avant le résultat de mtest.

**Pourquoi une mesure :** un transputer ne dit pas qui a fait sa carte. Le seul élément propre à Parsytec connu est le registre `0xC0`, en écriture seule (manuel GDS, notes §16). Duncan ne connaît pas de registre lisible propre aux cartes Parsytec (2026-12-18). pspy ne peut donc qu'essayer le registre et regarder si le voisin a été remis à zéro.

**Sens des lettres** (mode `/pa` seulement) :
- `p` : le registre de ce nœud a remis un voisin à zéro pendant cet appel. C'est une preuve.
- `i` : un reset a été essayé par ce nœud sur un voisin dont on sait qu'il tournait, et ce voisin tourne toujours. Carte INMOS, ou reset Parsytec qui ne marche pas comme prévu (H1 à H3 fausses). Si tous les nœuds du MC2 sortent `i`, c'est H1, H2 ou H3 qui est fausse.
- `-` : non testé. C'est toujours le cas de la racine B004, et celui d'un nœud qui n'a, au moment de ses sondes, ni voisin périmé ni voisin en attente de boot.
- Un reset vers un lien muet ne prouve rien (le lien est peut-être vraiment vide) : il ne compte pas pour la lettre.

**Témoin** (révisé le 2026-12-18 pendant l'exécution, voir plus bas « Correction ») : pour savoir si un reset a marché, il faut un voisin qui tourne avant le reset et dont la réponse à la sonde de N dit s'il tourne encore.
- Un lien muet (`qTXXX` de longueur 2) ou périmé de N qui répond T32 (ou T16) après le reset est une preuve : lettre `p`. Un lien muet peut être vraiment vide, mais un lien vide ne devient pas T32.
- Si N n'a aucun voisin périmé et qu'il a un voisin en attente de boot sur le lien `l` (réponse T32), pspy y démarre, à travers N, le **programme témoin** : 32 octets de code transputer écrits pour pspy (ci-dessous). La sonde laisse le voisin en attente de boot (`START` à la fin du programme de sonde, `check32.occ`) : le démarrer à ce moment est donc possible.
- **Ordre révisé le 2026-12-18 (mesuré sur le faux pendant la tâche 4) :** le témoin est démarré **après** la première série de resets de N, sur un lien qui répond T32 au nouveau sondage. Avant cette série, un T32 peut venir du bout d'un relais : le témoin partirait alors dans un nœud lointain que la série ne remet pas à zéro, et ce nœud resterait bloqué. Si la première série n'a donné aucune preuve, pspy fait une **deuxième série** de N, sur le seul lien du témoin. N n'a toujours démarré aucun enfant à ce moment, donc l'arrêt de N reste sans risque (même raison que plus haut). Au plus deux séries par nœud.
- Après le rechargement de N, le lien du témoin répond T32 (lettre `p`) ou par le numéro du témoin, `(session << 8) | 255` (lettre `i`). Dans les deux cas le témoin est ensuite en attente de boot, et le lien est traité comme T32 : aucun nœud n'est perdu.
- Un voisin périmé qui répond encore par son ancien numéro après le reset donne aussi `i`.
- Le numéro 255 est réservé au témoin : en mode `/pa`, au plus 254 transputers.

**Programme témoin** (32 octets, précédés de l'octet de longueur `0x20`, envoyés comme un boot primaire) :
```
21 B0        ajw 16          espace de travail loin du code
D1           stl 1
24 F2 21 F8  mint ; sthf     files de processus (comme la sonde d'ispy)
24 F2 21 FC  mint ; stlf
F0           rev             A = canal d'entree du lien de boot
D2           stl 2
14 72 21 48 F7   ldlp 4 ; ldl 2 ; ldc 24 ; in     lit les 24 octets de la sonde
2h 2l 2F 4F  ldc #hlFF       h, l = chiffres hexadecimaux de la session
DA 1A 72 60 5C 43 FB   stl 10 ; ldlp 10 ; ldl 2 ; ldnlp -4 ; ldc 3 ; out   repond FF, session, 00
21 2F FF     start           retour en attente de boot
```
- Le début (`mint`, `sthf`, `stlf`, `rev`, `ldnlp -4`) reprend le programme de sonde d'ispy, qui répond par ce même lien (`check32.occ` lignes 166-179 ; ses commentaires inversent `sthf` et `stlf`, sans effet). Que `rev` donne le canal du lien de boot est **déduit** de ce programme, à confirmer par l'essai.
- La sonde envoyée par un routeur fait 24 octets (`BOOT ! bootstring; (BYTE thischan)`). Trois octets en réponse font dire au routeur « transputer déjà démarré », avec le numéro tiré des deux premiers (`count = 3`, `check32.occ` lignes 241-248).
- Le code a été vérifié avec `tools/tdis/tdis.py` (2026-12-18).

**Correction (2026-12-18, relecture de `check32.occ` pendant la tâche 3) :** un routeur `check32` ne reconnaît une sonde que sur ses 3 autres liens. Sur son lien de boot (`COMMAND`, ligne 28), les octets de la sonde sont lus comme un paquet de longueur `$B117` et transmis vers son dernier chemin (lignes 77-140) ; le routeur ne répond pas et reste bloqué.
- Un témoin `check32` (premier choix) n'aurait donc jamais répondu par son numéro, et en cas d'échec du reset il aurait été perdu en envoyant des octets parasites dans le réseau. D'où le programme témoin ci-dessus.
- Au deuxième appel, un nœud périmé sondé par son ancien parent l'est sur son lien de boot. Il ne paraît pas muet, comme écrit d'abord : il sert de **relais** (voir ci-dessous).

**Relais (2026-12-18, mesuré sur le faux MC2 pendant la tâche 4) :** la boucle `COMMAND` d'un routeur périmé transmet les 24 octets de la sonde vers son dernier chemin (`OUTPUT[tag[2]]`), et les réponses reviennent par lui. Le sondeur voit donc ce qu'il y a au bout : un nœud en attente (T32), un de nos nœuds avec la bonne marque, lui-même (« moi-même »), un autre périmé ou rien. Sur le faux DOOM3X10, le deuxième appel `/pa` avec les règles de sécurité d'origine trouvait 36 nœuds sur 37 et une fausse liaison. Sur le vrai matériel, `tag[2]` vaut le lien du dernier enfant pour un nœud qui en avait (relais certain) ; pour une feuille, il dépend de la mémoire (relais ou nœud bloqué).

**Règle révisée :** dans la série de resets de N, tous les liens non-boot sont remis à zéro, T32, T16 et « moi-même » compris, sauf :
- C004 et lien à moitié (comme avant) ;
- un lien qui répond « un de nos nœuds `k`, lien `r` » avec la marque de la session **et** qui passe le contrôle de cohérence : `k` existe, son lien `r` n'est relié à aucun autre nœud, et son dernier résultat de sonde sur `r` était T32 ou T16 (N était alors en attente). Un relais ne peut pas passer ce contrôle : le nœud `k` aurait vu, sur `r`, le périmé et non un nœud en attente.

Remettre à zéro un vrai nœud en attente ne change rien pour lui. Ce qui compte est de ne jamais remettre à zéro un de nos nœuds, ce que garantit le contrôle.

**Précision (2026-12-18, trouvée par un test de la tâche 4) :** une réponse avec la marque de la session et le numéro d'un de nos nœuds qui **échoue** au contrôle est classée « non vérifiée » : le lien n'est ni relié ni remis à zéro. Remettre à zéro serait risqué, car un nœud sans registre `0xC0` (ou dont le reset a raté, lettre `i`) garde `PERIME` sur ce lien et ne peut jamais passer le contrôle ; c'est alors lui qui serait remis à zéro. Un numéro inconnu reste « périmé » et remis à zéro. Sur un MC2 tout Parsytec, un relais qui imite un de nos nœuds est remis à zéro de toute façon par le nœud qui le voit sur un lien non-boot (réponse « périmé »).

**Risque restant (déduit) :** avant d'être remis à zéro, un relais pousse les octets de la sonde vers un nœud qui peut être déjà en attente ; ce nœud est alors au milieu d'une commande de boot. S'il est sondé ensuite, il paraît muet et la série de resets de son sondeur le nettoie. S'il doit être chargé par un parent qui a déjà fait sa série, le chargement peut échouer : pspy le dit alors clairement (« chargement rate ... relancer pspy »), sans planter.
- **Risque connu (déduit, existe déjà avec ispy) :** avant ce reset, le périmé transmet les octets de la sonde sur son ancien chemin. S'ils atteignent un nœud en attente de boot, la sonde y est inoffensive (elle finit par `START`), mais l'octet qui la suit pourrait être pris pour un petit programme. À surveiller dans l'essai de Duncan.

**Affichage :** pspy met ` p`, ` i` ou ` -` dans le champ `info` du nœud, qu'ispy écrit déjà après le `]` (`writeup()`, `cklib.c`). La ligne devient `... ] p`, et mtest donne `... ] p 2044K,4` : le `lex()` d'origine et celui de philpem ignorent ce qui suit le `]`, puis mtest ajoute une espace et son résultat (vérifié dans les deux sources, 2026-12-18). Les lignes C004 n'ont pas de lettre. Sans `/pa`, pas de lettre.

**Coût :** un démarrage de `check32` de plus par nœud testé. L'arrêt et le rechargement de N avaient déjà lieu quand il y avait un lien muet.

**En sortie :** comme ispy, `pspy` laisse les routeurs tourner sur tous les nœuds, sinon `mtest` ne pourrait pas recharger les nœuds par eux. Pour relancer `mtest`, on relance d'abord `pspy`.

**Règles de sécurité :**
- **Jamais de reset `0xC0` sur la racine** (le T800 de la B004). Ce n'est pas une carte Parsytec : son adresse `0xC0` serait de la mémoire. Le premier nœud du MC2 est remis à zéro par `/r`, comme avec ispy.
- **Jamais de reset sur un lien qui mène à un de nos nœuds vérifié** (bonne marque de session et contrôle de cohérence, voir « Relais »), ni sur un lien C004 ou à moitié. Une boucle du réseau n'est donc jamais coupée. Les liens T32, T16 et « moi-même » sont remis à zéro (règle révisée le 2026-12-18) : un vrai nœud en attente le reste.
- Le seul nœud démarré qui peut être remis à zéro est le témoin (numéro 255), démarré exprès et pas encore dans la carte.
- Les nœuds déjà trouvés derrière N ne sont pas touchés. Leur lien de boot reste N, et le routeur de N est sans état en dehors de son numéro et de son lien de boot.
- Sur une carte non Parsytec (les T805 spéciales ?), l'écriture à `0xC0` touche au pire la mémoire externe de N, qui va de toute façon être rechargé : sans risque.
- La GDS-II a le même registre `0xC0` : bits 0 à 3 pour le reset des liens, bit 4 pour le reset du G300 (notes §16). La séquence ne met jamais le bit 4 : sans risque.

**Hypothèses à vérifier sur le MC2** (déduites, à confirmer par Duncan) :
- H1 : un nœud arrêté par `OPR #1FF` accepte un poke de son parent à l'adresse `0xC0`, et ce poke atteint bien le registre matériel.
- H2 : le reset du lien `l` atteint le voisin relié par le lien `l` (le NCM câble le niveau reset comme le niveau lien, manuel NCM p. 52).
- H3 : la séquence 0, 1, 2, 3, `1 << l` ne remet pas à zéro les voisins des liens 0 et 1 au passage. Helios l'utilise telle quelle sans tuer le parent, mais il écrit les cinq valeurs coup sur coup (quelques instructions, de l'ordre de 0,1 à 0,3 µs entre deux écritures, déduit). **pspy ne la reproduit pas à l'identique** (corrigé le 2026-12-18) : ses écritures arrivent par le lien, 9 octets par poke, soit quelques µs entre deux valeurs à la vitesse du lien, et le 0 qui précède 1 reste dans le registre pendant que le routeur parent attend la fin du paquet (quelques dizaines de µs, déduit). Si le registre est un simple verrou de bits qui remet à zéro dès qu'un bit est à 1, quelques µs de 1, 2 ou 3 suffiraient peut-être à remettre à zéro les voisins des liens 0 et 1 de N, dont parfois son parent. Déduit, à confirmer. Symptôme d'une H3 fausse : `pspy : chargement rate du noeud N, relancer pspy` juste après des lignes `# reset Parsytec : noeud N …` dans le journal `/j`, le parent de N étant perdu.

Pas d'étape d'essai séparée : l'essai réel décrit plus bas, avec `/i` et `/j`, montre directement si H1 tient.

Si H1 est fausse, ce sera une nouvelle demande, hors de cette version : il faudra modifier `check32` pour qu'il fasse le reset lui-même. On aura alors besoin du toolset occam 2 D7305 sous DOSBox : philpem l'automatise (`tools/occam-build.sh`), et l'archive est conservée sur transputer.classiccmp.org.

### Diagnostic

- Avec `/i` (informations), `pspy` écrit chaque reset Parsytec sur la sortie d'erreur, sous la forme `# reset Parsytec : nœud 5 lien 2`, et dit ce que le lien est devenu.
- **Journal `/j fichier` (ajout du 2026-12-18, relecture finale).** Sous DOS, `COMMAND.COM` ne redirige pas la sortie d'erreur, et la trace du deuxième appel fait environ 240 lignes. `/j fichier` écrit les lignes de trace de `pspy` (`# session Parsytec`, `# reset Parsytec`, `# lien`, `# temoin`, `# lettre`, et le message `chargement rate`) dans ce fichier, avec ou sans `/i` ; avec `/i`, elles restent aussi sur la sortie d'erreur. La sortie standard ne change pas. Chaque ligne est vidée aussitôt (un blocage laisse le journal à jour). Fichier impossible à ouvrir : `pspy : journal %s impossible a ouvrir` sur la sortie d'erreur et code de sortie 1, avant toute exploration. La lettre `j` était libre dans `check.c`.
- Un lien toujours muet après le reset garde `...` dans la carte, comme dans ispy.

## Comparaison avec un `.dsc` (ajout du 2026-12-17)

`pspy /d fichier.dsc [/u n] [/e]` compare le réseau trouvé au plan du `.dsc`, après l'exploration.

- **Plan attendu :** lecture par `dsc.c` de `ncmcfg`, puis liens physiques par `route.c`, comme les commute `ncmcfg` (renumérotation pair/impair). Avec `/e`, on garde les liens du fichier, comme `ncmcfg -x`.
- **Entrée utilisateur :** `/u n` (1 par défaut). L'hôte `10000` du fichier est l'entrée `n` ; `1000k` est l'entrée `k`. Le voisin de la racine B004 doit être le processeur relié à l'entrée `n`, par le lien physique prévu. Les autres entrées ne sont pas vues par `pspy` : elles sont signalées « non vérifiées ».
- **Appariement :** on part du voisin de la racine et on suit les liens. Un lien `l` du nœud trouvé correspond au lien `l` du processeur prévu. Comme les numéros de lien sont physiques, le parcours est déterministe. Si la racine a plusieurs voisins transputers, on essaie chacun comme point de départ et on garde celui qui donne le plus de liaisons conformes.
- **Rapport :** des lignes `#` à la fin de la sortie standard. mtest ne les prend pas pour des transputers, mais son `lex()` (sources 3.23 de wotug et de philpem, `cklib.c` ligne 354) les recopie dans sa sortie avec un `#` de plus (`## dsc : ...`) (correction 2026-12-18) ; elles restent dans le fichier quand Duncan redirige la sortie. On y trouve :
  - la correspondance « nœud pspy = processeur du `.dsc` » ;
  - les liaisons manquantes, en trop ou vers un autre lien, nommées avec les numéros du `.dsc` (`17 L3 - 18 L1`) ; dans « en trop », un nœud trouvé qui n'est apparié à aucun processeur du plan est nommé `pspy N` (numéro de la carte de `pspy`, précision du 2026-12-18) ;
  - les processeurs non atteints ;
  - un bilan, par exemple `# dsc : 33/33 processeurs, 71/71 liaisons conformes`.
- **Code de sortie :** 1 s'il y a une différence, comme ispy avec un modèle.

## Base de code et licence

- On part de **philpem/INMOS-ispy**, pris directement sur GitHub au commit `1775a3c` (pas depuis `~/ref/`), la version la plus récente : corrections C004, modèles d'entrée corrigés, tests. On n'en prend que `check.c`, `cklib.c`, `mtest.c`, leurs en-têtes et les tableaux d'octets.
- Couche hôte DOS : on remplace `b004link.c` et `b004asm.asm` par un adaptateur vers `link_c012.c` de `ncmcfg`.
- Licence d'origine : « freely used, provided above credits remain intact », et pour mtest « Any modifications must be distributed in source ».
  - On garde tous les crédits.
  - Le code vit dans `tools/pspy/`, avec un fichier `NOTICE` qui cite Andy Rabagliati, Jeremy Thorp, Christoph Niemann et philpem.
  - Ce dossier n'est pas sous la licence MIT du dépôt.
  - Le dépôt public satisfait la condition de diffusion des sources.

## Où et comment

- Dossier `tools/pspy/` ; exécutables dans `build/pspy/` (`pspy.exe`, `mtest.exe`).
- Compilation DOS avec OpenWatcom (`wcl -bt=dos -ml`), comme `ncmcfg`.
- Compilation Linux des mêmes sources avec un faux lien, pour les tests.
- Cible `make check-pspy`.
- Branche `pspy`, partie de `ncmcfg-2` pour reprendre `link_c012.c`. Rien n'est poussé sans accord.

## Tests

**Faux MC2 en C** (`fakemc2.c`), au niveau du protocole, sans émuler le jeu d'instructions :
- Des nœuds T800 reliés selon un `.dsc` (DOOM3X10, SPECIAL).
- États : en attente de boot, avec réponse aux peek et poke ; démarré « type » ; démarré « check32 », qui route selon `protocol.txt` et sonde ses liens ; ou « périmé », c'est-à-dire qui exécute encore le routeur d'un appel précédent et répond aux sondes avec son ancien numéro.
- Le registre `0xC0` remet à zéro le voisin du lien `l`.
- Journal des écritures `0xC0` (ajout du 2026-12-18) : date virtuelle, paquet iserver et segment de 32 octets du routeur parent, date de l'octet suivant reçu par le nœud. Le test exige, pour chaque lien remis à zéro : 0, 1, 2, 3, `1 << l` dans un même paquet, les valeurs non nulles dans un même segment, puis 0 dans un autre paquet au moins 10 ms plus tard, puis au moins 10 ms avant l'octet suivant.
- La reconnaissance du code chargé se fait par taille et somme de contrôle des tableaux d'octets connus.

**Cas à couvrir :**
- premier appel, tout est remis à zéro : `pspy` et `pspy /pa` trouvent tout ;
- deuxième appel sans `/pa` : seul le premier nœud est trouvé, ce qui reproduit le symptôme de Duncan ;
- deuxième appel avec `/pa` : tout est retrouvé, y compris quand les nœuds périmés répondent avec leur ancien numéro ;
- lettre : `p` sur les nœuds du MC2 testés, `-` sur la racine et les nœuds sans témoin, `i` pour un nœud sans registre `0xC0` dans le faux MC2, sans perdre aucun nœud ;
- `/p` seul garde son sens, `/pa` et `/PA` donnent le mode Parsytec ;
- `/d` : conforme sur DOOM3X10 et SPECIAL ; une liaison coupée dans le faux MC2 est signalée avec les numéros du `.dsc` ;
- boucles (tore DOOM3X10) : aucun nœud démarré n'est remis à zéro ;
- lien vraiment vide ;
- jamais de poke `0xC0` vers la racine ;
- la sortie est relue par le `lex()` de mtest ;
- format de vitesse `%4.2fM`.

**Essai réel par Duncan** (révisé le 2026-12-18 : un fichier par appel, `/j`, NCM configuré d'abord) :
0. Configurer le NCM (`ncmcfg doom3x10.dsc`), pour que le premier appel soit vraiment un premier appel sur réseau neuf.
1. `pspy /r /i > a1.txt`, puis `pspy /r /i > a2.txt`, sans `/pa` : on doit voir le symptôme dans `a2.txt`.
2. Puis `pspy /r /pa /i /j j1.txt > b1.txt`, puis `pspy /r /pa /i /j j2.txt > b2.txt`.
3. Puis `pspy /r /pa | mtest > m.txt`.
4. Puis `pspy /r /pa /d doom3x10.dsc /j j3.txt > d.txt`.

Il renvoie `a1.txt`, `a2.txt`, `b1.txt`, `b2.txt`, `m.txt`, `d.txt` et les journaux `j1.txt` à `j3.txt`. Les lettres de `b1.txt` et `b2.txt` disent directement si le reset par `0xC0` marche (`p`) ou non (`i` partout).

## Laissé au constructeur

- Noms internes, découpage des fichiers de l'adaptateur, format exact des lignes `/i`.
- Délais d'attente des sondes : ceux d'ispy, sans les modifier sauf besoin mesuré.

## Ajout du 2026-12-19 : `/t`, test d'une plage d'adresses

Demande de l'utilisateur (notes §18.28) : vérifier les 2 Mo de VRAM des TIP-VPU, en `$90000000`-`$901FFFFF`, que `mtest` ne voit pas. `mtest32` teste depuis le bas de la mémoire, et son tableau `[#4000000]INT` s'arrête à `$8FFFFFFF`.

- **Syntaxe :** `pspy ... /t <n> <adresse> <taille>`. Nœud = numéro de la carte de `pspy` ; adresse et taille en hexadécimal, multiples de 4. Plage dans `[$80000074, $FFFFFFFF]` : les adresses positives sont des registres, et le bas de la RAM interne tient les mots des liens et l'en-tête. Sont refusés aussi : la racine, un C004, un 16 bits. Un seul nœud par appel.
- **Moyen, sans nouveau code transputer :**
  - arrêt du nœud (`TAG_HALT`), puis son parent en mode brut vers lui (`pa_brut`, comme `pa_reset_links`) ;
  - écritures en paquets de 28 poke ;
  - lectures en paquets de 60 mots. Chaque paquet commence par un poke de l'en-tête `$80000070` = `(A55A << 16) | (2 + 4n)`, suivi du peek de l'en-tête et des n peek. Le processus « return packets » de `check32.occ`, chez le parent, lit les 2 premiers octets comme une longueur et renvoie `5A A5` puis les n mots. Déduit des sources, vérifié sur le faux seulement.
- **Test :**
  - lecture du premier mot (présence) ;
  - 2 passes d'écriture puis de relecture. Motif `(a × 9E3779B1) ^ 5A5A5A5A`, puis son complément. Repliement reconnu si la valeur lue est le motif d'une adresse de la plage distante d'une puissance de 2.
  - Code 0 si bon, 1 sinon. Lignes `# memoire` sur la sortie standard et dans le journal `/j`.
- **Faux MC2 :** options `mem=P:A:T[:R]`, `bloque=P:A:T` et `colle=P:M`.
- **Code :** `plage.c`/`plage.h` (licence MIT) ; tests `tests/test_plage.c` et `t_t_*` dans `test_pspy.sh`.
