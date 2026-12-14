/* Ecriture d'une carte de ressources Helios (.rm) : voir rm.h.
 * Licence MIT (voir LICENSE). C89 strict. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

#define NOM_MAX   9     /* 8 caracteres + NUL */
#define TMPL_MAX  65536L
#define MARQUE    "#NCMCFG"

typedef struct {
    int logical;
    char name[NOM_MAX];
    char f[4][NOM_MAX + 1];   /* "~nom" ou "" */
} rm_proc;

static void erreur(char *err, int errlen, const char *msg)
{
    if (errlen <= 0) return;
    strncpy(err, msg, (size_t)(errlen - 1));
    err[errlen - 1] = '\0';
}

static void ligne(FILE *o, const char *s)
{
    fputs(s, o);
    fputs("\r\n", o);
}

/* dst : "~nom" (nom : 8 caracteres au plus) */
static void champ(char *dst, const char *nom)
{
    dst[0] = '~';
    strncpy(dst + 1, nom, NOM_MAX - 1);
    dst[NOM_MAX] = '\0';
}

static int est_special(int logical)
{
    return logical >= 1100 && logical <= 1800;
}

static int cherche(const rm_proc *p, int np, int logical)
{
    int i;
    for (i = 0; i < np; i++)
        if (p[i].logical == logical) return i;
    return -1;
}

/* Ecrit le bloc "\t{" ... "\t}" avec ses fins de ligne CRLF. */
static void bloc(FILE *o, const rm_proc *p, int np, const char *opts)
{
    char b[200];
    int i;
    ligne(o, "\t{");
    ligne(o, "\t\tReset     { driver; ; pa_ra.d }");
    sprintf(b, "\t\tConfigure { driver; %.100s; pa_c.d }", opts);
    ligne(o, b);
    for (i = 0; i < np; i++) {
        sprintf(b, "\t\t# processeur %d du .dsc", p[i].logical);
        ligne(o, b);
        sprintf(b, "\t\tprocessor %s\t{ %s, %s, %s, %s; }", p[i].name,
                p[i].f[0], p[i].f[1], p[i].f[2], p[i].f[3]);
        ligne(o, b);
    }
    ligne(o, "\t}");
}

/* Ligne dont le contenu, sans blancs, vaut MARQUE ? */
static int est_marque(const char *s, const char *fin)
{
    size_t k = strlen(MARQUE);
    while (s < fin && (*s == ' ' || *s == '\t' || *s == '\r')) s++;
    while (fin > s && (fin[-1] == ' ' || fin[-1] == '\t' || fin[-1] == '\r'))
        fin--;
    return (size_t)(fin - s) == k && memcmp(s, MARQUE, k) == 0;
}

int rm_write(FILE *out, const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen)
{
    static rm_proc p[DSC_MAXPROC];
    static char tbuf[TMPL_MAX + 1];
    int np = 0, i, j, k, a, b, host = -1, first;
    size_t tl = 0, debut = 0, fin = 0, pos;
    int marques = 0;
    char buf[200], nom[20];

    if (root == NULL || root[0] == '\0' || strlen(root) > 8) {
        erreur(err, errlen, "nom de racine invalide");
        return -1;
    }
    if (rootlink < 1 || rootlink > 3) {
        erreur(err, errlen, rootlink == 0
               ? "le lien 0 de la racine va au serveur d'E/S"
               : "lien de racine invalide (1 a 3)");
        return -1;
    }
    /* noms, dans l'ordre des lignes PROCESSOR */
    k = 0;
    for (i = 0; i < n->nproc; i++) {
        if (n->proc[i].logical == DSC_HOST) continue;
        if (np >= DSC_MAXPROC) break;
        p[np].logical = n->proc[i].logical;
        if (est_special(p[np].logical)) {
            sprintf(nom, "%d", p[np].logical);
        } else {
            k++;
            sprintf(nom, "%02d", k);
        }
        strcpy(p[np].name, nom);
        for (j = 0; j < 4; j++) p[np].f[j][0] = '\0';
        np++;
    }
    /* liens */
    first = -1;
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        int la = l->la, lb = l->lb;
        if (la < 0 || la > 3 || lb < 0 || lb > 3) {
            erreur(err, errlen, "numero de lien invalide");
            return -1;
        }
        if (l->pa == DSC_HOST || l->pb == DSC_HOST) {
            int q = (l->pa == DSC_HOST) ? l->pb : l->pa;
            int lq = (l->pa == DSC_HOST) ? lb : la;
            host = cherche(p, np, q);
            if (host < 0) {
                erreur(err, errlen, "liaison avec un processeur inconnu");
                return -1;
            }
            if (first < 0) {
                first = host;
                champ(p[host].f[lq], root);
            }
            continue;
        }
        a = cherche(p, np, l->pa);
        b = cherche(p, np, l->pb);
        if (a < 0 || b < 0) {
            erreur(err, errlen, "liaison avec un processeur inconnu");
            return -1;
        }
        champ(p[a].f[la], p[b].name);
        champ(p[b].f[lb], p[a].name);
    }
    if (first < 0) {
        erreur(err, errlen, "aucune liaison avec l'hote 10000");
        return -1;
    }

    if (tmpl == NULL) {
        ligne(out, "network /Cluster {");
        sprintf(buf, "\treset { driver; ~%s; tram_ra.d }", root);
        ligne(out, buf);
        {
            char r[4][NOM_MAX + 2];
            for (j = 0; j < 4; j++) r[j][0] = '\0';
            strcpy(r[0], "~IO");
            sprintf(r[rootlink], "~%s", p[first].name);
            sprintf(buf, "\tprocessor %s\t{ %s, %s, %s, %s; }", root,
                    r[0], r[1], r[2], r[3]);
            ligne(out, buf);
        }
        sprintf(buf, "\tprocessor IO\t{ ~%s ; IO; }", root);
        ligne(out, buf);
        bloc(out, p, np, opts);
        ligne(out, "}");
        return ferror(out) ? (erreur(err, errlen, "erreur d'ecriture"), -1) : 0;
    }

    /* gabarit */
    tl = fread(tbuf, 1, (size_t)TMPL_MAX + 1, tmpl);
    if (tl > (size_t)TMPL_MAX) {
        erreur(err, errlen, "gabarit trop grand");
        return -1;
    }
    tbuf[tl] = '\0';
    pos = 0;
    while (pos < tl) {
        size_t e = pos;
        while (e < tl && tbuf[e] != '\n') e++;
        if (est_marque(tbuf + pos, tbuf + e)) {
            marques++;
            debut = pos;
            fin = (e < tl) ? e + 1 : e;
        }
        pos = (e < tl) ? e + 1 : e;
    }
    if (marques != 1) {
        erreur(err, errlen, "gabarit : une seule ligne #NCMCFG attendue");
        return -1;
    }
    fprintf(stderr, "dsc2rm : la racine %s doit declarer ~%s vers le MC2\n",
            root, p[first].name);
    sprintf(buf, "~%s", p[first].name);
    if (strstr(tbuf, buf) == NULL)
        fprintf(stderr, "dsc2rm : attention, ~%s absent du gabarit\n",
                p[first].name);
    fwrite(tbuf, 1, debut, out);
    bloc(out, p, np, opts);
    fwrite(tbuf + fin, 1, tl - fin, out);
    return ferror(out) ? (erreur(err, errlen, "erreur d'ecriture"), -1) : 0;
}
