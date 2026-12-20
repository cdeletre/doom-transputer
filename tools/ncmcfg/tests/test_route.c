/* Tests de la renumerotation pair / impair. */
#include <stdio.h>
#include <string.h>
#include "../dsc.h"
#include "../route.h"
#include "test_main.h"

#ifndef DATA_DIR
#define DATA_DIR "tests/data"
#endif

static int lire_chaine(const char *s, dsc_net *n)
{
    char err[128];
    FILE *f = tmpfile();
    int r;
    if (f == NULL) return -2;
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    r = dsc_read(f, n, err, sizeof err);
    fclose(f);
    return r;
}

static int lire_fichier(const char *nom, dsc_net *n)
{
    char err[128];
    FILE *f = fopen(nom, "r");
    int r;
    if (f == NULL) return -2;
    r = dsc_read(f, n, err, sizeof err);
    fclose(f);
    return r;
}

/* Verifie toutes les contraintes ; renvoie le nombre de violations. */
static int verifie(const dsc_net *n, const route_edge *out)
{
    int i, j, mauvais = 0, nhote = 0;
    for (i = 0; i < n->nlink; i++) {
        const route_edge *e = &out[i];
        if (e->pa != n->link[i].pa || e->pb != n->link[i].pb) mauvais++;
        if (e->pa == DSC_HOST || e->pb == DSC_HOST) nhote++;
        if (DSC_IS_HOST(e->pa)) {
            if (e->pha != -1 || e->phb < 0 || e->phb > 3
                || (e->phb % 2 != 0) != (e->pont >= 0))
                mauvais++;
        } else if (DSC_IS_HOST(e->pb)) {
            if (e->phb != -1 || e->pha < 0 || e->pha > 3
                || (e->pha % 2 != 0) != (e->pont >= 0))
                mauvais++;
        } else {
            if (e->pha < 0 || e->pha > 3 || e->phb < 0 || e->phb > 3)
                mauvais++;
            else if ((e->pha % 2 != e->phb % 2) != (e->pont >= 0))
                mauvais++;
        }
        /* ponts numerotes 0, 1, 2... dans l'ordre du fichier */
        if (e->pont >= 0) {
            int k, avant = 0;
            for (k = 0; k < i; k++) if (out[k].pont >= 0) avant++;
            if (e->pont != avant) mauvais++;
        }
        for (j = 0; j < i; j++) {
            const route_edge *f = &out[j];
            if (!DSC_IS_HOST(e->pa) && ((f->pa == e->pa && f->pha == e->pha)
                    || (f->pb == e->pa && f->phb == e->pha))) mauvais++;
            if (!DSC_IS_HOST(e->pb) && ((f->pa == e->pb && f->pha == e->phb)
                    || (f->pb == e->pb && f->phb == e->phb))) mauvais++;
        }
        if (e->pa == e->pb && e->pha == e->phb) mauvais++;
    }
    if (nhote > 1) mauvais++;
    return mauvais;
}

/* Nombre de liens physiques pairs du processeur p. */
static int pairs(const dsc_net *n, const route_edge *out, int p)
{
    int i, k = 0;
    for (i = 0; i < n->nlink; i++) {
        if (out[i].pa == p && out[i].pha % 2 == 0) k++;
        if (out[i].pb == p && out[i].phb % 2 == 0) k++;
    }
    return k;
}

