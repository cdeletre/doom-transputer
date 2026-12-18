/* Mini-harnais de test de pspy : appelle tous les t_*.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include "test_main.h"

int t_checks = 0;
int t_fails = 0;

void t_fake_charge_doom3x10(void);
void t_fake_peek_poke_racine(void);
void t_fake_reset_sous_systeme(void);
void t_fake_reg_c0_h3(void);
void t_fake_racine_c0(void);
void t_fake_etat_persiste(void);

#define RUN(t) do { int f0 = t_fails; t(); \
    printf("%-28s %s\n", #t, t_fails == f0 ? "ok" : "ECHEC"); } while (0)

int main(void)
{
    RUN(t_fake_charge_doom3x10);
    RUN(t_fake_peek_poke_racine);
    RUN(t_fake_reset_sous_systeme);
    RUN(t_fake_reg_c0_h3);
    RUN(t_fake_racine_c0);
    RUN(t_fake_etat_persiste);
    printf("%d verifications, %d echec(s)\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}
