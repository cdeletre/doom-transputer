/* Decodeur du flux d'ecran du NCM (protocole SS d'INMOS) : voir tt.c.
 * Licence MIT (voir LICENSE). */
#ifndef TT_H
#define TT_H

#include "vscr.h"

#define TT_NONE 0
#define TT_BEEP 1
#define TT_TERM 2

/* state : 0 attend un tag, 1 lit les arguments, 2 lit une chaine.
 * left : octets restants (arguments ou chaine). unknown : tags inconnus ;
 * bad : longueurs de chaine absurdes. */
typedef struct {
    int state, tag, nbuf;
    unsigned char buf[8];
    long left;
    int unknown, bad;
} tt_dec;

void tt_init(tt_dec *d);
/* Un octet du flux. Renvoie TT_NONE, TT_BEEP ou TT_TERM. */
int  tt_byte(tt_dec *d, vscr *v, unsigned char b);

#endif