void t_route_pipe_inchange(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    int i;
    CHECK(lire_fichier(DATA_DIR "/pipe3.dsc", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    for (i = 0; i < n.nlink; i++) {
        CHECK(out[i].pha == (n.link[i].pa == DSC_HOST ? -1 : n.link[i].la));
        CHECK(out[i].phb == (n.link[i].pb == DSC_HOST ? -1 : n.link[i].lb));
    }
    CHECK(route_assign(&n, 1, 0, out, err, sizeof err) == 0);
}

void t_route_pair_impair(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "LINK 0 0, 1 1\n", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    CHECK(out[0].pha % 2 == out[0].phb % 2);
}

void t_route_anneau4(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    int p;
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "PROCESSOR 2 2\nPROCESSOR 3 3\n"
                      "LINK 0 0, 1 1\nLINK 0 1, 1 0\n"
                      "LINK 1 2, 2 3\nLINK 1 3, 2 2\n"
                      "LINK 2 0, 3 1\nLINK 2 1, 3 0\n"
                      "LINK 3 2, 0 3\nLINK 3 3, 0 2\n", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    for (p = 0; p < 4; p++) CHECK(pairs(&n, out, p) == 2);
}

void t_route_hote_pair(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\n"
                      "LINK 10000 2, 0 1\n", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    CHECK(out[0].pha == -1);
    CHECK(out[0].phb == 0 || out[0].phb == 2);
}

void t_route_exact_refus(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "LINK 0 0, 1 1\n", &n) == 0);
    err[0] = '\0';
    CHECK(route_assign(&n, 1, 0, out, err, sizeof err) == -1);
    CHECK(strchr(err, '0') != NULL);
    CHECK(strchr(err, '1') != NULL);
    printf("    (message : %s)\n", err);
    /* hote sur un lien impair, en mode exact : refus */
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 7\n"
                      "LINK 10000 2, 7 1\n", &n) == 0);
    err[0] = '\0';
    CHECK(route_assign(&n, 1, 0, out, err, sizeof err) == -1);
    CHECK(strstr(err, "7") != NULL);
}

void t_route_triangle_double(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    int p;
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "PROCESSOR 2 2\n"
                      "LINK 0 0, 1 0\nLINK 0 1, 1 2\n"
                      "LINK 1 1, 2 0\nLINK 1 3, 2 1\n"
                      "LINK 2 2, 0 2\nLINK 2 3, 0 3\n", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    for (p = 0; p < 3; p++) CHECK(pairs(&n, out, p) == 2);
}

void t_route_special(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[128];
    CHECK(lire_fichier(DATA_DIR "/special.dsc", &n) == 0);
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
}

/* Generateur pseudo-aleatoire fixe (LCG, graine fixe) : resultats
 * reproductibles quelle que soit la libc. */
static unsigned long graine;
static int hasard(int k)
{
    graine = graine * 1103515245UL + 12345UL;
    return (int)((graine >> 16) % (unsigned long)k);
}

/* Multigraphe aleatoire : nn processeurs (logiques 0..nn-1) de degre 4,
 * sans boucle ; avec hote, le processeur 0 a un lien vers l'hote et un
 * autre processeur a un lien libre (sinon le nombre de bouts est impair). */
static void aleatoire(dsc_net *n, int nn, int hote)
{
    static int bp[4 * DSC_MAXPROC], bl[4 * DSC_MAXPROC];
    int nb, i, j, ok, t;
    do {
        nb = 0;
        for (i = 0; i < nn; i++)
            for (j = 0; j < 4; j++) {
                if (hote && ((i == 0 && j == 0) || (i == nn - 1 && j == 3)))
                    continue;
                bp[nb] = i; bl[nb] = j; nb++;
            }
        for (i = nb - 1; i > 0; i--) {
            j = hasard(i + 1);
            t = bp[i]; bp[i] = bp[j]; bp[j] = t;
            t = bl[i]; bl[i] = bl[j]; bl[j] = t;
        }
        ok = 1;
        for (i = 0; i < nb; i += 2)
            if (bp[i] == bp[i + 1]) ok = 0;
    } while (!ok);
    n->nproc = 0;
    n->nlink = 0;
    if (hote) {
        n->proc[0].internal = 0; n->proc[0].logical = DSC_HOST;
        n->nproc = 1;
        n->link[0].pa = DSC_HOST; n->link[0].la = 2;
        n->link[0].pb = 0; n->link[0].lb = 0;
        n->nlink = 1;
    }
    for (i = 0; i < nn; i++) {
        n->proc[n->nproc].internal = n->nproc;
        n->proc[n->nproc].logical = i;
        n->nproc++;
    }
    for (i = 0; i < nb; i += 2) {
        dsc_link *l = &n->link[n->nlink++];
        l->pa = bp[i]; l->la = bl[i]; l->pb = bp[i + 1]; l->lb = bl[i + 1];
    }
}

