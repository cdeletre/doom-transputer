/* ncmcfg : configure le reseau d'un MultiCluster-2 par le NCM 3.0 a partir
 * d'un .dsc Parsytec. Licence MIT (voir LICENSE).
 * Codes de sortie : 0 ok, 1 fichier/plan/options, 2 NCM,
 * 3 ecarts trouves par -c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"
#include "plan.h"
#include "ncm.h"
#include "journal.h"
#include "vscr.h"
#include "verif.h"
#include "intr.h"
#include "path.h"
#ifndef __TRAN
#include "con.h"
#include "moni.h"
#endif

#if defined(NCMCFG_SIM)
#include "fakencm.h"
#include "replay.h"
static fakencm g_fake;
#elif defined(__TRAN)
#include "link_hel.h"
static int g_linkno = 0;          /* -l : lien relie a ConfigIn */
#elif (defined(__DOS__) || defined(__NT__))
#include "link_c012.h"
static unsigned g_base = 0x150;   /* -b : notes 18.9, defaut INMOS */
static int g_relay = 0;           /* -l : lien du transputer de la carte (relais) */
#endif

static int quiet = 0;
static const char *g_jpath = NULL;    /* -j : journal du trafic */
static const char *g_rpath = NULL;    /* -r : .dsc relu du NCM */
static pont_set g_ponts;              /* -p : ponts entre NCU (n = 0 : aucun) */
static int g_jopen = 0;
static ncm_link g_inner;              /* lien enveloppe par le journal */
static vscr g_vs;                     /* ecran virtuel (moniteur, -c) */
static vf_state g_vf;                 /* paires lues par -c */
#define ENV_BUF 256
#define ENV_WORDS 32
static char g_envbuf[ENV_BUF];
#ifdef NCMCFG_SIM
static int g_dump = 0;
static const char *g_keys = "";       /* -K : touches du moniteur */
static long g_vmaj = 3, g_vmin = 0;   /* -V : version du faux NCM */
static const char *g_seedpath = NULL; /* -P : plan qui amorce le faux NCM */
static int g_inject = 0;              /* -E : injection FAKE_INJ_* */
static const char *g_replay = NULL;   /* -J : journal rejoue au lieu du faux NCM */
static ncm_conn g_seed[DSC_MAXLINK + PONT_MAX];
static int g_nseed = 0;
#endif
/* Gros objets en statique : la pile du DOS 16 bits est petite. */
static dsc_net g_net;
static ncm_plan g_plan;
static char g_err[200];

/* -D (simulation) : ce que le faux NCM a recu, pour les tests. */
static void dump_sim(void)
{
#ifdef NCMCFG_SIM
    if (g_dump)
        printf("dump : reset=%d nconn=%d nalloc=%d closed=%d violations=%d"
               " autres_touches=%d q=%d\n",
               g_fake.reset_seen, g_fake.nconn, g_fake.nalloc,
               g_fake.closed, g_fake.violations,
               g_fake.keys_other, g_fake.q_seen);
#endif
}

/* lecture stricte d'un entier dans [lo, hi] ; 0 ou -1 */
static int num(const char *s, long lo, long hi, long *v)
{
    char *end;
    long x;
    if (s == NULL || *s == '\0') return -1;
    x = strtol(s, &end, 10);
    if (*end != '\0' || x < lo || x > hi) return -1;
    *v = x;
    return 0;
}

/* Version renvoyee par le NCM : 0 plausible (3 attendu, autre = simple
 * avertissement, un NCM plus recent peut convenir), -1 invalide (octets
 * 0xFF d'un bus sans carte, lien mort...) : fermeture tentee, sortie 2. */
static int check_version(ncm_link *l, long major, long minor)
{
    if (major < 1 || major > 9 || minor < 0 || minor > 99) {
        fprintf(stderr, "ncmcfg : reponse invalide du NCM (version %ld.%ld)\n",
                major, minor);
        ncm_close(l);
        return -1;
    }
    if (major != 3)
        fprintf(stderr, "ncmcfg : attention, NCM 3.0 attendu\n");
    return 0;
}

/* Ouverture de la couche lien : simulation, Helios (-l) ou DOS (-b).
 * mute/nack : options -F et -N (simulation). */
