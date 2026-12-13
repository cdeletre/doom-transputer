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
    CHECK(fakencm_clean(&f));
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
    CHECK(fakencm_clean(&f));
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
    CHECK(fakencm_clean(&f));  /* rien envoye apres le refus */
}

void t_proto_timeout(void)
{
    fakencm f; ncm_link l; long x, y;
    fakencm_init(&f);
    f.mute_after = 4;
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_ETIMEOUT);
    CHECK(strcmp(ncm_strerror(NCM_ETIMEOUT), "pas de reponse du NCM") == 0);
}

/* silence au milieu d'une commande, apres un open reussi */
static int muet(int cmd, int mute)
{
    fakencm f; ncm_link l; long x, y; ncm_conn c; int p = 7;
    c.ncu = 0; c.a = 1; c.b = 2;
    fakencm_init(&f);
    f.mute_after = mute;
    link_sim_init(&l, &f);
    if (ncm_open(&l, 1000L, &x, &y) != NCM_OK) return -100;
    switch (cmd) {
    case 0: return ncm_reset_all(&l);
    case 1: return ncm_connect(&l, &c, 1);
    case 2: return ncm_alloc(&l, &p, 1);
    }
    return ncm_close(&l);
}

void t_proto_timeout_milieu(void)
{
    CHECK(muet(0, 8) == NCM_ETIMEOUT);   /* code 14 recu, pas d'ack */
    CHECK(muet(1, 8) == NCM_ETIMEOUT);
    CHECK(muet(2, 8) == NCM_ETIMEOUT);
    CHECK(muet(3, 8) == NCM_ETIMEOUT);
}

void t_proto_close_ack(void)
{
    fakencm f; ncm_link l; long x, y;
    fakencm_init(&f);
    f.nack_code = 99;
    link_sim_init(&l, &f);
    CHECK(ncm_open(&l, 1000L, &x, &y) == NCM_OK);
    CHECK(ncm_close(&l) == NCM_ENACK);
}

/* lien a acks scriptes : flux brut independant du decodage du faux NCM */
typedef struct { unsigned char buf[128]; int n; unsigned char ans[32]; int na, pa; long t; } srec;
static int srec_out(ncm_link *l, const unsigned char *b, int n)
{
    srec *r = (srec *)l->priv;
    if (r->n + n > (int)sizeof r->buf) return -1;
    memcpy(r->buf + r->n, b, (size_t)n);
    r->n += n;
    return 0;
}
static int srec_in(ncm_link *l, unsigned char *b, int n, long t)
{
    srec *r = (srec *)l->priv;
    r->t = t;
    if (r->na - r->pa < n) return -2;
    memcpy(b, r->ans + r->pa, (size_t)n);
    r->pa += n;
    return 0;
}

void t_proto_flux_brut(void)
{
    static const unsigned char att_conn[] = {
        0x0B,0,0,0,  1,0,0,0,
        0x2C,0x01,0,0,  0x2D,0x01,0,0,  2,0,0,0,
        0x90,0x01,0,0,  0x91,0x01,0,0,  0xFF,0xFF,0xFF,0xFF };
    static const unsigned char att_alloc[] = {
        0x11,0,0,0,  0x2C,0x01,0,0,  0xE8,0x03,0,0,  0xFF,0xFF,0xFF,0xFF };
    srec r; ncm_link l; ncm_conn c[2]; int p[2]; long x, y;
    memset(&r, 0, sizeof r);
    l.out = srec_out; l.in = srec_in; l.priv = &r;
    /* reponse d'open : 3, 0 ; puis acks 0 */
    r.ans[0] = 3; r.na = 8;
    CHECK(ncm_open(&l, 777L, &x, &y) == NCM_OK);
    CHECK(x == 3 && y == 0);
    r.n = 0; r.na += 4;
    c[0].ncu = 1; c[0].a = 300; c[0].b = 301; 
    c[1].ncu = 2; c[1].a = 400; c[1].b = 401;
    CHECK(ncm_connect(&l, c, 2) == NCM_OK);
    CHECK(r.t == 777L);
    CHECK(r.n == (int)sizeof att_conn);
    CHECK(memcmp(r.buf, att_conn, sizeof att_conn) == 0);
    r.n = 0; r.na += 4;
    p[0] = 300; p[1] = 1000;
    CHECK(ncm_alloc(&l, p, 2) == NCM_OK);
    CHECK(r.n == (int)sizeof att_alloc);
    CHECK(memcmp(r.buf, att_alloc, sizeof att_alloc) == 0);
}

void t_proto_ack_negatif(void)
{
    srec r; ncm_link l;
    memset(&r, 0, sizeof r);
    l.out = srec_out; l.in = srec_in; l.priv = &r;
    r.ans[0] = r.ans[1] = r.ans[2] = r.ans[3] = 0xFF; r.na = 4;
    CHECK(ncm_reset_all(&l) == NCM_ENACK);
    r.pa = 0;
    r.ans[0] = 1; r.ans[1] = r.ans[2] = r.ans[3] = 0; r.na = 4;
    CHECK(ncm_close(&l) == NCM_ENACK);
}
