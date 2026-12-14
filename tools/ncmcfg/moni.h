/* Boucle du moniteur interactif du NCM : voir moni.c. C89 strict.
 * Licence MIT (voir LICENSE). */
#ifndef MONI_H
#define MONI_H

#include "ncmlink.h"
#include "vscr.h"

#define MONI_NCM 0          /* termine par le NCM (tag 15) */
#define MONI_LOCAL 1        /* F10 ou Ctrl-C */
#define MONI_NOCONTACT (-1)
#define MONI_EIO (-2)

/* Ouvre le mode interactif (mot 13), decode l'ecran du NCM dans v, le
 * recopie sur la console et transmet les touches. contact_ms : attente du
 * premier octet. */
int moni_run(ncm_link *l, vscr *v, long contact_ms);

#endif
