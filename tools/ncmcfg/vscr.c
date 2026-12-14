/* Ecran virtuel 80 x 25 : voir vscr.h. Licence MIT (voir LICENSE). C89 strict. */
#include <string.h>
#include "vscr.h"

static void blank_row(vscr *v, int y)
{
    memset(v->c[y], ' ', VS_W);
    v->dirty[y] = 1;
}

static void scroll_up(vscr *v)
{
    int y;
    for (y = 1; y < VS_H; y++) memcpy(v->c[y - 1], v->c[y], VS_W);
    blank_row(v, VS_H - 1);
    for (y = 0; y < VS_H; y++) v->dirty[y] = 1;
}

static void next_row(vscr *v)
{
    if (v->y + 1 >= VS_H) scroll_up(v);
    else v->y++;
}

void vs_init(vscr *v)
{
    int y;
    for (y = 0; y < VS_H; y++) blank_row(v, y);
    v->x = 0;
    v->y = 0;
}

/* Octet non affichable (hors 8, 9, 10, 13 traites par vs_put) : stocke comme
 * un espace, pour qu'un NUL ne coupe pas la fin de la ligne (vs_row). */
static char cell(int ch)
{
    ch &= 0xFF;
    if (ch < 32 || ch == 127) return ' ';
    return (char)ch;
}

void vs_put(vscr *v, int ch)
{
    ch &= 0xFF;
    if (ch == 13) {
        v->x = 0;
    } else if (ch == 10) {
        next_row(v);
    } else if (ch == 8) {
        if (v->x > 0) v->x--;
    } else if (ch == 9) {
        v->x = (v->x / 8 + 1) * 8;
        if (v->x >= VS_W) {
            v->x = 0;
            next_row(v);
        }
    } else {
        v->c[v->y][v->x] = cell(ch);
        v->dirty[v->y] = 1;
        v->x++;
        if (v->x >= VS_W) {
            v->x = 0;
            next_row(v);
        }
    }
}

void vs_goto(vscr *v, int x, int y)
{
    v->x = x < 0 ? 0 : (x >= VS_W ? VS_W - 1 : x);
    v->y = y < 0 ? 0 : (y >= VS_H ? VS_H - 1 : y);
}

void vs_move(vscr *v, int dx, int dy)
{
    /* dx, dy petits : evite tout depassement d'entier */
    if (dx < -VS_W) dx = -VS_W;
    if (dx > VS_W) dx = VS_W;
    if (dy < -VS_H) dy = -VS_H;
    if (dy > VS_H) dy = VS_H;
    vs_goto(v, v->x + dx, v->y + dy);
}

void vs_clear_eol(vscr *v)
{
    memset(&v->c[v->y][v->x], ' ', (size_t)(VS_W - v->x));
    v->dirty[v->y] = 1;
}

void vs_clear_eos(vscr *v)
{
    int y;
    vs_clear_eol(v);
    for (y = v->y + 1; y < VS_H; y++) blank_row(v, y);
}

void vs_ins_line(vscr *v)
{
    int y;
    for (y = VS_H - 1; y > v->y; y--) memcpy(v->c[y], v->c[y - 1], VS_W);
    blank_row(v, v->y);
    for (y = v->y; y < VS_H; y++) v->dirty[y] = 1;
}

void vs_del_line(vscr *v)
{
    int y;
    for (y = v->y; y < VS_H - 1; y++) memcpy(v->c[y], v->c[y + 1], VS_W);
    blank_row(v, VS_H - 1);
    for (y = v->y; y < VS_H; y++) v->dirty[y] = 1;
}

void vs_ins_char(vscr *v, int ch)
{
    char *r = v->c[v->y];
    memmove(r + v->x + 1, r + v->x, (size_t)(VS_W - v->x - 1));
    r[v->x] = cell(ch);
    v->dirty[v->y] = 1;
}

void vs_del_char(vscr *v)
{
    char *r = v->c[v->y];
    memmove(r + v->x, r + v->x + 1, (size_t)(VS_W - v->x - 1));
    r[VS_W - 1] = ' ';
    v->dirty[v->y] = 1;
}

static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

void vs_row(const vscr *v, int y, char *out)
{
    int n = VS_W;
    memcpy(out, v->c[y], VS_W);
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = '\0';
}

int vs_find(const vscr *v, const char *s)
{
    char row[VS_W + 1];
    int y, i, j;
    for (y = 0; y < VS_H; y++) {
        vs_row(v, y, row);
        for (i = 0; row[i] != '\0' || s[0] == '\0'; i++) {
            for (j = 0; s[j] != '\0' && row[i + j] != '\0'
                        && lower((unsigned char)row[i + j])
                           == lower((unsigned char)s[j]); j++)
                ;
            if (s[j] == '\0') return y;
            if (row[i] == '\0') break;
        }
    }
    return -1;
}