static int open_raw(ncm_link *l, int mute, int nack)
{
#if defined(NCMCFG_SIM)
    if (g_replay != NULL) {
        static char rerr[200];
        (void)mute; (void)nack;
        if (replay_open(l, g_replay, rerr, (int)sizeof rerr) != 0) {
            fprintf(stderr, "ncmcfg : %s\n", rerr);
            return -1;
        }
        return 0;
    }
    fakencm_init(&g_fake);
    g_fake.inject = g_inject;
    if (g_nseed > 0) fakencm_seed(&g_fake, g_seed, g_nseed);
    if (mute) g_fake.mute_after = 0;
    g_fake.nack_code = nack;
    g_fake.version_major = (int)g_vmaj;
    g_fake.version_minor = (int)g_vmin;
    link_sim_init(l, &g_fake);
    return 0;
#elif defined(__TRAN)
    (void)mute; (void)nack;
    return link_hel_init(l, g_linkno);
#elif (defined(__DOS__) || defined(__NT__))
    (void)mute; (void)nack;
    if (link_c012_init(l, g_base) != 0) return -1;
    if (g_relay != 0) {
        if (link_c012_relay(g_base, g_relay) != 0) return -1;
        if (!quiet)
            printf("relais charge : lien 0 <-> lien %d du transputer de la carte\n",
                   g_relay);
    }
    return 0;
#else
    (void)l; (void)mute; (void)nack;
    fprintf(stderr, "ncmcfg : aucune couche lien dans cette version\n");
    return -1;
#endif
}

/* Ouverture du lien, enveloppe par le journal si -j. */
static int open_link(ncm_link *l, int mute, int nack)
{
    if (!g_jopen) return open_raw(l, mute, nack);
    if (open_raw(&g_inner, mute, nack) != 0) return -1;
    jn_wrap(l, &g_inner);
    return 0;
}

static void usage_to(FILE *o)
{
    fprintf(o,
        "usage : ncmcfg [-v] [-n] [-c] [-r sortie.dsc] [-u n] [-x] [-p ponts] [-k] [-q] [-t ms] [-j journal] [-h]"
#ifdef NCMCFG_SIM
        " [-F] [-N code] [-D] [-V maj.min] [-K touches]\n"
        "         [-P plan.dsc] [-E sens|erreur|reset|plus|page] [-J journal]"
#elif defined(__TRAN)
        " [-l lien]"
#elif (defined(__DOS__) || defined(__NT__))
        " [-b adresse] [-l lien]"
#endif
        " [fichier.dsc]\n");
    fprintf(o,
        "  sans fichier : moniteur du NCM\n"
        "  -j fichier journal du trafic du lien  -h cette aide\n"
        "  la variable NCMCFG donne des options placees avant celles de la ligne\n"
        "  -v version seulement (ignore le reste)  -n afficher le plan sans envoyer\n"
        "  -c verifier la configuration commutee (lecture seule, code 3 si ecart)\n"
        "  -r sortie.dsc relire la configuration du NCM et l'ecrire en .dsc\n"
        );
    fprintf(o,
        "  -u n utilisateur 1..8 (1)     -x liens exacts du fichier\n"
        "  -p ponts canaux cables du NCU 0 au NCU 1, ex. 88-95 ou 88-95:95-88\n"
        "     (pair:impair) : liaisons pair - impair permises par ces ponts\n"
        "  -k pas de remise a zero (14)  -q silencieux\n"
        "  -t ms delai d'attente (5000)\n"
#if defined(__TRAN)
        "  -l lien 0..3 relie a ConfigIn (0)\n"
#elif (defined(__DOS__) || defined(__NT__))
        "  -b adresse de la carte hote, ex. 0x150 (0x150)\n"
        "  -l lien 1..3 du transputer de la carte relie a ConfigIn : charge\n"
        "     un relais sur ce transputer (B004 : -l 3 comme boot_ncm) ;\n"
        "     sans -l, l'adaptateur du PC doit etre relie a ConfigIn\n"
#endif
        );
}

static void usage(void)
{
    usage_to(stderr);
}

static int fail_ncm(const char *what, int rc)
{
    fprintf(stderr, "ncmcfg : %s : %s\n", what, ncm_strerror(rc));
#if (defined(__DOS__) || defined(__NT__)) && !defined(NCMCFG_SIM) && !defined(__TRAN)
    if (g_relay == 0 && strcmp(what, "ouverture") == 0)
        fprintf(stderr, "ncmcfg : si ConfigIn est relie a un lien du transputer "
                "de la carte, ajouter -l <lien> (ex. -l 3 comme boot_ncm)\n");
#endif
    return 2;
}

