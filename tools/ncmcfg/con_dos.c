/* Console DOS du moniteur : BIOS int 10h et clavier getch. C89 strict.
 * Licence MIT (voir LICENSE). */
#include <conio.h>
#include <dos.h>
#include <string.h>
#include "con.h"
#include "vscr.h"

#define ATTR 0x07

static void bios(union REGS *r, int intno)
{
    int86(intno, r, r);
}

static void set_cursor(int x, int y)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.h.ah = 0x02;
    r.h.bh = 0;
    r.h.dh = (unsigned char)y;
    r.h.dl = (unsigned char)x;
    bios(&r, 0x10);
}

int con_open(void)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.h.ah = 0x06;                 /* defilement : 0 ligne = efface la fenetre */
    r.h.al = 0;
    r.h.bh = ATTR;
    r.h.ch = 0; r.h.cl = 0;
    r.h.dh = VS_H - 1; r.h.dl = VS_W - 1;
    bios(&r, 0x10);
    set_cursor(0, 0);
    return 0;
}

void con_close(void)
{
    set_cursor(0, VS_H - 1);
}

void con_row(int y, const char *s)
{
    union REGS r;
    int x;
    for (x = 0; x < VS_W; x++) {
        set_cursor(x, y);
        memset(&r, 0, sizeof r);
        r.h.ah = 0x09;
        r.h.al = (unsigned char)s[x];
        r.h.bh = 0;
        r.h.bl = ATTR;
        r.x.cx = 1;
        bios(&r, 0x10);
    }
}

void con_cursor(int x, int y)
{
    set_cursor(x, y);
}

int con_key(void)
{
    int c;
    if (!kbhit()) return CON_NONE;
    c = getch();
    if (c == 0 || c == 0xE0) {
        c = getch();
        return c == 68 ? CON_F10 : CON_EXT;
    }
    return c & 0xFF;
}

void con_beep(void)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.h.ah = 0x0E;
    r.h.al = 7;
    r.h.bh = 0;
    bios(&r, 0x10);
}
