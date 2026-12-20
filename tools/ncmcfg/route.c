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

/* Etat, en statique pour menager la pile DOS 16 bits (aucune recursion).
 * Sommets : 0..nproc-1 = n->proc ; nproc = hote s'il n'a pas de ligne
 * PROCESSOR ; nproc+1 = sommet fictif. Aretes : 0..nlink-1 = n->link,
 * puis les aretes fictives (une par sommet de degre impair). */
#define R_NV    (DSC_MAXPROC + 2)
#define R_NE    (DSC_MAXLINK + R_NV)
static unsigned char occupe[DSC_MAXPROC][4];
static int ia[DSC_MAXLINK], ib[DSC_MAXLINK];
static int ea[R_NE], eb[R_NE];          /* bouts de chaque arete */
static int deg[R_NV], debut[R_NV + 1], pos[R_NV];
static int adj[2 * R_NE];
static unsigned char vue[R_NE], fait[R_NV], comp_e[R_NE];
static int pile_v[R_NE + 1], pile_e[R_NE + 1];
static int circuit[R_NE];
static int parite[R_NE];

/* Parite des aretes par circuits euleriens alternes (Petersen constructif).
 *
 * Preuve. On ajoute un sommet fictif F relie a chaque sommet de degre
 * impair : tous les degres deviennent pairs, chaque composante connexe a un
 * circuit eulerien. Le long du circuit e0 e1 ... e(m-1) (aretes fictives
 * COMPRISES dans le comptage), l'arete ek recoit la parite k % 2.
 * Chaque passage par un sommet v (hors raccord fin/debut) utilise deux
 * aretes consecutives ek, ek+1 : une paire, une impaire. Un sommet reel de
 * degre d <= 4 :
 *  - d pair : d/2 passages equilibres -> d/2 <= 2 de chaque parite ;
 *  - d impair (1 ou 3) : une arete fictive en plus, (d+1)/2 passages
 *    equilibres ; en retirant l'arete fictive, il reste au plus
 *    (d+1)/2 <= 2 aretes reelles de chaque parite.
 * Le raccord e(m-1), e0 n'est equilibre que si m est pair. On part donc :
 *  - du sommet fictif s'il est dans la composante (il n'a aucune contrainte),
 *  - sinon, si m est impair, de l'hote (sans contrainte) ou d'un sommet de
 *    degre 2 (il recoit 2 aretes de meme parite, <= 2) : il en existe un,
 *    car si tous les sommets reels avaient le degre 4 (et pas d'hote),
 *    on aurait m = 2n, pair ;
 *  - sinon de n'importe quel sommet.
 * Une boucle sur v compte pour ses deux bouts et le raisonnement tient.
 * L'hote n'a pas de contrainte de lien. Inverser toutes les parites d'une
 * composante garde ces bornes : on s'en sert pour rendre l'arete hote paire.
 * Le code reverifie tout de meme les bornes (prudence) et renvoie -1. */
