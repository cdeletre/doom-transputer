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

/* Valide tout sans rien ecrire (modele, options, marque unique du
   gabarit) et affiche les messages sur le gabarit (stderr). 0 ou -1.
   A appeler avant d'ouvrir la sortie : un echec ne doit jamais
   tronquer une carte existante. rm_write relit le gabarit (rewind). */
int rm_check(const dsc_net *n, const char *root, int rootlink,
             const char *opts, FILE *tmpl, char *err, int errlen);

#endif
