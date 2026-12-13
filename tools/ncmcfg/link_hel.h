/* Couche lien Helios (lien du transputer en mode dumb). Licence MIT. */
#ifndef NCMCFG_LINK_HEL_H
#define NCMCFG_LINK_HEL_H
#include "ncmlink.h"
/* linkno : 0..3 ; 0 ou -1 avec message */
int link_hel_init(ncm_link *l, int linkno);
#endif
