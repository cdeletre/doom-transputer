/* Construction du plan de configuration a partir du .dsc.
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <string.h>
#include "plan.h"
#include "chan.h"

static void msg(char *err, int errlen, const char *s)
{
    int k;
    if (err == NULL || errlen <= 0) return;
    k = (int)strlen(s);
    if (k > errlen - 1) k = errlen - 1;
    memcpy(err, s, (size_t)k);
    err[k] = '\0';
}

/* extremite -> (ncu, canal) ; 0 ou -1 */
static int ends(int proc, int ph, int user, int *ncu, int *chan)
{
    if (DSC_IS_HOST(proc)) return chan_user(dsc_host_user(proc, user), ncu, chan);
    return chan_of(proc, ph, ncu, chan);
}

int plan_build(const dsc_net *n, int user, int exact, ncm_plan *p,
               char *err, int errlen)
{
    char m[160];
    int i, j, ncu_a, ncu_b, ca, cb;

    p->nconn = p->nalloc = p->nspecial = p->nedge = 0;
    if (chan_user(user, &ncu_a, &ca) != 0) {
        msg(err, errlen, "utilisateur hors de 1..8");
        return -1;
    }
    /* processeurs : controle avant toute renumerotation */
    for (i = 0; i < n->nproc; i++) {
        int l = n->proc[i].logical;
        if (DSC_IS_HOST(l)) continue;
        if (chan_of(l, 0, &ncu_a, &ca) != 0) {
            sprintf(m, "processeur %d absent d'un MC2/32", l);
            msg(err, errlen, m);
            return -1;
        }
        if (l <= 31) {
            if (p->nalloc < DSC_MAXPROC) p->alloc[p->nalloc++] = l;
        } else if (p->nspecial < 8) { /* 8 max sur un MC2/32 */
            p->special[p->nspecial++] = l;
        }
    }
    if (route_assign(n, exact, p->edge, err, errlen) != 0) return -1;
    p->nedge = n->nlink;
    /* une entree utilisateur ne porte qu'un lien (10000 et 1000u, -u u) */
    for (j = 0; j < n->nlink; j++) {
        int k, uj = 0, uk;
        const dsc_link *a = &n->link[j];
        if (DSC_IS_HOST(a->pa)) uj = dsc_host_user(a->pa, user);
        else if (DSC_IS_HOST(a->pb)) uj = dsc_host_user(a->pb, user);
        if (uj == 0) continue;
        for (k = 0; k < j; k++) {
            const dsc_link *b = &n->link[k];
            uk = DSC_IS_HOST(b->pa) ? dsc_host_user(b->pa, user)
               : DSC_IS_HOST(b->pb) ? dsc_host_user(b->pb, user) : 0;
            if (uk == uj) {
                sprintf(m, "entree utilisateur %d utilisee deux fois"
                        " (hote 10000 avec -u %d, et %d)", uj, user,
                        DSC_HOST + uj);
                msg(err, errlen, m);
                return -1;
            }
        }
    }
    for (j = 0; j < p->nedge; j++) {
        const route_edge *e = &p->edge[j];
        if (DSC_IS_HOST(e->pa) && DSC_IS_HOST(e->pb)) {
            msg(err, errlen, "lien hote - hote");
            return -1;
        }
        if (ends(e->pa, e->pha, user, &ncu_a, &ca) != 0
            || ends(e->pb, e->phb, user, &ncu_b, &cb) != 0) {
            sprintf(m, "lien %d - %d : canal inconnu", e->pa, e->pb);
            msg(err, errlen, m);
            return -1;
        }
        if (ncu_a != ncu_b) {
            sprintf(m, "lien %d - %d : extremites sur des NCU differents",
                    e->pa, e->pb);
            msg(err, errlen, m);
            return -1;
        }
        p->conn[p->nconn].ncu = ncu_a;
        p->conn[p->nconn].a = ca;
        p->conn[p->nconn].b = cb;
        p->nconn++;
    }
    return 0;
}

void plan_print(FILE *f, const dsc_net *n, const ncm_plan *p)
{
    int i, j, k;

    fprintf(f, "renumerotation (lien du fichier -> lien physique) :\n");
    for (i = 0; i < n->nproc; i++) {
        int l = n->proc[i].logical;
        int any = 0;
        for (j = 0; j < p->nedge && j < n->nlink; j++) {
            if (n->link[j].pa == l) {
                if (!any) fprintf(f, "  proc %d :", l);
                any = 1;
                if (p->edge[j].pha < 0) fprintf(f, "  L%d->hote", n->link[j].la);
                else fprintf(f, "  L%d->L%d", n->link[j].la, p->edge[j].pha);
            }
            if (n->link[j].pb == l) {
                if (!any) fprintf(f, "  proc %d :", l);
                any = 1;
                if (p->edge[j].phb < 0) fprintf(f, "  L%d->hote", n->link[j].lb);
                else fprintf(f, "  L%d->L%d", n->link[j].lb, p->edge[j].phb);
            }
        }
        if (any) fprintf(f, "\n");
    }
    for (k = 0; k < 2; k++) {
        fprintf(f, "NCU %d :", k);
        for (j = 0; j < p->nconn; j++)
            if (p->conn[j].ncu == k)
                fprintf(f, "  %d <> %d", p->conn[j].a, p->conn[j].b);
        fprintf(f, "\n");
    }
    fprintf(f, "reserves :");
    for (i = 0; i < p->nalloc; i++) fprintf(f, " %d", p->alloc[i]);
    fprintf(f, " ; speciaux (non reserves) :");
    for (i = 0; i < p->nspecial; i++) fprintf(f, " %d", p->special[i]);
    fprintf(f, "\n");
}
