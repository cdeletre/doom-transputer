/* Decodeur du flux d'ecran SS (guide TDS d'INMOS, annexe C.2) : voir tt.h.
 * Licence MIT (voir LICENSE). C89 strict. */
#include <stdio.h>
#include "tt.h"

#define TT_MAX_TAG 25
#define TT_STR_MAX 65535L

void tt_init(tt_dec *d)
{
    d->state = 0;
    d->tag = 0;
    d->nbuf = 0;
    d->left = 0;
    d->unknown = 0;
    d->bad = 0;
}

/* Nombre d'octets d'arguments fixes du tag. */
static int arg_len(int tag)
{
    switch (tag) {
    case 5: return 8;
    case 8: case 19: case 25: return 4;
    case 6: case 18: return 1;
    default: return 0;
    }
}

/* INT32 petit-boutiste, complement a deux, sans depasser un long de 32 bits. */
static long int32_at(const unsigned char *p)
{
    unsigned long u = (unsigned long)p[0] | ((unsigned long)p[1] << 8)
                    | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
    if (u & 0x80000000UL)
        return -(long)(0x7FFFFFFFUL - (u & 0x7FFFFFFFUL)) - 1L;
    return (long)u;
}

static int clamp(long n)
{
    return n < -10000L ? -10000 : (n > 10000L ? 10000 : (int)n);
}

/* Action d'un tag sans argument. */
static int simple(tt_dec *d, vscr *v, int tag)
{
    (void)d;
    switch (tag) {
    case 0: vs_init(v); break;
    case 1: vs_move(v, 0, -1); break;
    case 2: vs_move(v, 0, 1); break;
    case 3: vs_move(v, -1, 0); break;
    case 4: vs_move(v, 1, 0); break;
    case 7: vs_del_char(v); break;
    case 9: vs_clear_eol(v); break;
    case 10: vs_clear_eos(v); break;
    case 11: vs_ins_line(v); break;
    case 12: vs_del_line(v); break;
    case 13: return TT_BEEP;
    case 15: return TT_TERM;
    default: break; /* 14, 16, 17, 20-24 : ignores */
    }
    return TT_NONE;
}

/* Arguments complets. */
static void complete(tt_dec *d, vscr *v)
{
    char s[16];
    int i;
    long n;
    switch (d->tag) {
    case 5:
        vs_goto(v, clamp(int32_at(d->buf)), clamp(int32_at(d->buf + 4)));
        break;
    case 6: vs_ins_char(v, d->buf[0]); break;
    case 18: vs_put(v, d->buf[0]); break;
    case 19:
        sprintf(s, "%ld", int32_at(d->buf));
        for (i = 0; s[i] != '\0'; i++) vs_put(v, (unsigned char)s[i]);
        break;
    case 8:
        n = int32_at(d->buf);
        if (n < 0 || n > TT_STR_MAX) {
            d->bad++;
        } else if (n > 0) {
            d->state = 2;
            d->left = n;
        }
        break;
    default: break; /* 25 : lu puis ignore */
    }
}

int tt_byte(tt_dec *d, vscr *v, unsigned char b)
{
    if (d->state == 2) {
        vs_put(v, b);
        if (--d->left <= 0) d->state = 0;
        return TT_NONE;
    }
    if (d->state == 1) {
        d->buf[d->nbuf++] = b;
        if (--d->left <= 0) {
            d->state = 0;
            complete(d, v);
        }
        return TT_NONE;
    }
    if (b > TT_MAX_TAG) {
        d->unknown++;
        return TT_NONE;
    }
    d->tag = b;
    if (arg_len(b) > 0) {
        d->state = 1;
        d->nbuf = 0;
        d->left = arg_len(b);
        return TT_NONE;
    }
    return simple(d, v, b);
}
