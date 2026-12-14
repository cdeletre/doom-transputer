/* Console Windows du moniteur : API console et clavier getch.
 * Licence MIT (voir LICENSE). */
#include <windows.h>
#include <conio.h>
#include "con.h"
#include "vscr.h"

#define ATTR 0x07

static HANDLE g_out = INVALID_HANDLE_VALUE;

static void set_cursor(int x, int y)
{
    COORD c;
    c.X = (SHORT)x;
    c.Y = (SHORT)y;
    SetConsoleCursorPosition(g_out, c);
}

int con_open(void)
{
    COORD c;
    DWORD n;
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (g_out == INVALID_HANDLE_VALUE) return -1;
    c.X = 0;
    c.Y = 0;
    (void)FillConsoleOutputCharacterA(g_out, ' ', VS_W * VS_H, c, &n);
    (void)FillConsoleOutputAttribute(g_out, ATTR, VS_W * VS_H, c, &n);
    set_cursor(0, 0);
    return 0;
}

void con_close(void)
{
    set_cursor(0, VS_H - 1);
}

void con_row(int y, const char *s)
{
    COORD c;
    DWORD n;
    c.X = 0;
    c.Y = (SHORT)y;
    (void)WriteConsoleOutputCharacterA(g_out, s, VS_W, c, &n);
}

void con_cursor(int x, int y)
{
    set_cursor(x, y);
}

int con_key(void)
{
    int c;
    if (!kbhit()) {
        Sleep(1);                  /* la boucle du moniteur interroge */
        return CON_NONE;
    }
    c = getch();
    if (c == 0 || c == 0xE0) {
        c = getch();
        return c == 68 ? CON_F10 : CON_EXT;
    }
    return c & 0xFF;
}

void con_beep(void)
{
    (void)MessageBeep(0);
}
