/* Mini-harnais de test de ncmcfg : appelle tous les t_*. */
#include <stdio.h>
#include "test_main.h"

int t_checks = 0;
int t_fails = 0;

void t_dsc_pipe3(void);
void t_dsc_special(void);
void t_dsc_crlf(void);
void t_dsc_lien_double(void);
void t_dsc_proc_inconnu(void);
void t_dsc_lien_4(void);
void t_dsc_trop_grand(void);

#define RUN(t) do { int f0 = t_fails; t(); \
    printf("%-24s %s\n", #t, t_fails == f0 ? "ok" : "ECHEC"); } while (0)

int main(void)
{
    RUN(t_dsc_pipe3);
    RUN(t_dsc_special);
    RUN(t_dsc_crlf);
    RUN(t_dsc_lien_double);
    RUN(t_dsc_proc_inconnu);
    RUN(t_dsc_lien_4);
    RUN(t_dsc_trop_grand);
    printf("%d verifications, %d echecs\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}
