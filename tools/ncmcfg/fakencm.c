/* Faux NCM 3.0 : protocole du manuel p. 71-73, cote NCM. */
#include <string.h>
#include "fakencm.h"

enum { S_OPEN, S_CMD, S_C_NCU, S_C_A, S_C_B, S_ALLOC };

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
        } else f->violations++;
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

int fakencm_clean(const fakencm *f)
{
    return f->violations == 0 && f->state == S_CMD && f->wlen == 0
        && f->qpos == f->qlen;
}
