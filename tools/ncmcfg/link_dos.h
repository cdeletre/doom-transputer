/* Couche lien DOS (C012 d'une B004/B008). Licence MIT. */
#ifndef NCMCFG_LINK_DOS_H
#define NCMCFG_LINK_DOS_H
#include "ncmlink.h"
/* base : adresse d'E/S de la carte (0x150 par defaut, notes 18.9) ; 0 */
int link_dos_init(ncm_link *l, unsigned base);
/* Reinitialise le transputer de la carte et lui charge le relais lien 0 <->
 * lien 'link' (1..3), pour un ConfigIn relie a ce lien ; 0 ou -1. */
int link_dos_relay(unsigned base, int link);
#endif
