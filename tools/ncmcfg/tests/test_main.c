/* Mini-harnais de test de ncmcfg : appelle tous les t_*. */
#include <stdio.h>
#include "test_main.h"

int t_checks = 0;
int t_fails = 0;

void t_dsc_pipe3(void);
void t_dsc_special(void);
void t_dsc_crlf(void);
void t_dsc_ligne_vide_en_tete(void);
void t_dsc_lien_double(void);
void t_dsc_proc_inconnu(void);
void t_dsc_lien_4(void);
void t_dsc_trop_grand(void);
void t_chan_fig42(void);
void t_chan_special(void);
void t_chan_user(void);
void t_chan_hors_mc32(void);
void t_chan_injectif(void);
void t_route_pipe_inchange(void);
void t_route_pair_impair(void);
void t_route_anneau4(void);
void t_route_hote_pair(void);
void t_route_exact_refus(void);
void t_route_triangle_double(void);
void t_route_special(void);
void t_route_aleatoire(void);
void t_proto_open(void);
void t_proto_sequence(void);
void t_proto_octets(void);
void t_proto_nack(void);
void t_proto_timeout(void);
void t_proto_timeout_milieu(void);
void t_proto_close_ack(void);
void t_proto_flux_brut(void);
void t_proto_ack_negatif(void);
void t_relay_liens(void);
void t_relay_refus(void);
void t_relay_stable(void);

void t_tt_chaine(void);
void t_tt_goto(void);
void t_tt_coupe(void);
void t_tt_entier(void);
void t_tt_beep_term(void);
void t_tt_effacements(void);
void t_tt_inconnu(void);
void t_tt_longueur_absurde(void);
void t_tt_setpoll(void);
void t_tt_inschar(void);
void t_tt_crlf_defilement(void);
void t_vs_long(void);
void t_vs_find(void);
void t_journal_ecrit(void);
void t_journal_16(void);
void t_journal_rejoue(void);
void t_journal_aller_retour(void);
void t_journal_malforme(void);
void t_journal_lignes_vides(void);
void t_journal_mot_negatif_et_x(void);
void t_journal_epuise(void);
void t_fake_menu(void);
void t_fake_pages(void);
void t_fake_quitte(void);
void t_fake_autre_touche(void);
void t_fake_injections(void);
void t_fake_touches(void);

#define RUN(t) do { int f0 = t_fails; t(); \
    printf("%-24s %s\n", #t, t_fails == f0 ? "ok" : "ECHEC"); } while (0)

int main(void)
{
    RUN(t_dsc_pipe3);
    RUN(t_dsc_special);
    RUN(t_dsc_crlf);
    RUN(t_dsc_ligne_vide_en_tete);
    RUN(t_dsc_lien_double);
    RUN(t_dsc_proc_inconnu);
    RUN(t_dsc_lien_4);
    RUN(t_dsc_trop_grand);
    RUN(t_chan_fig42);
    RUN(t_chan_special);
    RUN(t_chan_user);
    RUN(t_chan_hors_mc32);
    RUN(t_chan_injectif);
    RUN(t_route_pipe_inchange);
    RUN(t_route_pair_impair);
    RUN(t_route_anneau4);
    RUN(t_route_hote_pair);
    RUN(t_route_exact_refus);
    RUN(t_route_triangle_double);
    RUN(t_route_special);
    RUN(t_route_aleatoire);
    RUN(t_proto_open);
    RUN(t_proto_sequence);
    RUN(t_proto_octets);
    RUN(t_proto_nack);
    RUN(t_proto_timeout);
    RUN(t_proto_timeout_milieu);
    RUN(t_proto_close_ack);
    RUN(t_proto_flux_brut);
    RUN(t_proto_ack_negatif);
    RUN(t_relay_liens);
    RUN(t_relay_refus);
    RUN(t_relay_stable);
    RUN(t_tt_chaine);
    RUN(t_tt_goto);
    RUN(t_tt_coupe);
    RUN(t_tt_entier);
    RUN(t_tt_beep_term);
    RUN(t_tt_effacements);
    RUN(t_tt_inconnu);
    RUN(t_tt_longueur_absurde);
    RUN(t_tt_setpoll);
    RUN(t_tt_inschar);
    RUN(t_tt_crlf_defilement);
    RUN(t_vs_long);
    RUN(t_vs_find);
    RUN(t_journal_ecrit);
    RUN(t_journal_16);
    RUN(t_journal_rejoue);
    RUN(t_journal_aller_retour);
    RUN(t_journal_malforme);
    RUN(t_journal_lignes_vides);
    RUN(t_journal_mot_negatif_et_x);
    RUN(t_journal_epuise);
    RUN(t_fake_menu);
    RUN(t_fake_pages);
    RUN(t_fake_quitte);
    RUN(t_fake_autre_touche);
    RUN(t_fake_injections);
    RUN(t_fake_touches);
    printf("%d verifications, %d echecs\n", t_checks, t_fails);
    return t_fails ? 1 : 0;
}
