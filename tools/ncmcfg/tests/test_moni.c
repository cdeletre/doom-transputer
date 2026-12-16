/* Tests de la boucle du moniteur (faux NCM, console simulee). Licence MIT (voir LICENSE). */
#include <string.h>
#include <stdio.h>
#include "test_main.h"
#include "../fakencm.h"
#include "../vscr.h"
#include "../moni.h"
#include "../con.h"

static vscr v;
static fakencm f;
static ncm_link l;

static void setup(const ncm_conn *c, int n, const char *script)
{
    fakencm_init(&f);
    if (n) fakencm_seed(&f, c, n);
    link_sim_init(&l, &f);
    con_sim_script(script);
}

static int keys_are(const long *k, int n)
{
    int i;
    if (f.nkeys != n) return 0;
    for (i = 0; i < n; i++) if (f.keys[i] != k[i]) return 0;
    return 1;
}

void t_moni_q(void)
{
    setup(0, 0, "Q");
    CHECK(moni_run(&l, &v, 50L) == MONI_NCM);
    CHECK(vs_find(&v, "Enter command") >= 0);
    CHECK(f.keys_other == 0);
}

void t_moni_pages(void)
{
    static const ncm_conn seed[] = { {0, 64, 0} };
    /* S ouvre les pages, S S S les fait defiler, Q sur la derniere page
     * quitte (journal de Duncan, 2026-12-16) */
    static const long att[] = { 13, 'S', 'S', 'S', 'S', 'Q' };
    setup(seed, 1, "SSSSQ");
    CHECK(moni_run(&l, &v, 50L) == MONI_NCM);
    CHECK(keys_are(att, 6));
}

void t_moni_f10(void)
{
    setup(0, 0, "");
    CHECK(moni_run(&l, &v, 50L) == MONI_LOCAL);
    CHECK(f.interactive == 1);
}

void t_moni_ctrl_c(void)
{
    static const long att[] = { 13 };
    setup(0, 0, "^");
    CHECK(moni_run(&l, &v, 50L) == MONI_LOCAL);
    CHECK(keys_are(att, 1));
}

void t_moni_filtre(void)
{
    static const long att[] = { 13, 8, 13, 'x', 'Q' };
    setup(0, 0, "#<|xQ");
    CHECK(moni_run(&l, &v, 50L) == MONI_NCM);
    CHECK(keys_are(att, 5));
}

void t_moni_muet(void)
{
    setup(0, 0, "Q");
    f.mute_after = 0;
    CHECK(moni_run(&l, &v, 50L) == MONI_NOCONTACT);
}
