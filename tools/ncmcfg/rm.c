/* Ecriture d'une carte de ressources Helios (.rm) : voir rm.h.
 * Licence MIT (voir LICENSE). C89 strict. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

#define NOM_MAX   9     /* 8 caracteres + NUL */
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
    size_t k = strlen(nom);
    if (k > NOM_MAX - 1) k = NOM_MAX - 1;
    dst[0] = '~';
    memcpy(dst + 1, nom, k);
    dst[1 + k] = '\0';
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

/* Passe 1 du gabarit, octet par octet (aucun tampon, aucune taille
 * limite) : compte les lignes qui valent MARQUE (blancs de tete et de
 * queue ignores), note leur position, et cherche tok comme mot entier
 * (le caractere suivant n'est pas alphanumerique). */
typedef struct {
    int marques;
    long debut, fin;   /* de la derniere marque : [debut, fin[ */
    int tok;           /* tok trouve en entier */
} scan_t;

static int alnum(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')
        || (c >= 'A' && c <= 'Z');
}

static void scanne(FILE *t, const char *tok, scan_t *r)
{
    int c, phase = 0, k = 0, m = 0, attente = 0;
    int lt = (int)strlen(tok), lm = (int)strlen(MARQUE);
    long pos = 0, ldebut = 0;

    r->marques = 0;
    r->debut = r->fin = 0;
    r->tok = 0;
    rewind(t);
    for (;;) {
        c = getc(t);
        /* mot entier */
        if (attente) {
            attente = 0;
            if (!alnum(c)) r->tok = 1;
            m = 0;
        }
        if (c != EOF) {
            if (m > 0 && tok[m] == (char)c) {
                m++;
                if (m == lt) { attente = 1; m = 0; }
            } else {
                m = (tok[0] == (char)c) ? 1 : 0;
            }
        }
        /* ligne marque : phase 0 tete, 1 dans MARQUE, 2 queue, 3 non */
        if (c == '\n' || c == EOF) {
            if (phase == 2 || (phase == 1 && k == lm)) {
                if (k == lm) {
                    r->marques++;
                    r->debut = ldebut;
                    r->fin = (c == EOF) ? pos : pos + 1;
                }
            }
            if (c == EOF) break;
            phase = 0;
            k = 0;
            ldebut = pos + 1;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            if (phase == 1) phase = 2;
        } else if (phase == 0 || phase == 1) {
            if (k < lm && MARQUE[k] == (char)c) { phase = 1; k++; }
            else phase = 3;
        } else {
            phase = 3;
        }
        pos++;
    }
}

/* Modele : noms, champs des liens ; first = processeur lie a l'hote. */
static int modele(const dsc_net *n, const char *root, int rootlink,
                  rm_proc *p, int *pnp, int *pfirst, char *err, int errlen)
{
    int np = 0, i, j, k = 0, a, b, first = -1, host;
    char nom[20];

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
    for (i = 0; i < n->nproc; i++) {
        if (DSC_IS_HOST(n->proc[i].logical)) continue;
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
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        int la = l->la, lb = l->lb;
        if (la < 0 || la > 3 || lb < 0 || lb > 3) {
            erreur(err, errlen, "numero de lien invalide");
            return -1;
        }
        /* plusieurs hotes (10000..10008) : seul le premier lien d'hote
         * du fichier va a la racine, les autres restent libres */
        if (DSC_IS_HOST(l->pa) || DSC_IS_HOST(l->pb)) {
            int q = DSC_IS_HOST(l->pa) ? l->pb : l->pa;
            int lq = DSC_IS_HOST(l->pa) ? lb : la;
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
    *pnp = np;
    *pfirst = first;
    return 0;
}

static int opts_ok(const char *opts, char *err, int errlen)
{
    if (opts == NULL || strlen(opts) > 100 || strchr(opts, '\n') != NULL
        || strchr(opts, '\r') != NULL) {
        erreur(err, errlen, "options invalides (100 caracteres, une ligne)");
        return -1;
    }
    return 0;
}

int rm_check(const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen)
{
    static rm_proc p[DSC_MAXPROC];
    int np, first;
    char tok[20];
    scan_t sc;

    if (opts_ok(opts, err, errlen) != 0) return -1;
    if (modele(n, root, rootlink, p, &np, &first, err, errlen) != 0)
        return -1;
    if (tmpl != NULL) {
        champ(tok, p[first].name);
        scanne(tmpl, tok, &sc);
        if (sc.marques != 1) {
            erreur(err, errlen, "gabarit : une seule ligne #NCMCFG attendue");
            return -1;
        }
        fprintf(stderr,
                "dsc2rm : la racine %s doit declarer ~%s vers le MC2\n",
                root, p[first].name);
        if (!sc.tok)
            fprintf(stderr, "dsc2rm : attention, ~%s absent du gabarit\n",
                    p[first].name);
    }
    return 0;
}

static void copie(FILE *t, FILE *o, long de, long a)
{
    long i;
    int c;
    fseek(t, de, SEEK_SET);
    for (i = de; i < a || a < 0; i++) {
        c = getc(t);
        if (c == EOF) break;
        putc(c, o);
    }
}

int rm_write(FILE *out, const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen)
{
    static rm_proc p[DSC_MAXPROC];
    int np, first, j;
    char buf[200], tok[20];
    scan_t sc;

    if (opts_ok(opts, err, errlen) != 0) return -1;
    if (modele(n, root, rootlink, p, &np, &first, err, errlen) != 0)
        return -1;
    if (tmpl != NULL) {
        champ(tok, p[first].name);
        scanne(tmpl, tok, &sc);
        if (sc.marques != 1) {
            erreur(err, errlen, "gabarit : une seule ligne #NCMCFG attendue");
            return -1;
        }
        copie(tmpl, out, 0L, sc.debut);
        bloc(out, p, np, opts);
        copie(tmpl, out, sc.fin, -1L);
    } else {
        char r[4][NOM_MAX + 2];
        ligne(out, "network /Cluster {");
        sprintf(buf, "\treset { driver; ~%s; tram_ra.d }", root);
        ligne(out, buf);
        for (j = 0; j < 4; j++) r[j][0] = '\0';
        strcpy(r[0], "~IO");
        champ(r[rootlink], p[first].name);
        sprintf(buf, "\tprocessor %s\t{ %s, %s, %s, %s; }", root,
                r[0], r[1], r[2], r[3]);
        ligne(out, buf);
        sprintf(buf, "\tprocessor IO\t{ ~%s ; IO; }", root);
        ligne(out, buf);
        bloc(out, p, np, opts);
        ligne(out, "}");
    }
    if (ferror(out)) {
        erreur(err, errlen, "erreur d'ecriture");
        return -1;
    }
    return 0;
}
