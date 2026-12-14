/* Tests du relais charge sur le transputer de la carte hote (relay.c).
 * Un mini-emulateur de transputer 32 bits demarre le paquet comme le vrai
 * processeur apres un reset (BootFromROM bas) :
 *   - le premier octet n (> 1) est la longueur, le code est charge a MemStart ;
 *   - Iptr = MemStart, Wptr = premier mot libre apres le code, priorite basse
 *     (annexe du jeu d'instructions, transputer.net/iset/appendix).
 * L'emulateur ne connait que les instructions dont le relais a besoin, ecrit
 * les mots de descripteur (Wptr-1, Wptr-2) et les mots des liens comme le
 * vrai processeur, et refuse toute ecriture dans le code. */
#include <string.h>
#include "../relay.h"
#include "test_main.h"

#define MOSTNEG 0x80000000UL
#define MEMSZ   4096
#define MASK    0xFFFFFFFFUL
#define NOTPROC MOSTNEG

typedef struct {
    unsigned char mem[MEMSZ];     /* adresses MOSTNEG .. MOSTNEG+MEMSZ */
    unsigned long code_lo, code_hi;
    unsigned long iptr, wptr, a, b, c, oreg;
    unsigned long lf, lb;         /* file basse priorite (avant, arriere) */
    unsigned long hf;
    int running;                  /* un processus est-il en cours */
    /* liens : entree n = file d'octets venant de l'exterieur */
    unsigned char inq[4][64]; int inlen[4], inpos[4];
    unsigned long inw[4], inptr[4]; long incnt[4];  /* processus en attente */
    unsigned char outq[4][64]; int outlen[4];
    int bad;                      /* instruction inconnue, acces hors memoire, code ecrase */
    int nproc;                    /* processus crees par startp */
} tp;

static unsigned char *at(tp *t, unsigned long addr)
{
    unsigned long off = (addr - MOSTNEG) & MASK;
    if (off >= MEMSZ) { t->bad = 1; return &t->mem[0]; }
    return &t->mem[off];
}

