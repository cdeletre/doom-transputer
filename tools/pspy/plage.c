/* pspy /t : test d'une plage d'adresses : voir plage.h.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "linkio.h"
#include "inmos.h"
#include "checklib.h"
#include "cklib.h"
#include "parsytec.h"
#include "plage.h"

#define MOTIF 0x5A5A5A5AUL
#define MULT  0x9E3779B1UL            /* impair : bijectif modulo 2^32 */
#define M32   0xFFFFFFFFUL
#define POINT 0x10000UL                 /* un point par 64 Ko */

static int hexa(const char *s, unsigned long *v)
{
    unsigned long r = 0;
    int n = 0;
    if (*s == '#' || *s == '$') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    for (; *s; s++, n++) {
        int c = *s, d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return -1;
        if (n == 8) return -1;          /* plus de 32 bits */
        r = (r << 4) | (unsigned long)d;
    }
    if (n == 0) return -1;
    *v = r;
    return 0;
}

int pt_args(const char *adr, const char *taille, unsigned long *a,
            unsigned long *t, char *err)
{
    unsigned long va, vt;
    if (hexa(adr, &va) != 0 || hexa(taille, &vt) != 0) {
        sprintf(err, "adresse ou taille hexadecimale invalide");
        return -1;
    }
    if ((va & 3) || (vt & 3) || vt == 0) {
        sprintf(err, "adresse et taille : multiples de 4, taille non nulle");
        return -1;
    }
    if (va < PT_BAS || va > M32) {
        sprintf(err, "plage avant %08lX (registres, liens, en-tete de pspy)",
                PT_BAS);
        return -1;
    }
    if (vt - 4 > M32 - va) {
        sprintf(err, "plage au-dela de FFFFFFFF");
        return -1;
    }
    *a = va;
    *t = vt;
    return 0;
}

unsigned long pt_motif(unsigned long a, int passe)
{
    unsigned long v = ((a * MULT) ^ MOTIF) & M32;
    return passe ? v ^ M32 : v;
}

unsigned long pt_repli(unsigned long v, unsigned long y, unsigned long a,
                       unsigned long t, int passe)
{
    int b;
    for (b = 2; b < 32; b++) {
        unsigned long z = (y ^ (1UL << b)) & M32;
        if (z >= a && z - a < t && pt_motif(z, passe) == v) return z;
    }
    return 0;
}

static int mot(unsigned char *b, unsigned long v)
{
    int k;
    for (k = 0; k < 4; k++) b[k] = (unsigned char)((v >> (8 * k)) & 0xFF);
    return 4;
}

int pt_paquet_lire(unsigned long a, int n, unsigned char *buf)
{
    int k, l = 0;
    buf[l++] = 0;                                   /* poke en-tete */
    l += mot(buf + l, PT_TETE);
    l += mot(buf + l, (PT_MARQUE << 16) | (unsigned long)(2 + 4 * n));
    buf[l++] = 1;                                   /* peek en-tete */
    l += mot(buf + l, PT_TETE);
    for (k = 0; k < n; k++) {
        buf[l++] = 1;
        l += mot(buf + l, a + 4UL * (unsigned long)k);
    }
    return l;
}

int pt_paquet_ecrire(unsigned long a, int passe, int n, unsigned char *buf)
{
    int k, l = 0;
    for (k = 0; k < n; k++) {
        unsigned long x = a + 4UL * (unsigned long)k;
        buf[l++] = 0;
        l += mot(buf + l, x);
        l += mot(buf + l, pt_motif(x, passe));
    }
    return l;
}

int pt_reponse(const unsigned char *b, unsigned len, int n, unsigned long *v)
{
    int k;
    if (len != (unsigned)(2 + 4 * n)) return -1;
    if (b[0] != (PT_MARQUE & 0xFF) || b[1] != (PT_MARQUE >> 8)) return -1;
    for (k = 0; k < n; k++) {
        const unsigned char *m = b + 2 + 4 * k;
        v[k] = (unsigned long)m[0] | ((unsigned long)m[1] << 8)
             | ((unsigned long)m[2] << 16) | ((unsigned long)m[3] << 24);
    }
    return 0;
}

static FILE *jr;

static void ligne(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    if (jr != NULL) {
        va_start(ap, fmt);
        vfprintf(jr, fmt, ap);
        va_end(ap);
        fflush(jr);
    }
}

