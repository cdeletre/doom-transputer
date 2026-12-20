/* Tests de la lecture des ecrans S et de la comparaison au plan.
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../fakencm.h"
#include "../vscr.h"
#include "../verif.h"
#include "../dsc.h"
#include "../plan.h"
#include "../intr.h"
#include <signal.h>

#ifndef DATA_DIR
#define DATA_DIR "tests/data"
#endif

static vscr v;
static fakencm f;
static ncm_link l;
static vf_state st;
static vf_diff d;
static ncm_plan plan;
static dsc_net net;

static void load_plan(void)
{
    FILE *fp = fopen(DATA_DIR "/pipe3.dsc", "r");
    char err[128];
    CHECK(fp != NULL);
    if (fp == NULL) return;
    CHECK(dsc_read(fp, &net, err, sizeof err) == 0);
    fclose(fp);
    CHECK(plan_build(&net, 1, 0, NULL, &plan, err, sizeof err) == 0);
    CHECK(plan.nconn == 3);
}

/* graine = conn[skip..], injection inj */
static void setup(int skip, int inj)
{
    load_plan();
    fakencm_init(&f);
    f.inject = inj;
    fakencm_seed(&f, plan.conn + skip, plan.nconn - skip);
    link_sim_init(&l, &f);
}

static int run_read(void) { return vf_read(&l, &v, 3000L, &st); }

static int run_cmp(void)
{
    FILE *o = tmpfile();
    int r = vf_compare(o, &st, &plan, &d);
    if (o) fclose(o);
    return r;
}

void t_vf_conforme(void)
{
    FILE *o = tmpfile();
    char buf[256];
    size_t n = 0;
    setup(0, 0);
    CHECK(run_read() == VF_OK);
    CHECK(st.npage == 4);
    CHECK(vf_compare(o, &st, &plan, &d) == 0);
    CHECK(o != NULL);
    if (o) {
        rewind(o);
        n = fread(buf, 1, sizeof buf - 1, o);
        buf[n] = 0;
        CHECK(strstr(buf, "configuration conforme au plan (3 paires sur 2 NCU)")
              != NULL);
        fclose(o);
    }
    CHECK(f.keys_other == 0);
    CHECK(f.q_seen == 1);
}

void t_vf_absente(void)
{
    setup(1, 0);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 1);
    CHECK(d.missing == 1);
    CHECK(d.extra == 0);
}

void t_vf_en_trop(void)
{
    setup(0, FAKE_INJ_PLUS);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 1);
    CHECK(d.extra == 1);
    CHECK(d.rextra == 1);
}

void t_vf_sens(void)
{
    setup(0, FAKE_INJ_SENS);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 1);
    CHECK(d.oneway == 1);
    CHECK(d.missing == 0);
}

void t_vf_erreur(void)
{
    setup(0, FAKE_INJ_ERREUR);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 2);
    CHECK(d.error == 1);
    CHECK(d.missing == 1);
}

void t_vf_reset_seul(void)
{
    setup(0, FAKE_INJ_RESET);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 0);
    CHECK(d.rmissing == 1);
}

void t_vf_page(void)
{
    setup(0, FAKE_INJ_PAGE);
    CHECK(run_read() == VF_EPAGE);
    CHECK(f.q_seen == 1);
    CHECK(f.keys_other == 0);
}

void t_vf_muet(void)
{
    setup(0, 0);
    f.mute_after = 0;
    CHECK(run_read() == VF_ETIMEOUT);
    CHECK(f.q_seen == 0);
}

void t_vf_pages_vides(void)
{
    load_plan();
    fakencm_init(&f);
    link_sim_init(&l, &f);
    CHECK(run_read() == VF_OK);
    CHECK(run_cmp() == 3);
    CHECK(d.missing == 3);
    CHECK(d.nncu == 2);
    CHECK(f.q_seen == 1);
}

static void put_line(vscr *s, int y, const char *t)
{
    vs_goto(s, 0, y);
    while (*t) vs_put(s, (unsigned char)*t++);
}

void t_vf_entete_sans_niveau(void)
{
    vscr s;
    vf_state q;
    vs_init(&s);
    put_line(&s, 3, "NCU 0  board");
    put_line(&s, 5, "1 <> 2");
    CHECK(vf_parse_page(&s, &q) == VF_EPAGE);
}

