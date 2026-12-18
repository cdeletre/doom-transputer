/* delai_fini avec une horloge simulee a pas de 55 ms : la duree reelle doit
 * valoir au moins ms, quelle que soit la phase de l'horloge.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include "test_main.h"
#include "../delai.h"

void t_delai_pas_55ms(void)
{
    static const long cpss[2] = { 1000L, 100L };
    static const long mss[5] = { 0L, 1L, 10L, 100L, 1000L };
    int c, m;
    long phase;
    for (c = 0; c < 2; c++)
        for (m = 0; m < 5; m++)
            for (phase = 0; phase < 55; phase++) {
                delai d;
                long t = 0, fin = -1;
                delai_init(&d, mss[m], cpss[c]);
                while (t < 5000L) {
                    /* clock() : 55 ms par pas, converti en unites de 1/cps */
                    long clk = (((t + phase) / 55L) * 55L * cpss[c]) / 1000L;
                    if (delai_fini(&d, clk)) { fin = t; break; }
                    t++;
                }
                CHECK(fin >= mss[m]);
                CHECK(fin >= 0 && fin <= mss[m] + 200L);
            }
}
