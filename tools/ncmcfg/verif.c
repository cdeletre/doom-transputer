/* Lecture des ecrans S du moniteur du NCM et comparaison au plan.
 * Licence MIT (voir LICENSE). */
#include <string.h>
#include <time.h>
#include "chan.h"
#include "dsc.h"
#include "verif.h"
#include "ncm.h"
#include "tt.h"
#include "intr.h"

#define SILENCE_MS 300L
#define QWAIT_MS 1000L
#define MAXQ 8
#define MAXPAGES 64

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int isdig(int c) { return c >= '0' && c <= '9'; }
static int isalnum_(int c)
{
    c = lower(c);
    return isdig(c) || (c >= 'a' && c <= 'z');
}

/* Position de t dans s (casse ignoree), ou -1. */
static int findci(const char *s, const char *t)
{
    int i, j;
    for (i = 0; s[i]; i++) {
        for (j = 0; t[j] && s[i + j] && lower(s[i + j]) == lower(t[j]); j++)
            ;
        if (t[j] == 0) return i;
    }
    return -1;
}

/* "NCU" ou "N C U" (lettres espacees, comme sur le vrai NCM : journal de
 * Duncan du 2026-12-16) suivi de blancs puis d'un nombre : le nombre,
 * ou -1. */
static int ncu_number(const char *s)
{
    int i, n;
    for (i = 0; s[i]; i++) {
        int k = i, j;
        const char *w = "ncu";
        for (j = 0; j < 3; j++) {
            if (j > 0 && s[k] == ' ' && lower(s[k + 1]) == w[j]) k++;
            if (lower(s[k]) != w[j]) break;
            k++;
        }
        if (j == 3) {
            while (s[k] == ' ') k++;
            if (isdig(s[k])) {
                n = 0;
                while (isdig(s[k]) && n < 3000) n = n * 10 + (s[k++] - '0');
                return n;
            }
        }
    }
    return -1;
}

static int add_pair(vf_state *s, int ncu, int level, int a, int b, char kind)
{
    vf_pair *p;
    if (s->npair >= 512) return -1;
    p = &s->pair[s->npair++];
    p->ncu = ncu; p->level = level; p->a = a; p->b = b; p->kind = kind;
    return 0;
}

/* Paires "n op m" d'une ligne ; -1 si trop de paires. */
static int scan_line(const char *t, int ncu, int level, vf_state *s)
{
    int i = 0;
    while (t[i]) {
        int a, b, k, num;
        char kind;
        if (!isdig(t[i]) || (i > 0 && isalnum_(t[i - 1]))) { i++; continue; }
        a = 0;
        while (isdig(t[i])) { if (a < 3000) a = a * 10 + (t[i] - '0'); i++; }
        k = i;
        while (t[k] == ' ') k++;
        if (t[k] == '<' && t[k + 1] == '>') kind = '=';
        else if (t[k] == '-' && t[k + 1] == '>') kind = '>';
        else if (t[k] == '=' && t[k + 1] == '=') kind = '!';
        else continue;
        k += 2;
        while (t[k] == ' ') k++;
        num = isdig(t[k]);
        if (num) {
            b = 0;
            while (isdig(t[k])) { if (b < 3000) b = b * 10 + (t[k] - '0'); k++; }
        } else {
            if (kind != '!' || !isalnum_(t[k])) { i = k; continue; }
            b = -1;
            while (isalnum_(t[k])) k++;
        }
        if (add_pair(s, ncu, level, a, b, kind) != 0) return -1;
        i = k;
    }
    return 0;
}

int vf_parse_page(const vscr *v, vf_state *s)
{
    char row[VS_W + 1];
    int y, hy = -1, ncu = -1, level, lk, rs;
    for (y = 0; y < VS_H; y++) {
        vs_row(v, y, row);
        ncu = ncu_number(row);
        if (ncu >= 0) { hy = y; break; }
    }
    if (hy < 0) return VF_EPAGE;
    lk = findci(row, "link");
    rs = findci(row, "reset");
    if (lk < 0 && rs < 0) return VF_EPAGE;
    level = (lk >= 0 && (rs < 0 || lk < rs)) ? 0 : 1;
    for (y = 0; y < s->nncu_pages && s->ncu_pages[y] != ncu; y++)
        ;
    if (y == s->nncu_pages && y < 64) {
        s->ncu_pages[y] = ncu;
        s->nncu_pages++;
    }
    for (y = hy + 1; y < VS_H; y++) {
        vs_row(v, y, row);
        if (findci(row, "channel") >= 0) continue;
        if (scan_line(row, ncu, level, s) != 0) return VF_EPAGE;
    }
    return VF_OK;
}

