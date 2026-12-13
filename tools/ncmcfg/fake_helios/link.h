/* Substitut minimal de <link.h> (Helios) : les champs de LinkInfo et les
 * appels utilises par ncmcfg, avec les memes noms et types d'arguments. */
#ifndef __link_h
#define __link_h
#include <helios.h>
#include <config.h>
typedef struct LinkInfo {
    unsigned char Flags, Mode, State, Id;
} LinkInfo;
#define Link_Mode_Dumb     1
#define Link_State_Dumb    2
#define Link_State_Running 3
extern word Configure(LinkConf newconf);
extern word LinkData(word link, LinkInfo *info);
extern word LinkIn(word size, word link, void *buf, word timeout);
extern word LinkOut(word size, word link, void *buf, word timeout);
#endif
