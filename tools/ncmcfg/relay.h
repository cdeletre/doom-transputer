/* Relais lien 0 <-> lien n charge sur le transputer de la carte hote.
 * Licence MIT (voir LICENSE). */
#ifndef NCMCFG_RELAY_H
#define NCMCFG_RELAY_H

#define RELAY_MAX 128   /* taille maximale du paquet de demarrage */

/* Ecrit dans buf le paquet de demarrage par lien (un octet de longueur,
 * puis le code) d'un relais qui recopie le lien 0 (adaptateur du PC) vers
 * le lien 'link' et le lien 'link' vers le lien 0, octet par octet.
 * Renvoie le nombre d'octets ecrits, ou -1 si link n'est pas dans 1..3
 * ou si max est trop petit. */
int relay_boot(int link, unsigned char *buf, int max);

#endif
