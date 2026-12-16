/* Lecture des fichiers .dsc : voir dsc.h. C89 strict. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"

#define LIGNE_MAX 256

static void erreur(char *err, int errlen, const char *fmt, int a, int b)
{
    char tmp[200];
    if (errlen <= 0) return;
    sprintf(tmp, fmt, a, b);
    strncpy(err, tmp, (size_t)(errlen - 1));
    err[errlen - 1] = '\0';
}

static int minuscule(int c)
{
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

/* Lit au plus max entiers decimaux separes par blancs/virgules.
 * Renvoie le nombre lu, ou -1 si un mot n'est pas un entier. */
static int entiers(const char *s, long *v, int max)
{
    int k = 0;
    char *fin;
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == ',') s++;
        if (*s == '\0') return k;
        if (k == max) return max + 1;
        v[k] = strtol(s, &fin, 10);
        if (fin == s || (*fin != '\0' && *fin != ' ' && *fin != '\t'
                         && *fin != ',')) return -1;
        if (v[k] < 0 || v[k] > (long)DSC_HOST_MAX) return -1;
        k++;
        s = fin;
    }
}

static int trouve(const dsc_net *n, int logique)
{
    int i;
    for (i = 0; i < n->nproc; i++)
        if (n->proc[i].logical == logique) return i;
    return -1;
}

/* Le couple (processeur logique, lien) est-il deja relie ? */
static int lien_pris(const dsc_net *n, int proc, int lien)
{
    int i;
    for (i = 0; i < n->nlink; i++) {
        if (n->link[i].pa == proc && n->link[i].la == lien) return 1;
        if (n->link[i].pb == proc && n->link[i].lb == lien) return 1;
    }
    return 0;
}

int dsc_read(FILE *f, dsc_net *n, char *err, int errlen)
{
    char ligne[LIGNE_MAX];
    int no = 0;
    int i, k;
    long v[5];
    char hote_lie[DSC_HOST_MAX - DSC_HOST + 1];
    int comm = 0;                           /* lignes de commentaire lues */

    n->nproc = 0;
    n->nlink = 0;
    memset(hote_lie, 0, sizeof hote_lie);
    if (errlen > 0) err[0] = '\0';

    while (fgets(ligne, (int)sizeof ligne, f) != NULL) {
        char *p;
        int len = (int)strlen(ligne);
        no++;
        if (comm < 2) {                     /* 2 lignes de commentaire, */
            for (p = ligne; *p == ' ' || *p == '\t' || *p == '\r'; p++)
                ;
            if (*p != '\n' && *p != '\0') /* les lignes vides avant */
                comm++;                     /* ne comptent pas */
            while (len > 0 && ligne[len - 1] != '\n' && !feof(f)
                   && fgets(ligne, (int)sizeof ligne, f) != NULL)
                len = (int)strlen(ligne);
            continue;
        }
        if (len > 0 && ligne[len - 1] != '\n' && !feof(f)) {
            erreur(err, errlen, "ligne %d trop longue (%d car. max)",
                   no, LIGNE_MAX - 1);
            return no;
        }
        for (p = ligne; *p != '\0'; p++)    /* CR, fin de ligne = blanc */
            if (*p == '\r' || *p == '\n') *p = ' ';
        p = ligne;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') continue;           /* ligne vide */
        if (p[0] == '-' && p[1] == '-') continue;   /* commentaire "--" */

        if (strlen(p) >= 4 && minuscule(p[0]) == 'p' && minuscule(p[1]) == 'r'
            && minuscule(p[2]) == 'o' && minuscule(p[3]) == 'c') {
            while (*p != '\0' && *p != ' ' && *p != '\t') p++;
            k = entiers(p, v, 2);
            if (k != 2) {
                erreur(err, errlen,
                       "ligne %d : PROCESSOR attend 2 nombres entiers", no, 0);
                return no;
            }
            if (n->nproc >= DSC_MAXPROC) {
                erreur(err, errlen, "ligne %d : plus de %d processeurs",
                       no, DSC_MAXPROC);
                return no;
            }
            if (trouve(n, (int)v[1]) >= 0) {
                erreur(err, errlen,
                       "ligne %d : processeur %d declare deux fois",
                       no, (int)v[1]);
                return no;
            }
            n->proc[n->nproc].internal = (int)v[0];
            n->proc[n->nproc].logical = (int)v[1];
            n->nproc++;
        } else if (strlen(p) >= 4 && minuscule(p[0]) == 'l'
                   && minuscule(p[1]) == 'i' && minuscule(p[2]) == 'n'
                   && minuscule(p[3]) == 'k') {
            dsc_link *l;
            while (*p != '\0' && *p != ' ' && *p != '\t') p++;
            k = entiers(p, v, 4);
            if (k != 4) {
                erreur(err, errlen,
                       "ligne %d : LINK attend 4 nombres entiers", no, 0);
                return no;
            }
            if (v[1] > 3 || v[3] > 3) {
                erreur(err, errlen,
                       "ligne %d : numero de lien %d hors 0..3",
                       no, (int)(v[1] > 3 ? v[1] : v[3]));
                return no;
            }
            for (i = 0; i < 4; i += 2) {
                if (trouve(n, (int)v[i]) < 0) {
                    erreur(err, errlen,
                           "ligne %d : processeur %d non declare",
                           no, (int)v[i]);
                    return no;
                }
                if (lien_pris(n, (int)v[i], (int)v[i + 1])) {
                    erreur(err, errlen,
                           "ligne %d : processeur %d : lien deja utilise",
                           no, (int)v[i]);
                    return no;
                }
            }
            if (v[0] == v[2] && v[1] == v[3]) {
                erreur(err, errlen,
                       "ligne %d : processeur %d relie a lui-meme sur le"
                       " meme lien", no, (int)v[0]);
                return no;
            }
            for (i = 0; i < 4; i += 2) {
                if (!DSC_IS_HOST(v[i])) continue;
                if (hote_lie[v[i] - DSC_HOST]) {
                    erreur(err, errlen,
                           "ligne %d : plusieurs liens touchent l'hote %d",
                           no, (int)v[i]);
                    return no;
                }
                hote_lie[v[i] - DSC_HOST] = 1;
            }
            if (n->nlink >= DSC_MAXLINK) {
                erreur(err, errlen, "ligne %d : plus de %d liens",
                       no, DSC_MAXLINK);
                return no;
            }
            l = &n->link[n->nlink++];
            l->pa = (int)v[0]; l->la = (int)v[1];
            l->pb = (int)v[2]; l->lb = (int)v[3];
        } else {
            erreur(err, errlen, "ligne %d : mot-cle inconnu (PROCESSOR ou LINK attendu)", no, 0);
            return no;
        }
    }
    if (ferror(f)) {
        if (errlen > 0) {
            strncpy(err, "erreur de lecture du fichier", (size_t)(errlen - 1));
            err[errlen - 1] = '\0';
        }
        return -1;
    }
    return 0;
}

int dsc_host_user(int p, int u)
{
    if (p == DSC_HOST) return u;
    if (DSC_IS_HOST(p)) return p - DSC_HOST;
    return 0;
}
