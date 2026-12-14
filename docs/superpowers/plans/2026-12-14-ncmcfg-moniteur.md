# ncmcfg 2 (moniteur, vérification, Windows, dsc2rm) : plan de travail

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**But :** ajouter à `ncmcfg` le moniteur interactif du NCM, la vérification (`-c`) et la relecture (`-r`) de la configuration, le journal (`-j`), la variable `NCMCFG` et une version Windows. Écrire aussi l'utilitaire `dsc2rm` (`.dsc` vers `.rm` Helios avec bloc `Configure`).

**Architecture :**
- Le flux d'écran du NCM (protocole `SS` d'INMOS) est décodé octet par octet (`tt`) vers un écran virtuel 80 × 25 (`vscr`).
- Le moniteur (`moni`) recopie cet écran sur une console propre à chaque système (`con_*`). La vérification (`verif`) lit le même écran virtuel.
- L'accès aux ports du C012 passe par une petite couche (`port_*`), commune à DOS et Windows.
- `dsc2rm` est un programme à part, qui n'utilise que `dsc.c` et un nouveau `rm.c`.

**Outils :**
- C89 strict ;
- gcc et clang pour les tests ;
- OpenWatcom v2 (`~/opt/openwatcom`) : `wcl` pour l'exe DOS 16 bits, `wcl386 -bt=nt` pour l'exe Windows console ;
- `make check-ncmcfg`.

**Conception :** `docs/superpowers/specs/2026-12-14-ncmcfg-moniteur-design.md`. La lire en entier avant la tâche 1 : elle fixe les comportements, les messages-clés et les choix tranchés. Les notes §18.17 donnent la table du protocole d'écran.

## Contraintes globales

- **Branche `ncmcfg-2`.** `main` reste à l'étiquette `ncmcfg-1.0`. Ne jamais pousser.
- **C89 strict**, sans `//`, déclarations en tête de bloc, sans `long long`, sans hypothèse sur le signe de `char`. Le code doit passer `-std=c89 -pedantic -Wall -Wextra -Werror`, avec et sans `-funsigned-char`, sous gcc et clang.
- **Gros objets en `static`** : la pile du DOS 16 bits est petite.
- **Messages en français sans accents**, pour la console DOS.
- **En-tête de chaque nouveau fichier** : une ligne de rôle, puis `Licence MIT (voir LICENSE).`
- **Commits :**
  - `make check-ncmcfg` doit passer avant chaque commit (CLAUDE.md) ;
  - message en français, terminé par `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` ;
  - le propriétaire du matériel s'appelle **Duncan**, partout.
- **Non-régression 1.0** : avec un fichier `.dsc` ou `-v`, les options, les sorties et les codes de sortie ne changent pas. Tous les tests actuels passent sans modification.
- **Codes de sortie** : 0 réussite ; 1 fichier, plan ou options ; 2 lien ou NCM ; 3 `-c` a trouvé des différences au niveau lien.
- **Pilote automatique (`-c`, `-r`)** : il n'envoie que 13, `'S'` (83) et `'Q'` (81).
- **Délais** :
  - contact du moniteur : 3000 ms ;
  - silence qui clôt une page : 300 ms ;
  - attente de `Q` sur erreur : 1000 ms ;
  - délai `-t` : 5000 ms par défaut.
- **Textes reconnus à l'écran**, sans tenir compte de la casse : `Enter command`, `Hit any key`, `channel` (ligne de légende), `NCU` suivi d'un nombre, `link`, `reset`.
- **Fichiers `.rm`** : fins de ligne CRLF sur toutes les plateformes.

## Points à surveiller en relecture

Cinq cas qu'aucun test ne viserait sans ce plan. Chacun a un test, dans la tâche qui possède le code.

1. **Un vrai écran `S` qui ne ressemble pas à la fig. 2.4** (en-tête de niveau inconnu, pages vides). `-c` doit échouer bruyamment (code 2), ou signaler des paires absentes (code 3), et jamais dire « conforme » par défaut.
   - Tâche 8 : `t_vf_pages_vides`.
   - Tâche 8 : `t_vf_entete_sans_niveau`.
2. **Un lien corrompu** : longueur de chaîne absurde ou négative, tag inconnu. Pas de blocage, pas d'écriture hors de l'écran.
   - Tâche 1 : `t_tt_longueur_absurde`.
   - Tâche 1 : `t_tt_inconnu`.
   - Tâche 1 : la passe des tests sous ASan/UBSan.
3. **`NCMCFG` vide, ou fait seulement de blancs** : l'outil se comporte comme si la variable n'existait pas.
   - Tâche 6 : `t_main_env_blancs`.
4. **Un texte qui dépasse la ligne 25 ou la colonne 80** : retour à la ligne, défilement, aucun débordement.
   - Tâche 1 : `t_vs_long`.
5. **Un journal impossible à créer** (`-j` vers un dossier absent) : code 1, avant de toucher au lien.
   - Tâche 6 : `t_main_j_refus`.

---

## Carte des fichiers (`tools/ncmcfg/`)

| Fichier | Rôle | Tâche |
|---|---|---|
| `vscr.c/.h` | écran virtuel 80 × 25 | 1 |
| `tt.c/.h` | décodeur du flux d'écran `SS` | 1 |
| `journal.c/.h` | journal `-j`, lien enveloppé | 2 |
| `replay.c/.h` | lien qui rejoue un journal (tests et version simulée) | 2 |
| `fakencm.c/.h` | + mode interactif, injections, touches reçues | 3 |
| `intr.c/.h` | `Ctrl-C` (`signal(SIGINT)`) | 4 |
| `con.h`, `con_sim.c` | console ; version simulée à clavier scripté | 4 |
| `moni.c/.h` | boucle du moniteur | 4 |
| `ncm.c/.h` | + `ncm_send_word` | 4 |
| `port.h`, `port_dos.c` | accès aux ports, DOS | 5 |
| `link_c012.c/.h` | ex-`link_dos.c/.h` (renommé), sur `port.h`, lecture non bloquante | 5 |
| `con_dos.c` | console DOS | 6 |
| `main.c` | modes, `NCMCFG`, `-h`, `-j`, `-c`, `-r`, options simulées | 6, 9, 10 |
| `port_win.c`, `con_win.c` | Windows | 7 |
| `verif.c/.h` | pilote automatique, lecture des pages, comparaison, écriture `.dsc` | 8, 10 |
| `chan.c/.h` | + `chan_inv` | 10 |
| `dsc.c` | + lignes de commentaire `--` | 10 |
| `rm.c/.h`, `dsc2rm.c` | convertisseur | 11 |
| `Makefile`, `README.md`, `tests/…` | à chaque tâche | — |

