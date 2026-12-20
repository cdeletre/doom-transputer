/* Ponts entre le NCU pair et le NCU impair (voir pont.h).
 * Licence MIT (voir LICENSE). */
#include <stdio.h>
#include <string.h>
#include "chan.h"
#include "pont.h"

static void msg(char *err, int errlen, const char *s)
{
    int k;
    if (err == NULL || errlen <= 0) return;
    k = (int)strlen(s);
    if (k > errlen - 1) k = errlen - 1;
    memcpy(err, s, (size_t)k);
    err[k] = '\0';
}

/* Nombre decimal en *s ; avance *s. 0 / -1 (pas de chiffre). */
static int nombre(const char **s, int *v)
{
    const char *t = *s;
    int x = 0;
    if (*t < '0' || *t > '9') return -1;
    while (*t >= '0' && *t <= '9') {
        if (x < 1000) x = x * 10 + (*t - '0');
        t++;
    }
    *s = t;
    *v = x;
    return 0;
}

/* "a" ou "a-b" : 0 / -1. */
static int plage(const char **s, int *a, int *b)
{
    if (nombre(s, a) != 0) return -1;
    *b = *a;
    if (**s == '-') {
        (*s)++;
        if (nombre(s, b) != 0) return -1;
    }
    return 0;
}

/* Canal utilisable comme bout de pont sur ce NCU : 0 ; sinon -1 et err. */
static int canal_ok(int ncu, int c, char *err, int errlen)
{
    char m[120];
    int proc, lien;
    if (c < 0 || c > 95) {
        sprintf(m, "pont : canal %d du NCU %d hors de 0..95", c, ncu);
        msg(err, errlen, m);
        return -1;
    }
    if (chan_inv(ncu, c, &proc, &lien) == 0 && proc >= 0 && proc <= 31) {
        sprintf(m, "pont : canal %d du NCU %d = lien %d du processeur %d",
                c, ncu, lien, proc);
        msg(err, errlen, m);
        return -1;
    }
    return 0;
}

int pont_parse(const char *s, pont_set *p, char *err, int errlen)
{
    char m[120];
    const char *t = s;
    int i, j;

    p->n = 0;
    if (s == NULL || *s == '\0') {
        msg(err, errlen, "pont : liste vide");
        return -1;
    }
    for (;;) {
        int e1, e2, o1, o2, ne, no, k;
        if (plage(&t, &e1, &e2) != 0) goto syntaxe;
        o1 = e1; o2 = e2;
        if (*t == ':') {
            t++;
            if (plage(&t, &o1, &o2) != 0) goto syntaxe;
        }
        if (*t != ',' && *t != '\0') goto syntaxe;
        ne = e2 >= e1 ? e2 - e1 + 1 : e1 - e2 + 1;
        no = o2 >= o1 ? o2 - o1 + 1 : o1 - o2 + 1;
        if (ne != no) {
            sprintf(m, "pont : longueurs differentes (%d-%d : %d-%d)",
                    e1, e2, o1, o2);
            msg(err, errlen, m);
            return -1;
        }
        for (k = 0; k < ne; k++) {
            int e = e2 >= e1 ? e1 + k : e1 - k;
            int o = o2 >= o1 ? o1 + k : o1 - k;
            if (p->n >= PONT_MAX) {
                sprintf(m, "pont : plus de %d ponts", PONT_MAX);
                msg(err, errlen, m);
                return -1;
            }
            if (canal_ok(0, e, err, errlen) != 0
                || canal_ok(1, o, err, errlen) != 0) return -1;
            p->e[p->n] = e;
            p->o[p->n] = o;
            p->n++;
        }
        if (*t == '\0') break;
        t++;                            /* ',' */
    }
    for (i = 0; i < p->n; i++)
        for (j = 0; j < i; j++)
            if (p->e[i] == p->e[j] || p->o[i] == p->o[j]) {
                if (p->e[i] == p->e[j])
                    sprintf(m, "pont : canal %d du NCU 0 pris deux fois",
                            p->e[i]);
                else
                    sprintf(m, "pont : canal %d du NCU 1 pris deux fois",
                            p->o[i]);
                msg(err, errlen, m);
                return -1;
            }
    return 0;
syntaxe:
    sprintf(m, "pont : syntaxe (attendu par ex. 88-95 ou 88-95:95-88) : ");
    msg(err, errlen, m);
    if (err != NULL && errlen > 0) {
        int k = (int)strlen(err), l = (int)strlen(s);
        if (l > errlen - 1 - k) l = errlen - 1 - k;
        if (l > 0) {
            memcpy(err + k, s, (size_t)l);
            err[k + l] = '\0';
        }
    }
    return -1;
}

void pont_texte(const pont_set *p, char *buf)
{
    int i;
    buf[0] = '\0';
    for (i = 0; p != NULL && i < p->n; i++)
        sprintf(buf + strlen(buf), "%s%d:%d", i ? "," : "", p->e[i], p->o[i]);
}

int pont_de(const pont_set *p, int ncu, int chan)
{
    int i;
    for (i = 0; p != NULL && i < p->n; i++)
        if ((ncu == 0 && p->e[i] == chan) || (ncu == 1 && p->o[i] == chan))
            return i;
    return -1;
}
