# Convertisseur INMOS <-> UniLink : schéma complet et voyants

Document pour Duncan (2026-12-14, mis à jour le même jour pour son boîtier fait maison). Il répond à deux questions :
- peut-on ajouter des LED sur les resets et sur les liens (Link In, Link Out) du convertisseur INMOS <-> UniLink, et où, avec quelles résistances ?
- refaire un schéma complet du convertisseur.

**Réponse courte :** oui, mais pas en branchant une LED directement sur les signaux. Il faut un petit circuit par voie : deux boîtiers logiques (un 74HCT123 et un 74HCT14), quelques résistances et condensateurs, quatre LED. Les sections 4 à 6 donnent le schéma, les valeurs et la liste du matériel ; la section 3.1 donne les points de prélèvement dans le boîtier de Duncan.

Notation des valeurs : 1k = 1 kilohm, 470R = 470 ohms, 100n = 100 nF.

## 1. Sources et convention de sens

- Le schéma du convertisseur vient du manuel Parsytec « Cables and Connectors », section 12 « Converter Box LNK-CONV-4 », p. 23-24 (`par-cable2.pdf`, pages 26-27 du PDF).
  - Le boîtier LNK-CONV-4 convertit **quatre voies**. Chaque voie porte un lien et les deux resets.
  - Dans le sens TTL -> UniLink, ce sont des **26LS31** (pilotes différentiels). Dans le sens UniLink -> TTL, des **26LS32** (récepteurs différentiels). L'alimentation passe par un transformateur, un pont et un régulateur 7805.
- **Le boîtier de Duncan est fait maison** (message de Duncan, 2026-12-14). Les quatre liens passent par un couple 26LS31/26LS32, et les quatre resets par un autre couple. Le LNK-CONV-4 d'origine, lui, mélange un lien et un reset dans chaque boîtier. Le schéma de la section 3 reste valable signal par signal ; seule la répartition sur les boîtiers change (section 3.1).
- Duncan parle de « 26LM31 et 26LM32 ». Aucun circuit ne porte cette référence. Ce sont très probablement des **26LS31 / 26LS32** (AM26LS31, AM26LS32A chez TI, ou DS26LS31/32 chez National), dont le brochage est le même chez tous les fabricants. **À vérifier : le marquage exact des boîtiers.**
- Les numéros de broches viennent du schéma Parsytec. Je les ai vérifiés sur les fiches techniques TI AM26LS31 et AM26LS32A.
- **Sens des signaux.** Les noms du côté TTL sont donnés du point de vue du convertisseur :
  - **Link In** et **/Reset In** **entrent** dans le convertisseur. Ils viennent de la carte INMOS (B008 ou B004) et partent vers le MC2.
  - **Link Out** et **/Reset Out** **sortent** du convertisseur vers la carte INMOS. Ils viennent du MC2.
  - Les resets sont actifs à l'état bas côté TTL (d'où le « / »). Côté UniLink, ils sont différentiels.

## 2. Brochage des connecteurs

| Lemo TTL (côté INMOS) | Signal | | Lemo UniLink (côté MC2) | Signal |
|---|---|---|---|---|
| 2 | /Reset Out (sortie) | | 1 | RESETOUT+ |
| 7 | /Reset In (entrée) | | 2 | RESETOUT- |
| 3 | Link Out (sortie) | | 3 | LINKOUT+ |
| 6 | Link In (entrée) | | 4 | LINKOUT- |
| 4 et boîtier | masse | | 5 | LINKIN- |
| 1, 5, 8 | non connectées | | 6 | LINKIN+ |
| | | | 7 | RESETIN- |
| | | | 8 | RESETIN+ |
| | | | boîtier | masse |

## 3. Schéma d'une voie du convertisseur (redessiné d'après Parsytec)

Les quatre chemins d'une voie. Les numéros entre parenthèses sont les broches des Lemo, les autres sont les broches des circuits.

