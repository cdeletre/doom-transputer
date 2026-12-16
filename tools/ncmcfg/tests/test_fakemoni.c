/* Tests du mode interactif du faux NCM (menu, pages S, injections). Licence MIT (voir LICENSE). */
#include <string.h>
#include <stdio.h>
#include "test_main.h"
#include "../fakencm.h"
#include "../vscr.h"
#include "../tt.h"

static vscr v;
static fakencm f;
static tt_dec d;
static int last_byte;

/* Envoie un mot, puis decode tout ce que le faux NCM a emis. */
static void send(long w)
{
    unsigned char b[4], o;
    int i;
    unsigned long u = (unsigned long)w;
    for (i = 0; i < 4; i++) b[i] = (unsigned char)((u >> (8 * i)) & 0xFFUL);
    fakencm_feed(&f, b, 4);
    while (fakencm_take(&f, &o, 1) == 0) {
        tt_byte(&d, &v, o);
        last_byte = o;
    }
}

static void start(const ncm_conn *c, int n, int inject)
{
    fakencm_init(&f);
    f.inject = inject;
    if (n) fakencm_seed(&f, c, n);
    tt_init(&d);
    vs_init(&v);
    last_byte = -1;
    send(13L);
}

static void pages(int k) { int i; for (i = 0; i < k; i++) send('x'); }

static const ncm_conn seed1[] = { {0, 64, 0}, {0, 2, 3}, {1, 5, 6} };

void t_fake_menu(void)
{
    start(0, 0, 0);
    CHECK(vs_find(&v, "Enter command") >= 0);
    CHECK(vs_find(&v, "S: Show NCU status") >= 0);
    CHECK(vs_find(&v, "Q: Quit") >= 0);
    CHECK(f.interactive == 1);
}

void t_fake_pages(void)
{
    char row[VS_W + 1];
    start(seed1, 3, 0);
    send('S');
    CHECK(vs_find(&v, "Physical connections of NCU channels") == 2);
    CHECK(vs_find(&v, "N C U  0   link board.") == 3);
    CHECK(vs_find(&v, "link") >= 0);
    CHECK(vs_find(&v, "64 <> 0") >= 0);
    vs_row(&v, 20, row);
    CHECK(strstr(row, "channel") != 0);
    CHECK(vs_find(&v, "Hit any key") == 24);
    pages(1);
    CHECK(vs_find(&v, "reset board") == 3);
    pages(2);
    CHECK(vs_find(&v, "N C U  1") >= 0);
    CHECK(vs_find(&v, "reset") >= 0);
    CHECK(vs_find(&v, "5 <> 6") >= 0);
    CHECK(vs_find(&v, "64 <> 0") < 0);
    pages(1);
    CHECK(vs_find(&v, "Enter command") >= 0);
    CHECK(f.nkeys == 6);
    CHECK(f.keys[0] == 13 && f.keys[1] == 'S');
    CHECK(f.keys_other == 4);
    CHECK(f.violations == 0);
}

void t_fake_quitte(void)
{
    start(0, 0, 0);
    send('Q');
    CHECK(last_byte == 15);
    CHECK(f.q_seen == 1);
    CHECK(f.interactive == 0);
    send(13L);
    CHECK(f.interactive == 1);
    send('q');
    CHECK(f.q_seen == 2);
}

void t_fake_autre_touche(void)
{
    start(0, 0, 0);
    send('C');
    CHECK(f.keys_other == 1);
    CHECK(vs_find(&v, "Enter command") >= 0);
    send(13L);
    send('s');
    CHECK(f.keys_other == 1);
    CHECK(vs_find(&v, "Hit any key") == 24);
}

void t_fake_injections(void)
{
    char row[VS_W + 1];
    start(seed1, 3, FAKE_INJ_SENS);
    send('S');
    CHECK(vs_find(&v, "64 -> 0") >= 0);
    CHECK(vs_find(&v, "2 <> 3") >= 0);

    start(seed1, 3, FAKE_INJ_ERREUR);
    send('S');
    CHECK(vs_find(&v, "64 == xx") >= 0);

    start(seed1, 3, FAKE_INJ_RESET);
    send('S');
    CHECK(vs_find(&v, "64 <> 0") >= 0);
    pages(1);
    CHECK(vs_find(&v, "64 <> 0") < 0);
    CHECK(vs_find(&v, "2 <> 3") >= 0);

    start(seed1, 3, FAKE_INJ_PLUS);
    send('S');
    CHECK(vs_find(&v, "90 <> 91") >= 0);
    pages(1);
    CHECK(vs_find(&v, "90 <> 91") >= 0);
    pages(1);
    CHECK(vs_find(&v, "90 <> 91") < 0);

    start(seed1, 3, FAKE_INJ_PAGE);
    send('S');
    CHECK(vs_find(&v, "???") == 3);
    vs_row(&v, 3, row);
    CHECK(strcmp(row, "??? 0") == 0);
    pages(1);
    CHECK(vs_find(&v, "???") < 0);
}

void t_fake_touches(void)
{
    start(0, 0, 0);
    send(8L); send(13L); send('x'); send('Q');
    CHECK(f.nkeys == 5);
    CHECK(f.keys[0] == 13 && f.keys[1] == 8 && f.keys[2] == 13);
    CHECK(f.keys[3] == 'x' && f.keys[4] == 'Q');
    CHECK(f.keys_other == 2);   /* 8 et 'x' ; les 13 n'en sont pas */
    CHECK(f.q_seen == 1);
}
