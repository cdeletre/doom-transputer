/* ncmcfg : configure le reseau d'un MultiCluster-2 par le NCM 3.0 a partir
 * d'un .dsc Parsytec. Licence MIT (voir LICENSE).
 * Codes de sortie : 0 ok, 1 fichier/plan/options, 2 NCM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"
#include "plan.h"
#include "ncm.h"

#if defined(NCMCFG_SIM)
#include "fakencm.h"
static fakencm g_fake;
#elif defined(__TRAN)
#include "link_hel.h"
static int g_linkno = 0;          /* -l : lien relie a ConfigIn */
#elif defined(__DOS__)
#include "link_dos.h"
static unsigned g_base = 0x150;   /* -b : notes 18.9, defaut INMOS */
static int g_relay = 0;           /* -l : lien du transputer de la carte (relais) */
#endif

static int quiet = 0;
#ifdef NCMCFG_SIM
static int g_dump = 0;
static long g_vmaj = 3, g_vmin = 0;   /* -V : version du faux NCM */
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
        printf("dump : reset=%d nconn=%d nalloc=%d closed=%d violations=%d\n",
               g_fake.reset_seen, g_fake.nconn, g_fake.nalloc,
               g_fake.closed, g_fake.violations);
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
static int open_link(ncm_link *l, int mute, int nack)
{
#if defined(NCMCFG_SIM)
    fakencm_init(&g_fake);
    if (mute) g_fake.mute_after = 0;
    g_fake.nack_code = nack;
    g_fake.version_major = (int)g_vmaj;
    g_fake.version_minor = (int)g_vmin;
    link_sim_init(l, &g_fake);
    return 0;
#elif defined(__TRAN)
    (void)mute; (void)nack;
    return link_hel_init(l, g_linkno);
#elif defined(__DOS__)
    (void)mute; (void)nack;
    if (link_dos_init(l, g_base) != 0) return -1;
    if (g_relay != 0) {
        if (link_dos_relay(g_base, g_relay) != 0) return -1;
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

static void usage(void)
{
    fprintf(stderr,
        "usage : ncmcfg [-v] [-n] [-u n] [-x] [-k] [-q] [-t ms]"
#ifdef NCMCFG_SIM
        " [-F] [-N code] [-D] [-V maj.min]"
#elif defined(__TRAN)
        " [-l lien]"
#elif defined(__DOS__)
        " [-b adresse] [-l lien]"
#endif
        " fichier.dsc\n"
        "  -v version seulement (ignore le reste)  -n afficher le plan sans envoyer\n"
        "  -u n utilisateur 1..8 (1)     -x liens exacts du fichier\n"
        "  -k pas de remise a zero (14)  -q silencieux\n"
        "  -t ms delai d'attente (5000)\n"
#if defined(__TRAN)
        "  -l lien 0..3 relie a ConfigIn (0)\n"
#elif defined(__DOS__)
        "  -b adresse de la carte hote, ex. 0x150 (0x150)\n"
        "  -l lien 1..3 du transputer de la carte relie a ConfigIn : charge\n"
        "     un relais sur ce transputer (B004 : -l 3 comme boot_ncm) ;\n"
        "     sans -l, l'adaptateur du PC doit etre relie a ConfigIn\n"
#endif
        );
}

static int fail_ncm(const char *what, int rc)
{
    fprintf(stderr, "ncmcfg : %s : %s\n", what, ncm_strerror(rc));
#if defined(__DOS__) && !defined(NCMCFG_SIM) && !defined(__TRAN)
    if (g_relay == 0 && strcmp(what, "ouverture") == 0)
        fprintf(stderr, "ncmcfg : si ConfigIn est relie a un lien du transputer "
                "de la carte, ajouter -l <lien> (ex. -l 3 comme boot_ncm)\n");
#endif
    return 2;
}

int main(int argc, char **argv)
{
    const char *file = NULL;
    int verOnly = 0, plan_only = 0, user = 1, exact = 0, keep = 0;
    int mute = 0, nack = 0, i, rc;
    long timeout = 5000, major, minor;
    long v;
    FILE *f;
    ncm_link lk;
#define net g_net
#define plan g_plan
#define err g_err

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-' && a[1] != '\0' && a[2] == '\0') {
            switch (a[1]) {
            case 'v': verOnly = 1; break;
            case 'n': plan_only = 1; break;
            case 'x': exact = 1; break;
            case 'k': keep = 1; break;
            case 'q': quiet = 1; break;
#ifdef NCMCFG_SIM
            case 'F': mute = 1; break;
            case 'D': g_dump = 1; break;
            case 'V':
                {
                    char *end;
                    if (++i >= argc) { usage(); return 1; }
                    g_vmaj = strtol(argv[i], &end, 10);
                    if (*end != '.') { usage(); return 1; }
                    g_vmin = strtol(end + 1, &end, 10);
                    if (*end != '\0') { usage(); return 1; }
                }
                break;
            case 'N':
                if (++i >= argc) { usage(); return 1; }
                if (num(argv[i], 1, 1000, &v) != 0) {
                    fprintf(stderr, "ncmcfg : code invalide pour -N\n");
                    return 1;
                }
                nack = (int)v;
                break;
#endif
#if defined(__TRAN) && !defined(NCMCFG_SIM)
            case 'l':
                if (++i >= argc) { usage(); return 1; }
                if (num(argv[i], 0, 3, &v) != 0) {
                    fprintf(stderr, "ncmcfg : lien hors de 0..3\n");
                    return 1;
                }
                g_linkno = (int)v;
                break;
#endif
#if defined(__DOS__) && !defined(NCMCFG_SIM) && !defined(__TRAN)
            case 'l':
                if (++i >= argc) { usage(); return 1; }
                if (num(argv[i], 1, 3, &v) != 0) {
                    fprintf(stderr, "ncmcfg : lien hors de 1..3 (le lien 0 "
                            "est relie au PC)\n");
                    return 1;
                }
                g_relay = (int)v;
                break;
            case 'b':
                if (++i >= argc) { usage(); return 1; }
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
                if (++i >= argc) { usage(); return 1; }
                if (num(argv[i], 1, 8, &v) != 0) {
                    fprintf(stderr, "ncmcfg : utilisateur hors de 1..8\n");
                    return 1;
                }
                user = (int)v;
                break;
            case 't':
                if (++i >= argc) { usage(); return 1; }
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
        } else if (file == NULL) {
            file = a;
        } else {
            usage();
            return 1;
        }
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

    if (file == NULL) { usage(); return 1; }
    f = fopen(file, "r");
    if (f == NULL) {
        fprintf(stderr, "ncmcfg : impossible d'ouvrir %s\n", file);
        return 1;
    }
    rc = dsc_read(f, &net, err, (int)sizeof err);
    fclose(f);
    if (rc != 0) {
        if (rc > 0)
            fprintf(stderr, "ncmcfg : %s ligne %d : %s\n", file, rc, err);
        else
            fprintf(stderr, "ncmcfg : %s : %s\n", file, err);
        return 1;
    }
    if (plan_build(&net, user, exact, &plan, err, (int)sizeof err) != 0) {
        fprintf(stderr, "ncmcfg : %s\n", err);
        return 1;
    }
    if (plan_only) {
        plan_print(stdout, &net, &plan);
        return 0;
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
