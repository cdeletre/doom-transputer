/* Comparaison du reseau trouve par pspy au plan d'un .dsc : voir dsccmp.h.
 *
 * Les liens du plan sont physiques (route_assign) ; on les compare aux
 * liens trouves, de meme numero. On part de chaque voisin transputer de la
 * racine (ancre), on apparie les noeuds en largeur, et on garde l'ancre qui
 * donne le plus de liaisons conformes. Un lien sans voisin resolu (« ... »)
 * est un lien sans liaison.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "linkio.h"
#include "inmos.h"
#include "checklib.h"
#include "cklib.h"
#include "dsccmp.h"

#define MAXN 512        /* noeuds trouves, racine comprise */

typedef struct tpstats TP;

typedef struct {
    int nn;                     /* noeuds trouves, racine = 0 */
    TP *node[MAXN];
    int np;                     /* processeurs du plan (hors hotes) */
    int proc[DSC_MAXPROC];      /* numero logique */
    int fd[MAXN];               /* noeud trouve -> processeur du plan, -1 */
    int df[DSC_MAXPROC];        /* processeur du plan -> noeud trouve, -1 */
    int ok[MAXN][4];            /* lien trouve explique par le plan */
    int conf, diff;             /* liaisons conformes, differences */
} ctx;

static int nidx(const ctx *c, const TP *p)
{
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->node[i] == p) return i;
    return -1;
}

static int pidx(const ctx *c, int logical)
{
    int i;
    for (i = 0; i < c->np; i++)
        if (c->proc[i] == logical) return i;
    return -1;
}

/* voisin trouve du lien l de i : indice du noeud (hors racine), ou -1 ;
 * *ml = numero de lien de l'autre cote */
static int voisin(const ctx *c, int i, int l, int *ml)
{
    const TP *p = c->node[i], *q = p->links[l];
    int j;
    if (q == NULL || p->linkno[l] < 0 || p->linkno[l] > 3) return -1;
    j = nidx(c, q);
    if (j <= 0) return -1;
    *ml = p->linkno[l];
    return j;
}

/* la liaison prevue du plan par (processeur, lien physique) */
static int prevu(const ctx *c, const dsc_net *n, const route_edge *e,
                 int d, int l, int *d2, int *l2)
{
    int k;
    for (k = 0; k < n->nlink; k++) {
        if (DSC_IS_HOST(e[k].pa) || DSC_IS_HOST(e[k].pb)) continue;
        if (e[k].pa == c->proc[d] && e[k].pha == l) {
            *d2 = pidx(c, e[k].pb); *l2 = e[k].phb; return *d2 >= 0;
        }
        if (e[k].pb == c->proc[d] && e[k].phb == l) {
            *d2 = pidx(c, e[k].pa); *l2 = e[k].pha; return *d2 >= 0;
        }
    }
    return 0;
}

static void pair(ctx *c, int f, int d) { c->fd[f] = d; c->df[d] = f; }

static void apparie(ctx *c, const dsc_net *n, const route_edge *e,
                    int f0, int d0)
{
    int q[MAXN], h = 0, t = 0, i;
    for (i = 0; i < c->nn; i++) c->fd[i] = -1;
    for (i = 0; i < c->np; i++) c->df[i] = -1;
    if (f0 < 0) return;         /* pas d'ancre : rien n'est apparie */
    pair(c, f0, d0);
    q[t++] = f0;
    while (h < t) {
        int f = q[h++], d = c->fd[f], l;
        for (l = 0; l < 4; l++) {
            int d2, l2, ml, f2;
            f2 = voisin(c, f, l, &ml);
            if (f2 < 0 || !prevu(c, n, e, d, l, &d2, &l2)) continue;
            if (c->fd[f2] < 0 && c->df[d2] < 0) {
                pair(c, f2, d2);
                q[t++] = f2;
            }
        }
    }
}

/* nom d'un noeud pour "en trop" : numero du plan s'il est apparie, sinon
 * "pspy N" (numero pspy) ; buf d'au moins 16 octets */
static const char *nom(const ctx *c, int f, char *buf)
{
    if (c->fd[f] >= 0)
        sprintf(buf, "%d", c->proc[c->fd[f]]);
    else
        sprintf(buf, "pspy %d", c->node[f]->tpid);
    return buf;
}

/* evaluation d'une ancre ; out = NULL : on compte seulement.
 * f0 = noeud de l'ancre (-1 : aucune), xl = lien de la racine, d0 et ph =
 * processeur et lien physique de l'arete de l'hote. */
