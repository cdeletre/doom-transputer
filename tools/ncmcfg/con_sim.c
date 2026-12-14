/* Console simulee a clavier scripte (tests et version simulee).
 * Licence MIT (voir LICENSE). */
#include <stddef.h>
#include "con.h"

static const char *g_script = "";

void con_sim_script(const char *keys) { g_script = keys ? keys : ""; }

int  con_open(void) { return 0; }
void con_close(void) {}
void con_row(int y, const char *s) { (void)y; (void)s; }
void con_cursor(int x, int y) { (void)x; (void)y; }
void con_beep(void) {}

int con_key(void)
{
    int c = (unsigned char)*g_script;
    if (c == 0) return CON_F10;
    g_script++;
    switch (c) {
    case '!': return CON_F10;
    case '^': return 3;
    case '#': return CON_EXT;
    case '<': return 8;
    case '|': return 13;
    default:  return c;
    }
}