static unsigned long rd(tp *t, unsigned long addr)
{
    unsigned char *p;
    if (addr & 3UL) { t->bad = 1; return 0; }
    p = at(t, addr);
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
         | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static void wr(tp *t, unsigned long addr, unsigned long v)
{
    unsigned char *p;
    if (addr & 3UL) { t->bad = 1; return; }
    if (addr + 3UL >= t->code_lo && addr < t->code_hi) { t->bad = 1; return; }
    p = at(t, addr);
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

static void wrb(tp *t, unsigned long addr, unsigned char v)
{
    if (addr >= t->code_lo && addr < t->code_hi) { t->bad = 1; return; }
    *at(t, addr) = v;
}

static void push(tp *t, unsigned long v) { t->c = t->b; t->b = t->a; t->a = v & MASK; }
static void pop(tp *t) { t->a = t->b; t->b = t->c; }

/* ajoute le processus (Wptr w, Iptr sauve en w-4) a la file basse */
static void enqueue(tp *t, unsigned long w)
{
    if (t->lf == NOTPROC) t->lf = w;
    else wr(t, t->lb - 8, w);     /* mot "lien" (Wptr-2) du dernier */
    t->lb = w;
}

/* desordonnance le processus courant (Iptr deja a jour) */
static void deschedule(tp *t)
{
    wr(t, t->wptr - 4, t->iptr);  /* Wptr-1 = Iptr */
    t->running = 0;
}

static void schedule(tp *t)
{
    if (t->running || t->lf == NOTPROC) return;
    t->wptr = t->lf;
    t->iptr = rd(t, t->wptr - 4);
    if (t->lf == t->lb) t->lf = NOTPROC;
    else t->lf = rd(t, t->lf - 8);
    t->running = 1;
}

/* termine les entrees en attente pour lesquelles des octets sont arrives */
static void links(tp *t)
{
    int n;
    for (n = 0; n < 4; n++) {
        while (t->inw[n] != 0 && t->incnt[n] > 0 && t->inpos[n] < t->inlen[n]) {
            wrb(t, t->inptr[n]++, t->inq[n][t->inpos[n]++]);
            if (--t->incnt[n] == 0) {
                wr(t, MOSTNEG + 16UL + 4UL * (unsigned long)n, NOTPROC);
                enqueue(t, t->inw[n]);
                t->inw[n] = 0;
            }
        }
    }
}

/* canal de lien : 0..3 sortie, 4..7 entree ; -1 si autre adresse */
static int chan(unsigned long addr)
{
    unsigned long off = (addr - MOSTNEG) & MASK;
    if (off % 4 != 0 || off >= 32) return -1;
    return (int)(off / 4);
}

static void op(tp *t, unsigned long o)
{
    unsigned long cnt, ch, ptr, i;
    int k;
    switch (o) {
    case 0x42: push(t, MOSTNEG); break;                       /* mint */
    case 0x18: t->hf = t->a; pop(t); break;                   /* sthf */
    case 0x1C: t->lf = t->a; pop(t); break;                   /* stlf */
    case 0x0D:                                                /* startp */
        wr(t, t->a - 4, (t->iptr + t->b) & MASK);
        enqueue(t, t->a);
        t->nproc++;
        break;
    case 0x07: case 0x0B:                                     /* in, out */
        cnt = t->a; ch = t->b; ptr = t->c;
        k = chan(ch);
        if (k < 0 || cnt == 0 || cnt > 16) { t->bad = 1; return; }
        if (rd(t, ch) != NOTPROC) { t->bad = 1; return; }  /* mot de lien non initialise */
        if (o == 0x0B) {
            if (k >= 4) { t->bad = 1; return; }
            for (i = 0; i < cnt; i++)
                t->outq[k][t->outlen[k]++] = *at(t, ptr + i);
            deschedule(t);            /* attend l'acquittement... */
            enqueue(t, t->wptr);      /* ...qui arrive tout de suite */
        } else {
            if (k < 4) { t->bad = 1; return; }
            k -= 4;
            wr(t, ch, t->wptr);       /* le mot du lien garde le processus */
            t->inw[k] = t->wptr; t->inptr[k] = ptr; t->incnt[k] = (long)cnt;
            deschedule(t);
        }
        break;
    default:
        t->bad = 1;
    }
}

/* execute jusqu'a ce qu'aucun processus ne soit pret ; limite de pas */
static void run(tp *t)
{
    long steps = 0;
    for (;;) {
        unsigned char ins;
        unsigned long f, v;
        links(t);
        schedule(t);
        if (!t->running || t->bad || ++steps > 100000L) break;
        ins = *at(t, t->iptr);
        if (t->iptr < t->code_lo || t->iptr >= t->code_hi) { t->bad = 1; break; }
        t->iptr = (t->iptr + 1) & MASK;
        f = (unsigned long)(ins >> 4);
        v = (t->oreg | (unsigned long)(ins & 15)) & MASK;
        if (f == 2) { t->oreg = (v << 4) & MASK; continue; }
        if (f == 6) { t->oreg = ((~v) << 4) & MASK; continue; }
        t->oreg = 0;
        switch (f) {
        case 0x0: t->iptr = (t->iptr + v) & MASK; break;                  /* j */
        case 0x1: push(t, t->wptr + 4 * v); break;                          /* ldlp */
        case 0x4: push(t, v); break;                                        /* ldc */
        case 0x5: t->a = (t->a + 4 * v) & MASK; break;                      /* ldnlp */
        case 0x7: push(t, rd(t, t->wptr + 4 * v)); break;                   /* ldl */
        case 0xB: t->wptr = (t->wptr + 4 * v) & MASK; break;                /* ajw */
        case 0xD: wr(t, t->wptr + 4 * v, t->a); pop(t); break;              /* stl */
        case 0xE: wr(t, t->a + 4 * v, t->b); t->a = t->c; break;            /* stnl */
        case 0xF: op(t, v); break;
        default: t->bad = 1;
        }
        if (steps > 100000L) t->bad = 1;
    }
    if (steps > 100000L) t->bad = 1;
}

/* demarrage : memoire pleine d'ordures, comme apres un reset */
static int boot(tp *t, const unsigned char *pkt, int n, unsigned long memstart)
{
    int i;
    memset(t, 0, sizeof *t);
    for (i = 0; i < MEMSZ; i++) t->mem[i] = (unsigned char)(0xA5 ^ i);
    t->lf = 0x12345678UL; t->hf = 0x9ABCDEF0UL;      /* files non initialisees */
    if (n < 2 || pkt[0] < 2 || pkt[0] != n - 1) return -1;
    for (i = 0; i < pkt[0]; i++) t->mem[memstart - MOSTNEG + (unsigned long)i] = pkt[1 + i];
    t->code_lo = memstart;
    t->code_hi = memstart + pkt[0];
    t->iptr = memstart;
    t->wptr = (memstart + pkt[0] + 3UL) & ~3UL;       /* premier mot libre */
    t->running = 1;
    return 0;
}

static void feed(tp *t, int n, const char *s)
{
    while (*s) t->inq[n][t->inlen[n]++] = (unsigned char)*s++;
}

static int out_is(tp *t, int n, const char *s)
{
    return t->outlen[n] == (int)strlen(s) && memcmp(t->outq[n], s, strlen(s)) == 0;
}

static tp g_t;

static void relais(int link, unsigned long memstart)
{
    unsigned char pkt[RELAY_MAX];
    int n = relay_boot(link, pkt, (int)sizeof pkt), k;
    tp *t = &g_t;
    CHECK(n > 2 && n <= RELAY_MAX);
    if (n <= 2) return;
    CHECK(pkt[0] == n - 1);
    CHECK(boot(t, pkt, n, memstart) == 0);
    run(t);                                   /* demarrage, puis attente */
    CHECK(!t->bad);
    CHECK(t->nproc == 1);                     /* deux processus en tout */
    CHECK(t->inw[0] != 0 && t->inw[link] != 0);
    feed(t, 0, "INIT");                       /* PC -> NCM */
    run(t);
    CHECK(!t->bad);
    CHECK(out_is(t, link, "INIT"));
    CHECK(t->outlen[0] == 0);
    feed(t, link, "3000");                    /* NCM -> PC */
    run(t);
    CHECK(!t->bad);
    CHECK(out_is(t, 0, "3000"));
    feed(t, 0, "ab"); feed(t, link, "xy");    /* les deux sens a la fois */
    run(t);
    CHECK(!t->bad);
    CHECK(out_is(t, link, "INITab"));
    CHECK(out_is(t, 0, "3000xy"));
    for (k = 1; k < 4; k++)                   /* rien sur les autres liens */
        if (k != link) CHECK(t->outlen[k] == 0);
}

void t_relay_liens(void)
{
    relais(1, 0x80000048UL);   /* T4 : MemStart #80000048 (TN34) */
    relais(2, 0x80000048UL);
    relais(3, 0x80000048UL);
    relais(3, 0x80000070UL);   /* T8 : MemStart #80000070 (TN34) */
}

void t_relay_refus(void)
{
    unsigned char pkt[RELAY_MAX];
    CHECK(relay_boot(0, pkt, (int)sizeof pkt) == -1);   /* lien 0 = le PC */
    CHECK(relay_boot(4, pkt, (int)sizeof pkt) == -1);
    CHECK(relay_boot(-1, pkt, (int)sizeof pkt) == -1);
    CHECK(relay_boot(3, pkt, 10) == -1);                /* tampon trop petit */
}

/* le paquet ne depend que du lien : deux octets changent entre -l 1 et -l 3 */
void t_relay_stable(void)
{
    unsigned char p1[RELAY_MAX], p3[RELAY_MAX];
    int n1 = relay_boot(1, p1, (int)sizeof p1);
    int n3 = relay_boot(3, p3, (int)sizeof p3), i, diff = 0;
    CHECK(n1 == n3);
    for (i = 0; i < n1 && i < n3; i++) if (p1[i] != p3[i]) diff++;
    CHECK(diff == 2);
}