```
 Côté TTL (Lemo TTL)                              Côté UniLink (Lemo UniLink)

                        26LS31, pilote 1
 Link In    (6) >--+-------> 1 A        Y 2 -----------------> (3) LINKOUT+
                   |                    Z 3 -----------------> (4) LINKOUT-
                  [1k]
                   |
                  GND

                        26LS31, pilote 2
 /Reset In  (7) >--+-------> 7 A        Z 5 -----------------> (1) RESETOUT+
                   |                    Y 6 -----------------> (2) RESETOUT-
                  [1k]
                   |
                  VCC
                                                          VCC
                        26LS32, récepteur 1                |
                                                          [1k]
 Link Out   (3) <--[100R]--- 3 Y        B 1 <-----+--------+---< (5) LINKIN-
                                                  |
                                                [120R]
                                                  |
                                        A 2 <-----+--------+---< (6) LINKIN+
                                                           |
                                                          [1k]
                                                           |
                                                          GND
                                                          VCC
                        26LS32, récepteur 2                |
                                                          [1k]
 /Reset Out (2) <----------- 5 Y        A 6 <-----+--------+---< (7) RESETIN-
                                                  |
                                                [120R]
                                                  |
                                        B 7 <-----+--------+---< (8) RESETIN+
                                                           |
                                                          [1k]
                                                           |
                                                          GND

 26LS31 : G (4) -> VCC, /G (12) -> GND, VCC (16), GND (8)
 26LS32 : G (4) -> VCC, /G (12) -> GND, VCC (16), GND (8)
```

Ce que font les résistances :
- **Link In : 1k vers la masse.** Une entrée débranchée lit un lien au repos (niveau bas).
- **/Reset In : 1k vers VCC.** Une entrée débranchée lit « pas de reset ».
- **Côté UniLink, 1k / 120R / 1k sur chaque paire reçue :** la 120R adapte la ligne. Les deux 1k polarisent la paire pour qu'un câble débranché donne « lien au repos » et « pas de reset ».
- **100R en série sur Link Out :** amortit la ligne vers la carte INMOS.
- **Sens des resets :** /Reset In bas (reset demandé) donne RESETOUT+ haut. RESETIN+ haut donne /Reset Out bas. Le pilote 2 utilise sa sortie inversée Z pour RESETOUT+, et le récepteur 2 a ses entrées croisées.

**Autres voies du LNK-CONV-4.** Un 26LS31 contient quatre pilotes et un 26LS32 quatre récepteurs : dans le boîtier d'origine, un couple de boîtiers sert deux voies. Le manuel ne dessine qu'une voie. Broches des sections (fiches TI) :

| Section | 26LS31 : entrée A, sortie Y, sortie Z | 26LS32 : entrée A, entrée B, sortie Y |
|---|---|---|
| section 1 | 1, 2, 3 | 2, 1, 3 |
| section 2 | 7, 6, 5 | 6, 7, 5 |
| section 3 | 9, 10, 11 | 10, 9, 11 |
| section 4 | 15, 14, 13 | 14, 15, 13 |

### 3.1 Le boîtier de Duncan : un couple de circuits pour les liens, un autre pour les resets

Les quatre boîtiers se répartissent ainsi :

| Boîtier | Contenu | Section n (n = 1 à 4) |
|---|---|---|
| 26LS31 « liens » | les 4 Link In (TTL -> UniLink) | entrée A = Link In de la voie n |
| 26LS32 « liens » | les 4 Link Out (UniLink -> TTL) | sortie Y = Link Out de la voie n |
| 26LS31 « resets » | les 4 /Reset In | entrée A = /Reset In de la voie n |
| 26LS32 « resets » | les 4 /Reset Out | sortie Y = /Reset Out de la voie n |

Points de prélèvement pour les voyants, en supposant que la section n sert la voie n (**à vérifier sur la carte**) :

| Voie | Link In : 26LS31 « liens » | Link Out : 26LS32 « liens » | /Reset In : 26LS31 « resets » | /Reset Out : 26LS32 « resets » |
|---|---|---|---|---|
| voie 1 | broche 1 | broche 3 | broche 1 | broche 3 |
| voie 2 | broche 7 | broche 5 | broche 7 | broche 5 |
| voie 3 | broche 9 | broche 11 | broche 9 | broche 11 |
| voie 4 | broche 15 | broche 13 | broche 15 | broche 13 |

Prélever les sorties Link Out directement sur la broche du 26LS32, **avant** une éventuelle résistance série.