static void legende(vscr *s)
{
    put_line(s, 20, "1 <> 95 : Channel 1 is connected bidirectional to channel 95");
    put_line(s, 21, "1 -> 95 : Output channel 1 is connected to channel 95");
    put_line(s, 22, "1 == xx : Error xx while reading channel 1.");
    put_line(s, 23, "Hit any key");
}

void t_vf_legende_ignoree(void)
{
    vscr s;
    vf_state q;
    vs_init(&s);
    put_line(&s, 1, "NETWORK CONFIGURATION MANAGER  Version: 3.0");
    put_line(&s, 2, "Physical connections of NCU channels");
    put_line(&s, 3, "NCU        0     link board");
    legende(&s);
    memset(&q, 0, sizeof q);
    CHECK(vf_parse_page(&s, &q) == VF_OK);
    CHECK(q.npair == 0);
}

void t_vf_page_reelle(void)
{
    vscr s;
    vf_state q;
    vs_init(&s);
    put_line(&s, 2, "Physical connections of NCU channels");
    put_line(&s, 3, "NCU        0     link board");
    put_line(&s, 5, "12 <> 34       14 <> 45");
    legende(&s);
    memset(&q, 0, sizeof q);
    CHECK(vf_parse_page(&s, &q) == VF_OK);
    CHECK(q.npair == 2);
    CHECK(q.pair[0].kind == '=' && q.pair[0].a == 12 && q.pair[0].b == 34);
    CHECK(q.pair[1].kind == '=' && q.pair[1].a == 14 && q.pair[1].b == 45);
    CHECK(q.pair[0].ncu == 0 && q.pair[0].level == 0);
}

/* ---- lien scripte : octets, -2 (silence), -1 (erreur) ---- */

typedef struct {
    int script[512]; int n, pos;
    int tail;           /* 1 : apres le script, octet 0 puis -2, sans fin */
    int ncalls, sig_at; /* raise(SIGINT) au sig_at-ieme in() (0 = jamais) */
    int out_fail;       /* le out_fail-ieme out() echoue (0 = jamais) */
    int nout; long words[64];
} stub;

static stub sb;

static int stub_out(ncm_link *lk, const unsigned char *b, int n)
{
    (void)lk;
    sb.nout++;
    if (n == 4 && sb.nout <= 64)
        sb.words[sb.nout - 1] = (long)b[0] | ((long)b[1] << 8)
                              | ((long)b[2] << 16) | ((long)b[3] << 24);
    return (sb.out_fail && sb.nout == sb.out_fail) ? -1 : 0;
}

static int stub_in(ncm_link *lk, unsigned char *b, int n, long ms)
{
    int it;
    (void)lk; (void)n; (void)ms;
    sb.ncalls++;
    if (sb.sig_at && sb.ncalls == sb.sig_at) raise(SIGINT);
    if (sb.pos < sb.n) it = sb.script[sb.pos++];
    else if (sb.tail) it = (sb.ncalls & 1) ? 0 : -2;
    else it = -2;
    if (it < 0) return it;
    b[0] = (unsigned char)it;
    return 0;
}

static void push(int v) { sb.script[sb.n++] = v; }
/* ecran : effacement, puis le texte (tag 18 + caractere) */
static void push_screen(const char *t)
{
    push(0);
    while (*t) { push(18); push((unsigned char)*t++); }
}

static void stub_init(void)
{
    intr_arm(); intr_disarm();   /* efface le drapeau */
    memset(&sb, 0, sizeof sb);
    l.out = stub_out;
    l.in = stub_in;
    l.priv = &sb;
}

static int nwords_q(int from)
{
    int i, k = 0;
    for (i = from; i < sb.nout; i++) if (sb.words[i] == 'Q') k++;
    return k;
}

void t_vf_term_spontane(void)
{
    stub_init();
    push(0); push(15);
    CHECK(vf_read(&l, &v, 600L, &st) == VF_EPAGE);
    CHECK(sb.nout == 1 && sb.words[0] == 13L);
}

void t_vf_q_sans_octet(void)
{
    stub_init();
    push(0); push(-2); push(-2);
    CHECK(vf_read(&l, &v, 600L, &st) == VF_ETIMEOUT);
    CHECK(sb.nout == 2 && sb.words[0] == 13L && sb.words[1] == 'Q');
    CHECK(sb.ncalls == 7);   /* 3 + 1000 ms comptes (4 x 300) */
}

