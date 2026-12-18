/* Mode Parsytec de pspy (/pa) : marque de session des numeros envoyes aux
 * routeurs, reset des voisins par le registre 0xC0 d'un noeud Parsytec,
 * programme temoin de 32 octets (spec 2026-12-17-pspy-design.md, "Le
 * mode Parsytec" et "Lettre INMOS / Parsytec").
 * A inclure apres linkio.h, inmos.h, checklib.h et cklib.h.
 * Licence MIT (voir ../ncmcfg/LICENSE) */
#ifndef PARSYTEC_H
#define PARSYTEC_H

#define  PA_TEMOIN 255                       /* tpid reserve au temoin */
#define  PA_REG    0x000000C0UL              /* registre de reset des liens */
#define  PA_ATTENTE_MS 10L                   /* attente mini (pa_reset.c) */

int      pa_session_new(void);              /* 1..255, depend de time() */
unsigned pa_id(int session, int tpid);      /* (session<<8)|tpid */
int      pa_id_session(unsigned id);
int      pa_id_tpid(unsigned id);
/* 1 si un lien non-boot qui a ce resultat de sonde est remis a zero
 * (regle revisee le 2026-12-18, relais) : TXXX, PERIME, T32, T16. Les
 * liens vers un noeud (moi-meme, noeud non verifie) sont traites dans
 * check.c ; C004 et lien a moitie ne le sont jamais. */
int      pa_must_reset(int linkno);
/* Ecrit dans buf l'octet de longueur 0x20 puis les 32 octets du
 * programme temoin (spec, "Programme temoin") pour cette session.
 * Rend 33. */
int      pa_temoin_code(int session, unsigned char *buf);
/* Demarre le programme temoin sur le voisin en attente du lien link de p,
 * a travers p (route vers p puis mode brut sur link, comme bootroute).
 * N'attend aucune reponse. 0 ou -1. */
int      pa_temoin_boot(LINK l, struct tpstats *p, int link, int session);
/* N arrete (stop), sequence 0xC0 pour chaque lien de mask, par poke
 * depuis le parent (bootroute + paquets de 9 octets) ; 0 ou -1.
 * Ne recharge pas N. Refuse p->routelen == 0 (-1, sans rien ecrire). */
int      pa_reset_links(LINK l, struct tpstats *p, unsigned mask);

/* Attente d'au moins ms millisecondes, fournie par la couche lien
 * (link_fake.c : horloge virtuelle du faux MC2). */
void     link_wait_ms(long ms);

#endif
