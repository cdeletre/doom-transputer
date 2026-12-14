/* Protocole non interactif du NCM (manuel MultiCluster-2, p. 71-73). */
#include <stddef.h>
#include "ncm.h"

#define NCM_MAGIC 0x54494E49UL  /* "INIT" ; p. 71 */

static long g_timeout = 5000L;  /* ms ; defaut 5 s (choix de conception) */

/* Serialise un mot de 32 bits, petit-boutiste, sans hypothese sur sizeof(long). */
int ncm_send_word(ncm_link *l, long v)
{
    unsigned char b[4];
    unsigned long u = (unsigned long)v;  /* modulo 2^N : complement a deux */
    b[0] = (unsigned char)(u & 0xFFUL);
    b[1] = (unsigned char)((u >> 8) & 0xFFUL);
    b[2] = (unsigned char)((u >> 16) & 0xFFUL);
    b[3] = (unsigned char)((u >> 24) & 0xFFUL);
    return l->out(l, b, 4) == 0 ? NCM_OK : NCM_EIO;
}

static int get_word(ncm_link *l, long *v)
{
    unsigned char b[4];
    unsigned long u;
    int r = l->in(l, b, 4, g_timeout);
    if (r == -2) return NCM_ETIMEOUT;
    if (r != 0) return NCM_EIO;
    u = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
      | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
    if (u & 0x80000000UL)
        *v = -(long)((~u) & 0x7FFFFFFFUL) - 1L;
    else
        *v = (long)u;
    return NCM_OK;
}

/* Envoie un code de commande et lit l'ack ; NCM_ENACK si ack < 0. */
static int command(ncm_link *l, long code, long *ack)
{
    int rc = ncm_send_word(l, code);
    if (rc != NCM_OK) return rc;
    rc = get_word(l, ack);
    if (rc != NCM_OK) return rc;
    return *ack < 0 ? NCM_ENACK : NCM_OK;
}

int ncm_open(ncm_link *l, long timeout_ms, long *major, long *minor)
{
    long x, y;
    int rc;
    g_timeout = timeout_ms;
    rc = ncm_send_word(l, (long)NCM_MAGIC);
    if (rc != NCM_OK) return rc;
    rc = get_word(l, &x);
    if (rc != NCM_OK) return rc;
    rc = get_word(l, &y);
    if (rc != NCM_OK) return rc;
    if (major != NULL) *major = x;
    if (minor != NULL) *minor = y;
    return NCM_OK;
}

int ncm_close(ncm_link *l)
{
    long ack;
    int rc = command(l, 99L, &ack);
    if (rc != NCM_OK) return rc;
    return ack == 0 ? NCM_OK : NCM_ENACK;
}

int ncm_reset_all(ncm_link *l)
{
    long ack;
    return command(l, 14L, &ack);
}

int ncm_connect(ncm_link *l, const ncm_conn *c, int n)
{
    long ack;
    int i, rc;
    if (n <= 0) return NCM_OK;
    rc = command(l, 11L, &ack);
    if (rc != NCM_OK) return rc;
    rc = ncm_send_word(l, (long)c[0].ncu);
    for (i = 0; rc == NCM_OK && i < n; i++) {
        rc = ncm_send_word(l, (long)c[i].a);
        if (rc == NCM_OK) rc = ncm_send_word(l, (long)c[i].b);
        if (rc == NCM_OK)
            rc = ncm_send_word(l, i + 1 < n ? (long)c[i + 1].ncu : -1L);
    }
    return rc;
}

int ncm_alloc(ncm_link *l, const int *procs, int n)
{
    long ack;
    int i, rc = command(l, 17L, &ack);
    for (i = 0; rc == NCM_OK && i < n; i++)
        rc = ncm_send_word(l, (long)procs[i]);
    if (rc == NCM_OK) rc = ncm_send_word(l, -1L);
    return rc;
}

const char *ncm_strerror(int rc)
{
    switch (rc) {
    case NCM_OK:       return "ok";
    case NCM_ETIMEOUT: return "pas de reponse du NCM";
    case NCM_ENACK:    return "commande refusee par le NCM";
    case NCM_EIO:      return "erreur d'entree-sortie sur le lien";
    }
    return "erreur inconnue";
}
