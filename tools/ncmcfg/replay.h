/* Lien qui rejoue un journal (tests et version simulee seulement).
 * Licence MIT (voir LICENSE). */
#ifndef NCMCFG_REPLAY_H
#define NCMCFG_REPLAY_H

#include "ncmlink.h"

/* 0 / -1 ; en cas d'echec, err recoit le message */
int replay_open(ncm_link *l, const char *path, char *err, int errlen);

#endif