Deux points à contrôler dans un montage maison, parce qu'ils comptent pour la sonnerie du NCM :
- **Polarisation des paires reçues côté UniLink.** Le 26LS32A met sa sortie à l'état **haut** quand ses entrées sont en l'air (fiche TI, « open input fail-safe »). Pour un reset, c'est sans danger : haut veut dire « pas de reset ». Pour un lien, c'est gênant : un lien au repos est **bas**. Sans les 1k / 120R / 1k du montage Parsytec (LINKIN+ tiré vers la masse, LINKIN- vers VCC), une voie dont le câble UniLink est débranché envoie un niveau haut permanent au transputer, qui le prend pour un début de paquet.
- **Sens des resets.** Il faut que /Reset In bas (la B008 demande un reset) donne RESETOUT+ haut et RESETOUT- bas, comme dans le montage Parsytec (pilote branché par sa sortie inversée Z sur RESETOUT+). Si les fils + et - sont inversés, le MC2 voit un reset permanent quand la B008 n'en demande pas. Le voyant /Reset In montre ce que la B008 envoie ; un voltmètre sur les broches 1 et 2 du Lemo UniLink montre ce qui part vers le MC2.

**Alimentation** (même page) : transformateur (primaire 220 V, ou deux fois 110 V), pont de diodes, condensateur de filtrage, régulateur **7805**, condensateur de sortie. Le 5 V régulé alimente tous les 26LS31/32 et alimentera aussi les voyants.

## 4. Pourquoi pas une LED directement sur les signaux

- **Les liens sont trop rapides pour l'œil.** À 20 Mbit/s, un bit dure 50 ns et le lien est au niveau bas au repos. Une LED branchée sur le lien resterait presque éteinte : elle ne luirait faiblement que pendant un gros transfert. Un acquittement isolé (deux bits) serait invisible.
- **Une LED chargerait la ligne.** Une LED consomme 2 à 10 mA. Côté B008, les liens du C004 sortent à travers des résistances série de 56 ohms (schéma B008, p. 53) ; la sortie du 26LS32 n'est garantie au niveau haut qu'à partir de 2,5 V pour 0,44 mA (fiche TI). Ajouter ce courant déforme le signal et peut provoquer des erreurs de lien.
- **Certains resets sont courts.** Une impulsion de reset de quelques millisecondes ne se verrait pas.

**Solution :** prélever chaque signal avec une entrée logique, qui ne consomme presque rien (±1 µA, quelques pF), et **allonger** chaque impulsion pour que l'œil la voie. C'est la logique qui alimente la LED, jamais le signal lui-même.

