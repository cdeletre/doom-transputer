/* Faux MC2 au niveau du protocole : voir fakemc2.h.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"
#include "route.h"
#include "fakemc2.h"

#define MAXN    (DSC_MAXPROC + 1)
#define MAXCUT  32
#define MAXMEM  16
#define MAXRQ   4096
#define MAXLOG  256
#define REG_C0  0x000000C0UL
#define REG_SS  0x00000000UL
#define RESET_MS 10             /* modele H3 : duree mini avant le 0 final */

#define PEER_NONE (-1)
#define PEER_HOST (-2)

typedef struct {
    int logical;
    int state, id, bootlink;
    int peer[4], peerlink[4];   /* noeud voisin et son lien ; PEER_* */
    int sansreg;
    int resets;
    /* automate de boot */
    int cmd;                    /* -1 repos, 0 poke, 1 peek, n>=2 code */
    int have, need;
    unsigned char buf[256];
    /* registre 0xC0 / 0x0 : derniere valeur et date d'ecriture */
    unsigned long regv;
    long regt;
    struct { unsigned long a, v; } mem[MAXMEM];
    int nmem;
} node;

struct fake_mc2 {
    int nn;                     /* noeuds ; le dernier est la racine */
    node n[MAXN];
    int root;                   /* indice de la racine */
    int ulink;                  /* lien racine vers l'entree u */
    long now;                   /* ms virtuelles */
    int c0writes;
    unsigned char rq[MAXRQ];    /* sortie vers l'hote */
    int rqh, rqt;
    char etat[256];
    int nlog;
    struct { int logical, id; } log[MAXLOG];
};

static void seterr(char *err, int len, const char *m)
{
    if (err && len > 0) { strncpy(err, m, (size_t)len - 1); err[len - 1] = 0; }
}

static int find(const fake_mc2 *f, int logical)
{
    int i;
    for (i = 0; i < f->nn; i++)
        if (f->n[i].logical == logical) return i;
    return -1;
}

static void idle(node *x)
{
    x->cmd = -1; x->have = 0; x->need = 0;
}

static void do_reset(fake_mc2 *f, int i)
{
    node *x = &f->n[i];
    if (f->nlog < MAXLOG) {
        f->log[f->nlog].logical = x->logical;
        f->log[f->nlog].id = x->id;
        f->nlog++;
    }
    x->resets++;
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    x->regv = 0;
    x->regt = f->now;
    idle(x);
}

/* Ecriture d'un mot dans le registre de reset d'un noeud (modele H3 :
 * 1<<l puis 0 au moins 10 ms plus tard remet a zero le voisin du lien l). */
static void reg_c0(fake_mc2 *f, int i, unsigned long v)
{
    node *x = &f->n[i];
    if (i == f->root) { f->c0writes++; return; }
    if (x->sansreg) return;
    if (v == 0 && x->regv != 0 && f->now - x->regt >= RESET_MS) {
        int l;
        for (l = 0; l < 4; l++)
            if (x->regv == (1UL << l)) {
                int p = x->peer[l];
                if (p >= 0 && p != f->root) do_reset(f, p);
            }
    }
    x->regv = v;
    x->regt = f->now;
}

/* Reset du sous-systeme : poke 1 puis poke 0 a l'adresse 0 de la racine. */
static void reg_ss(fake_mc2 *f, unsigned long v)
{
    node *x = &f->n[f->root];
    if (v == 0 && x->regv == 1) {
        int p = x->peer[f->ulink];
        if (p >= 0) do_reset(f, p);
    }
    x->regv = v;
    x->regt = f->now;
}

static void out_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    int p = f->n[i].peer[link];
    if (p == PEER_HOST) {
        if (f->rqt < MAXRQ) f->rq[f->rqt++] = b;
    }
    /* vers un noeud voisin : rien avant la tache 3 */
}

static unsigned long le32(const unsigned char *b)
{
    return (unsigned long)b[0] | ((unsigned long)b[1] << 8)
         | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}

static unsigned long mem_get(const node *x, unsigned long a)
{
    int k;
    for (k = 0; k < x->nmem; k++)
        if (x->mem[k].a == a) return x->mem[k].v;
    return 0;
}

static void mem_put(node *x, unsigned long a, unsigned long v)
{
    int k;
    for (k = 0; k < x->nmem; k++)
        if (x->mem[k].a == a) { x->mem[k].v = v; return; }
    if (x->nmem < MAXMEM) {
        x->mem[x->nmem].a = a;
        x->mem[x->nmem].v = v;
        x->nmem++;
    }
}

/* Fin d'un code charge par le lien : seul point qui sort un noeud de
 * l'attente. La tache 3 y reconnaitra les programmes d'ispy. */
