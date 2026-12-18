/* Voir delai.h. Licence MIT (voir ../ncmcfg/LICENSE) */
#include "delai.h"

void delai_init(delai *d, long ms, long cps)
{
    d->cps = cps;
    /* arrondi par exces, plus une unite de marge */
    d->ticks = (ms * cps + 999L) / 1000L + 1L;
    d->t0 = -1L;
    d->synchro = 0;
}

int delai_fini(delai *d, long now)
{
    if (d->t0 < 0L) { d->t0 = now; return 0; }   /* premiere lecture */
    if (now < d->t0) { d->t0 = now; d->synchro = 0; return 0; }
    if (!d->synchro) {
        if (now != d->t0) { d->t0 = now; d->synchro = 1; }
        return 0;
    }
    return now - d->t0 >= d->ticks;
}
