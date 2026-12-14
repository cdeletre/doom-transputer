/* Lien de rejeu : relit un journal ecrit par journal.c. in() rend les
 * octets des lignes "<" jusqu'a la prochaine ligne ">" ; out() compare au
 * mot de la ligne ">" suivante.
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "replay.h"

typedef struct {
    int dir;            /* '<' ou '>' */
    int line;           /* numero de ligne dans le fichier */
    long off, len;      /* octets dans g_data */
} rp_ev;

static rp_ev *g_ev;
static int g_nev, g_cur;
static long g_pos;      /* octets deja rendus dans l'evenement courant */
static unsigned char *g_data;
static long g_ndata;
static int g_lastline;
static char g_msg[64];

static void seterr(char *err, int errlen, const char *fmt, int line)
{
    if (err && errlen > 0) {
        char tmp[100];
        sprintf(tmp, fmt, line);
        strncpy(err, tmp, (size_t)(errlen - 1));
        err[errlen - 1] = '\0';
    }
}

static void diverge(void)
{
    int line = g_cur < g_nev ? g_ev[g_cur].line : g_lastline + 1;
    sprintf(g_msg, "divergence avec le journal (ligne %d)", line);
}

const char *replay_error(void)
{
    return g_msg;
}

static int rp_out(ncm_link *l, const unsigned char *b, int n)
{
    (void)l;
    if (g_cur >= g_nev || g_ev[g_cur].dir != '>'
        || g_ev[g_cur].len != (long)n
        || memcmp(g_data + g_ev[g_cur].off, b, (size_t)n) != 0) {
        diverge();
        return -1;
    }
    g_cur++;
    g_pos = 0;
    return 0;
}

static int rp_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    long avail = 0;
    int i;
    long pos;
    (void)l; (void)timeout_ms;
    for (i = g_cur, pos = g_pos; i < g_nev && g_ev[i].dir == '<'; i++, pos = 0)
        avail += g_ev[i].len - pos;
    if (avail < (long)n) return -2;
    while (n > 0) {
        long k = g_ev[g_cur].len - g_pos;
        if (k > (long)n) k = n;
        memcpy(b, g_data + g_ev[g_cur].off + g_pos, (size_t)k);
        b += k;
        n -= (int)k;
        g_pos += k;
        if (g_pos >= g_ev[g_cur].len) { g_cur++; g_pos = 0; }
    }
    return 0;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* analyse une ligne ; 0 ok, -1 mal formee. Ajoute un evenement. */
static int parse_line(const char *s, int lineno, long cap)
{
    char *end;
    int dir;
    rp_ev *e;
    long v;
    (void)strtol(s, &end, 10);
    if (end == s) return -1;
    s = end;
    while (*s == ' ') s++;
    dir = *s;
    if (dir != '<' && dir != '>') return -1;
    s++;
    while (*s == ' ') s++;
    e = &g_ev[g_nev];
    e->dir = dir;
    e->line = lineno;
    e->off = g_ndata;
    e->len = 0;
    if (dir == '>' && *s != 'x') {
        unsigned long u;
        v = strtol(s, &end, 10);
        if (end == s || *end != '\0') return -1;
        u = (unsigned long)v;
        if (g_ndata + 4 > cap) return -1;
        g_data[g_ndata++] = (unsigned char)(u & 0xFF);
        g_data[g_ndata++] = (unsigned char)((u >> 8) & 0xFF);
        g_data[g_ndata++] = (unsigned char)((u >> 16) & 0xFF);
        g_data[g_ndata++] = (unsigned char)((u >> 24) & 0xFF);
        e->len = 4;
    } else {
        if (dir == '>') s++;
        for (;;) {
            int h, lo;
            while (*s == ' ') s++;
            if (*s == '\0') break;
            h = hexval((unsigned char)s[0]);
            lo = h < 0 ? -1 : hexval((unsigned char)s[1]);
            if (lo < 0) return -1;
            if (g_ndata + 1 > cap) return -1;
            g_data[g_ndata++] = (unsigned char)(h * 16 + lo);
            e->len++;
            s += 2;
        }
    }
    g_nev++;
    return 0;
}

int replay_open(ncm_link *l, const char *path, char *err, int errlen)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int lineno = 0, nl = 0;
    long cap;
    int c, bad = 0;

    if (!f) {
        if (err && errlen > 0) {
            strncpy(err, "journal illisible", (size_t)(errlen - 1));
            err[errlen - 1] = '\0';
        }
        return -1;
    }
    while ((c = fgetc(f)) != EOF) if (c == '\n') nl++;
    rewind(f);
    nl += 1;
    free(g_ev); free(g_data);
    cap = (long)nl * 256 + 16;
    g_ev = (rp_ev *)malloc((size_t)nl * sizeof(rp_ev));
    g_data = (unsigned char *)malloc((size_t)cap);
    g_nev = g_cur = 0;
    g_pos = g_ndata = 0;
    g_lastline = 0;
    g_msg[0] = '\0';
    if (!g_ev || !g_data) { fclose(f); seterr(err, errlen, "memoire insuffisante (%d)", nl); return -1; }
    while (fgets(line, (int)sizeof line, f)) {
        char *p;
        lineno++;
        g_lastline = lineno;
        for (p = line; *p; p++) if (*p == '\r' || *p == '\n') *p = '\0';
        for (p = line; *p == ' '; p++) ;
        if (*p == '\0') continue;
        if (parse_line(line, lineno, cap) != 0) { bad = 1; break; }
    }
    fclose(f);
    if (bad) {
        seterr(err, errlen, "journal mal forme (ligne %d)", lineno);
        return -1;
    }
    l->out = rp_out;
    l->in = rp_in;
    l->priv = NULL;
    return 0;
}