Chaque nouveau fichier de tests C, `tests/test_<x>.c`, déclare ses fonctions `void t_…(void)`. Elles sont aussi déclarées et appelées par `RUN(…)` dans `tests/test_main.c`, et le fichier rejoint `TESTS` dans le `Makefile`. Les tests du programme simulé vont dans `tests/test_main.sh` (fonction `run nom code motif -- args`).

---

### Tâche 1 : écran virtuel et décodeur du flux d'écran

**Fichiers :**
- Créer `vscr.c`, `vscr.h`, `tt.c`, `tt.h`, `tests/test_tt.c`.
- Modifier `Makefile` et `tests/test_main.c`.

**Interfaces produites :**
```c
/* vscr.h */
#define VS_W 80
#define VS_H 25
typedef struct { char c[VS_H][VS_W]; int x, y; unsigned char dirty[VS_H]; } vscr;
void vs_init(vscr *v);                 /* espaces, curseur (0,0), toutes lignes sales */
void vs_put(vscr *v, int ch);          /* 13 col 0 ; 10 ligne suivante (defile en bas) ;
                                          8 recule ; 9 tab de 8 ; autre : ecrit, avance,
                                          passe a la ligne apres la colonne 79 */
void vs_goto(vscr *v, int x, int y);   /* borne a l'ecran */
void vs_move(vscr *v, int dx, int dy); /* borne */
void vs_clear_eol(vscr *v);  void vs_clear_eos(vscr *v);
void vs_ins_line(vscr *v);   void vs_del_line(vscr *v);
void vs_ins_char(vscr *v, int ch);     void vs_del_char(vscr *v);
int  vs_find(const vscr *v, const char *s);   /* 1re ligne contenant s (casse ignoree), -1 */
void vs_row(const vscr *v, int y, char *out); /* ligne y sans blancs finaux, terminee par 0 ; out >= VS_W+1 */

/* tt.h */
#define TT_NONE 0
#define TT_BEEP 1
#define TT_TERM 2
typedef struct { int state, tag, nbuf; unsigned char buf[8]; long left; int unknown, bad; } tt_dec;
void tt_init(tt_dec *d);
int  tt_byte(tt_dec *d, vscr *v, unsigned char b);   /* TT_NONE / TT_BEEP / TT_TERM */
```