void t_vf_q_deux_fois(void)
{
    stub_init();
    push(0); push(-2); push(-2);    /* delai apres ouverture */
    push(0); push(-2);              /* des octets sans TERM : 2e Q */
    CHECK(vf_read(&l, &v, 600L, &st) == VF_ETIMEOUT);
    CHECK(sb.nout == 3 && sb.words[0] == 13L);
    CHECK(sb.words[1] == 'Q' && sb.words[2] == 'Q');
}

void t_vf_q_huit_max(void)
{
    stub_init();
    push(0); push(-2); push(-2);
    sb.tail = 1;
    CHECK(vf_read(&l, &v, 600L, &st) == VF_ETIMEOUT);
    CHECK(sb.nout == 9 && sb.words[0] == 13L);
    CHECK(nwords_q(1) == 8);
}

void t_vf_eint_ouvert(void)
{
    stub_init();
    push(0); push(-2); push(0); push(15);
    sb.sig_at = 2;
    intr_arm();
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_EINT);
    intr_disarm();
    CHECK(sb.nout == 2 && sb.words[0] == 13L && sb.words[1] == 'Q');
    CHECK(sb.ncalls == 4);   /* le TERM a clos la sequence */
}

void t_vf_eio_ouvert(void)
{
    stub_init();
    push(0); push(-1);
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_EIO);
    CHECK(sb.nout == 2 && sb.words[0] == 13L && sb.words[1] == 'Q');
}

void t_vf_eio_sortie(void)
{
    stub_init();
    sb.out_fail = 1;
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_EIO);
    CHECK(sb.nout == 1 && sb.words[0] == 13L);
}

void t_vf_eio_jamais_ouvert(void)
{
    stub_init();
    push(-1);
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_EIO);
    CHECK(sb.nout == 1 && sb.words[0] == 13L);
}

void t_vf_q_normal_sans_term(void)
{
    stub_init();
    push_screen("Enter command:"); push(-2);
    push_screen("Enter command:"); push(-2);
    CHECK(vf_read(&l, &v, 600L, &st) == VF_ETIMEOUT);
    CHECK(sb.nout == 4);
    CHECK(sb.words[0] == 13L && sb.words[1] == 'S');
    CHECK(sb.words[2] == 'Q' && sb.words[3] == 'Q');
}

/* ---- -r : ecriture .dsc ---- */
static int ncu_cmp_pair(const ncm_conn *x, const ncm_conn *y)
{
    return x->ncu == y->ncu
        && ((x->a == y->a && x->b == y->b) || (x->a == y->b && x->b == y->a));
}

static int meme_plan(const ncm_plan *p, const ncm_plan *q)
{
    int i, j, ok;
    if (p->nconn != q->nconn) return 0;
    for (i = 0; i < p->nconn; i++) {
        ok = 0;
        for (j = 0; j < q->nconn; j++)
            if (ncu_cmp_pair(&p->conn[i], &q->conn[j])) ok = 1;
        if (!ok) return 0;
    }
    return 1;
}

static ncm_plan plan2;
static dsc_net net2;

/* plan (sans -x) -> graine -> vf_read -> .dsc -> dsc_read -> plan exact.
 * ponts != NULL : -p, et le plan de depart est en -x. */
static void aller_retour_p(const char *chaine, const char *nom, int user,
                           const char *ponts)
{
    FILE *fp, *o;
    char err[160];
    int un = -1;
    static char txt[4096];
    size_t n;
    pont_set ps, *pp = NULL;

    if (ponts != NULL) {
        CHECK(pont_parse(ponts, &ps, err, (int)sizeof err) == 0);
        pp = &ps;
    }
    if (nom != NULL) fp = fopen(nom, "r");
    else { fp = tmpfile(); if (fp) { fputs(chaine, fp); rewind(fp); } }
    CHECK(fp != NULL);
    if (fp == NULL) return;
    CHECK(dsc_read(fp, &net, err, sizeof err) == 0);
    fclose(fp);
    CHECK(plan_build(&net, user, pp != NULL, pp, &plan, err, sizeof err) == 0);
    fakencm_init(&f);
    fakencm_seed(&f, plan.conn, plan.nconn);
    link_sim_init(&l, &f);
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_OK);
    o = tmpfile();
    CHECK(o != NULL);
    if (o == NULL) return;
    CHECK(vf_write_dsc(o, &st, pp, &un) == 0);
    CHECK(un == 0);
    rewind(o);
    n = fread(txt, 1, sizeof txt - 1, o);
    txt[n] = '\0';
    if (user == 2) CHECK(strstr(txt, "-u 2") != NULL);
    else CHECK(strstr(txt, "rejouer avec -u") == NULL);
    if (pp != NULL) {
        char e[PONT_TEXTE + 40];
        sprintf(e, "rejouer avec -p ");
        pont_texte(pp, e + strlen(e));
        CHECK(strstr(txt, e) != NULL);
    }
    rewind(o);
    CHECK(dsc_read(o, &net2, err, sizeof err) == 0);
    fclose(o);
    CHECK(plan_build(&net2, user, 1, pp, &plan2, err, sizeof err) == 0);
    CHECK(meme_plan(&plan, &plan2));
}