/* Lecture des ecrans S (-c, -r) : 0, ou 2 apres message. */
static int read_screens(ncm_link *lk, long timeout)
{
    int rc;
    intr_arm();
    rc = vf_read(lk, &g_vs, timeout, &g_vf);
    intr_disarm();
    dump_sim();
    switch (rc) {
    case VF_OK:
        return 0;
    case VF_ETIMEOUT:
        fprintf(stderr, "ncmcfg : lecture : pas de reponse du NCM\n");
        return 2;
    case VF_EPAGE:
        fprintf(stderr, "ncmcfg : page d'ecran non reconnue, voir le journal (-j)\n");
        return 2;
    case VF_EINT:
        fprintf(stderr, "ncmcfg : interrompu\n");
        return 2;
    default:
        fprintf(stderr, "ncmcfg : erreur de lien\n");
#ifdef NCMCFG_SIM
        if (g_replay != NULL && replay_error()[0] != '\0')
            fprintf(stderr, "ncmcfg : %s\n", replay_error());
#endif
        return 2;
    }
}

static int g_rexisted = 0;             /* la sortie -r existait avant */

/* Avant le lien : la sortie est-elle ecrivable ? Sans la tronquer. */
static int prepare_out(void)
{
    FILE *t = fopen(g_rpath, "r");
    if (t != NULL) { g_rexisted = 1; fclose(t); }
    t = fopen(g_rpath, "a");
    if (t == NULL) {
        fprintf(stderr, "ncmcfg : %s impossible a creer\n", g_rpath);
        return -1;
    }
    fclose(t);
    return 0;
}

static void drop_out(void)
{
    if (!g_rexisted) remove(g_rpath);  /* un fichier ancien reste intact */
}

/* Apres la lecture : ecrit le .dsc relu (-r) ; 0, ou rcread, ou 2. */
static int finish_dsc(int rcread)
{
    int un = 0, rc = 0;
    FILE *o;
    if (rcread != 0) {
        drop_out();
        return rcread;
    }
    o = fopen(g_rpath, "w");
    if (o == NULL || vf_write_dsc(o, &g_vf, &g_ponts, &un) != 0) rc = 2;
    if (o != NULL && fclose(o) != 0) rc = 2;
    if (rc != 0) {
        drop_out();
        fprintf(stderr, "ncmcfg : ecriture de %s impossible\n", g_rpath);
        return rc;
    }
    if (un > 0)
        fprintf(stderr, "ncmcfg : %d paire(s) non traduite(s), voir les "
                "commentaires de %s\n", un, g_rpath);
    return 0;
}

#ifdef __TRAN
static int monitor(int mute, int nack)
{
    (void)mute; (void)nack;
    fprintf(stderr, "ncmcfg : moniteur non disponible sous Helios\n");
    return 1;
}
#else
/* Moniteur interactif : le NCM reste maitre de l'ecran. */
static int monitor(int mute, int nack)
{
    ncm_link lk;
    int rc;
#ifdef NCMCFG_SIM
    char row[VS_W + 1];
    int y;
    con_sim_script(g_keys);
#endif
    if (open_link(&lk, mute, nack) != 0) return 2;
    if (con_open() != 0) {
        fprintf(stderr, "ncmcfg : console impossible\n");
        return 2;
    }
    rc = moni_run(&lk, &g_vs, 3000L);
    con_close();
#ifdef NCMCFG_SIM
    for (y = 0; y < VS_H; y++) {
        vs_row(&g_vs, y, row);
        if (row[0] != '\0') printf("%s\n", row);
    }
    fflush(stdout);
    dump_sim();
#endif
    switch (rc) {
    case MONI_NCM:
        return 0;
    case MONI_LOCAL:
        fprintf(stderr, "ncmcfg : moniteur quitte sans Q : le NCM reste en "
                "mode interactif ; relancer ncmcfg puis Q\n");
        return 0;
    case MONI_NOCONTACT:
        fprintf(stderr, "ncmcfg : pas de contact avec le NCM\n");
#if (defined(__DOS__) || defined(__NT__)) && !defined(NCMCFG_SIM)
        if (g_relay == 0)
            fprintf(stderr, "ncmcfg : si ConfigIn est relie a un lien du "
                    "transputer de la carte, ajouter -l 3 (ou SET NCMCFG=-l 3)\n");
#endif
        return 2;
    default:
        fprintf(stderr, "ncmcfg : erreur de lien\n");
        return 2;
    }
}
#endif

