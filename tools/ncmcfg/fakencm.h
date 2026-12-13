/* Faux NCM en memoire : machine a etats pilotee par les octets recus. */
#ifndef NCMCFG_FAKENCM_H
#define NCMCFG_FAKENCM_H

#include "ncmlink.h"
#include "ncm.h"

typedef struct {
    int version_major, version_minor;
    int nack_code;      /* code de commande auquel on repond -1 (0 = aucun) */
    int mute_after;     /* octets lus avant silence, -1 = jamais */
    int nconn; ncm_conn conn[256];
    int nalloc; int alloc[64];
    int reset_seen, closed;
    /* etat interne */
    int violations;     /* ecarts de protocole constates */
    int state, nbytes, wlen, silent, qpos, qlen, cur_ncu, cur_a;
    unsigned char wbuf[4];
    unsigned char q[32];
} fakencm;

void fakencm_init(fakencm *f);
void link_sim_init(ncm_link *l, fakencm *f);
/* octet recu par le faux NCM (utilise par link_sim.c) */
void fakencm_feed(fakencm *f, const unsigned char *b, int n);
/* octets en attente de lecture : 0 ok, -2 si pas assez (ou silence) */
int fakencm_take(fakencm *f, unsigned char *b, int n);

/* 1 si aucun ecart, attente de commande, rien en attente de lecture */
int fakencm_clean(const fakencm *f);

#endif
