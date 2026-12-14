/* Ecriture d'une carte de ressources Helios (.rm) depuis un .dsc.
 * Licence MIT (voir LICENSE). */
#ifndef RM_H
#define RM_H

#include <stdio.h>
#include "dsc.h"

/* 0 ok ; -1 erreur (message dans err). tmpl == NULL : carte minimale.
   Avertissements (gabarit sans ~XX) : sur stderr, sans erreur. */
int rm_write(FILE *out, const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen);

#endif