static int parites(const dsc_net *n, int nponts, char *err, int errlen)
{
    char m[200];
    int nv = n->nproc + 2, fict = n->nproc + 1, hote, ne, i, v, e, k, nimp;
    int sp, nc, depart, c;

    hote = indice(n, DSC_HOST);
    if (hote < 0) hote = n->nproc;
    for (i = 0; i < n->nlink; i++) {
        ea[i] = ia[i] >= 0 ? ia[i] : hote;
        eb[i] = ib[i] >= 0 ? ib[i] : hote;
    }
    for (v = 0; v < nv; v++) deg[v] = 0;
    for (i = 0; i < n->nlink; i++) { deg[ea[i]]++; deg[eb[i]]++; }
    ne = n->nlink;
    for (v = 0; v < fict; v++)
        if (deg[v] % 2) { ea[ne] = v; eb[ne] = fict; ne++; }
    /* listes d'adjacence (tri par comptage) */
    for (v = 0; v < nv; v++) deg[v] = 0;
    for (e = 0; e < ne; e++) { deg[ea[e]]++; deg[eb[e]]++; }
    debut[0] = 0;
    for (v = 0; v < nv; v++) debut[v + 1] = debut[v] + deg[v];
    for (v = 0; v < nv; v++) pos[v] = debut[v];
    for (e = 0; e < ne; e++) {
        adj[pos[ea[e]]++] = e;
        adj[pos[eb[e]]++] = e;
    }
    for (e = 0; e < ne; e++) vue[e] = 0;
    for (v = 0; v < nv; v++) { fait[v] = 0; pos[v] = debut[v]; }

    for (c = 0; c < ne; c++) {
        /* premiere arete non parcourue : nouvelle composante */
        if (vue[c]) continue;
        /* composante : marquage par parcours (pile_v sert de pile) */
        for (e = 0; e < ne; e++) comp_e[e] = 0;
        sp = 0; pile_v[sp++] = ea[c]; fait[ea[c]] = 1;
        while (sp > 0) {
            v = pile_v[--sp];
            for (k = debut[v]; k < debut[v + 1]; k++) {
                int w;
                e = adj[k];
                comp_e[e] = 1;
                w = ea[e] == v ? eb[e] : ea[e];
                if (!fait[w]) { fait[w] = 1; pile_v[sp++] = w; }
            }
        }
        /* choix du depart (voir la preuve) */
        nc = 0;
        for (e = 0; e < ne; e++) nc += comp_e[e];
        depart = -1;
        for (e = 0; e < ne && depart < 0; e++)
            if (comp_e[e] && (ea[e] == fict || eb[e] == fict)) depart = fict;
        if (depart < 0 && nc % 2)
            for (e = 0; e < ne && depart < 0; e++) {
                if (!comp_e[e]) continue;
                if (deg[ea[e]] == 2 || ea[e] == hote) depart = ea[e];
                else if (deg[eb[e]] == 2 || eb[e] == hote) depart = eb[e];
            }
        if (depart < 0) depart = ea[c];
        /* Hierholzer iteratif */
        k = 0; sp = 0;
        pile_v[sp] = depart; pile_e[sp] = -1; sp++;
        while (sp > 0) {
            v = pile_v[sp - 1];
            while (pos[v] < debut[v + 1] && vue[adj[pos[v]]]) pos[v]++;
            if (pos[v] < debut[v + 1]) {
                e = adj[pos[v]];
                vue[e] = 1;
                pile_v[sp] = ea[e] == v ? eb[e] : ea[e];
                pile_e[sp] = e;
                sp++;
            } else {
                sp--;
                if (pile_e[sp] >= 0) circuit[k++] = pile_e[sp];
            }
        }
        for (i = 0; i < k; i++) parite[circuit[i]] = i % 2;
        /* arete hote paire : inverser la composante si besoin */
        for (e = 0; e < n->nlink; e++)
            if (comp_e[e] && (ea[e] == hote || eb[e] == hote)
                && parite[e]) {
                for (i = 0; i < k; i++)
                    parite[circuit[i]] ^= 1;
                break;
            }
    }

    /* verifications de prudence. Limite connue : l'alternance ne rend
     * paire qu'une arete d'hote par composante (on inverse la composante
     * entiere) ; avec plusieurs entrees utilisateur (10000..10008) dans le
     * meme reseau, elle peut echouer alors qu'une solution existe. Une
     * arete d'hote restee impaire passe alors par un pont, s'il y en a
     * (route_assign). */
    for (e = 0, k = 0, nimp = 0; e < n->nlink; e++) {
        if (ia[e] < 0 || ib[e] < 0) k++;
        if ((ia[e] < 0 || ib[e] < 0) && parite[e]) nimp++;
    }
    for (e = 0; e < n->nlink && nimp > nponts; e++)
        if ((ia[e] < 0 || ib[e] < 0) && parite[e]) {
            if (k > 1)
                sprintf(m, "plusieurs entrees utilisateur : renumerotation"
                        " non trouvee (processeur %d) ; ecrire des liens"
                        " compatibles et utiliser -x, ou un pont (-p)",
                        ia[e] < 0 ? n->link[e].pb : n->link[e].pa);
            else
                sprintf(m, "arete de l'hote vers le processeur %d : pas de"
                        " lien pair possible (ou un pont, -p)",
                        ia[e] < 0 ? n->link[e].pb : n->link[e].pa);
            msg(err, errlen, m);
            return -1;
        }
    for (v = 0; v < n->nproc; v++) {
        int np = 0, ni = 0;
        if (v == hote) continue;
        for (e = 0; e < n->nlink; e++) {
            if (ea[e] == v) { if (parite[e]) ni++; else np++; }
            if (eb[e] == v) { if (parite[e]) ni++; else np++; }
        }
        if (np > 2 || ni > 2) {
            sprintf(m, "processeur %d : pas de numerotation pair/impair"
                    " possible", n->proc[v].logical);
            msg(err, errlen, m);
            return -1;
        }
    }
    return 0;
}

