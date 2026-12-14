/* Ctrl-C (SIGINT) converti en drapeau : voir intr.c. C89 strict.
 * Licence MIT (voir LICENSE). */
#ifndef INTR_H
#define INTR_H

void intr_arm(void);      /* efface le drapeau, installe le gestionnaire */
void intr_disarm(void);   /* restaure le gestionnaire precedent */
int  intr_hit(void);      /* 1 si SIGINT recu depuis intr_arm */

#endif
