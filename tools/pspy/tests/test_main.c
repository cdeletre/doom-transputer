/* Mini-harnais de test de pspy : appelle tous les t_*.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#include <stdio.h>
#include "test_main.h"

/* cklib.c (lie pour parsytec.c) attend le nom du programme */
char *PROGRAM_NAME = "test_pspy";

int t_checks = 0;
int t_fails = 0;

void t_fake_charge_doom3x10(void);
void t_fake_peek_poke_racine(void);
void t_fake_reset_sous_systeme(void);
void t_fake_reg_c0_h3(void);
void t_fake_racine_c0(void);
void t_fake_etat_persiste(void);
void t_fake_findtype(void);
void t_fake_type32(void);
void t_fake_routeur_sondes(void);
void t_fake_routeur_perime(void);
void t_fake_routeur_soi(void);
void t_fake_etat_routeur(void);
void t_fake_racine_c0_routeur(void);
void t_fake_options_invalides(void);
void t_fake_temoin(void);
void t_fake_memoire_zones(void);
void t_pa_id(void);
void t_pa_temoin_code(void);
void t_pa_session(void);
void t_pa_must_reset(void);
void t_pa_reset_racine(void);
void t_pa_reset_paquet(void);
void t_lex_sortie_pspy(void);
void t_speedstr(void);
void t_d_lex(void);
void t_dc_conforme(void);
void t_dc_manque(void);
void t_dc_absent(void);
void t_dc_autre_lien(void);
void t_dc_en_trop(void);
void t_dc_en_trop_inconnu(void);
void t_dc_boot_autre(void);
void t_delai_pas_55ms(void);
void t_pt_args(void);
void t_pt_motif(void);
void t_pt_paquets(void);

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
    RUN(t_fake_findtype);
    RUN(t_fake_type32);
    RUN(t_fake_routeur_sondes);
    RUN(t_fake_routeur_perime);
    RUN(t_fake_routeur_soi);
    RUN(t_fake_etat_routeur);
    RUN(t_fake_racine_c0_routeur);
    RUN(t_fake_options_invalides);
    RUN(t_fake_temoin);
    RUN(t_fake_memoire_zones);
    RUN(t_pa_id);
    RUN(t_pa_temoin_code);
    RUN(t_pa_session);
    RUN(t_pa_must_reset);
    RUN(t_pa_reset_racine);
    RUN(t_pa_reset_paquet);
    RUN(t_lex_sortie_pspy);
    RUN(t_speedstr);
    RUN(t_d_lex);
    RUN(t_dc_conforme);
    RUN(t_dc_manque);
    RUN(t_dc_absent);
    RUN(t_dc_autre_lien);
    RUN(t_dc_en_trop);
    RUN(t_dc_en_trop_inconnu);
    RUN(t_dc_boot_autre);
    RUN(t_delai_pas_55ms);
    RUN(t_pt_args);
    RUN(t_pt_motif);
    RUN(t_pt_paquets);
    printf("%d verifications, %d echec(s)\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}