/* ---- lecture ---- */

static int send_key(ncm_link *l, long k)
{
    return ncm_send_word(l, k) == NCM_OK ? 0 : -1;
}

/* Apres une erreur, mode ouvert : Q jusqu'a TT_TERM (1000 ms de silence
 * compte au plus, 8 Q au plus). */
static void error_exit(ncm_link *l, vscr *v, tt_dec *d)
{
    unsigned char b;
    int nq = 0, got;
    long idle = 0;
    while (nq < MAXQ) {
        if (send_key(l, 'Q') != 0) return;
        nq++;
        got = 0;
        for (;;) {
            int rc = l->in(l, &b, 1, SILENCE_MS);
            if (rc == 0) {
                got = 1; idle = 0;
                if (tt_byte(d, v, b) == TT_TERM) return;
                continue;
            }
            if (rc != -2) return;
            if (got) break;             /* 300 ms de silence apres des octets */
            idle += SILENCE_MS;
            if (idle >= QWAIT_MS) return;
        }
    }
}

int vf_read(ncm_link *l, vscr *v, long timeout_ms, vf_state *s)
{
    static tt_dec d;
    unsigned char b;
    long idle = 0;
    int since = 0, phase = 0, opened = 0, rc, res = VF_OK, finished = 0;

    vs_init(v);
    tt_init(&d);
    s->npair = 0;
    s->npage = 0;
    s->nncu_pages = 0;
    if (send_key(l, 13L) != 0) return VF_EIO;
    for (;;) {
        if (intr_hit()) { res = VF_EINT; break; }
        rc = l->in(l, &b, 1, SILENCE_MS);
        if (rc == 0) {
            opened = 1; since = 1; idle = 0;
            if (tt_byte(&d, v, b) == TT_TERM) {
                /* Fin du flux. Apres des pages lues, c'est le Q de la
                 * derniere page : le vrai NCM quitte alors le moniteur
                 * (journal de Duncan, 2026-12-16). Sinon, le NCM a
                 * quitte de lui-meme. */
                return (phase == 1 && s->npage > 0) ? VF_OK : VF_EPAGE;
            }
            continue;
        }
        if (rc != -2) { res = VF_EIO; break; }
        idle += SILENCE_MS;
        if (idle >= timeout_ms) { res = VF_ETIMEOUT; break; }
        if (!since) continue;
        /* decision, 300 ms apres le dernier octet */
        if (vs_find(v, "Enter command") >= 0) {
            if (phase == 0) {
                phase = 1;
                if (send_key(l, 'S') != 0) { res = VF_EIO; break; }
                since = 0; idle = 0;
            } else {
                finished = 1;
                break;
            }
        } else if (phase == 1 && vs_find(v, "Hit any key") >= 0) {
            if (vf_parse_page(v, s) != VF_OK) { res = VF_EPAGE; break; }
            if (++s->npage > MAXPAGES) { res = VF_EPAGE; break; }
            /* Q, pas S : sur le vrai NCM, toute touche passe a la page
             * suivante, et la touche de la derniere page est prise comme
             * commande du menu (Q y quitte le moniteur, S relancerait les
             * pages). Journal de Duncan, 2026-12-16. */
            if (send_key(l, 'Q') != 0) { res = VF_EIO; break; }
            since = 0; idle = 0;
        }
    }
    if (!opened) return res;
    if (finished) {
        /* Q normal : attendre TT_TERM */
        long w = 0;
        if (send_key(l, 'Q') != 0) return VF_EIO;
        for (;;) {
            if (intr_hit()) { res = VF_EINT; break; }
            rc = l->in(l, &b, 1, SILENCE_MS);
            if (rc == 0) {
                w = 0;
                if (tt_byte(&d, v, b) == TT_TERM) {
                    return s->npage > 0 ? VF_OK : VF_EPAGE;
                }
                continue;
            }
            if (rc != -2) { res = VF_EIO; break; }
            w += SILENCE_MS;
            if (w >= timeout_ms) { res = VF_ETIMEOUT; break; }
        }
    }
    error_exit(l, v, &d);
    return res;
}