static void evalue(ctx *c, const dsc_net *n, const route_edge *e,
                   int f0, int xl, int d0, int ph, FILE *out)
{
    int k, i, l;
    memset(c->ok, 0, sizeof c->ok);
    c->conf = c->diff = 0;
    if (f0 < 0) {
        if (out) fprintf(out, "# dsc manque : hote - %d L%d\n", c->proc[d0], ph);
        c->diff++;
    } else if (c->node[0]->linkno[xl] == ph) {
        c->conf++;
    } else {
        if (out)
            fprintf(out, "# dsc autre lien : hote - %d L%d (prevu L%d)\n",
                    c->proc[d0], c->node[0]->linkno[xl], ph);
        c->diff++;
    }
    for (k = 0; k < n->nlink; k++) {
        int a, b, la, lb, fa, fb;
        if (DSC_IS_HOST(e[k].pa) || DSC_IS_HOST(e[k].pb)) continue;
        a = pidx(c, e[k].pa); b = pidx(c, e[k].pb);
        la = e[k].pha; lb = e[k].phb;
        if (a < 0 || b < 0) continue;
        fa = c->df[a]; fb = c->df[b];
        if (fa < 0 && fb < 0) continue;       /* couvert par "absent" */
        if (fa >= 0 && fb >= 0 && c->node[fa]->links[la] == c->node[fb]
            && c->node[fa]->linkno[la] >= 0 && c->node[fa]->linkno[la] <= 3) {
            int ml = c->node[fa]->linkno[la];
            c->ok[fa][la] = 1;
            c->ok[fb][ml] = 1;
            if (ml == lb) { c->conf++; continue; }
            if (out)
                fprintf(out, "# dsc autre lien : %d L%d - %d L%d (prevu L%d)\n",
                        e[k].pa, la, e[k].pb, ml, lb);
            c->diff++;
            continue;
        }
        if (out)
            fprintf(out, "# dsc manque : %d L%d - %d L%d\n",
                    e[k].pa, la, e[k].pb, lb);
        c->diff++;
    }
    for (i = 1; i < c->nn; i++)
        for (l = 0; l < 4; l++) {
            int ml, j = voisin(c, i, l, &ml);
            char ni[16], nj[16];
            if (j < 0 || c->ok[i][l]) continue;
            if (j < i || (j == i && ml < l)) continue;  /* une seule fois */
            if (c->ok[j][ml]) continue;
            if (out)
                fprintf(out, "# dsc en trop : %s L%d - %s L%d\n",
                        nom(c, i, ni), l, nom(c, j, nj), ml);
            c->diff++;
        }
    for (i = 0; i < c->np; i++)
        if (c->df[i] < 0) {
            if (out) fprintf(out, "# dsc absent : processeur %d\n", c->proc[i]);
            c->diff++;
        }
}

int dsccmp(const struct tpstats *root, const dsc_net *n,
           const route_edge *e, int user, FILE *out)
{
    static ctx c;
    int i, k, hk = -1, d0 = -1, ph = -1, nl, best = -1, bf = -1, bx = 0;
    int nant = 0, ant[4], paired = 0;
    const TP *p;

    memset(&c, 0, sizeof c);
    for (p = root; p != NULL && c.nn < MAXN; p = p->next)
        c.node[c.nn++] = (TP *)p;
    if (c.nn == 0 || c.node[0] != root) {
        fprintf(out, "# dsc : arbre trouve inutilisable\n");
        return -1;
    }
    for (i = 0; i < n->nproc; i++)
        if (!DSC_IS_HOST(n->proc[i].logical) && c.np < DSC_MAXPROC)
            c.proc[c.np++] = n->proc[i].logical;
    /* arete de l'hote de l'entree user */
    for (k = 0; k < n->nlink && hk < 0; k++) {
        if (DSC_IS_HOST(e[k].pa) && !DSC_IS_HOST(e[k].pb)
            && dsc_host_user(e[k].pa, user) == user)
            { hk = k; d0 = pidx(&c, e[k].pb); ph = e[k].phb; }
        else if (DSC_IS_HOST(e[k].pb) && !DSC_IS_HOST(e[k].pa)
                 && dsc_host_user(e[k].pb, user) == user)
            { hk = k; d0 = pidx(&c, e[k].pa); ph = e[k].pha; }
    }
    if (hk < 0 || d0 < 0) {
        fprintf(out, "# dsc : entree utilisateur %d absente du fichier\n", user);
        return -1;
    }
    for (i = 0; i < 4; i++)
        if (voisin(&c, 0, i, &nl) >= 0)
            ant[nant++] = i;
    /* tentative sur chaque ancre ; sans ancre, un seul passage a vide */
    for (i = 0; i < (nant ? nant : 1); i++) {
        int f0 = nant ? voisin(&c, 0, ant[i], &nl) : -1;
        apparie(&c, n, e, f0, d0);
        evalue(&c, n, e, f0, nant ? ant[i] : 0, d0, ph, NULL);
        if (c.conf > bf) { bf = c.conf; best = f0; bx = nant ? ant[i] : 0; }
    }
    apparie(&c, n, e, best, d0);
    for (i = 1; i < c.nn; i++)
        if (c.fd[i] >= 0) {
            fprintf(out, "# dsc : noeud pspy %d = processeur %d\n",
                    c.node[i]->tpid, c.proc[c.fd[i]]);
            paired++;
        }
    evalue(&c, n, e, best, bx, d0, ph, out);
    /* entrees utilisateur non verifiees */
    for (k = 0; k < n->nlink; k++) {
        int h, pr, pl;
        if (k == hk) continue;
        if (DSC_IS_HOST(e[k].pa) && !DSC_IS_HOST(e[k].pb))
            { h = e[k].pa; pr = e[k].pb; pl = e[k].phb; }
        else if (DSC_IS_HOST(e[k].pb) && !DSC_IS_HOST(e[k].pa))
            { h = e[k].pb; pr = e[k].pa; pl = e[k].pha; }
        else continue;
        fprintf(out, "# dsc non verifie : entree utilisateur %d (processeur %d L%d)\n",
                dsc_host_user(h, user), pr, pl);
    }
    {
        int total = 1;      /* l'arete de l'hote verifiee */
        for (k = 0; k < n->nlink; k++)
            if (!DSC_IS_HOST(e[k].pa) && !DSC_IS_HOST(e[k].pb)) total++;
        fprintf(out, "# dsc : %d/%d processeurs, %d/%d liaisons conformes\n",
                paired, c.np, c.conf, total);
    }
    return c.diff;
}