static int run_main(int argc, char **argv, int nenv)
{
    const char *file = NULL;
    int verOnly = 0, plan_only = 0, user = 1, exact = 0, keep = 0;
    int mute = 0, nack = 0, check = 0, i, rc;
    long timeout = 5000, major, minor;
    long v;
    FILE *f;
    ncm_link lk;
#define net g_net
#define plan g_plan
#define err g_err

    /* La valeur d'une option : mot suivant. Une option qui termine NCMCFG
     * ne doit pas prendre le premier mot de la ligne de commande. */
#define NEEDVAL(opt) \
    do { \
        if (i < nenv && i + 1 >= nenv) { \
            fprintf(stderr, "ncmcfg : NCMCFG : %s sans valeur\n", opt); \
            return 1; \
        } \
        if (++i >= argc) { usage(); return 1; } \
    } while (0)

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-' && a[1] != '\0' && a[2] == '\0') {
            switch (a[1]) {
            case 'h':
            case '?':
                usage_to(stdout);
                return 0;
            case 'j':
                NEEDVAL(a);
                g_jpath = argv[i];
                break;
            case 'v': verOnly = 1; break;
            case 'n': plan_only = 1; break;
            case 'c': check = 1; break;
            case 'r':
                NEEDVAL(a);
                g_rpath = argv[i];
                break;
            case 'x': exact = 1; break;
            case 'p':
                NEEDVAL(a);
                if (pont_parse(argv[i], &g_ponts, err, (int)sizeof err) != 0) {
                    fprintf(stderr, "ncmcfg : %s\n", err);
                    return 1;
                }
                for (v = 0; v < g_ponts.n; v++)
                    if (g_ponts.e[v] >= 64 && g_ponts.e[v] <= 71)
                        fprintf(stderr, "ncmcfg : attention, pont sur le canal"
                                " %d du NCU 0 = entree utilisateur %d : un reset"
                                " qui arrive par ce pont passe pour une sonnerie"
                                " (README)\n", g_ponts.e[v],
                                g_ponts.e[v] - 63);
                break;
            case 'k': keep = 1; break;
            case 'q': quiet = 1; break;
#ifdef NCMCFG_SIM
            case 'F': mute = 1; break;
            case 'K':
                NEEDVAL(a);
                g_keys = argv[i];
                break;
            case 'D': g_dump = 1; break;
            case 'P':
                NEEDVAL(a);
                g_seedpath = argv[i];
                break;
            case 'J':
                NEEDVAL(a);
                g_replay = argv[i];
                break;
            case 'E':
                NEEDVAL(a);
                if (strcmp(argv[i], "sens") == 0) g_inject = FAKE_INJ_SENS;
                else if (strcmp(argv[i], "erreur") == 0) g_inject = FAKE_INJ_ERREUR;
                else if (strcmp(argv[i], "reset") == 0) g_inject = FAKE_INJ_RESET;
                else if (strcmp(argv[i], "plus") == 0) g_inject = FAKE_INJ_PLUS;
                else if (strcmp(argv[i], "page") == 0) g_inject = FAKE_INJ_PAGE;
                else {
                    fprintf(stderr, "ncmcfg : injection inconnue pour -E\n");
                    return 1;
                }
                break;
            case 'V':
                {
                    char *end;
                    NEEDVAL(a);
                    g_vmaj = strtol(argv[i], &end, 10);
                    if (*end != '.') { usage(); return 1; }
                    g_vmin = strtol(end + 1, &end, 10);
                    if (*end != '\0') { usage(); return 1; }
                }
                break;
            case 'N':
                NEEDVAL(a);
                if (num(argv[i], 1, 1000, &v) != 0) {
                    fprintf(stderr, "ncmcfg : code invalide pour -N\n");
                    return 1;
                }
                nack = (int)v;
                break;
#endif
#if defined(__TRAN) && !defined(NCMCFG_SIM)
            case 'l':
                NEEDVAL(a);
                if (num(argv[i], 0, 3, &v) != 0) {
                    fprintf(stderr, "ncmcfg : lien hors de 0..3\n");
                    return 1;
                }
                g_linkno = (int)v;
                break;
#endif
#if (defined(__DOS__) || defined(__NT__)) && !defined(NCMCFG_SIM) && !defined(__TRAN)
            case 'l':
                NEEDVAL(a);
                if (num(argv[i], 1, 3, &v) != 0) {
                    fprintf(stderr, "ncmcfg : lien hors de 1..3 (le lien 0 "
                            "est relie au PC)\n");
                    return 1;
                }
                g_relay = (int)v;
                break;
            case 'b':
                NEEDVAL(a);
                {
                    char *end;
                    unsigned long b = strtoul(argv[i], &end, 0);
                    if (*argv[i] == '\0' || *end != '\0' || b == 0 || b > 0x3FCUL) {
                        fprintf(stderr, "ncmcfg : adresse invalide pour -b\n");
                        return 1;
                    }
                    g_base = (unsigned)b;
                }
                break;
#endif
            case 'u':
                NEEDVAL(a);
                if (num(argv[i], 1, 8, &v) != 0) {
                    fprintf(stderr, "ncmcfg : utilisateur hors de 1..8\n");
                    return 1;
                }
                user = (int)v;
                break;
            case 't':
                NEEDVAL(a);
                if (num(argv[i], 1, 2000000000L, &timeout) != 0) {
                    fprintf(stderr, "ncmcfg : delai invalide (> 0 attendu)\n");
                    return 1;
                }
                break;
            default:
                fprintf(stderr, "ncmcfg : option inconnue %s\n", a);
                usage();
                return 1;
            }
        } else if (a[0] == '-' && a[1] != '\0') {
            fprintf(stderr, "ncmcfg : option inconnue %s\n", a);
            usage();
            return 1;
        } else if (i < nenv) {
            fprintf(stderr, "ncmcfg : NCMCFG : nom de fichier interdit (%s)\n", a);
            return 1;
        } else if (file == NULL) {
            file = a;
        } else {
            usage();
            return 1;
        }
    }

    if (!verOnly && check) {
        if (file == NULL) { usage(); return 1; }
        if (plan_only) {
            fprintf(stderr, "ncmcfg : -c et -n incompatibles\n");
            return 1;
        }
    }

    if (!verOnly && g_rpath != NULL) {
        if (plan_only) {
            fprintf(stderr, "ncmcfg : -r et -n incompatibles\n");
            return 1;
        }
        if (file != NULL && path_same(file, g_rpath)) {
            fprintf(stderr, "ncmcfg : -r et le .dsc lu sont le meme fichier\n");
            return 1;
        }
        if (file != NULL && !check) {
            fprintf(stderr, "ncmcfg : avec -r, un .dsc n'est permis qu'avec -c\n");
            return 1;
        }
    }

    if (!verOnly && plan_only && file == NULL) { usage(); return 1; }

    if (g_jpath != NULL) {
        const char *same = NULL;
        if (file != NULL && path_same(g_jpath, file)) same = file;
        else if (g_rpath != NULL && path_same(g_jpath, g_rpath)) same = g_rpath;
        if (same != NULL) {
            fprintf(stderr, "ncmcfg : -j et %s sont le meme fichier\n", same);
            return 1;
        }
    }

    if (g_jpath != NULL && (verOnly || file == NULL || !plan_only)) {
        if (jn_open(g_jpath) != 0) {
            fprintf(stderr, "ncmcfg : journal %s impossible a creer\n", g_jpath);
            return 1;
        }
        g_jopen = 1;
    }

    if (verOnly) {
        if (open_link(&lk, mute, nack) != 0) return 2;
        rc = ncm_open(&lk, timeout, &major, &minor);
        if (rc != NCM_OK) return fail_ncm("ouverture", rc);
        if (check_version(&lk, major, minor) != 0) { dump_sim(); return 2; }
        printf("NCM %ld.%ld\n", major, minor);
        ncm_close(&lk);
        dump_sim();
        return 0;
    }