/* ---- comparaison ---- */

static int same(int a, int b, int c, int e)
{
    return (a == c && b == e) || (a == e && b == c);
}

static int in_plan(const ncm_plan *p, int ncu, int a, int b)
{
    int i;
    for (i = 0; i < p->nconn; i++)
        if (p->conn[i].ncu == ncu && same(p->conn[i].a, p->conn[i].b, a, b))
            return 1;
    return 0;
}

static int in_read(const vf_state *s, int level, int ncu, int a, int b)
{
    int i;
    for (i = 0; i < s->npair; i++) {
        const vf_pair *q = &s->pair[i];
        if (q->level == level && q->ncu == ncu && q->kind != '!'
            && same(q->a, q->b, a, b))
            return 1;
    }
    return 0;
}

#define MAXNCU 64
static int add_ncu(int *list, int *n, int ncu)
{
    int i;
    for (i = 0; i < *n; i++) if (list[i] == ncu) return 0;
    if (*n >= MAXNCU) return 0;
    list[(*n)++] = ncu;
    return 1;
}

static void prefix(FILE *f, int level, int ncu)
{
    if (level) fprintf(f, "attention : NCU %d reset : ", ncu);
    else fprintf(f, "NCU %d lien : ", ncu);
}

static void level_cmp(FILE *f, const vf_state *s, const ncm_plan *p,
                      int level, const int *ncus, int nn, int *r)
{
    int k, i;
    r[0] = r[1] = r[2] = r[3] = 0;     /* missing extra oneway error */
    for (k = 0; k < nn; k++) {
        int ncu = ncus[k];
        for (i = 0; i < p->nconn; i++) {
            const ncm_conn *c = &p->conn[i];
            if (c->ncu != ncu || in_read(s, level, ncu, c->a, c->b)) continue;
            r[0]++;
            prefix(f, level, ncu);
            fprintf(f, "paire %d <> %d absente\n", c->a, c->b);
        }
        for (i = 0; i < s->npair; i++) {
            const vf_pair *q = &s->pair[i];
            if (q->level != level || q->ncu != ncu || q->kind == '!') continue;
            if (in_plan(p, ncu, q->a, q->b)) continue;
            r[1]++;
            prefix(f, level, ncu);
            fprintf(f, "paire %d <> %d en trop\n", q->a, q->b);
        }
        for (i = 0; i < s->npair; i++) {
            const vf_pair *q = &s->pair[i];
            if (q->level != level || q->ncu != ncu || q->kind != '>') continue;
            r[2]++;
            prefix(f, level, ncu);
            fprintf(f, "%d -> %d sens unique\n", q->a, q->b);
        }
        for (i = 0; i < s->npair; i++) {
            const vf_pair *q = &s->pair[i];
            if (q->level != level || q->ncu != ncu || q->kind != '!') continue;
            r[3]++;
            prefix(f, level, ncu);
            if (q->b >= 0) fprintf(f, "%d == %d erreur\n", q->a, q->b);
            else fprintf(f, "%d == xx erreur\n", q->a);
        }
    }
}

int vf_compare(FILE *f, const vf_state *s, const ncm_plan *p, vf_diff *d)
{
    int ncus[MAXNCU], nn = 0, i, j, t, r[4];

    for (i = 0; i < p->nconn; i++) add_ncu(ncus, &nn, p->conn[i].ncu);
    for (i = 0; i < s->npair; i++) add_ncu(ncus, &nn, s->pair[i].ncu);
    for (i = 1; i < nn; i++)            /* tri par insertion */
        for (j = i; j > 0 && ncus[j - 1] > ncus[j]; j--) {
            t = ncus[j]; ncus[j] = ncus[j - 1]; ncus[j - 1] = t;
        }
    memset(d, 0, sizeof *d);
    level_cmp(f, s, p, 0, ncus, nn, r);
    d->missing = r[0]; d->extra = r[1]; d->oneway = r[2]; d->error = r[3];
    level_cmp(f, s, p, 1, ncus, nn, r);
    d->rmissing = r[0]; d->rextra = r[1]; d->roneway = r[2]; d->rerror = r[3];
    d->npairs = p->nconn;
    d->nncu = s->nncu_pages;
    t = d->missing + d->extra + d->oneway + d->error;
    if (t == 0)
        fprintf(f, "configuration conforme au plan (%d paires sur %d NCU)\n",
                d->npairs, d->nncu);
    return t;
}

