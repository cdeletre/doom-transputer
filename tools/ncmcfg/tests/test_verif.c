/* Tests de la lecture des ecrans S et de la comparaison au plan. */
#include <stdio.h>
#include <string.h>
#include "test_main.h"
#include "../fakencm.h"
#include "../vscr.h"
#include "../verif.h"
#include "../dsc.h"
#include "../plan.h"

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
    CHECK(plan_build(&net, 1, 0, &plan, err, sizeof err) == 0);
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
        CHECK(strstr(buf, "configuration conforme au plan (3 paires sur 1 NCU)")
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
