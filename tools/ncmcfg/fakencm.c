/* Faux NCM 3.0 : protocole du manuel p. 71-73, cote NCM. */
#include <string.h>
#include <stdio.h>
#include "fakencm.h"

enum { S_OPEN, S_CMD, S_C_NCU, S_C_A, S_C_B, S_ALLOC, S_MENU, S_PAGE };

void fakencm_init(fakencm *f)
{
    memset(f, 0, sizeof *f);
    f->version_major = 3;
    f->version_minor = 0;
    f->mute_after = -1;
    f->state = S_OPEN;
}

static void push_word(fakencm *f, long v)
{
    unsigned long u = (unsigned long)v;
    int i;
    if (f->qlen + 4 > (int)sizeof f->q) { f->violations++; return; }
    for (i = 0; i < 4; i++)
        f->q[f->qlen++] = (unsigned char)((u >> (8 * i)) & 0xFFUL);
}

static void put_byte(fakencm *f, int b)
{
    if (f->qlen + 1 > (int)sizeof f->q) { f->violations++; return; }
    f->q[f->qlen++] = (unsigned char)b;
}

static void put_int(fakencm *f, long v)
{
    int i;
    for (i = 0; i < 4; i++) put_byte(f, (int)(((unsigned long)v >> (8 * i)) & 0xFFUL));
}

static void scr_goto(fakencm *f, int x, int y)
{
    put_byte(f, 5); put_int(f, x); put_int(f, y);
}

static void scr_text(fakencm *f, int x, int y, const char *s)
{
    int n = (int)strlen(s);
    int i;
    scr_goto(f, x, y);
    put_byte(f, 8); put_int(f, n);
    for (i = 0; i < n; i++) put_byte(f, (unsigned char)s[i]);
}

static void show_menu(fakencm *f)
{
    put_byte(f, 0);
    scr_text(f, 0, 0, "Parsytec Network Configuration Manager");
    scr_text(f, 0, 2, "S: Show NCU status");
    scr_text(f, 0, 3, "Q: Quit");
    scr_text(f, 0, 5, "Enter command:");
    scr_goto(f, 15, 5);
    put_byte(f, 10);
    f->state = S_MENU;
}

/* page 0..3 : NCU page/2, niveau lien (pair) ou reset (impair) */
static void show_page(fakencm *f, int page)
{
    int ncu = page / 2, reset = page & 1;
    int i, k = 0, first = 1;
    char buf[64];
    put_byte(f, 0);
    scr_text(f, 0, 2, "Physical connections of NCU channels");
    if (page == 0 && f->inject == FAKE_INJ_PAGE)
        scr_text(f, 0, 3, "??? 0");
    else {
        /* format du vrai NCM (journal de Duncan, 2026-12-16) */
        sprintf(buf, "N C U  %d   %s board.", ncu, reset ? "reset" : "link");
        scr_text(f, 0, 3, buf);
    }
    for (i = 0; i < f->nconn; i++) {
        const char *sep = "<>";
        if (f->conn[i].ncu != ncu) continue;
        if (ncu == 0 && first) {
            first = 0;
            if (reset && f->inject == FAKE_INJ_RESET) continue;
            if (!reset && f->inject == FAKE_INJ_SENS) sep = "->";
        }
        if (k >= 75) { f->violations++; break; }
        if (ncu == 0 && !reset && !first && k == 0 && f->inject == FAKE_INJ_ERREUR)
            sprintf(buf, "%d == xx", f->conn[i].a);
        else
            sprintf(buf, "%d %s %d", f->conn[i].a, sep, f->conn[i].b);
        scr_text(f, (k % 5) * 16, 5 + k / 5, buf);
        k++;
    }
    if (ncu == 0 && f->inject == FAKE_INJ_PLUS && k < 75) {
        scr_text(f, (k % 5) * 16, 5 + k / 5, "90 <> 91");
        k++;
    }
    if (k == 0) scr_text(f, 0, 5, "No connections.");
    scr_text(f, 0, 20, "Each pair a <> b: channel a of this NCU is");
    scr_text(f, 0, 21, "switched to channel b (see fig. 2.4 for the");
    scr_text(f, 0, 22, "channel numbering of the link board).");
    scr_text(f, 0, 24, "Hit any key");
    f->page = page;
    f->state = S_PAGE;
}