/* Lien physique de parite par pour le bout d'indice p (lien logique l) :
 * l s'il a la bonne parite et est libre, sinon l'autre de cette parite. */
static int choisir(int p, int l, int par)
{
    int x = (l % 2 == par) ? l : par;
    if (!occupe[p][x]) return x;
    if (!occupe[p][x ^ 2]) return x ^ 2;
    return -1;
}

/* Message d'une arete croisee sans pont libre. */
static void sans_pont(char *m, int nponts)
{
    if (nponts == 0) strcat(m, " (sans pont : voir -p)");
    else sprintf(m + strlen(m), " ; plus de pont libre (%d declare%s par -p)",
                 nponts, nponts > 1 ? "s" : "");
}

static int exact_verif(const dsc_net *n, int nponts, route_edge *out,
                       char *err, int errlen)
{
    char m[200];
    int i, np = 0;
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        out[i].pa = l->pa; out[i].pha = (DSC_IS_HOST(l->pa)) ? -1 : l->la;
        out[i].pb = l->pb; out[i].phb = (DSC_IS_HOST(l->pb)) ? -1 : l->lb;
        out[i].pont = -1;
        if (DSC_IS_HOST(l->pa) || DSC_IS_HOST(l->pb)) {
            int p = (DSC_IS_HOST(l->pa)) ? l->pb : l->pa;
            int k = (DSC_IS_HOST(l->pa)) ? l->lb : l->la;
            if (k % 2) {
                if (np < nponts) {
                    out[i].pont = np++;
                } else {
                    sprintf(m, "hote relie au lien impair %d du processeur %d"
                            " (doit etre pair : NCU 0)", k, p);
                    sans_pont(m, nponts);
                    msg(err, errlen, m);
                    return -1;
                }
            }
        } else if (l->la % 2 != l->lb % 2) {
            if (np < nponts) {
                out[i].pont = np++;
            } else {
                sprintf(m, "lien %d du processeur %d relie au lien %d du"
                        " processeur %d : pair et impair incompatibles",
                        l->la, l->pa, l->lb, l->pb);
                sans_pont(m, nponts);
                msg(err, errlen, m);
                return -1;
            }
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

int route_assign(const dsc_net *n, int exact, int nponts, route_edge *out,
                 char *err, int errlen)
{
    char m[128];
    int i, np = 0;
    memset(occupe, 0, sizeof occupe);
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        ia[i] = (DSC_IS_HOST(l->pa)) ? -1 : indice(n, l->pa);
        ib[i] = (DSC_IS_HOST(l->pb)) ? -1 : indice(n, l->pb);
        if ((!DSC_IS_HOST(l->pa) && ia[i] < 0) ||
            (!DSC_IS_HOST(l->pb) && ib[i] < 0) ||
            l->la < 0 || l->la > 3 || l->lb < 0 || l->lb > 3) {
            sprintf(m, "lien %d du fichier invalide (processeurs %d et %d)",
                    i + 1, l->pa, l->pb);
            msg(err, errlen, m);
            return -1;
        }
    }
    if (exact) return exact_verif(n, nponts, out, err, errlen);
    /* Fichier deja compatible : on le garde tel quel (aucun changement,
     * aucun pont). */
    if (exact_verif(n, 0, out, NULL, 0) == 0) return 0;
    memset(occupe, 0, sizeof occupe);

    if (parites(n, nponts, err, errlen) != 0) return -1;
    for (i = 0; i < n->nlink; i++) {
        const dsc_link *l = &n->link[i];
        int x = -1, y = -1;
        if (ia[i] >= 0) {
            x = choisir(ia[i], l->la, parite[i]);
            if (x >= 0) occupe[ia[i]][x] = 1;
        }
        if (ib[i] >= 0) {
            y = choisir(ib[i], l->lb, parite[i]);
            if (y >= 0) occupe[ib[i]][y] = 1;
        }
        if ((ia[i] >= 0 && x < 0) || (ib[i] >= 0 && y < 0)) {
            sprintf(m, "processeur %d : plus de lien libre",
                    (ia[i] >= 0 && x < 0) ? l->pa : l->pb);
            msg(err, errlen, m);
            return -1;
        }
        out[i].pa = l->pa; out[i].pha = x;
        out[i].pb = l->pb; out[i].phb = y;
        /* arete d'hote restee impaire : par un pont (parites a compte) */
        out[i].pont = ((ia[i] < 0 || ib[i] < 0) && parite[i]) ? np++ : -1;
    }
    return 0;
}