static void code_done(fake_mc2 *f, int i) /* code dans n[i].buf */
{
    f->n[i].state = FAKE_AUTRE;
}

static void deliver_byte(fake_mc2 *f, int i, int link, unsigned char b)
{
    node *x = &f->n[i];
    int k;
    if (x->state != FAKE_ATTENTE) return;       /* tache 3 */
    if (x->cmd < 0) {
        x->bootlink = link;
        x->cmd = b;
        x->have = 0;
        x->need = b == 0 ? 8 : b == 1 ? 4 : b;
        return;
    }
    if (link != x->bootlink) return;
    x->buf[x->have++] = b;
    if (x->have < x->need) return;
    if (x->cmd == 0) {
        unsigned long a = le32(x->buf), v = le32(x->buf + 4);
        if (a == REG_C0) reg_c0(f, i, v);
        else if (a == REG_SS && i == f->root) reg_ss(f, v);
        else mem_put(x, a, v);
    } else if (x->cmd == 1) {
        unsigned long v = mem_get(x, le32(x->buf));
        for (k = 0; k < 4; k++)
            out_byte(f, i, x->bootlink, (unsigned char)(v >> (8 * k)));
    } else {
        code_done(f, i);
    }
    if (x->state == FAKE_ATTENTE) idle(x);
}

static void deliver(fake_mc2 *f, int i, int link,
                    const unsigned char *b, int n)
{
    int k;
    for (k = 0; k < n; k++) deliver_byte(f, i, link, b[k]);
}

/* ---- construction ---- */

static void unlink_pair(fake_mc2 *f, int i, int l)
{
    int p = f->n[i].peer[l], pl = f->n[i].peerlink[l];
    f->n[i].peer[l] = PEER_NONE;
    if (p >= 0) f->n[p].peer[pl] = PEER_NONE;
}

static void join(fake_mc2 *f, int a, int la, int b, int lb)
{
    f->n[a].peer[la] = b;  f->n[a].peerlink[la] = lb;
    f->n[b].peer[lb] = a;  f->n[b].peerlink[lb] = la;
}

static void init_node(node *x, int logical)
{
    int l;
    memset(x, 0, sizeof *x);
    x->logical = logical;
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    x->cmd = -1;
    for (l = 0; l < 4; l++) x->peer[l] = PEER_NONE;
}

static void load_state(fake_mc2 *f)
{
    FILE *fp = fopen(f->etat, "r");
    char line[200];
    if (!fp) return;
    while (fgets(line, sizeof line, fp)) {
        int lg, st, id, bl, i;
        if (sscanf(line, "%d %d %d %d", &lg, &st, &id, &bl) != 4) continue;
        i = find(f, lg);
        if (i < 0 || st < FAKE_ATTENTE || st > FAKE_AUTRE) continue;
        f->n[i].state = st;
        f->n[i].id = id;
        f->n[i].bootlink = bl;
    }
    fclose(fp);
}