#ifdef NCMCFG_SIM
    if (g_seedpath != NULL) {          /* -P : memes -u et -x que le plan */
        f = fopen(g_seedpath, "r");
        if (f == NULL) {
            fprintf(stderr, "ncmcfg : impossible d'ouvrir %s\n", g_seedpath);
            return 1;
        }
        rc = dsc_read(f, &net, err, (int)sizeof err);
        fclose(f);
        if (rc != 0 || plan_build(&net, user, exact, &g_ponts, &plan, err,
                                  (int)sizeof err) != 0) {
            fprintf(stderr, "ncmcfg : %s : %s\n", g_seedpath, err);
            return 1;
        }
        g_nseed = plan.nconn;
        memcpy(g_seed, plan.conn, sizeof(ncm_conn) * (size_t)plan.nconn);
    }
#endif
    if (file == NULL && g_rpath != NULL) {      /* -r seul */
        if (prepare_out() != 0) return 1;
        if (open_link(&lk, mute, nack) != 0) {
            drop_out();
            return 2;
        }
        rc = finish_dsc(read_screens(&lk, timeout));
        if (rc == 0 && !quiet) printf("configuration ecrite dans %s\n", g_rpath);
        return rc;
    }
    if (file == NULL) return monitor(mute, nack);
    f = fopen(file, "r");
    if (f == NULL) {
        fprintf(stderr, "ncmcfg : impossible d'ouvrir %s\n", file);
        return 1;
    }
    rc = dsc_read(f, &net, err, (int)sizeof err);
    fclose(f);
    if (rc != 0) {
        fprintf(stderr, "ncmcfg : %s : %s\n", file, err);   /* err cite la ligne */
        return 1;
    }
    if (plan_build(&net, user, exact, &g_ponts, &plan, err, (int)sizeof err) != 0) {
        fprintf(stderr, "ncmcfg : %s\n", err);
        return 1;
    }
    if (plan_only) {
        plan_print(stdout, &net, &plan);
        return 0;
    }
    if (check) {
        vf_diff d;
        if (g_rpath != NULL && prepare_out() != 0) return 1;
        if (open_link(&lk, mute, nack) != 0) {
            if (g_rpath != NULL) drop_out();
            return 2;
        }
        rc = read_screens(&lk, timeout);
        if (g_rpath != NULL) rc = finish_dsc(rc);
        if (rc != 0) return rc;
        return vf_compare(stdout, &g_vf, &plan, &d) > 0 ? 3 : 0;
    }
    if (!quiet) plan_print(stdout, &net, &plan);

    if (open_link(&lk, mute, nack) != 0) return 2;
    rc = ncm_open(&lk, timeout, &major, &minor);
    if (rc != NCM_OK) { dump_sim(); return fail_ncm("ouverture", rc); }
    if (check_version(&lk, major, minor) != 0) { dump_sim(); return 2; }
    if (!quiet) printf("NCM %ld.%ld\n", major, minor);
    if (!keep && (rc = ncm_reset_all(&lk)) != NCM_OK) {
        ncm_close(&lk);
        dump_sim();
        return fail_ncm("remise a zero (14)", rc);
    }
    if ((rc = ncm_connect(&lk, plan.conn, plan.nconn)) != NCM_OK) {
        ncm_close(&lk);
        dump_sim();
        return fail_ncm("connexions (11)", rc);
    }
    if ((rc = ncm_alloc(&lk, plan.alloc, plan.nalloc)) != NCM_OK) {
        ncm_close(&lk);
        dump_sim();
        return fail_ncm("reservation (17)", rc);
    }
    if ((rc = ncm_close(&lk)) != NCM_OK) {
        dump_sim();
        return fail_ncm("fermeture (99)", rc);
    }
    dump_sim();
    if (!quiet) printf("configuration envoyee\n");
    return 0;
}

