/* Acces aux ports d'E/S (DOS : inp/outp ; Windows : pilote). Licence MIT (voir LICENSE). */
#ifndef NCMCFG_PORT_H
#define NCMCFG_PORT_H
/* 0 ; -1 avec message sur stderr */
int port_init(void);
unsigned port_in(unsigned addr);
void port_out(unsigned addr, unsigned val);
#endif
