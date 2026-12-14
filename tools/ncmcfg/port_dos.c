/* Ports d'E/S sous DOS : inp/outp d'OpenWatcom. Licence MIT. */
#include <conio.h>
#include "port.h"

int port_init(void)
{
    return 0;
}

unsigned port_in(unsigned addr)
{
    return (unsigned)inp(addr);
}

void port_out(unsigned addr, unsigned val)
{
    (void)outp(addr, (int)val);
}