On prend la famille **HCT** (et non HC) parce que la sortie du 26LS32 est au niveau TTL (2,5 V minimum à l'état haut). Les entrées HCT reconnaissent un niveau haut dès 2 V ; les entrées HC demandent 3,15 V (à 4,5 V).

## 5. Schéma des voyants (pour une voie)

Il faut quatre voyants par voie. Le tableau donne les broches pour une voie du montage Parsytec ; pour le boîtier de Duncan, prendre les broches de la section 3.1.

| Voyant | Signal | Sens | Point de prélèvement | Entrée du circuit à LED |
|---|---|---|---|---|
| Link In | Link In | B008 -> MC2 | 26LS31 broche 1 (entrée du pilote 1) | 74HCT123 broche 2 |
| Link Out | Link Out | MC2 -> B008 | 26LS32 broche 3 (sortie du récepteur 1, **avant** la 100R) | 74HCT123 broche 10 |
| /Reset In | /Reset In | B008 -> MC2 | 26LS31 broche 7 (entrée du pilote 2) | 74HCT14 broche 1 |
| /Reset Out | /Reset Out | MC2 -> B008 | 26LS32 broche 5 (sortie du récepteur 2) | 74HCT14 broche 5 |

### 5.1 Activité d'un lien : monostable redéclenchable (74HCT123)

Chaque front montant du lien (chaque paquet commence par un bit à 1) relance un monostable de 45 ms. Un paquet isolé donne un éclair bien visible, un trafic continu garde la LED allumée. Le 74HCT123 contient deux monostables : un pour Link In, un pour Link Out.

```
 Monostable 1 du 74HCT123 : voyant Link In

                        VCC
                         |
                       [100k]   Rext
                         |
                         +---------------- 15  1Rext/Cext
                         |
                       [1 µF]   Cext (céramique ou film, non polarisé)
                         |
                         +---------------- 14  1Cext
                         |
                        GND

 Link In (prélèvement) >-------------------  2  1B   (front montant)
 GND --------------------------------------  1  1A
 VCC --------------------------------------  3  /1RD
                                             4  /1Q ---[K  LED  A]---[1k]--- VCC
                                            13  1Q  (non connectée)

 Monostable 2 : voyant Link Out, même montage avec les broches
   10 (2B) <- Link Out,  9 (2A) -> GND,  11 (/2RD) -> VCC,
   12 (/2Q) -> LED,  7 (2Rext/Cext),  6 (2Cext) -> GND,  5 (2Q) non connectée.

 74HCT123 : VCC broche 16, GND broche 8, 100n entre 16 et 8.
```

- **Durée de l'éclair :** tW = 0,45 x Rext x Cext = 0,45 x 100k x 1 µF = **45 ms** (fiche Philips 74HC/HCT123, K = 0,45 à 5 V). Avec Rext = 220k, l'éclair dure environ 100 ms. Rext doit rester entre 2k et 1 M.
- **Vitesse :** le 74HCT123 accepte des impulsions de déclenchement de 20 ns (25 °C, 4,5 V ; 25 ns de -40 à 85 °C). Un bit à 20 Mbit/s dure 50 ns : il est bien vu.
- **Condensateur :** la fiche recommande de relier la broche Cext (14, et 6) à la masse. Le condensateur se trouve donc entre la broche Rext/Cext et la masse.
- **Mise sous tension :** le monostable peut donner une impulsion à l'allumage (fiche, §13.2). Un éclair des voyants de lien à l'allumage est donc normal : il sert de test des LED.
- **LED :** l'anode va à la 1k, elle-même reliée à VCC, et la cathode à /Q. /Q passe à l'état bas pendant l'éclair et absorbe environ 3 mA.

### 5.2 Resets : allongeur d'impulsion (74HCT14)

Le voyant doit rester allumé **tant que le reset dure**, et encore un peu après, pour qu'une impulsion courte se voie. Deux inverseurs à seuil (trigger de Schmitt) et un réseau RC suffisent.

```
 Voyant /Reset In (portes 1 et 2 du 74HCT14)

 /Reset In (prélèvement)
      |
      v                    1N4148
      1 |>o 2 ---------[A      K]---[470R]---+--------+------ 3 |>o 4 ---+
                                             |        |                  |
                                          [100n]   [470k]           [K LED A]
                                             |        |                  |
                                            GND      GND               [1k]
                                                                         |
                                                                        VCC

 Voyant /Reset Out : même montage avec les portes 3 et 4
   /Reset Out -> broche 5,  broche 6 -> diode -> 470R -> RC -> broche 9,
   broche 8 -> LED.

 74HCT14 : VCC broche 14, GND broche 7, 100n entre 14 et 7.
           Portes 5 et 6 inutilisées : entrées 11 et 13 à la masse.
```

Fonctionnement : pendant un reset, /Reset est bas, donc la sortie de la première porte est haute. Elle charge vite le 100n à travers la diode et la 470R. La deuxième porte voit le condensateur chargé : sa sortie passe à l'état bas et allume la LED. Quand le reset cesse, la diode bloque et le 100n se décharge lentement dans la 470k.

Valeurs calculées avec les seuils du 74HCT14 (fiche TI SN74HCT14, à 4,5 V : basculement montant 1,2 à 1,9 V, descendant 0,5 à 1,2 V) :
- **Charge :** 470R x 100n = 47 µs. Un reset de plus de **35 µs environ** allume le voyant à coup sûr. Les resets des cartes hôtes et du NCM durent bien plus longtemps.
- **Décharge :** 470k x 100n = 47 ms. Le voyant reste allumé **50 à 95 ms** après la fin du reset.
- **Courant de charge** au début : environ 8 mA, sous la limite de 25 mA par sortie.

Avec 220k et 220n à la place de 470k et 100n, le temps d'extinction est le même. En contrepartie, le circuit devient moins sensible aux fuites, mais ne voit plus que les resets de plus de 75 µs environ.

### 5.3 Option : voyant de mise sous tension

`VCC ---[1k]---[A LED K]--- GND`, après le 7805.

## 6. Liste du matériel

| Par voie | Quantité |
|---|---|
| 74HCT123 (double monostable redéclenchable) | 1 |
| 74HCT14 (six inverseurs à seuil) | 1 |
| Condensateur céramique 100n (découplage des deux boîtiers) | 2 |
| Résistance 100k (Rext) | 2 |
| Condensateur 1 µF céramique X7R ou film (Cext) | 2 |
| Diode 1N4148 | 2 |
| Résistance 470R | 2 |
| Condensateur 100n (allongeur de reset) | 2 |
| Résistance 470k | 2 |
| LED 3 mm « haut rendement » ou « faible courant » (bien visible à 2-3 mA) | 4 |
| Résistance 1k (LED) | 4 |

Pour les quatre voies du LNK-CONV-4 : multiplier par quatre.

- **Couleurs suggérées :** vert pour Link In, jaune pour Link Out, rouge pour les deux resets.
- **Résistance des LED :** 1k donne environ 3 mA avec une LED rouge, verte ou jaune (tension de seuil de 1,8 à 2,2 V). Pour une LED ordinaire de 20 mA, qui serait pâle à 3 mA, passer à 470R (environ 6 mA). Pour une LED bleue ou blanche (environ 3 V), prendre 470R. Ne pas descendre sous 220R : chaque sortie est limitée à 25 mA, et chaque boîtier à 50 mA en tout.
- **Consommation ajoutée :** au plus 16 LED x 3 mA, soit environ 50 mA. Les boîtiers HCT consomment quelques microampères. Les 26LS31/32 consomment déjà jusqu'à 70-80 mA chacun (fiches TI). **Vérifier que le 7805 et son radiateur ont cette marge.**

## 7. Montage

- Dans le boîtier de Duncan, le plus simple est de faire deux plaquettes : une près du couple « liens » (quatre 74HCT123, un par voie), une près du couple « resets » (quatre 74HCT14, un par voie ; trois suffiraient, à raison de trois resets par boîtier, mais le câblage serait moins lisible).
- Monter les voyants sur une petite plaquette, près des 26LS31/32. Prélever les signaux sur les broches indiquées avec des fils **courts (moins de 5 cm)**. Une pince DIP 16 broches, ou un support empilé, évite de souder sur les boîtiers.
- **Ne rien brancher côté UniLink.** Les paires différentielles sont adaptées et polarisées : toute charge ajoutée les déséquilibre.
- Prélever Link Out **sur la sortie du 26LS32**, avant une éventuelle résistance série, pour que celle-ci reste entre la ligne et tout le reste.
- Alimentation : le 5 V et la masse du convertisseur. Un condensateur 100n au plus près de chaque boîtier ajouté.
- Les entrées inutilisées du 74HCT14 vont à la masse ; une entrée CMOS ne doit jamais rester en l'air.

## 8. Essais

1. **À l'allumage :** un éclair possible des voyants de lien (impulsion de mise sous tension du 74HCT123).
2. **Reset :** relancer Helios ou ISPY sur le PC. Le TRAM du slot 0 est réinitialisé, et son port de sous-système aussi (règle des TRAM, guide B008 §2.3.1). La broche 33 du D37 passe donc au niveau bas, et le voyant **/Reset In** doit s'allumer.
3. **Liens :** ISPY explore tous les liens. Si le C004 envoie un lien vers cette voie, le voyant **Link In** clignote ; **Link Out** clignote si quelque chose répond côté MC2.
4. **Sonnerie du NCM** (avec `pa_c.d` en mode `inmos`) : le voyant **/Reset In** reste allumé pendant la sonnerie. Ensuite, **Link Out** s'allume quand le NCM envoie ses 15 octets, puis **Link In** quand `pa_c.d` les renvoie. C'est exactement l'étape qui n'a jamais abouti : les voyants montreront où elle s'arrête.

## 9. À vérifier sur le convertisseur de Duncan

- Le marquage exact des circuits (« 26LM31 » n'existe pas ; 26LS31 probable).
- Le boîtier est fait maison : comparer son câblage au schéma de la section 3, en particulier les résistances 1k / 120R / 1k sur les paires reçues (section 3.1).
- Le sens des resets : RESETOUT+ doit monter quand /Reset In descend.
- Quelle section des 26LS31/32 sert quelle voie (quel Lemo).
- La marge du régulateur 7805 pour 50 mA de plus.

Fiches techniques utilisées : Philips 74HC/HCT123 rév. 03 (2004), TI SN74HCT14 (SCLS225G), TI AM26LS31 (SLLS114M), TI AM26LS32A.
