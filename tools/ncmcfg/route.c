/* Renumerotation pair / impair des liens physiques (voir route.h).
 * Parite des liens : 0/2 -> NCU 0, 1/3 -> NCU 1 (manuel MultiCluster-2,
 * fig. 4.2). L'arete de l'hote est paire : l'entree utilisateur est sur le
 * NCU 0 (deduit, notes de conception ncmcfg ; voir chan_user).
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <string.h>
#include "route.h"

/* Recopie bornee d'un message (pas de snprintf en C89). */
static void msg(char *err, int errlen, const char *s)
{
    int k;
    if (err == NULL || errlen <= 0) return;
    k = (int)strlen(s);
    if (k > errlen - 1) k = errlen - 1;
    memcpy(err, s, (size_t)k);
    err[k] = '\0';
}

/* Indice du processeur logique p dans n->proc, -1 si absent. */
static int indice(const dsc_net *n, int p)
{
    int i;
    for (i = 0; i < n->nproc; i++)
        if (n->proc[i].logical == p) return i;
    return -1;
}

/* Lien physique de parite par pour un bout de lien logique l :
 * alt = 0 -> l lui-meme s'il a la bonne parite, sinon par ;
 * alt = 1 -> l'autre lien de cette parite. */
static int phys(int l, int par, int alt)
{
    int premier = (l % 2 == par) ? l : par;
    return alt ? (premier ^ 2) : premier;
}

/* Etat de la recherche, statique pour menager la pile DOS 16 bits
 * (pas de recursion : retour arriere iteratif). */
static signed char occupe[DSC_MAXPROC][4];
static unsigned char choix[DSC_MAXLINK];
static int ia[DSC_MAXLINK], ib[DSC_MAXLINK];

/* Essaie le choix c (0..7) pour l'arete i ; 0 = pose, -1 = impossible. */
static int poser(const dsc_net *n, int i, int c, route_edge *e)
{
    const dsc_link *l = &n->link[i];
    int hote = (l->pa == DSC_HOST || l->pb == DSC_HOST);
    int orig = (l->pa == DSC_HOST) ? l->lb % 2 : l->la % 2;
    int par = (c >> 2) ? 1 - orig : orig;
    int a = -1, b = -1;
    if (hote && par != 0) return -1;
    if (ia[i] >= 0) {
        a = phys(l->la, par, (c >> 1) & 1);
        if (occupe[ia[i]][a]) return -1;
    } else if ((c >> 1) & 1) return -1;
    if (ib[i] >= 0) {
        b = phys(l->lb, par, c & 1);
        if (occupe[ib[i]][b]) return -1;
        if (ia[i] == ib[i] && a == b) return -1;
    } else if (c & 1) return -1;
    if (a >= 0) occupe[ia[i]][a] = 1;
    if (b >= 0) occupe[ib[i]][b] = 1;
    e->pa = l->pa; e->pha = a;
    e->pb = l->pb; e->phb = b;
    return 0;
}

static void retirer(int i, const route_edge *e)
{
    if (e->pha >= 0) occupe[ia[i]][e->pha] = 0;
    if (e->phb >= 0) occupe[ib[i]][e->phb] = 0;
}

static int exact_verif(const dsc_net *n, route_edge *out,
                       char *err, int errlen)
{
    char m[128];
    int i;
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        out[i].pa = l->pa; out[i].pha = (l->pa == DSC_HOST) ? -1 : l->la;
        out[i].pb = l->pb; out[i].phb = (l->pb == DSC_HOST) ? -1 : l->lb;
        if (l->pa == DSC_HOST || l->pb == DSC_HOST) {
            int p = (l->pa == DSC_HOST) ? l->pb : l->pa;
            int k = (l->pa == DSC_HOST) ? l->lb : l->la;
            if (k % 2) {
                sprintf(m, "hote relie au lien impair %d du processeur %d"
                        " (doit etre pair : NCU 0)", k, p);
                msg(err, errlen, m);
                return -1;
            }
        } else if (l->la % 2 != l->lb % 2) {
            sprintf(m, "lien %d du processeur %d relie au lien %d du"
                    " processeur %d : pair et impair incompatibles",
                    l->la, l->pa, l->lb, l->pb);
            msg(err, errlen, m);
            return -1;
        }
        if (ia[i] >= 0) {
            if (occupe[ia[i]][l->la]) goto double_a;
            occupe[ia[i]][l->la] = 1;
        }
        if (ib[i] >= 0) {
            if (occupe[ib[i]][l->lb]) goto double_b;
            occupe[ib[i]][l->lb] = 1;
        }
    }
    return 0;
double_a:
    sprintf(m, "lien %d du processeur %d utilise deux fois",
            n->link[i].la, n->link[i].pa);
    msg(err, errlen, m);
    return -1;
double_b:
    sprintf(m, "lien %d du processeur %d utilise deux fois",
            n->link[i].lb, n->link[i].pb);
    msg(err, errlen, m);
    return -1;
}

int route_assign(const dsc_net *n, int exact, route_edge *out,
                 char *err, int errlen)
{
    char m[128];
    int i, c;
    memset(occupe, 0, sizeof occupe);
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        ia[i] = (l->pa == DSC_HOST) ? -1 : indice(n, l->pa);
        ib[i] = (l->pb == DSC_HOST) ? -1 : indice(n, l->pb);
        if ((l->pa != DSC_HOST && ia[i] < 0) ||
            (l->pb != DSC_HOST && ib[i] < 0) ||
            l->la < 0 || l->la > 3 || l->lb < 0 || l->lb > 3) {
            sprintf(m, "lien %d du fichier invalide (processeurs %d et %d)",
                    i + 1, l->pa, l->pb);
            msg(err, errlen, m);
            return -1;
        }
    }
    if (exact) return exact_verif(n, out, err, errlen);

    /* Retour arriere iteratif : choix[i] = prochain choix a essayer. */
    i = 0;
    if (n->nlink > 0) choix[0] = 0;
    while (i < n->nlink) {
        for (c = choix[i]; c < 8; c++)
            if (poser(n, i, c, &out[i]) == 0) break;
        if (c < 8) {
            choix[i] = (unsigned char)(c + 1);
            i++;
            if (i < n->nlink) choix[i] = 0;
        } else {
            if (i == 0) {
                /* aucun choix possible : nomme le processeur de la
                 * premiere arete (cas non atteint si degre <= 4) */
                sprintf(m, "pas de numerotation pair/impair possible"
                        " autour du processeur %d",
                        n->link[0].pa == DSC_HOST ? n->link[0].pb
                                                  : n->link[0].pa);
                msg(err, errlen, m);
                return -1;
            }
            i--;
            retirer(i, &out[i]);
        }
    }
    return 0;
}