/* Lit n mots a partir de x. 0, ou -1 (pas de reponse, reponse fausse). */
static int lire(LINK l, unsigned long x, int n, unsigned long *v)
{
    unsigned char b[PT_PAQUET_MAX];
    unsigned len = 0;
    int k = pt_paquet_lire(x, n, b);
    if (!sendiserver(l, (unsigned)k, b)) return -1;
    if (!getiserver(l, &len, b, sizeof b)) return -1;
    return pt_reponse(b, len, n, v);
}

static void points(unsigned long *fait, unsigned long pas)
{
    unsigned long avant = *fait / POINT;
    *fait += pas;
    while (avant++ < *fait / POINT) fputc('.', stderr);
}

int pt_teste(LINK l, struct tpstats *p, unsigned long a, unsigned long t,
             FILE *journal)
{
    unsigned char b[PT_PAQUET_MAX];
    unsigned long v[PT_LOT], mots = t / 4, faux = 0, bits = 0, fait = 0;
    unsigned long replis = 0;
    unsigned long x, reste;
    int passe, k, n, rc = 0;

    jr = journal;
    ligne("# memoire : noeud %d, %08lX a %08lX (%lu Ko), 2 passes\n",
          p->tpid, a, a + (t - 4), (t + 1023) / 1024);
    fflush(stdout);
    if (p->routelen <= 0 || p->parent == NULL
        || !tryroute(l, p, TAG_HALT) || !pa_brut(l, p->parent, p->route)) {
        ligne("# memoire : echec de l'arret du noeud %d\n", p->tpid);
        return 2;
    }
    if (lire(l, a, 1, v) != 0) {            /* presence, avant d'ecrire */
        ligne("# memoire : pas de reponse a la lecture de %08lX "
              "(bus bloque ? carte absente ?)\n", a);
        rc = 2;
    }
    for (passe = 0; passe < 2 && rc != 2; passe++) {
        for (x = a, reste = mots; reste > 0; x += 4UL * (unsigned long)n, reste -= (unsigned long)n) {
            n = reste > PT_LOT_EC ? PT_LOT_EC : (int)reste;
            k = pt_paquet_ecrire(x, passe, n, b);
            if (!sendiserver(l, (unsigned)k, b)) {
                ligne("# memoire : ecriture bloquee vers le noeud %d, paquet "
                      "de %08lX a %08lX (bus bloque ?)\n", p->tpid, x,
                      x + 4UL * (unsigned long)(n - 1));
                rc = 2;
                break;
            }
            points(&fait, 4UL * (unsigned long)n);
        }
        for (x = a, reste = mots; reste > 0 && rc != 2; x += 4UL * (unsigned long)n, reste -= (unsigned long)n) {
            n = reste > PT_LOT ? PT_LOT : (int)reste;
            if (lire(l, x, n, v) != 0) {
                ligne("# memoire : pas de reponse a la lecture de %08lX "
                      "(bus bloque ?)\n", x);
                rc = 2;
                break;
            }
            for (k = 0; k < n; k++) {
                unsigned long y = x + 4UL * (unsigned long)k;
                unsigned long e = pt_motif(y, passe), z;
                if (v[k] == e) continue;
                faux++;
                bits |= (v[k] ^ e) & M32;
                z = pt_repli(v[k], y, a, t, passe);
                if (z != 0) replis++;
                if (faux > PT_FAUX_MAX) continue;
                if (z != 0)
                    ligne("# memoire faux : %08lX lu %08lX attendu %08lX "
                          "(passe %d) : valeur ecrite en %08lX, repliement ?\n",
                          y, v[k], e, passe + 1, z);
                else
                    ligne("# memoire faux : %08lX lu %08lX attendu %08lX "
                          "(passe %d) : bits faux %08lX\n",
                          y, v[k], e, passe + 1, (v[k] ^ e) & M32);
            }
            points(&fait, 4UL * (unsigned long)n);
        }
    }
    fputc('\n', stderr);
    if (faux > PT_FAUX_MAX)
        ligne("# memoire : %lu autres mots faux non affiches\n",
              faux - PT_FAUX_MAX);
    if (rc == 2)
        ligne("# memoire : test interrompu, %lu lectures fausses avant\n", faux);
    else if (faux == 0)
        ligne("# memoire : bon (%lu mots, 2 passes)\n", mots);
    else {
        ligne("# memoire : %lu lectures fausses sur %lu (%lu mots, 2 passes), "
              "bits faux %08lX\n", faux, 2 * mots, mots, bits);
        if (replis > 0)
            ligne("# memoire : dont %lu repliements (la memoire reelle est "
                  "plus petite que la plage ?)\n", replis);
        rc = 1;
    }
    ligne("# memoire : noeud %d arrete ; relancer pspy /r /pa avant tout "
          "autre essai\n", p->tpid);
    return rc;
}
