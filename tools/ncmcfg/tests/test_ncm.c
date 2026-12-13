/* Tests du protocole NCM contre le faux NCM. */
#include <string.h>
#include "../fakencm.h"
#include "test_main.h"

void t_proto_open(void)
{
    fakencm f; ncm_link l; long x = 0, y = 9;
    fakencm_init(&f);
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_OK);
    CHECK(x == 3 && y == 0);
}

void t_proto_sequence(void)
{
    fakencm f; ncm_link l; long x, y;
    ncm_conn c[3];
    int p[3];
    c[0].ncu = 0; c[0].a = 1; c[0].b = 2;
    c[1].ncu = 0; c[1].a = 3; c[1].b = 4;
    c[2].ncu = 1; c[2].a = 5; c[2].b = 6;
    p[0] = 0; p[1] = 1; p[2] = 2;
    fakencm_init(&f);
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_OK);
    CHECK(ncm_reset_all(&l) == NCM_OK);
    CHECK(ncm_connect(&l, c, 0) == NCM_OK);
    CHECK(ncm_connect(&l, c, 3) == NCM_OK);
    CHECK(ncm_alloc(&l, p, 3) == NCM_OK);
    CHECK(ncm_close(&l) == NCM_OK);
    CHECK(f.reset_seen == 1);
    CHECK(f.nconn == 3);
    CHECK(f.conn[0].ncu == 0 && f.conn[0].a == 1 && f.conn[0].b == 2);
    CHECK(f.conn[1].ncu == 0 && f.conn[1].a == 3 && f.conn[1].b == 4);
    CHECK(f.conn[2].ncu == 1 && f.conn[2].a == 5 && f.conn[2].b == 6);
    CHECK(f.nalloc == 3 && f.alloc[0] == 0 && f.alloc[1] == 1
          && f.alloc[2] == 2);
    CHECK(f.closed == 1);
}

/* lien qui enregistre le flux brut */
typedef struct { unsigned char buf[64]; int n; } rec;
static int rec_out(ncm_link *l, const unsigned char *b, int n)
{
    rec *r = (rec *)l->priv;
    memcpy(r->buf + r->n, b, (size_t)n);
    r->n += n;
    return 0;
}
static int rec_in(ncm_link *l, unsigned char *b, int n, long t)
{
    (void)l; (void)b; (void)n; (void)t;
    return -2;
}

void t_proto_octets(void)
{
    rec r; ncm_link l; ncm_conn c;
    r.n = 0;
    l.out = rec_out; l.in = rec_in; l.priv = &r;
    CHECK(ncm_open(&l, 10L, NULL, NULL) == NCM_ETIMEOUT);
    CHECK(r.n == 4);
    CHECK(r.buf[0] == 0x49 && r.buf[1] == 0x4E
          && r.buf[2] == 0x49 && r.buf[3] == 0x54);
    /* -1 en complement a deux : ack absent, donc seul le code part */
    r.n = 0;
    c.ncu = 0; c.a = 1; c.b = 2;
    CHECK(ncm_connect(&l, &c, 1) == NCM_ETIMEOUT);
    CHECK(r.n == 4 && r.buf[0] == 11 && r.buf[1] == 0);
}

void t_proto_nack(void)
{
    fakencm f; ncm_link l; ncm_conn c; long x, y;
    c.ncu = 0; c.a = 1; c.b = 2;
    fakencm_init(&f);
    f.nack_code = 11;
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_OK);
    CHECK(ncm_connect(&l, &c, 1) == NCM_ENACK);
    CHECK(f.nconn == 0);
    /* retour a "attente de commande" : la fermeture passe */
    CHECK(ncm_close(&l) == NCM_OK);
    CHECK(f.closed == 1);
}

void t_proto_timeout(void)
{
    fakencm f; ncm_link l; long x, y;
    fakencm_init(&f);
    f.mute_after = 4;
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_ETIMEOUT);
    CHECK(strlen(ncm_strerror(NCM_ETIMEOUT)) > 0);
}
