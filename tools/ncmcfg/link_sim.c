/* Lien simule : relie un ncm_link au faux NCM. in sans reponse en attente
 * rend -2 (delai) immediatement, sans attendre. */
#include "fakencm.h"

static int sim_out(ncm_link *l, const unsigned char *b, int n)
{
    fakencm_feed((fakencm *)l->priv, b, n);
    return 0;
}

static int sim_in(ncm_link *l, unsigned char *b, int n, long timeout_ms)
{
    (void)timeout_ms;
    return fakencm_take((fakencm *)l->priv, b, n);
}

void link_sim_init(ncm_link *l, fakencm *f)
{
    l->out = sim_out;
    l->in = sim_in;
    l->priv = f;
}
