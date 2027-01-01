/* Substitut minimal de <link.h> (Helios) : liens en mode dumb
 * (LinkData, Configure, AllocLink, LinkIn, LinkOut). */
#ifndef __link_h
#define __link_h
#include <helios.h>
typedef struct LinkConf {
    unsigned char Flags, Mode, State, Id;
} LinkConf;
typedef struct LinkInfo {
    unsigned char Flags, Mode, State, Id;
} LinkInfo;
#define Link_Mode_Dumb		1
#define Link_State_Dumb		2
#define OneSec			1000000L
word LinkData (word link, LinkInfo *info);
word Configure (LinkConf newconf);
word AllocLink (word link);
word FreeLink (word link);
word LinkIn (word size, word link, void *buf, word timeout);
word LinkOut (word size, word link, void *buf, word timeout);
#endif