static void aller_retour(const char *chaine, const char *nom, int user)
{
    aller_retour_p(chaine, nom, user, NULL);
}

static const char *anneau4 =
    "#\n#\nPROCESSOR 0 0\nPROCESSOR 1 1\nPROCESSOR 2 2\nPROCESSOR 3 3\n"
    "LINK 0 0, 1 1\nLINK 0 1, 1 0\nLINK 1 2, 2 3\nLINK 1 3, 2 2\n"
    "LINK 2 0, 3 1\nLINK 2 1, 3 0\nLINK 3 2, 0 3\nLINK 3 3, 0 2\n";

void t_vf_aller_retour(void)
{
    aller_retour(NULL, DATA_DIR "/pipe3.dsc", 1);
    aller_retour(NULL, DATA_DIR "/special.dsc", 1);
    aller_retour(anneau4, NULL, 1);
}

void t_vf_aller_retour_u2(void)
{
    aller_retour(NULL, DATA_DIR "/pipe3.dsc", 2);
}

/* -r avec des ponts : les deux moities (NCU 0 et NCU 1) redonnent la
 * liaison pair - impair, et l'hote sur un lien impair. */
void t_vf_aller_retour_ponts(void)
{
    aller_retour_p("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                   "PROCESSOR 3 2\n"
                   "LINK 10000 0, 0 1\nLINK 0 2, 1 1\nLINK 1 0, 2 3\n"
                   "LINK 0 0, 2 2\n", NULL, 1, "88-95:95-88");
    aller_retour_p("#\n#\nPROCESSOR 0 10000\nPROCESSOR 1 0\nPROCESSOR 2 1\n"
                   "LINK 10000 0, 0 0\nLINK 0 2, 1 1\n", NULL, 2, "66:64,67:65");
}

/* Une moitie de pont sans l'autre : mise en commentaire ; sans -p, les
 * paires d'un pont ne sont pas traduites. */
void t_vf_pont_moitie(void)
{
    FILE *o;
    char err[128], txt[2048];
    int un = 0;
    size_t n;
    pont_set ps;
    CHECK(pont_parse("88-95", &ps, err, (int)sizeof err) == 0);
    memset(&st, 0, sizeof st);
    st.npair = 3;
    st.pair[0].ncu = 0; st.pair[0].level = 0;
    st.pair[0].a = 64; st.pair[0].b = 0; st.pair[0].kind = '=';
    st.pair[1].ncu = 0; st.pair[1].level = 0;
    st.pair[1].a = 2; st.pair[1].b = 89; st.pair[1].kind = '=';
    st.pair[2].ncu = 1; st.pair[2].level = 0;          /* autre pont */
    st.pair[2].a = 90; st.pair[2].b = 16; st.pair[2].kind = '=';
    o = tmpfile();
    CHECK(o != NULL);
    if (o == NULL) return;
    CHECK(vf_write_dsc(o, &st, &ps, &un) == 0);
    CHECK(un == 2);
    rewind(o);
    n = fread(txt, 1, sizeof txt - 1, o);
    txt[n] = '\0';
    CHECK(strstr(txt, "-- pont 89:89 : seule la moitie du NCU 0 (2 <> 89)") != NULL);
    CHECK(strstr(txt, "-- pont 90:90 : seule la moitie du NCU 1 (90 <> 16)") != NULL);
    rewind(o);
    CHECK(dsc_read(o, &net, err, sizeof err) == 0);
    CHECK(net.nlink == 1);
    fclose(o);
    /* sans -p : les deux paires des canaux 88-95 ne sont pas traduites */
    o = tmpfile();
    CHECK(o != NULL);
    if (o == NULL) return;
    CHECK(vf_write_dsc(o, &st, NULL, &un) == 0);
    CHECK(un == 2);
    fclose(o);
}

