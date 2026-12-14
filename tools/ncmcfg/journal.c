/* Journal du trafic du lien : lignes "ms > mot" (envoi) et "ms < octets"
 * (reception, 16 octets au plus par ligne).
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <time.h>
#ifdef __DOS__
#include <dos.h>
#endif
#include "journal.h"

#define JN_LINE 16

static ncm_link *g_inner;
static FILE *g_fp;
static clock_t g_t0;
static unsigned char g_pend[JN_LINE];
static int g_npend;

/* Apres un envoi : fflush, puis sous DOS validation du fichier sur le disque
 * (int 21h AH=68h, BX = handle) : la taille du fichier n'est ecrite dans le
 * repertoire qu'a la fermeture ou a la validation. */
static void jn_sync(void)
{
    fflush(g_fp);
#ifdef __DOS__
    {
        union REGS r;
        r.h.ah = 0x68;
        r.x.bx = (unsigned)fileno(g_fp);
        intdos(&r, &r);
    }
#endif
}

static long now_ms(void)
{
    return (long)(((double)(clock() - g_t0)) * 1000.0 / (double)CLOCKS_PER_SEC);
}

static void flush_pending(void)
{
    int i;
    if (!g_fp || g_npend == 0) return;
    fprintf(g_fp, "%ld <", now_ms());
    for (i = 0; i < g_npend; i++) fprintf(g_fp, " %02X", (unsigned)g_pend[i]);
    fputc('\n', g_fp);
    fflush(g_fp);       /* survit a un blocage ou a un reboot */
    g_npend = 0;
}

int jn_open(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    if (g_fp) fclose(g_fp);
    g_fp = f;
    g_t0 = clock();
    g_npend = 0;
    return 0;
}

static int jn_out(ncm_link *l, const unsigned char *b, int n)
{
    int i;
    (void)l;
    if (g_fp) {
        flush_pending();
        if (n == 4) {
            unsigned long u = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
                | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
            long v = (long)(u & 0x7FFFFFFFUL);
            if (u & 0x80000000UL) v = v - 2147483647L - 1L;
            fprintf(g_fp, "%ld > %ld\n", now_ms(), v);
        } else {
            fprintf(g_fp, "%ld > x", now_ms());
            for (i = 0; i < n; i++) fprintf(g_fp, " %02X", (unsigned)b[i]);
            fputc('\n', g_fp);
        }
        jn_sync();
    }
    return g_inner->out(g_inner, b, n);
}

static int jn_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    int r, i;
    (void)l;
    r = g_inner->in(g_inner, b, n, timeout_ms);
    if (r == 0 && g_fp) {
        for (i = 0; i < n; i++) {
            g_pend[g_npend++] = b[i];
            if (g_npend == JN_LINE) flush_pending();
        }
    }
    return r;
}

void jn_wrap(ncm_link *outer, ncm_link *inner)
{
    g_inner = inner;
    outer->out = jn_out;
    outer->in = jn_in;
    outer->priv = inner->priv;
}

void jn_close(void)
{
    if (!g_fp) return;
    flush_pending();
    fclose(g_fp);
    g_fp = NULL;
}
