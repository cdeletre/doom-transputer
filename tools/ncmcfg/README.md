# ncmcfg : configurer le réseau d'un MultiCluster-2 par ConfigIn

`ncmcfg` lit un fichier `.dsc` Parsytec et configure en une fois le réseau d'un MC2/32 par le gestionnaire de réseau (NCM 3.0). Il passe par le lien **Config In**, en mode « non interactif » du NCM (manuel NCM p. 71-73, notes §18.1). C'est l'équivalent de ce que l'on fait à la main dans MTOOL, canal par canal, mais sans la « sonnerie » d'une entrée utilisateur, qui échoue avec `saconfig` / `hconfig` (notes §18.4).

Séquence envoyée : ouverture (`#54494E49`, le NCM renvoie sa version), remise à zéro des NCU (14, sauf `-k`), connexions (11), réservation des processeurs (17), fermeture (99). L'outil ne touche **jamais** au reset ni à l'analyse de la carte hôte.

Licence MIT (voir `LICENSE`).

## Options

```
ncmcfg [-v] [-n] [-u n] [-x] [-k] [-q] [-t ms] [-b adresse | -l lien] fichier.dsc
  -v      version du NCM seulement (aucune configuration)
  -n      afficher le plan sans rien envoyer
  -u n    utilisateur 1..8 (1)
  -x      garder les liens exacts du fichier (sinon renumérotation pair/impair)
  -k      pas de remise à zéro (14)
  -q      silencieux
  -t ms   délai d'attente d'une réponse (5000)
  -b adr  DOS : adresse d'E/S de la carte hôte B004/B008 (0x150)
  -l n    Helios : lien du transputer relié à ConfigIn (0)
```

Codes de sortie : 0 réussite, 1 fichier, plan ou options, 2 lien ou NCM (carte absente, pas de réponse, refus, version invalide).

Une version invalide (octets `0xFF`, majeure hors de 1..9) est fatale. Une version plausible autre que 3 donne seulement un avertissement.

## Les trois essais conseillés, dans l'ordre

1. `ncmcfg -v` : ouvre le mode non interactif et affiche la version. `NCM 3.0` est attendu. Aucun risque : rien n'est configuré. Si rien ne répond, vérifier le câble ConfigIn, que le NCM est démarré (`boot_ncm`) et l'adresse `-b`.
   - **Limite de la version DOS (constatée le 2026-12-14) :** elle parle directement à l'adaptateur de lien (C002/C012) de la carte hôte. Elle ne marche donc que si **le lien de cet adaptateur** va à ConfigIn. Sur une B004 câblée comme pour `boot_ncm -l 3` (ConfigIn sur le lien 3 du transputer de la carte), les octets partent vers le lien 0 de ce transputer, que personne ne lit. Le premier mot n'est jamais acquitté et l'outil répond « ouverture : erreur d'entree-sortie sur le lien » au bout de 5 s. Rien n'a été envoyé au NCM. Même situation sur une B008 si le C012 est relié au TRAM du slot 0 (réglage d'usine).
2. `ncmcfg -n fichier.dsc` : affiche la renumérotation des liens, les connexions par NCU et les processeurs réservés, sans rien envoyer. À relire.
3. `ncmcfg fichier.dsc` : envoie la configuration. Vérifier ensuite dans le moniteur de MTOOL avec `S` (état) et `X` (connexions) que les canaux sont ceux affichés à l'étape 2.

## Version DOS

L'exécutable `ncmcfg.exe` (DOS 16 bits, modèle large) est produit ici avec OpenWatcom v2 :

```
make -C tools/ncmcfg dos     # -> build/ncmcfg/ncmcfg.exe
```

`WATCOM` (défaut `~/opt/openwatcom`) désigne l'installation. Le code est compilé en C89 strict (`-za`), avertissements bloquants.

La couche DOS (`link_dos.c`) parle au C012 de la carte hôte par scrutation (notes §18.9, guide IMS B008 tableau 7 p. 30) : données en `base+0` / `base+1`, état en `base+2` / `base+3` (bit 0). Au démarrage, elle écrit 0 dans `base+2` et `base+3` (interruptions coupées, comme `initC012`). Les délais sont mesurés avec `clock()` (pas de 55 ms). Si les deux registres d'état lisent `0xFF` (bus sans carte), l'outil s'arrête : « aucune carte a l'adresse 0x... », code 2.

Essai en émulateur : sous DOSBox 0.74 (sans carte), `ncmcfg.exe -n pipe3.dsc` donne exactement la même sortie que la version simulée. `-v` y détecte l'absence de carte et sort avec le code 2.

## Version Helios

À compiler sur la machine, avec le compilateur C d'Helios :

```
c -o ncmcfg main.c plan.c dsc.c route.c chan.c ncm.c link_hel.c
```

La couche Helios (`link_hel.c`) suit le listing 13 du *Helios Application Guide* (p. 70-72, notes §18.7) : `LinkData`, puis `Configure` en `Link_Mode_Dumb` si besoin, puis `LinkIn` / `LinkOut` avec délai (en microsecondes). Elle refuse un lien qui porte le réseau Helios. À la fin, le lien reste en mode dumb (il est relié à ConfigIn).

Le dossier `fake_helios/` contient des en-têtes minimaux écrits ici, qui servent seulement à vérifier la syntaxe sur PC (`make check`).

## Tests sur PC

```
make -C tools/ncmcfg check   # tests du coeur, faux NCM, syntaxe Helios, exe DOS si OpenWatcom est là
```

## Points non vérifiés

- **Table de canaux** (`chan.c`) : déduite du manuel NCM (p. 128, 133), jamais comparée à une configuration réelle. L'essai 3 (`S` / `X`) la tranche.
- **GDS-II et processeurs spéciaux** (1100-1800) : la table de la p. 128 est en désaccord avec notes §17.3. On suit §18.5.
- **Code 22** du protocole : non utilisé ; seul le code 17 réserve les processeurs.
- Valeur de retour de `LinkIn` / `LinkOut` (0 = réussite) : déduite du listing 13, à confirmer sous Helios.
- Bits 1-7 des registres d'état du C012 : non documentés ; la détection « carte absente » suppose qu'ils lisent 0 sur une vraie carte.
- Sous Helios, délai et erreur de `LinkIn` ne se distinguent pas : en cas de « pas de reponse » douteux, réessayer avec un `-t` plus grand.

## Sources

- *MultiCluster-2 Network Configuration Manager* (Parsytec), p. 16-23, 69-73, 128-141 : notes §18.1-18.6.
- *Helios Application Guide* (Helios 1.15), p. 70-72 : notes §18.7 ; en-têtes `link.h`, `config.h`, `helios.h` d'Helios.
- *IMS B008 User Guide and Reference Manual*, tableau 7 p. 30, annexe C p. 32-33 : notes §18.9.
