/* Ports d'E/S sous Windows : inpout32.dll, ou acces direct sous 9x.
 * Licence MIT (voir LICENSE). */
#include <windows.h>
#include <conio.h>
#include <stdio.h>
#include "port.h"

typedef short (__stdcall *inp32_fn)(short);
typedef void (__stdcall *out32_fn)(short, short);

static inp32_fn g_inp32 = NULL;
static out32_fn g_out32 = NULL;

int port_init(void)
{
    HMODULE h = LoadLibraryA("inpout32.dll");
    if (h != NULL) {
        g_inp32 = (inp32_fn)GetProcAddress(h, "Inp32");
        g_out32 = (out32_fn)GetProcAddress(h, "Out32");
        if (g_inp32 != NULL && g_out32 != NULL) return 0;
        g_inp32 = NULL;
        g_out32 = NULL;
    }
    if ((GetVersion() & 0x80000000UL) != 0) return 0;   /* Windows 9x */
    fprintf(stderr, "ncmcfg : Windows NT/XP : acces aux ports impossible "
            "sans inpout32.dll (a placer a cote de ncmcfgw.exe)\n");
    return -1;
}

unsigned port_in(unsigned addr)
{
    if (g_inp32 != NULL) return (unsigned)g_inp32((short)addr) & 0xFFu;
    return (unsigned)inp(addr) & 0xFFu;
}

void port_out(unsigned addr, unsigned val)
{
    if (g_out32 != NULL) {
        g_out32((short)addr, (short)(val & 0xFFu));
        return;
    }
    (void)outp(addr, (int)(val & 0xFFu));
}