fake_mc2 *fake_new(const char *opts, char *err, int errlen)
{
    fake_mc2 *f;
    char o[1024], *tok, *save;
    char dsc[256] = "", etat[256] = "";
    int u = 1, racine = 2, exact = 0;
    int cut_p[MAXCUT], cut_l[MAXCUT], ncut = 0;
    int nsr[MAXCUT], nnsr = 0;
    dsc_net net;
    route_edge e[DSC_MAXLINK];
    char m[200];
    FILE *fp;
    int i, k;

    if (!opts || strlen(opts) >= sizeof o) {
        seterr(err, errlen, "options absentes ou trop longues");
        return NULL;
    }
    strcpy(o, opts);
    for (tok = strtok_r(o, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        int a, b;
        if (strncmp(tok, "dsc=", 4) == 0 && strlen(tok + 4) < sizeof dsc)
            strcpy(dsc, tok + 4);
        else if (sscanf(tok, "u=%d", &a) == 1) u = a;
        else if (sscanf(tok, "racine=%d", &a) == 1) racine = a;
        else if (sscanf(tok, "coupe=%d:%d", &a, &b) == 2 && ncut < MAXCUT) {
            cut_p[ncut] = a; cut_l[ncut++] = b;
        } else if (sscanf(tok, "sansreg=%d", &a) == 1 && nnsr < MAXCUT)
            nsr[nnsr++] = a;
        else if (strcmp(tok, "x") == 0) exact = 1;
        else if (strncmp(tok, "etat=", 5) == 0 && strlen(tok + 5) < sizeof etat)
            strcpy(etat, tok + 5);
        else {
            snprintf(m, sizeof m, "option inconnue : %s", tok);
            seterr(err, errlen, m);
            return NULL;
        }
    }
    if (!dsc[0] || u < 1 || u > 8 || racine < 1 || racine > 3) {
        seterr(err, errlen, "options invalides (dsc, u, racine)");
        return NULL;
    }
    fp = fopen(dsc, "r");
    if (!fp) {
        snprintf(m, sizeof m, "dsc illisible : %s", dsc);
        seterr(err, errlen, m);
        return NULL;
    }
    i = dsc_read(fp, &net, m, sizeof m);
    fclose(fp);
    if (i != 0) { seterr(err, errlen, m); return NULL; }
    if (route_assign(&net, exact, e, m, sizeof m) != 0) {
        seterr(err, errlen, m);
        return NULL;
    }
    f = (fake_mc2 *)calloc(1, sizeof *f);
    if (!f) { seterr(err, errlen, "memoire"); return NULL; }
    for (i = 0; i < net.nproc; i++)
        if (!DSC_IS_HOST(net.proc[i].logical)) {
            init_node(&f->n[f->nn], net.proc[i].logical);
            f->nn++;
        }
    f->root = f->nn;
    init_node(&f->n[f->nn++], FAKE_RACINE);
    strcpy(f->etat, etat);
    f->ulink = racine;
    f->n[f->root].peer[0] = PEER_HOST;
    for (k = 0; k < net.nlink; k++) {
        int a = e[k].pa, b = e[k].pb, ia, ib;
        if (DSC_IS_HOST(a) || DSC_IS_HOST(b)) {
            int h = DSC_IS_HOST(a) ? a : b;
            int p = DSC_IS_HOST(a) ? b : a;
            int ph = DSC_IS_HOST(a) ? e[k].phb : e[k].pha;
            if (dsc_host_user(h, u) != u) continue;
            ia = find(f, p);
            if (ia >= 0 && ph >= 0 && ph < 4)
                join(f, f->root, racine, ia, ph);
            continue;
        }
        ia = find(f, a); ib = find(f, b);
        if (ia < 0 || ib < 0 || e[k].pha < 0 || e[k].phb < 0) continue;
        join(f, ia, e[k].pha, ib, e[k].phb);
    }
    for (k = 0; k < ncut; k++) {
        i = find(f, cut_p[k]);
        if (i >= 0 && cut_l[k] >= 0 && cut_l[k] < 4) unlink_pair(f, i, cut_l[k]);
    }
    for (k = 0; k < nnsr; k++) {
        i = find(f, nsr[k]);
        if (i >= 0) f->n[i].sansreg = 1;
    }
    if (f->etat[0]) load_state(f);
    return f;
}

void fake_free(fake_mc2 *f)
{
    if (!f) return;
    if (f->etat[0]) {
        FILE *fp = fopen(f->etat, "w");
        int i;
        if (fp) {
            for (i = 0; i < f->nn; i++)
                fprintf(fp, "%d %d %d %d\n", f->n[i].logical, f->n[i].state,
                        f->n[i].id, f->n[i].bootlink);
            for (i = 0; i < f->nlog; i++)
                fprintf(fp, "reset %d %d\n", f->log[i].logical, f->log[i].id);
            fprintf(fp, "racinec0 %d\n", f->c0writes);
            fclose(fp);
        }
    }
    free(f);
}

/* ---- interface hote ---- */

int fake_host_write(fake_mc2 *f, const unsigned char *b, int n)
{
    deliver(f, f->root, 0, b, n);
    return n;
}

int fake_host_read(fake_mc2 *f, unsigned char *b, int n)
{
    int k = 0;
    while (k < n && f->rqh < f->rqt) b[k++] = f->rq[f->rqh++];
    if (f->rqh == f->rqt) f->rqh = f->rqt = 0;
    return k;
}

void fake_reset_root(fake_mc2 *f)
{
    idle(&f->n[f->root]);
    f->rqh = f->rqt = 0;
}

void fake_analyse_root(fake_mc2 *f)
{
    node *x = &f->n[f->root];
    idle(x);
    x->state = FAKE_ATTENTE;
    x->id = -1;
    x->bootlink = -1;
    f->rqh = f->rqt = 0;
}

void fake_wait_ms(fake_mc2 *f, long ms)
{
    f->now += ms;
}

int fake_state(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].state;
}

int fake_id(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].id;
}

int fake_reset_count(const fake_mc2 *f, int logical)
{
    int i = find(f, logical);
    return i < 0 ? -1 : f->n[i].resets;
}

int fake_root_c0_writes(const fake_mc2 *f)
{
    return f->c0writes;
}

int fake_node_write(fake_mc2 *f, int logical, int link,
                    const unsigned char *b, int n)
{
    int i = find(f, logical);
    if (i < 0 || link < 0 || link > 3) return -1;
    deliver(f, i, link, b, n);
    return n;
}