/* ---- ecriture .dsc (-r) ---- */

typedef struct { int pa, la, pb, lb; } wlink;   /* numeros physiques */

static int w_dup(const vf_state *s, int i)
{
    const vf_pair *q = &s->pair[i];
    int j;
    for (j = 0; j < i; j++) {
        const vf_pair *r = &s->pair[j];
        if (r->level != 0 || r->ncu != q->ncu || r->kind != q->kind)
            continue;
        if (r->a == q->a && r->b == q->b) return 1;
        if (q->kind != '>' && r->a == q->b && r->b == q->a) return 1;
    }
    return 0;
}

static void w_comment(FILE *f, const vf_pair *q, int *un)
{
    (*un)++;
    if (q->kind == '=')
        fprintf(f, "-- NCU %d : %d <> %d non traduite\n", q->ncu, q->a, q->b);
    else if (q->kind == '>')
        fprintf(f, "-- NCU %d : %d -> %d non traduite\n", q->ncu, q->a, q->b);
    else if (q->b >= 0)
        fprintf(f, "-- NCU %d : %d == %d non traduite\n", q->ncu, q->a, q->b);
    else
        fprintf(f, "-- NCU %d : %d == xx non traduite\n", q->ncu, q->a);
}

int vf_write_dsc(FILE *f, const vf_state *s, const pont_set *ponts,
                 int *untranslated)
{
    static wlink lk[512];
    static char bad[512];               /* 0 lien, 1 non traduite, 2 rien,
                                           3 moitie de pont recollee,
                                           4 moitie de pont seule */
    static int na[512], ca[512], nb[512], cb[512], kp[512], kq[512];
    int procs[48], nproc = 0, nlk = 0, nit = 0;
    int i, j, u = 0, un = 0, k;
    char vu[9];                             /* entrees utilisateur vues */
    time_t t;

    /* 1. paires du niveau lien ; les moities de pont a part */
    for (i = 0; i < s->npair; i++) {
        const vf_pair *q = &s->pair[i];
        bad[i] = 0;
        if (q->level != 0 || w_dup(s, i)) { bad[i] = 2; continue; }
        if (q->kind != '=') { bad[i] = 1; continue; }
        if (pont_de(ponts, q->ncu, q->a) >= 0
            || pont_de(ponts, q->ncu, q->b) >= 0) bad[i] = 4;
    }
    /* 2. elements : paires simples, puis ponts recolles (ordre des ponts) */
    for (i = 0; i < s->npair; i++) {
        const vf_pair *q = &s->pair[i];
        if (bad[i] != 0 || nit >= 512) continue;
        na[nit] = nb[nit] = q->ncu; ca[nit] = q->a; cb[nit] = q->b;
        kp[nit] = i; kq[nit] = -1; nit++;
    }
    for (k = 0; ponts != NULL && k < ponts->n; k++) {
        int i0 = -1, i1 = -1, x0, x1;
        for (i = 0; i < s->npair; i++) {
            const vf_pair *q = &s->pair[i];
            if (bad[i] != 4) continue;
            if (q->ncu == 0 && (q->a == ponts->e[k] || q->b == ponts->e[k])
                && i0 < 0) i0 = i;
            if (q->ncu == 1 && (q->a == ponts->o[k] || q->b == ponts->o[k])
                && i1 < 0) i1 = i;
        }
        if (i0 < 0 || i1 < 0 || nit >= 512) continue;
        x0 = s->pair[i0].a == ponts->e[k] ? s->pair[i0].b : s->pair[i0].a;
        x1 = s->pair[i1].a == ponts->o[k] ? s->pair[i1].b : s->pair[i1].a;
        if (pont_de(ponts, 0, x0) >= 0 || pont_de(ponts, 1, x1) >= 0)
            continue;                   /* pont relie a un pont : seul */
        bad[i0] = bad[i1] = 3;
        na[nit] = 0; ca[nit] = x0; nb[nit] = 1; cb[nit] = x1;
        kp[nit] = i0; kq[nit] = i1; nit++;
    }

    /* entree principale (hote 10000) : la plus petite entree relue ; les
     * autres deviennent les hotes 10001..10008 */
    memset(vu, 0, sizeof vu);
    for (i = 0; i < nit; i++) {
        int pa, la, pb, lb, ra, rb;
        ra = chan_inv(na[i], ca[i], &pa, &la);
        rb = chan_inv(nb[i], cb[i], &pb, &lb);
        if (ra < 0 || rb < 0 || (ra == 1 && rb == 1)) continue;
        if (ra == 1) vu[pa] = 1;
        if (rb == 1) vu[pb] = 1;
    }
    for (k = 1; k <= 8 && u == 0; k++)
        if (vu[k]) u = k;

    for (i = 0; i < nit; i++) {
        int pa, la, pb, lb, ra, rb;
        ra = chan_inv(na[i], ca[i], &pa, &la);
        rb = chan_inv(nb[i], cb[i], &pb, &lb);
        if (ra < 0 || rb < 0 || (ra == 1 && rb == 1)
            || nlk >= DSC_MAXLINK) {
            bad[kp[i]] = 1;             /* pont recolle : les deux moities */
            if (kq[i] >= 0) bad[kq[i]] = 1;
            continue;
        }
        if (ra == 1) { pa = (pa == u) ? DSC_HOST : DSC_HOST + pa; la = 0; }
        if (rb == 1) { pb = (pb == u) ? DSC_HOST : DSC_HOST + pb; lb = 0; }
        lk[nlk].pa = pa; lk[nlk].la = la; lk[nlk].pb = pb; lk[nlk].lb = lb;
        nlk++;
        for (k = 0; k < 2; k++) {
            int p = k ? pb : pa;
            if (DSC_IS_HOST(p)) continue;
            for (j = 0; j < nproc && procs[j] != p; j++)
                ;
            if (j == nproc && nproc < 48) procs[nproc++] = p;
        }
    }
    for (i = 1; i < nproc; i++)             /* tri par insertion */
        for (j = i; j > 0 && procs[j - 1] > procs[j]; j--) {
            k = procs[j]; procs[j] = procs[j - 1]; procs[j - 1] = k;
        }

    fprintf(f, "-- ncmcfg : configuration relue du NCM\n");
    fprintf(f, "-- liens physiques ; rejouer avec ncmcfg -x");
    t = time(NULL);
    if (t != (time_t)-1) {
        const char *c = ctime(&t);
        if (c != NULL) {
            char d[64];
            size_t n = strlen(c);
            if (n > 0 && n < sizeof d) {
                strcpy(d, c);
                if (d[n - 1] == '\n') d[n - 1] = '\0';
                fprintf(f, " (%s)", d);
            }
        }
    }
    fprintf(f, "\n");
    if (u > 1)
        fprintf(f, "-- entree utilisateur %d : rejouer avec -u %d\n", u, u);
    if (ponts != NULL && ponts->n > 0) {
        char pt[PONT_TEXTE];
        pont_texte(ponts, pt);
        fprintf(f, "-- ponts entre NCU : rejouer avec -p %s\n", pt);
    }
    fprintf(f, "PROCESSOR 0 %d\n", DSC_HOST);
    k = 1;
    for (j = u + 1; j <= 8; j++)
        if (vu[j]) fprintf(f, "PROCESSOR %d %d\n", k++, DSC_HOST + j);
    for (i = 0; i < nproc; i++) fprintf(f, "PROCESSOR %d %d\n", k + i, procs[i]);
    for (i = 0; i < nlk; i++)
        fprintf(f, "LINK %d %d, %d %d\n", lk[i].pa, lk[i].la, lk[i].pb, lk[i].lb);
    for (i = 0; i < s->npair; i++) {
        const vf_pair *q = &s->pair[i];
        int c, k2;
        if (bad[i] == 1) w_comment(f, q, &un);
        if (bad[i] != 4) continue;
        un++;
        c = pont_de(ponts, q->ncu, q->a) >= 0 ? q->a : q->b;
        k2 = pont_de(ponts, q->ncu, c);
        fprintf(f, "-- pont %d:%d : seule la moitie du NCU %d (%d <> %d)\n",
                ponts->e[k2], ponts->o[k2], q->ncu, q->a, q->b);
    }
    if (untranslated != NULL) *untranslated = un;
    if (fflush(f) != 0 || ferror(f)) return -1;
    return 0;
}
