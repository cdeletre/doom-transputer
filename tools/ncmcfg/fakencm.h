/* Faux NCM en memoire : machine a etats pilotee par les octets recus. */
#ifndef NCMCFG_FAKENCM_H
#define NCMCFG_FAKENCM_H

#include "ncmlink.h"
#include "ncm.h"

#define FAKE_INJ_SENS 1    /* 1re paire NCU 0 lien affichee "a -> b" */
#define FAKE_INJ_ERREUR 2  /* 1re paire NCU 0 lien affichee "a == xx" */
#define FAKE_INJ_RESET 3   /* 1re paire absente du niveau reset seulement */
#define FAKE_INJ_PLUS 4    /* "90 <> 91" en plus, NCU 0, deux niveaux */
#define FAKE_INJ_PAGE 5    /* en-tete de la 1re page remplace par "??? 0" */

typedef struct {
    int version_major, version_minor;
    int nack_code;      /* code de commande auquel on repond -1 (0 = aucun) */
    int mute_after;     /* octets lus avant silence, -1 = jamais */
    int nconn; ncm_conn conn[256];
    int nalloc; int alloc[64];
    int reset_seen, closed;
    int inject;         /* FAKE_INJ_*, 0 = aucune */
    int interactive;    /* 1 depuis l'ouverture par le mot 13 jusqu'a Q */
    int nkeys; long keys[64];   /* touches recues en mode interactif */
    int keys_other;     /* touches hors {13,'S','s','Q','q'} */
    int q_seen;         /* 'Q'/'q' recus au menu */
    /* etat interne */
    int violations;     /* ecarts de protocole constates */
    int state, nbytes, wlen, silent, qpos, qlen, cur_ncu, cur_a, page;
    unsigned char wbuf[4];
    unsigned char q[8192];
} fakencm;

void fakencm_init(fakencm *f);
void link_sim_init(ncm_link *l, fakencm *f);
/* octet recu par le faux NCM (utilise par link_sim.c) */
void fakencm_feed(fakencm *f, const unsigned char *b, int n);
/* octets en attente de lecture : 0 ok, -2 si pas assez (ou silence) */
int fakencm_take(fakencm *f, unsigned char *b, int n);

/* connexions deja commutees (comme apres ncm_connect) */
void fakencm_seed(fakencm *f, const ncm_conn *c, int n);

/* 1 si aucun ecart, attente de commande, rien en attente de lecture */
int fakencm_clean(const fakencm *f);

#endif
