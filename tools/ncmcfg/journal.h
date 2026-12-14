/* Journal du trafic du lien (option -j) : un seul journal par programme.
 * Licence MIT (voir LICENSE). */
#ifndef NCMCFG_JOURNAL_H
#define NCMCFG_JOURNAL_H

#include "ncmlink.h"

int  jn_open(const char *path);                  /* 0 / -1 (fopen) */
void jn_wrap(ncm_link *outer, ncm_link *inner);  /* outer : meme lien, trafic journalise */
void jn_close(void);                             /* vide le tampon et ferme */

#endif
