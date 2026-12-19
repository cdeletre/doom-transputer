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
#define  PA_RAM    0x80000070UL              /* MemStart, RAM interne (deduit) */
#define  PA_PAQUET_MAX 63                    /* 7 poke de 9 octets */

int      pa_session_new(void);              /* 1..255, depend de time() */
unsigned pa_id(int session, int tpid);      /* (session<<8)|tpid */
int      pa_id_session(unsigned id);
int      pa_id_tpid(unsigned id);
/* Numero rendu par un routeur (octets poids faible, poids fort), calcule
 * en non signe : (int) hi << 8 deborde un int de 16 bits si hi >= 128. */
unsigned pa_id_octets(unsigned char lo, unsigned char hi);
/* 1 si un lien non-boot qui a ce resultat de sonde est remis a zero
 * (regle revisee le 2026-12-18, relais) : TXXX, PERIME, T32, T16. Les
 * liens vers un noeud (moi-meme, noeud non verifie) sont traites dans
 * check.c ; C004 et lien a moitie ne le sont jamais. */
int      pa_must_reset(int linkno);
/* Ecrit dans buf l'octet de longueur 0x20 puis les 32 octets du
 * programme temoin (spec, "Programme temoin") pour cette session.
 * Rend 33. */
int      pa_temoin_code(int session, unsigned char *buf);
/* Route vers p, puis mode brut sur son lien link : les paquets suivants
 * arrivent sans leur longueur au voisin de ce lien (bootroute de cklib.c).
 * 1 si les octets sont partis, 0 sinon. */
int      pa_brut(LINK l, struct tpstats *p, int link);
/* Demarre le programme temoin sur le voisin en attente du lien link de p,
 * a travers p (route vers p puis mode brut sur link, comme bootroute).
 * N'attend aucune reponse. 0 ou -1. */
int      pa_temoin_boot(LINK l, struct tpstats *p, int link, int session);
/* Ecrit dans buf (PA_PAQUET_MAX octets au moins) les poke de boot de la
 * premiere partie du reset du lien l, envoyes en un seul paquet iserver :
 * 2 poke de bourrage a PA_RAM (valeur 0), puis 0, 1, 2, 3, 1 << l a
 * PA_REG. Rend la longueur (63). Le routeur parent passe le paquet par
 * segments de 32 octets (check32.occ, pass.packet en mode brut) ; avec le
 * bourrage, la coupure tombe pendant que le registre vaut 0 et les quatre
 * valeurs non nulles partent dans le meme segment. */
int      pa_reset_paquet(int l, unsigned char *buf);
/* N arrete (stop), puis pour chaque lien l de mask, par poke depuis le
 * parent (bootroute) : paquet de pa_reset_paquet, attente, poke 0 (paquet
 * separe), attente ; 0 ou -1.
 * Ne recharge pas N. Refuse p->routelen == 0 (-1, sans rien ecrire). */
int      pa_reset_links(LINK l, struct tpstats *p, unsigned mask);

/* Attente d'au moins ms millisecondes, fournie par la couche lien
 * (link_fake.c : horloge virtuelle du faux MC2). */
void     link_wait_ms(long ms);

#endif