void t_vf_non_traduite(void)
{
    FILE *o = tmpfile();
    char err[128];
    int un = 0;
    CHECK(o != NULL);
    if (o == NULL) return;
    memset(&st, 0, sizeof st);
    st.npair = 3;
    st.pair[0].ncu = 0; st.pair[0].level = 0;
    st.pair[0].a = 90; st.pair[0].b = 91; st.pair[0].kind = '=';
    st.pair[1].ncu = 0; st.pair[1].level = 0;
    st.pair[1].a = 64; st.pair[1].b = 0; st.pair[1].kind = '=';
    st.pair[2].ncu = 0; st.pair[2].level = 1;     /* reset : ignore */
    st.pair[2].a = 1; st.pair[2].b = 2; st.pair[2].kind = '=';
    CHECK(vf_write_dsc(o, &st, NULL, &un) == 0);
    CHECK(un == 1);
    rewind(o);
    CHECK(dsc_read(o, &net, err, sizeof err) == 0);
    CHECK(net.nlink == 1);
    fclose(o);
}

void t_vf_nul_cache_rien(void)
{
    vscr s;
    vf_state q;
    const char *t = "64 <> 0";
    vs_init(&s);
    put_line(&s, 2, "Physical connections of NCU channels");
    put_line(&s, 3, "NCU        0     link board");
    vs_goto(&s, 0, 5);
    while (*t) vs_put(&s, (unsigned char)*t++);
    vs_put(&s, 0);
    vs_put(&s, 0);
    t = "90 <> 91";
    while (*t) vs_put(&s, (unsigned char)*t++);
    memset(&q, 0, sizeof q);
    CHECK(vf_parse_page(&s, &q) == VF_OK);
    CHECK(q.npair == 2);
    CHECK(q.pair[0].a == 64 && q.pair[0].b == 0);
    CHECK(q.pair[1].a == 90 && q.pair[1].b == 91);
}

/* Deux entrees utilisateur dans le meme fichier (2026-12-16). */
void t_vf_deux_hotes(void)
{
    FILE *fp = fopen(DATA_DIR "/deux_hotes.dsc", "r"), *o;
    char err[128];
    static char txt[4096];
    size_t k;
    int i, n64 = 0, n65 = 0, un = -1;
    CHECK(fp != NULL);
    if (fp == NULL) return;
    CHECK(dsc_read(fp, &net, err, sizeof err) == 0);
    fclose(fp);
    CHECK(plan_build(&net, 1, 1, NULL, &plan, err, sizeof err) == 0);
    for (i = 0; i < plan.nconn; i++) {
        if (plan.conn[i].ncu == 0 && plan.conn[i].a == 64 && plan.conn[i].b == 0) n64++;
        if (plan.conn[i].ncu == 0 && plan.conn[i].a == 16 && plan.conn[i].b == 65) n65++;
    }
    CHECK(n64 == 1 && n65 == 1);
    /* -u 2 : 10000 et 10002 tombent sur la meme entree */
    err[0] = '\0';
    CHECK(plan_build(&net, 2, 1, NULL, &plan2, err, sizeof err) == -1);
    CHECK(strstr(err, "entree utilisateur 2") != NULL);
    /* relecture (-r) : l'entree 2 redevient 10002 */
    CHECK(plan_build(&net, 1, 1, NULL, &plan, err, sizeof err) == 0);
    fakencm_init(&f);
    fakencm_seed(&f, plan.conn, plan.nconn);
    link_sim_init(&l, &f);
    CHECK(vf_read(&l, &v, 3000L, &st) == VF_OK);
    o = tmpfile();
    CHECK(o != NULL);
    if (o == NULL) return;
    CHECK(vf_write_dsc(o, &st, NULL, &un) == 0);
    CHECK(un == 0);
    rewind(o);
    k = fread(txt, 1, sizeof txt - 1, o);
    txt[k] = '\0';
    CHECK(strstr(txt, "PROCESSOR 0 10000") != NULL);
    CHECK(strstr(txt, " 10002\n") != NULL);
    CHECK(strstr(txt, "rejouer avec -u") == NULL);
    rewind(o);
    CHECK(dsc_read(o, &net2, err, sizeof err) == 0);
    fclose(o);
    CHECK(plan_build(&net2, 1, 1, NULL, &plan2, err, sizeof err) == 0);
    CHECK(meme_plan(&plan, &plan2));
}