- Le décodeur suit la table de la conception :
  - tag 0 : écran effacé, curseur en (0,0) ;
  - 1-4 : `vs_move` ;
  - 5 : `vs_goto(x, y)` ;
  - 6 : `vs_ins_char` ;
  - 7 : `vs_del_char` ;
  - 8 : chaque octet de la chaîne passe par `vs_put` (rien n'est mis en mémoire) ;
  - 9-12 : effacements, insertion et suppression de ligne ;
  - 13 : `TT_BEEP` ;
  - 15 : `TT_TERM` ;
  - 18 : `vs_put` ;
  - 19 : l'entier en décimal, par `vs_put` ;
  - 25 : un INT32 lu puis ignoré ;
  - 14, 16, 17, 20-24 : ignorés.
- Un tag au-delà de 25 incrémente `unknown`.
- Une longueur de chaîne négative ou supérieure à 65535 incrémente `bad`, et le décodeur revient à l'attente d'un tag.
- Les INT32 sont petit-boutistes, signés en complément à deux.

- [ ] **Étape 1 : écrire les tests qui échouent** (`tests/test_tt.c`). Helper `static void feed(tt_dec *d, vscr *v, const unsigned char *b, int n)`.
  - `t_tt_chaine` : `{8, 5,0,0,0, 'H','e','l','l','o'}` donne la ligne 0 = `"Hello"` et `v.x == 5`.
  - `t_tt_goto` : `{5, 10,0,0,0, 3,0,0,0, 18,'X'}` donne `v.c[3][10] == 'X'`.
  - `t_tt_coupe` : le flux de `t_tt_goto`, coupé à chacun des 11 points possibles (deux appels de `feed`), donne toujours le même écran.
  - `t_tt_entier` : `{19, 0xD6,0xFF,0xFF,0xFF}` donne la ligne 0 = `"-42"`.
  - `t_tt_beep_term` : `tt_byte(..., 13) == TT_BEEP` ; `tt_byte(..., 15) == TT_TERM`.
  - `t_tt_effacements` : deux lignes écrites, `goto(2,0)`, tag 9, donne la ligne 0 tronquée à 2 caractères. Tag 10 en (0,1) efface la ligne 1 et les suivantes. Tags 11 et 12 décalent les lignes.
  - `t_tt_inconnu` : `{200, 18,'A'}` donne `d.unknown == 1` et `'A'` affiché.
  - `t_tt_longueur_absurde` : `{8, 0xFF,0xFF,0xFF,0x7F, 18,'B'}` donne `d.bad == 1` et `'B'` affiché en (0,0).
  - `t_tt_setpoll` : `{25, 1,0,0,0, 18,'C'}` donne `'C'` en (0,0).
  - `t_tt_inschar` : `"ab"`, `goto(0,0)`, `{6,'Z'}` donne `"Zab"`.
  - `t_tt_crlf_defilement` : chaîne `"a\r\nb"` donne les lignes 0 et 1 = `"a"` et `"b"`. 30 chaînes `"Lnn\r\n"` donnent la ligne 0 = `"L06"`, et la ligne 23 = `"L29"` (la ligne 24, vide, porte le curseur).
  - `t_vs_long` : une chaîne de 3000 `'x'` ne plante pas, et donne `0 <= v.x < 80` et `0 <= v.y < 25`.
  - `t_vs_find` : `"Hit any key"` écrit en ligne 24 donne `vs_find(&v, "hit ANY key") == 24`.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec de compilation (`tt.h` absent).
- [ ] **Étape 3 :** écrire `vscr.c` et `tt.c` selon les interfaces. Ajouter `vscr.c tt.c` à `CORE` et `tests/test_tt.c` à `TESTS`. Ajouter à `check` une passe des tests sous sanitizers :
  ```make
  	$(CC) -std=c89 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o $(OUT)/test_asan $(CORE) $(SIM) $(TESTS) && ./$(OUT)/test_asan
  ```
  Cette passe garde toujours les mêmes sources que `test_ncmcfg` (`$(MONI)` y entrera à la tâche 4).
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : `0 echecs`, `check ncmcfg : OK`, l'exe DOS reconstruit.
- [ ] **Étape 5 :** commit « ncmcfg : écran virtuel et décodeur du protocole d'écran SS (guide TDS annexe C.2) ».

### Tâche 2 : journal et rejeu

**Fichiers :**
- Créer `journal.c`, `journal.h`, `replay.c`, `replay.h`, `tests/test_journal.c`.
- Modifier `Makefile` (`journal.c` dans `CORE`, `replay.c` dans `SIM`) et `tests/test_main.c`.

**Interfaces produites :**
```c
/* journal.h : un seul journal par programme */
int  jn_open(const char *path);                      /* 0 / -1 (fopen) */
void jn_wrap(ncm_link *outer, ncm_link *inner);      /* outer : meme lien, trafic journalise */
void jn_close(void);                                 /* vide le tampon et ferme */
/* replay.h (version simulee et tests seulement) */
int  replay_open(ncm_link *l, const char *path, char *err, int errlen);  /* 0 / -1 */
```

- **Format** (conception, « Journal ») :
  - chaque ligne commence par les millisecondes écoulées depuis `jn_open` (`clock()`) ;
  - `out()` de 4 octets écrit `"%ld > %ld\n"` (mot signé décodé) ; une autre taille écrit `"%ld > x"` suivi des octets en hexadécimal ;
  - les octets reçus s'accumulent et sont écrits en lignes `"%ld <"` suivies de `" %02X"` par octet, 16 au plus par ligne ;
  - le tampon est vidé avant chaque `>`, quand il atteint 16 octets, et à la fermeture.
- **Rejeu** :
  - `in()` rend les octets des lignes `<` jusqu'à la prochaine ligne `>`, puis rend -2 ;
  - `out()` compare le mot envoyé à la ligne `>` suivante. S'il diffère, il affiche `"divergence avec le journal (ligne %d)"` sur `stderr` et rend -1.

- [ ] **Étape 1 : tests qui échouent.**
  - `t_journal_ecrit` : faux NCM et `jn_wrap`. On envoie le mot `0x54494E49` puis on lit 8 octets. Le fichier relu contient une ligne qui finit par `" > 1414090313"` et une ligne `<` qui finit par `" 03 00 00 00 00 00 00 00"`.
  - `t_journal_16` : 40 octets reçus d'un coup donnent 3 lignes `<`, de 16, 16 et 8 octets.
  - `t_journal_rejoue` : un fichier écrit à la main, `"0 > 13\n5 < 08 02 00 00 00 4F 4B\n9 > 81\n"`, puis `replay_open`.
    - `out(13)` rend 0 ;
    - `in(7 octets)` rend 0, avec les octets attendus ;
    - `in(1)` rend -2 ;
    - `out(81)` rend 0 ;
    - un `out(83)` de plus rend -1.
  - `t_journal_aller_retour` : un journal écrit par `t_journal_ecrit`, rejoué, rend les mêmes 8 octets.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec (`journal.h` absent).
- [ ] **Étape 3 :** écrire `journal.c` et `replay.c`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK.
- [ ] **Étape 5 :** commit « ncmcfg : journal du trafic (-j, format texte) et lien de rejeu pour les tests ».

### Tâche 3 : faux NCM interactif

**Fichiers :**
- Modifier `fakencm.c`, `fakencm.h`, `tests/test_main.c`.
- Créer `tests/test_fakemoni.c`.

**Interfaces produites** (ajouts à `fakencm`) :
```c
#define FAKE_INJ_SENS 1    /* 1re paire NCU 0 lien affichee "a -> b" */
#define FAKE_INJ_ERREUR 2  /* 1re paire NCU 0 lien affichee "a == xx" */
#define FAKE_INJ_RESET 3   /* 1re paire absente du niveau reset seulement */
#define FAKE_INJ_PLUS 4    /* "90 <> 91" en plus, NCU 0, deux niveaux */
#define FAKE_INJ_PAGE 5    /* en-tete de la 1re page remplace par "??? 0" */
/* champs : int inject; int interactive; int nkeys; long keys[64];
            int keys_other;   touches hors {13,'S','s','Q','q'} recues en mode interactif
            int q_seen;       nombre de 'Q'/'q' recus au menu
   file d'emission q[] agrandie a 8192 octets */
void fakencm_seed(fakencm *f, const ncm_conn *c, int n);   /* connexions deja commutees */
```

- **Comportement du faux NCM, tout en tags `SS`** (`goto`, chaînes, `clear.eos`) :
  - Un mot 13 en attente d'ouverture ouvre le mode interactif. Le faux NCM envoie le menu : titre, lignes `"S: Show NCU status"`, `"Q: Quit"`, puis `"Enter command:"`.
  - Au menu :
    - `S` ou `s` : 4 pages, dans l'ordre NCU 0 niveau lien, NCU 0 niveau reset, NCU 1 lien, NCU 1 reset ;
    - `Q` ou `q` : tag 15, et retour à l'attente d'ouverture ;
    - autre touche : `keys_other++`, et le menu est réaffiché.
  - Une page contient, dans l'ordre :
    - la ligne 2 `"Physical connections of NCU channels"` ;
    - la ligne 3 `"NCU %d     link board"` (ou `reset board`) ;
    - les paires `"%d <> %d"` des connexions de ce NCU, 5 par ligne à partir de la ligne 5 ;
    - la légende de la fig. 2.4 en lignes 20 à 22 (contient `channel`) ;
    - `"Hit any key"` en ligne 24.
  - En page, toute touche passe à la suivante. Après la 4e page, le menu revient.
  - Chaque touche reçue est ajoutée à `keys[]`.
- Le mode non interactif ne change pas. Les tests de `test_ncm.c` et `test_main.sh` passent sans modification.

- [ ] **Étape 1 : tests qui échouent** (`tests/test_fakemoni.c`). On décode avec `tt` + `vscr`.
  - `t_fake_menu` : mot 13, puis décodage : `vs_find(&v, "Enter command") >= 0` et `f.interactive == 1`.
  - `t_fake_pages` : graine `{0,64,0}` puis 13, `S` : la page 1 contient `"NCU 0"`, `"link"` et `"64 <> 0"`. Après 3 touches de plus, la page 4 contient `"NCU 1"` et `"reset"`. Une touche de plus ramène le menu.
  - `t_fake_quitte` : 13 puis `Q` : le dernier octet émis est 15, `f.q_seen == 1`, `f.interactive == 0`.
  - `t_fake_autre_touche` : 13 puis `C` : `f.keys_other == 1`.
  - `t_fake_injections` : chaque `FAKE_INJ_*` donne son motif sur la page attendue (`"->"`, `"=="`, paire absente seulement en page 2, `"90 <> 91"`, `"???"`).
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec.
- [ ] **Étape 3 :** étendre `fakencm.c` et `fakencm.h`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK, anciens tests inchangés.
- [ ] **Étape 5 :** commit « ncmcfg : faux NCM, mode interactif (menu, pages S, injections) ».

### Tâche 4 : moniteur (boucle, console simulée, Ctrl-C)

**Fichiers :**
- Créer `con.h`, `con_sim.c`, `moni.c`, `moni.h`, `intr.c`, `intr.h`, `tests/test_moni.c`.
- Modifier `ncm.c`, `ncm.h`, `Makefile` et `tests/test_main.c`.
- `Makefile` : `intr.c` dans `CORE` ; `con_sim.c` dans `SIM` ; nouvelle variable `MONI := moni.c`, ajoutée aux règles de `test_ncmcfg`, `ncmcfg_sim` et de la passe ASan. Elle n'entre pas dans l'exe DOS avant la tâche 6 : `moni.c` appelle `con_*`, et la console DOS n'existe pas encore.

**Interfaces produites :**
```c
/* ncm.h */
int ncm_send_word(ncm_link *l, long v);     /* l'ancien put_word, rendu public : NCM_OK / NCM_EIO */
/* intr.h */
void intr_arm(void);  void intr_disarm(void);  int intr_hit(void);   /* SIGINT -> drapeau */
/* con.h */
#define CON_NONE (-1)
#define CON_F10  (-2)
#define CON_EXT  (-3)   /* autre touche etendue */
int  con_open(void);  void con_close(void);
void con_row(int y, const char *s);          /* s : VS_W caracteres */
void con_cursor(int x, int y);
int  con_key(void);                          /* CON_NONE, CON_F10, CON_EXT ou 0..255 */
void con_beep(void);
void con_sim_script(const char *keys);       /* con_sim.c seulement */
/* moni.h */
#define MONI_NCM 0          /* termine par le NCM (tag 15) */
#define MONI_LOCAL 1        /* F10 ou Ctrl-C */
#define MONI_NOCONTACT (-1)
#define MONI_EIO (-2)
int moni_run(ncm_link *l, vscr *v, long contact_ms);
```

- **Script de `con_sim`**, un caractère par touche :
  - `!` = `CON_F10` ;
  - `^` = 3 (Ctrl-C) ;
  - `#` = `CON_EXT` ;
  - `<` = 8 ;
  - `|` = 13 ;
  - les autres caractères sont tels quels.
  - Script épuisé : `CON_F10`, pour que les tests se terminent.
  - `con_row`, `con_cursor` et `con_beep` ne font rien.
- **`moni_run`** :
  1. `intr_arm`, puis `vs_init`, puis envoi de 13 par `ncm_send_word`.
  2. Contact : attendre un premier octet, `in(l, b, 1, contact_ms)` ; s'il ne vient pas : `MONI_NOCONTACT`.
  3. Boucle :
     - vider le lien avec `in(l, b, 1, 0)` jusqu'à -2, en passant chaque octet par `tt_byte` ;
     - `TT_TERM` : `MONI_NCM` ; `TT_BEEP` : `con_beep()` ;
     - recopier les lignes sales par `con_row`, puis `con_cursor` ;
     - lire `con_key` :
       - `CON_F10`, la touche 3 ou `intr_hit()` : `MONI_LOCAL` ;
       - 32 à 126, 8, 13 et 27 : envoyés par `ncm_send_word` ;
       - toute autre touche : ignorée.
  - Une erreur d'envoi ou de lien (rc -1) donne `MONI_EIO`.
  - `intr_disarm` à chaque sortie.

- [ ] **Étape 1 : tests qui échouent** (`tests/test_moni.c`, avec le faux NCM).
  - `t_moni_q` : script `"Q"` : `moni_run(..., 50L) == MONI_NCM`, `vs_find(&v, "Enter command") >= 0` et `f.keys_other == 0`.
  - `t_moni_pages` : graine `{0,64,0}`, script `"SSSSSQ"` : `MONI_NCM`, et `f.keys` vaut `{13,'S','S','S','S','S','Q'}`.
  - `t_moni_f10` : script `""` : `MONI_LOCAL` et `f.interactive == 1`.
  - `t_moni_ctrl_c` : script `"^"` : `MONI_LOCAL`, et la touche 3 n'est pas envoyée.
  - `t_moni_filtre` : script `"#<|xQ"` : `f.keys` vaut `{13, 8, 13, 'x', 'Q'}`.
  - `t_moni_muet` : `f.mute_after = 0` : `MONI_NOCONTACT`.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec.
- [ ] **Étape 3 :** écrire `intr.c`, `con_sim.c` et `moni.c` ; exposer `ncm_send_word`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK.
- [ ] **Étape 5 :** commit « ncmcfg : boucle du moniteur interactif, console simulée, Ctrl-C ».

### Tâche 5 : couche des ports et lien C012 commun à DOS et Windows

**Fichiers :**
- `git mv link_dos.c link_c012.c` et `git mv link_dos.h link_c012.h`.
- Créer `port.h` et `port_dos.c`.
- Modifier `main.c` (noms), `Makefile` (`DOSSRC`) et `README.md` (nom du fichier).

**Interfaces produites :**
```c
/* port.h */
int      port_init(void);                     /* 0 ; -1 avec message sur stderr */
unsigned port_in(unsigned addr);
void     port_out(unsigned addr, unsigned val);
/* link_c012.h (renommage) */
int link_c012_init(ncm_link *l, unsigned base);   /* appelle port_init d'abord */
int link_c012_relay(unsigned base, int link);
```

- `link_c012.c` remplace chaque `inp` / `outp` par `port_in` / `port_out`. `port_dos.c` les implémente avec `inp` / `outp` de `conio.h`.
- **Lecture non bloquante** : si `timeout_ms <= 0`, `in()` teste le bit d'état une seule fois avant le premier octet. Il rend -2 tout de suite si rien n'attend. Les octets suivants d'un même appel gardent un délai de 100 ms.
- L'en-tête de `link_c012.c` est mis à jour (DOS et Windows).

- [ ] **Étape 1 :** pas de test sur PC possible (matériel). Garde-fou : `grep -n "inp(\|outp(" tools/ncmcfg/link_c012.c` ne doit rien trouver.
- [ ] **Étape 2 :** faire le renommage et les modifications.
- [ ] **Étape 3 :** `make -C tools/ncmcfg check`. Attendu : OK, `build/ncmcfg/ncmcfg.exe` reconstruit sans avertissement, et le garde-fou de l'étape 1 vide.
- [ ] **Étape 4 :** commit « ncmcfg : couche port_* (DOS), link_dos renommé link_c012, lecture non bloquante ».

### Tâche 6 : `main` (moniteur sans argument, `NCMCFG`, `-h`, `-j`), console DOS

**Fichiers :**
- Créer `con_dos.c`.
- Modifier `main.c`, `Makefile` (`DOSSRC := main.c $(CORE) $(MONI) link_c012.c port_dos.c con_dos.c`), `tests/test_main.sh` et `README.md`.

**Comportement** (conception, « Moniteur » et « Variable NCMCFG ») :
- **Choix du mode :** `-v` ; sinon fichier `.dsc` (1.0) ; sinon le moniteur. Sous Helios (`__TRAN`), sans fichier : `"ncmcfg : moniteur non disponible sous Helios"`, code 1.
- **Arguments :** les mots de `getenv("NCMCFG")` (séparés par des blancs, copiés dans un tampon statique de 256 octets, au plus 32 mots) sont placés avant `argv[1..]`. Un mot positionnel venu de `NCMCFG` donne `"ncmcfg : NCMCFG : nom de fichier interdit (%s)"`, code 1.
- **`-h`** (et `-?`) : l'aide, code 0. L'aide ajoute `[-j journal] [-h]`, et la ligne « sans fichier : moniteur du NCM ».
- **`-j fichier`** :
  - `jn_open` avant l'ouverture du lien. En cas d'échec : `"ncmcfg : journal %s impossible a creer"`, code 1.
  - Ensuite, `jn_wrap` autour du lien, dans tous les modes qui ouvrent le lien.
  - `jn_close` à la sortie.
- **Moniteur :**
  - `open_link`, puis `con_open`, puis `moni_run(&lk, &g_vs, 3000L)`, puis `con_close`.
  - `MONI_NCM` donne 0.
  - `MONI_LOCAL` donne `"ncmcfg : moniteur quitte sans Q : le NCM reste en mode interactif ; relancer ncmcfg puis Q"`, code 0.
  - `MONI_NOCONTACT` donne `"ncmcfg : pas de contact avec le NCM"`, plus le conseil `-l` / `NCMCFG` sous DOS sans relais, code 2.
  - `MONI_EIO` donne code 2.
- **Version simulée :**
  - `-K touches` appelle `con_sim_script`.
  - Après `moni_run`, l'écran virtuel est imprimé, une ligne non vide par ligne (`vs_row`).
  - `-D` ajoute à la fin de sa ligne `" autres_touches=%d q=%d"`.
- **`con_dos.c`** : BIOS (`int86(0x10, …)`) ou mémoire vidéo, au choix ; clavier par `kbhit` / `getch` (0 ou 0xE0 puis 68 = `CON_F10`, autre code étendu = `CON_EXT`). `con_open` efface l'écran. `con_close` place le curseur sur la dernière ligne.

- [ ] **Étape 1 : tests qui échouent** (`tests/test_main.sh`).
  - `run t_main_moni_q 0 'Enter command' -K Q`
  - `run t_main_moni_f10 0 'quitte sans Q' -K '!'`
  - `run t_main_moni_muet 2 'pas de contact' -F -K Q`
  - `run t_main_h 0 'usage' -h`
  - `run t_main_j_refus 1 'journal' -j /nonexistent/x/y -K Q`
  - `t_main_j` : `"$B" -j $T.j -K Q` donne le code 0, et `grep -q ' > 13$' $T.j`.
  - `t_main_env` : `NCMCFG=-F "$B" -K Q` donne le code 2.
  - `t_main_env_fichier` : `NCMCFG=x.dsc "$B" -v` donne le code 1 et le message `NCMCFG`.
  - `t_main_env_blancs` : `NCMCFG='   ' "$B" -v` donne le code 0 et `NCM 3.`.
  - `t_main_env_priorite` : `NCMCFG='-u 2' "$B" -n -u 3 $D/pipe3.dsc` affiche `66 <> 0`.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : `test_main.sh` en échec sur ces tests seulement.
- [ ] **Étape 3 :** écrire `main.c` et `con_dos.c`, et mettre à jour le `Makefile`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK, exe DOS sans avertissement, tous les anciens tests verts.
- [ ] **Étape 5 :** README :
  - section « Moniteur interactif » : lancement, touches, `F10`, `SET NCMCFG=-l 3`, `-j` ;
  - « Les essais conseillés » : `ncmcfg -j s.txt`, puis `S`, une page, puis `Q`, et renvoyer `s.txt` ;
  - commande Helios mise à jour : `c -o ncmcfg main.c plan.c dsc.c route.c chan.c ncm.c relay.c vscr.c tt.c journal.c intr.c link_hel.c`.
- [ ] **Étape 6 :** commit « ncmcfg : moniteur du NCM sans argument, NCMCFG, -h, -j ; console DOS ».

### Tâche 7 : version Windows, puis livraison 1

**Fichiers :**
- Créer `port_win.c` et `con_win.c`.
- Modifier `main.c` (les blocs `__DOS__` deviennent `defined(__DOS__) || defined(__NT__)`), `Makefile` (cible `win`, appelée par `check` si `$(WATCOM)/binl64/wcl386` existe) et `README.md`.

- **`port_win.c`** :
  - `port_init` essaie d'abord `LoadLibraryA("inpout32.dll")`, avec `GetProcAddress` sur `"Inp32"` et `"Out32"` (`short __stdcall Inp32(short)`, `void __stdcall Out32(short, short)`).
  - Sinon, si `GetVersion() & 0x80000000UL` (Windows 9x) : accès direct par `inp` / `outp`.
  - Sinon : `"ncmcfg : Windows NT/XP : acces aux ports impossible sans inpout32.dll (a placer a cote de ncmcfgw.exe)"`, et -1.
- **`con_win.c`** :
  - `GetStdHandle`, `WriteConsoleOutputCharacterA` pour `con_row`, `SetConsoleCursorPosition` ;
  - `FillConsoleOutputCharacterA` pour effacer dans `con_open` ;
  - `kbhit` / `getch` comme sous DOS ; `MessageBeep(0)` pour le bip.
- **Compilation :**
  ```
  wcl386 -q -bt=nt -l=nt -za -w4 -we -ox -fe=../../build/ncmcfg/ncmcfgw.exe
  ```
  - Sources : `main.c $(CORE) $(MONI) link_c012.c port_win.c con_win.c`.
  - Si `-za` refuse `windows.h`, compiler `port_win.c` et `con_win.c` à part avec `wcc386 -bt=nt -w4 -we -ox` (sans `-za`), puis lier le tout.

- [ ] **Étape 1 :** cible `win` ajoutée. `make -C tools/ncmcfg win` doit échouer tant que les fichiers manquent.
- [ ] **Étape 2 :** écrire `port_win.c` et `con_win.c`, puis adapter `main.c`.
- [ ] **Étape 3 :** `make -C tools/ncmcfg check`. Attendu : OK, `build/ncmcfg/ncmcfg.exe` et `build/ncmcfg/ncmcfgw.exe` produits sans avertissement. Vérification : `file build/ncmcfg/ncmcfgw.exe` doit indiquer « PE32 … console ».
- [ ] **Étape 4 :** README, section « Version Windows » : cible, `inpout32.dll` pour NT et XP, « jamais essayée ».
- [ ] **Étape 5 :** commit « ncmcfg : version Windows console (ncmcfgw.exe), ports par inpout32 ou accès direct sous 9x ».
- [ ] **Étape 6 : livraison 1.**
  - Copier `build/ncmcfg/ncmcfg.exe`, `build/ncmcfg/ncmcfgw.exe` et `tools/ncmcfg/README.md` (sous le nom `ncmcfg-README.md`) dans `~/sharing`. `ncmcfg-1.0.exe` y reste.
  - Ajouter aux notes un §18.18 daté : livraison 1, et ce que Duncan doit essayer (`SET NCMCFG=-l 3`, `ncmcfg -j s.txt`, `S`, les pages, `Q`, renvoyer `s.txt`).
  - Commit des notes.

### Tâche 8 : lecture des écrans `S` et comparaison au plan

**Fichiers :**
- Créer `verif.c`, `verif.h`, `tests/test_verif.c`.
- Modifier `Makefile` (`verif.c` dans `CORE`) et `tests/test_main.c`.

**Interfaces produites :**
```c
#define VF_OK 0
#define VF_ETIMEOUT (-1)
#define VF_EIO (-3)
#define VF_EPAGE (-4)
#define VF_EINT (-5)
typedef struct { int ncu, level, a, b; char kind; } vf_pair;
    /* level 0 lien, 1 reset ; kind '=' (<>), '>' (->), '!' (== ; b = -1 si non numerique) */
typedef struct { int npair; vf_pair pair[512]; int npage; } vf_state;
typedef struct { int missing, extra, oneway, error;      /* niveau lien */
                 int rmissing, rextra, roneway, rerror;  /* niveau reset */
                 int npairs, nncu; } vf_diff;
int  vf_parse_page(const vscr *v, vf_state *s);   /* VF_OK ou VF_EPAGE */
int  vf_read(ncm_link *l, vscr *v, long timeout_ms, vf_state *s);
int  vf_compare(FILE *f, const vf_state *s, const ncm_plan *p, vf_diff *d);
     /* rend missing+extra+oneway+error */
```

- **`vf_parse_page`** :
  - l'en-tête est la première ligne qui contient `NCU` suivi d'un nombre ;
  - le niveau vient de `link` ou `reset` sur cette ligne ; sans eux, `VF_EPAGE` ;
  - les lignes qui contiennent `channel` sont ignorées ;
  - les autres lignes, après l'en-tête, sont parcourues à la recherche de `nombre op nombre-ou-xx` (op parmi `<>`, `->`, `==`), plusieurs fois par ligne.
- **`vf_read`**, dans l'ordre de la conception :
  1. Envoyer 13, puis lire avec `in(l, b, 1, 300)`.
  2. Une décision ne se prend qu'après 300 ms de silence, **et** si au moins un octet est arrivé depuis la dernière touche.
  3. Au premier silence, l'écran doit contenir `Enter command` ; sinon, continuer jusqu'à `timeout_ms`.
  4. Envoyer `S`.
  5. À chaque silence : `Hit any key` à l'écran, alors `vf_parse_page`, puis `S` ; `Enter command`, alors la lecture est finie.
  6. Envoyer `Q` et attendre `TT_TERM` (`timeout_ms`).
  - Aucun octet pendant `timeout_ms` après une touche : `VF_ETIMEOUT`.
  - **Le silence se compte sans horloge.** Chaque retour -2 de `in(…, 300)` compte pour 300 ms. Le lien simulé rend -2 tout de suite, sans attendre : les tests ne doivent pas durer des secondes. Même règle pour l'attente de `TT_TERM`.
  - `intr_hit()` : `VF_EINT`.
  - **Sur toute erreur une fois le mode ouvert**, envoyer `Q` et attendre `TT_TERM` 1000 ms au plus, puis rendre l'erreur.
  - Zéro page lue : `VF_EPAGE`.
- **`vf_compare`** (paires non orientées, par NCU) :
  - le plan, c'est `p->conn` ;
  - un `<>` ou un `->` correspond à une paire du plan ; un `==` ne correspond à rien et ne compte que dans `error` (ni `extra`, ni correspondance) ;
  - `->` compte dans `oneway`, `==` dans `error` ;
  - une paire du plan sans correspondance compte dans `missing`, une paire lue hors du plan dans `extra` ;
  - même chose au niveau reset, dans les champs `r*`.
- **Messages de `vf_compare`** sur `f` :
  - `"NCU %d lien : paire %d <> %d absente"`, `"... en trop"`, `"NCU %d lien : %d -> %d sens unique"`, `"NCU %d lien : %d == ... erreur"` ;
  - au niveau reset, les mêmes, précédés de `"attention : "` et avec `reset` au lieu de `lien` ;
  - sans aucune différence : `"configuration conforme au plan (%d paires sur %d NCU)"`.

- [ ] **Étape 1 : tests qui échouent** (`tests/test_verif.c`, faux NCM avec graine).
  - `t_vf_conforme` : plan de pipe3 (chaîne de `test_dsc.c` + `plan_build`), graine = `plan.conn` : `vf_read == VF_OK`, `vf_compare` rend 0, `f.keys_other == 0`, `f.q_seen == 1`.
  - `t_vf_absente` : graine sans la 1re paire : `d.missing == 1`, résultat 1.
  - `t_vf_en_trop` : `FAKE_INJ_PLUS` : `d.extra == 1` et `d.rextra == 1`.
  - `t_vf_sens` : `FAKE_INJ_SENS` : `d.oneway == 1`, `d.missing == 0`.
  - `t_vf_erreur` : `FAKE_INJ_ERREUR` : `d.error == 1`, `d.missing == 1`.
  - `t_vf_reset_seul` : `FAKE_INJ_RESET` : `d.rmissing == 1`, résultat 0.
  - `t_vf_page` : `FAKE_INJ_PAGE` : `vf_read == VF_EPAGE` et `f.q_seen == 1` (le `Q` est envoyé quand même).
  - `t_vf_muet` : `mute_after = 0` : `VF_ETIMEOUT`.
  - `t_vf_pages_vides` : graine vide, plan pipe3 : `vf_read == VF_OK`, `d.missing == 3`, résultat 3.
  - `t_vf_entete_sans_niveau` : un `vscr` écrit à la main avec `"NCU 0  board"` et `"1 <> 2"` : `vf_parse_page == VF_EPAGE`.
  - `t_vf_legende_ignoree` : une page qui ne contient que la légende de la fig. 2.4 ne donne aucune paire.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec.
- [ ] **Étape 3 :** écrire `verif.c`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK.
- [ ] **Étape 5 :** commit « ncmcfg : lecture des écrans S du moniteur et comparaison au plan ».

### Tâche 9 : option `-c` (vérification)

**Fichiers :**
- Modifier `main.c`, `tests/test_main.sh` et `README.md`.

- **Choix du mode, désormais :** `-v` ; sinon `-c` ou `-r` (tâche 10) ; sinon fichier `.dsc` (1.0) ; sinon le moniteur.
- **`-c`** :
  - indicateur, avec un fichier `.dsc` obligatoire (sinon aide, code 1) ;
  - incompatible avec `-n` : `"ncmcfg : -c et -n incompatibles"`, code 1 ;
  - `-v` garde la priorité, comme en 1.0.
- **Déroulement :**
  1. Plan construit comme en 1.0 (`-u`, `-x`), puis `open_link` et `jn_wrap` si `-j`.
  2. `vf_read`.
  3. Les erreurs donnent le code 2 : `"ncmcfg : lecture : pas de reponse du NCM"`, `"ncmcfg : page d'ecran non reconnue, voir le journal (-j)"`, `"ncmcfg : interrompu"`.
  4. Puis `vf_compare(stdout, …)`. Code 3 si le résultat est supérieur à 0, sinon 0.
- **Options simulées :**
  - `-P fichier.dsc` : graine du faux NCM, avec le plan de ce fichier (mêmes `-u` et `-x`) ;
  - `-E sens|erreur|reset|plus|page` : injection ;
  - `-J journal` : remplace le faux NCM par `replay_open`.
- Le `README.md` gagne une section « Vérifier avec -c », qui remplace la vérification à la main dans MTOOL (garder celle-ci en secours). La commande de compilation Helios ajoute `verif.c`.

- [ ] **Étape 1 : tests qui échouent** (`tests/test_main.sh`).
  - `run t_main_c_conforme 0 'conforme au plan' -c -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_absente 3 'absente' -c -P $D/pipe3.dsc $D/special.dsc`
  - `run t_main_c_sens 3 'sens unique' -c -E sens -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_reset 0 'attention' -c -E reset -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_page 2 'non reconnue' -c -E page -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_muet 2 'pas de reponse' -c -F $D/pipe3.dsc`
  - `run t_main_c_touches 0 'autres_touches=0 q=1' -D -c -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_page_q 2 'q=1' -D -c -E page -P $D/pipe3.dsc $D/pipe3.dsc`
  - `run t_main_c_sans_fichier 1 'usage' -c`
  - `run t_main_c_n 1 'incompatibles' -c -n $D/pipe3.dsc`
  - `t_main_c_rejoue` : `"$B" -j $T.j -c -P $D/pipe3.dsc $D/pipe3.dsc`, puis `run t_main_c_rejoue 0 'conforme au plan' -J $T.j -c $D/pipe3.dsc`.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec sur ces tests.
- [ ] **Étape 3 :** écrire `main.c`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK, exes DOS et Windows sans avertissement.
- [ ] **Étape 5 :** commit « ncmcfg : -c, vérification de la configuration commutée (code 3 si différences) ».

### Tâche 10 : option `-r` (relecture en `.dsc`)

**Fichiers :**
- Modifier `chan.c`, `chan.h`, `dsc.c`, `verif.c`, `verif.h`, `main.c`, `tests/test_chan.c`, `tests/test_dsc.c`, `tests/test_verif.c`, `tests/test_main.sh` et `README.md`.

**Interfaces produites :**
```c
/* chan.h : inverse de chan_of / chan_user */
int chan_inv(int ncu, int chan, int *proc, int *plink);
    /* 0 : processeur (0..31 ou 1100..1800) et lien physique ;
       1 : entree utilisateur, *proc = 1..8 ; -1 : canal inconnu */
/* verif.h */
int vf_write_dsc(FILE *f, const vf_state *s, int *untranslated);   /* 0 / -1 */
```

- **`dsc.c`** : une ligne dont le premier mot commence par `--` est sautée (manuel NCM p. 115).
- **`vf_write_dsc`**, sur les paires `<>` du niveau lien :
  - la ligne 1 vaut `"-- ncmcfg : configuration relue du NCM"` ;
  - la ligne 2 vaut `"-- liens physiques ; rejouer avec ncmcfg -x"`, suivi de la date si `time()` marche ;
  - puis `PROCESSOR 0 10000`, et `PROCESSOR k n` pour chaque processeur rencontré, par numéro croissant ;
  - puis les lignes `LINK`. Une entrée utilisateur devient `10000`, lien 0 ;
  - pour un utilisateur différent de 1, ajouter la ligne `"-- entree utilisateur %d : rejouer avec -u %d"` ;
  - une paire non traduisible (canal inconnu, deuxième utilisateur) devient `"-- NCU %d : %d <> %d non traduite"`, et incrémente `*untranslated`.
  - Les commentaires n'utilisent jamais les mots `PROC` ni `LINK`.
- **`-r sortie.dsc`** :
  - seul (sans fichier), ou avec `-c` et son fichier ;
  - avec un fichier sans `-c` : `"ncmcfg : avec -r, un .dsc n'est permis qu'avec -c"`, code 1 ;
  - incompatible avec `-n`.
  - Ouverture de la sortie avant le lien (échec : code 1).
  - Sur `stderr` : `"ncmcfg : %d paire(s) non traduite(s), voir les commentaires de %s"` si besoin.

- [ ] **Étape 1 : tests qui échouent.**
  - `t_chan_inv` : pour tout processeur 0..31 et tout lien, `chan_of` puis `chan_inv` rend le même couple. Idem pour 1100..1800. `chan_inv` sur le canal `63 + u` rend 1 et `u`. Un canal inutilisé rend -1.
  - `t_dsc_commentaire` : une ligne `"-- x"` entre deux lignes `PROCESSOR` est acceptée.
  - `t_vf_aller_retour` : pour pipe3, special et l'anneau à 4 de `test_route.c` :
    1. plan (sans `-x`) ;
    2. graine ;
    3. `vf_read` ;
    4. `vf_write_dsc` vers `tmpfile()` ;
    5. `dsc_read` ;
    6. `plan_build(exact = 1)`.
    - Attendu : même ensemble de paires (NCU, a, b) non orientées, et `untranslated == 0`.
  - `t_vf_aller_retour_u2` : même chose avec `user = 2`, relu avec `user = 2`. Le fichier contient `"-u 2"`.
  - `t_vf_non_traduite` : une paire `90 <> 91` donne `untranslated == 1`, et le fichier reste lisible par `dsc_read`.
  - `test_main.sh` :
    - `run t_main_r 0 '' -r $T.r -P $D/pipe3.dsc`, puis `run t_main_r_relu 0 '64 <> 0' -n -x $T.r` ;
    - `run t_main_r_fichier 1 'qu.avec -c' -r $T.r $D/pipe3.dsc`.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec.
- [ ] **Étape 3 :** écrire le code.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK.
- [ ] **Étape 5 :** le README gagne une section « Relire la configuration (-r) ». Commit « ncmcfg : -r, configuration relue du NCM écrite en .dsc ».

### Tâche 11 : `dsc2rm`, puis livraison 2

**Fichiers :**
- Créer `rm.c`, `rm.h`, `dsc2rm.c`, `tests/test_rm.c` et `tests/test_dsc2rm.sh`.
- Modifier `Makefile` (binaire `build/dsc2rm` ; `rm.c` dans les tests ; `dsc2rm.exe` DOS et `dsc2rmw.exe` Windows ; syntaxe Helios de `dsc2rm.c rm.c`), `README.md` et `tests/test_main.c`.

**Interfaces produites :**
```c
/* rm.h : 0 ok ; -1 erreur (message dans err). tmpl == NULL : carte minimale.
   Avertissements (gabarit sans ~XX) : sur stderr, sans erreur. */
int rm_write(FILE *out, const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen);
```

- **Ligne de commande :** `dsc2rm [-h nom:lien] [-o options] [-t gabarit.rm] fichier.dsc sortie.rm`.
  - Valeurs par défaut : `-h 00:3`, `-o "inmos MC2/32-2"`.
  - Nom de racine : 1 à 8 caractères alphanumériques. Lien 1 à 3 ; `x:0` est refusé (`"le lien 0 de la racine va au serveur d'E/S"`).
  - Sortie ouverte en `"wb"`, gabarit en `"rb"`.
  - Codes 0 et 1.
- **Noms :**
  - le k-ième processeur du MC2 (hors hôte et processeurs spéciaux, dans l'ordre des lignes `PROCESSOR`) s'appelle `"%02d"` avec k à partir de 1 ;
  - un processeur spécial (logique 1100 à 1800) s'appelle `"%d"`.
- **Sortie exacte pour le bloc à 4 nœuds** (tests, `\r\n` partout ; `-h 00:3` ; options par défaut) :
  ```
  network /Cluster {
  \treset { driver; ~00; tram_ra.d }
  \tprocessor 00\t{ ~IO, , , ~01; }
  \tprocessor IO\t{ ~00 ; IO; }
  \t{
  \t\tReset     { driver; ; pa_ra.d }
  \t\tConfigure { driver; inmos MC2/32-2; pa_c.d }
  \t\t# processeur 0 du .dsc
  \t\tprocessor 01\t{ ~00, ~02, ~03, ~04; }
  \t\t# processeur 1 du .dsc
  \t\tprocessor 02\t{ , ~03, ~01, ~04; }
  \t\t# processeur 2 du .dsc
  \t\tprocessor 03\t{ , ~04, ~02, ~01; }
  \t\t# processeur 3 du .dsc
  \t\tprocessor 04\t{ , ~01, ~03, ~02; }
  \t}
  }
  ```
  - Le `.dsc` correspondant :
    ```
    PROCESSOR 0 10000
    PROCESSOR 1 0
    PROCESSOR 2 1
    PROCESSOR 3 2
    PROCESSOR 4 3
    LINK 10000 0, 0 0
    LINK 0 1, 1 2
    LINK 0 2, 2 3
    LINK 0 3, 3 1
    LINK 1 1, 2 2
    LINK 1 3, 3 3
    LINK 2 1, 3 2
    ```
    Avec deux lignes de commentaire en tête. C'est le bloc de `tools/helios-rm/b008mc2.rm`.
- **Gabarit :** l'unique ligne dont le contenu, sans blancs, vaut `#NCMCFG` est remplacée par le bloc, de `\t{` à `\t}`. Le reste est recopié octet pour octet.
  - Zéro ou deux marques : erreur `"gabarit : une seule ligne #NCMCFG attendue"`.
  - Le message `"dsc2rm : la racine %s doit declarer ~%s vers le MC2"` est toujours affiché avec un gabarit. Si `~%s` n'apparaît nulle part dans le gabarit, il est suivi de `"dsc2rm : attention, ~%s absent du gabarit"`.
- **Sans liaison avec l'hôte 10000 :** erreur `"aucune liaison avec l'hote 10000"`.

- [ ] **Étape 1 : tests qui échouent.**
  - `t_rm_bloc4` : sortie exactement égale au texte ci-dessus.
  - `t_rm_hote_3e` : hôte relié au 3e processeur. La ligne de la racine contient `~03`, et la ligne `processor 03` contient `~00`.
  - `t_rm_symetrie` : pipeline à 16. Pour chaque `processor A` dont le champ i vaut `~B`, la ligne de B contient `~A`.
  - `t_rm_special` : le `.dsc` de `tests/data/special.dsc` donne les lignes `processor 1200` et `processor 1300`.
  - `t_rm_gabarit` : avec 1 marque, le bloc est inséré à sa place et le reste est identique. Avec 0 ou 2 marques, -1.
  - `t_rm_crlf` : chaque `\n` est précédé de `\r`.
  - `t_rm_sans_hote` : -1.
  - `tests/test_dsc2rm.sh` :
    - `-h 00:0` donne le code 1 ;
    - le cas normal donne le code 0, et le fichier est créé ;
    - un gabarit sans `~01` donne le code 0 et `attention` sur `stderr` ;
    - un fichier absent donne le code 1.
- [ ] **Étape 2 :** `make -C tools/ncmcfg check`. Attendu : échec.
- [ ] **Étape 3 :** écrire `rm.c` et `dsc2rm.c`, et mettre à jour le `Makefile`.
- [ ] **Étape 4 :** `make -C tools/ncmcfg check`. Attendu : OK, `dsc2rm.exe` et `dsc2rmw.exe` produits sans avertissement.
- [ ] **Étape 5 :** README :
  - section « dsc2rm » : usage, gabarit, et lien avec `b008mc2.rm`, où l'on ajoute `#NCMCFG` à la place du bloc intérieur ;
  - compilation Helios : `c -o dsc2rm dsc2rm.c rm.c dsc.c`.
  - Commit « dsc2rm : .dsc vers resource map Helios avec bloc Configure (pa_c.d) ».
- [ ] **Étape 6 : livraison 2.**
  - Copier les exes (`ncmcfg.exe`, `ncmcfgw.exe`, `dsc2rm.exe`, `dsc2rmw.exe`) et le README dans `~/sharing`.
  - Ajouter aux notes un §18.19 daté : `-c`, `-r` et `dsc2rm` livrés ; ce qui reste à régler sur le premier journal réel de Duncan (voir « Points non vérifiés » de la conception).
  - Commit des notes.

---

## Après ce plan (pas dans ses tâches)

- Quand Duncan renvoie son journal (`s.txt`) :
  - il devient `tests/data/journal-duncan-1.txt` ;
  - on ajoute un test `-J tests/data/journal-duncan-1.txt -c …` ;
  - on ajuste `vf_parse_page` et le faux NCM sur le vrai texte : en-tête du niveau reset, touche de page, casse.
- Fusion de `ncmcfg-2` dans `main`, puis envoi sur GitHub, seulement quand Duncan aura validé, et avec l'accord de l'utilisateur.
