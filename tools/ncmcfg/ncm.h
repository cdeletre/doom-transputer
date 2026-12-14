/* Protocole non interactif du NCM 3.0 (manuel MultiCluster-2, p. 71-73).
 * Tout mot est un long de 32 bits, serialise en 4 octets petit-boutistes
 * (negatifs en complement a deux : -1 = FF FF FF FF). */
#ifndef NCMCFG_NCM_H
#define NCMCFG_NCM_H

#include "ncmlink.h"

#define NCM_OK       0
#define NCM_ETIMEOUT (-1)   /* pas de reponse */
#define NCM_ENACK    (-2)   /* commande refusee (ack == -1) */
#define NCM_EIO      (-3)

typedef struct { int ncu, a, b; } ncm_conn;

/* ! #54494E49 ? x ? y ; memorise le delai pour toutes les attentes suivantes */
int ncm_open(ncm_link *l, long timeout_ms, long *major, long *minor);
/* ! 99 ? 0 */
int ncm_close(ncm_link *l);
/* Envoie un mot de 32 bits : NCM_OK ou NCM_EIO. */
int ncm_send_word(ncm_link *l, long v);
/* ! 14 ? ack */
int ncm_reset_all(ncm_link *l);
/* ! 11 ? ack, NCU, (a, b, NCU suivant)..., dernier suivant = -1 ; n == 0 : rien */
int ncm_connect(ncm_link *l, const ncm_conn *c, int n);
/* ! 17 ? ack, n° de processeur..., -1 */
int ncm_alloc(ncm_link *l, const int *procs, int n);
const char *ncm_strerror(int rc);

#endif