static void rec_key(fakencm *f, long v)
{
    if (f->nkeys < 64) f->keys[f->nkeys] = v;
    f->nkeys++;
}

static void key(fakencm *f, long v)
{
    rec_key(f, v);
    if (v != 13L && v != 'S' && v != 's' && v != 'Q' && v != 'q')
        f->keys_other++;
    if (f->state == S_PAGE && f->page < 3) {
        show_page(f, f->page + 1);
    } else if (v == 'S' || v == 's') {
        show_page(f, 0);
    } else if (v == 'Q' || v == 'q') {
        f->q_seen++;
        put_byte(f, 15);
        f->interactive = 0;
        f->state = S_OPEN;
    } else show_menu(f);
}

static long decode(const unsigned char *b)
{
    unsigned long u = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
      | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
    if (u & 0x80000000UL) return -(long)((~u) & 0x7FFFFFFFUL) - 1L;
    return (long)u;
}

static void word(fakencm *f, long v)
{
    switch (f->state) {
    case S_OPEN:
        if (v == 0x54494E49L) {
            push_word(f, f->version_major);
            push_word(f, f->version_minor);
            f->state = S_CMD;
        } else if (v == 13L) {
            f->interactive = 1;
            rec_key(f, v);
            show_menu(f);
        } else f->violations++;
        break;
    case S_MENU:
    case S_PAGE:
        key(f, v);
        break;
    case S_CMD:
        if (f->nack_code != 0 && v == f->nack_code) {
            push_word(f, -1L);
            break;
        }
        if (v != 11L && v != 14L && v != 17L && v != 99L) {
            f->violations++;
            push_word(f, -1L);
            break;
        }
        push_word(f, 0L);
        if (v == 11L) f->state = S_C_NCU;
        else if (v == 14L) f->reset_seen = 1;
        else if (v == 17L) f->state = S_ALLOC;
        else if (v == 99L) f->closed = 1;
        break;
    case S_C_NCU:
        if (v < 0) f->state = S_CMD;
        else { f->cur_ncu = (int)v; f->state = S_C_A; }
        break;
    case S_C_A:
        f->cur_a = (int)v;
        f->state = S_C_B;
        break;
    case S_C_B:
        if (f->nconn < 256) {
            f->conn[f->nconn].ncu = f->cur_ncu;
            f->conn[f->nconn].a = f->cur_a;
            f->conn[f->nconn].b = (int)v;
            f->nconn++;
        } else f->violations++;
        f->state = S_C_NCU;
        break;
    case S_ALLOC:
        if (v < 0) f->state = S_CMD;
        else if (f->nalloc < 64) f->alloc[f->nalloc++] = (int)v;
        else f->violations++;
        break;
    }
}

void fakencm_feed(fakencm *f, const unsigned char *b, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (f->silent) return;
        f->wbuf[f->wlen++] = b[i];
        f->nbytes++;
        if (f->wlen == 4) {
            f->wlen = 0;
            word(f, decode(f->wbuf));
        }
        if (f->mute_after >= 0 && f->nbytes >= f->mute_after) {
            f->silent = 1;
            f->qpos = f->qlen = 0;
        }
    }
}

int fakencm_take(fakencm *f, unsigned char *b, int n)
{
    int i;
    if (f->silent || f->qlen - f->qpos < n) return -2;
    for (i = 0; i < n; i++) b[i] = f->q[f->qpos++];
    if (f->qpos == f->qlen) f->qpos = f->qlen = 0;
    return 0;
}

void fakencm_seed(fakencm *f, const ncm_conn *c, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (f->nconn < 256) f->conn[f->nconn++] = c[i];
        else f->violations++;
    }
}

int fakencm_clean(const fakencm *f)
{
    return f->violations == 0 && f->state == S_CMD && f->wlen == 0
        && f->qpos == f->qlen;
}