static void essai(int nn, int hote, int fois)
{
    static dsc_net n;
    static route_edge out[DSC_MAXLINK];
    char err[128];
    int k, p, bon;
    for (k = 0; k < fois; k++) {
        aleatoire(&n, nn, hote);
        CHECK(n.nlink == 2 * nn);
        CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == 0);
        CHECK(verifie(&n, out) == 0);
        bon = 1;
        for (p = 0; p < nn; p++)
            if (pairs(&n, out, p) != 2) bon = 0;
        CHECK(bon || hote);
    }
}

void t_route_aleatoire(void)
{
    graine = 12345UL;
    essai(32, 0, 50);
    essai(48, 0, 50);
    essai(32, 1, 50);
    essai(47, 1, 50);
}

/* Nombre d'aretes qui passent par un pont. */
static int nponts(const dsc_net *n, const route_edge *out)
{
    int i, k = 0;
    for (i = 0; i < n->nlink; i++) if (out[i].pont >= 0) k++;
    return k;
}

/* -x : une liaison pair - impair passe par un pont s'il en reste un. */
void t_route_pont_exact(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[160];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                      "LINK 10000 0, 0 0\nLINK 0 2, 1 1\nLINK 0 1, 1 3\n",
                      &n) == 0);
    CHECK(route_assign(&n, 1, 1, out, err, sizeof err) == 0);
    CHECK(verifie(&n, out) == 0);
    CHECK(out[0].pont == -1 && out[1].pont == 0 && out[2].pont == -1);
    CHECK(out[1].pha == 2 && out[1].phb == 1);        /* liens gardes */
    err[0] = '\0';
    CHECK(route_assign(&n, 1, 0, out, err, sizeof err) == -1);
    CHECK(strstr(err, "pont") != NULL);
    printf("    (message : %s)\n", err);
}

/* -x : plus de liaisons croisees que de ponts. */
void t_route_pont_epuise(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[160];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "LINK 0 0, 1 1\nLINK 0 3, 1 2\n", &n) == 0);
    CHECK(route_assign(&n, 1, 2, out, err, sizeof err) == 0);
    CHECK(nponts(&n, out) == 2 && out[0].pont == 0 && out[1].pont == 1);
    err[0] = '\0';
    CHECK(route_assign(&n, 1, 1, out, err, sizeof err) == -1);
    CHECK(strstr(err, "pont") != NULL);
}

/* -x : l'hote (NCU 0) sur un lien impair, par un pont. */
void t_route_pont_hote_impair(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[160];
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 7\n"
                      "LINK 10000 2, 7 1\n", &n) == 0);
    CHECK(route_assign(&n, 1, 1, out, err, sizeof err) == 0);
    CHECK(out[0].pont == 0 && out[0].phb == 1);
    CHECK(verifie(&n, out) == 0);
}

/* Sans -x : un fichier compatible reste tel quel, sans pont ; un fichier
 * a renumeroter est renumerote, sans pont si possible. */
void t_route_pont_sans_x(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[160];
    CHECK(lire_fichier(DATA_DIR "/pipe3.dsc", &n) == 0);
    CHECK(route_assign(&n, 0, 8, out, err, sizeof err) == 0);
    CHECK(nponts(&n, out) == 0 && verifie(&n, out) == 0);
    CHECK(lire_chaine("#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\n"
                      "LINK 0 0, 1 1\n", &n) == 0);
    CHECK(route_assign(&n, 0, 8, out, err, sizeof err) == 0);
    CHECK(nponts(&n, out) == 0 && verifie(&n, out) == 0);
}

/* Sans -x, deux entrees utilisateur : la limite connue de la
 * renumerotation (une seule arete d'hote rendue paire par composante) est
 * levee par un pont pour l'autre arete d'hote. */
void t_route_pont_deux_hotes(void)
{
    dsc_net n;
    route_edge out[DSC_MAXLINK];
    char err[160];
    CHECK(lire_fichier(DATA_DIR "/deux_hotes_renum.dsc", &n) == 0);
    err[0] = '\0';
    CHECK(route_assign(&n, 0, 0, out, err, sizeof err) == -1);
    CHECK(strstr(err, "-p") != NULL);
    printf("    (message : %s)\n", err);
    CHECK(route_assign(&n, 0, 1, out, err, sizeof err) == 0);
    CHECK(nponts(&n, out) <= 1 && verifie(&n, out) == 0);
}