/* Les mots de NCMCFG precedent argv[1..] : la ligne de commande l'emporte. */
int main(int argc, char **argv)
{
    const char *e = getenv("NCMCFG");
    char **av;
    int nw = 0, i, rc;
    char *p;

    if (e != NULL && strlen(e) > ENV_BUF - 1) {
        fprintf(stderr, "ncmcfg : NCMCFG trop long\n");
        return 1;
    }
    av = (char **)malloc(sizeof(char *) * (size_t)(argc + ENV_WORDS + 1));
    if (av == NULL) {
        fprintf(stderr, "ncmcfg : memoire insuffisante\n");
        return 1;
    }
    av[0] = argv[0];
    if (e != NULL) {
        strcpy(g_envbuf, e);
        p = g_envbuf;
        for (;;) {
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '\0') break;
            if (nw >= ENV_WORDS) {
                fprintf(stderr, "ncmcfg : NCMCFG trop long\n");
                free(av);
                return 1;
            }
            av[1 + nw++] = p;
            while (*p != '\0' && *p != ' ' && *p != '\t') p++;
            if (*p != '\0') *p++ = '\0';
        }
    }
    for (i = 1; i < argc; i++) av[nw + i] = argv[i];
    av[nw + argc] = NULL;
    rc = run_main(argc + nw, av, nw + 1);
    jn_close();
    free(av);
    return rc;
}
