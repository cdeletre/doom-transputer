/* Tests du decodeur de flux d'ecran et de l'ecran virtuel.
 * Licence MIT (voir LICENSE). */
#include <string.h>
#include <stdio.h>
#include "test_main.h"
#include "../vscr.h"
#include "../tt.h"

static void feed(tt_dec *d, vscr *v, const unsigned char *b, int n)
{
    int i;
    for (i = 0; i < n; i++) tt_byte(d, v, b[i]);
}

static void setup(tt_dec *d, vscr *v)
{
    tt_init(d);
    vs_init(v);
}

static int row_is(const vscr *v, int y, const char *s)
{
    char r[VS_W + 1];
    vs_row(v, y, r);
    return strcmp(r, s) == 0;
}

void t_tt_chaine(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {8, 5,0,0,0, 'H','e','l','l','o'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(row_is(&v, 0, "Hello"));
    CHECK(v.x == 5);
}

void t_tt_goto(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {5, 10,0,0,0, 3,0,0,0, 18,'X'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(v.c[3][10] == 'X');
}

void t_tt_coupe(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {5, 10,0,0,0, 3,0,0,0, 18,'X'};
    int k;
    for (k = 0; k <= (int)sizeof s; k++) {
        setup(&d, &v);
        feed(&d, &v, s, k);
        feed(&d, &v, s + k, (int)sizeof s - k);
        CHECK(v.c[3][10] == 'X');
        CHECK(v.x == 11 && v.y == 3);
    }
}

void t_tt_entier(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {19, 0xD6,0xFF,0xFF,0xFF};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(row_is(&v, 0, "-42"));
}

void t_tt_beep_term(void)
{
    static vscr v;
    tt_dec d;
    setup(&d, &v);
    CHECK(tt_byte(&d, &v, 13) == TT_BEEP);
    CHECK(tt_byte(&d, &v, 15) == TT_TERM);
    CHECK(tt_byte(&d, &v, 14) == TT_NONE);
}

void t_tt_effacements(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char l0[] = {8, 5,0,0,0, 'a','b','c','d','e'};
    static const unsigned char l1[] = {8, 3,0,0,0, 'f','g','h'};
    static const unsigned char g20[] = {5, 2,0,0,0, 0,0,0,0};
    static const unsigned char g01[] = {5, 0,0,0,0, 1,0,0,0};
    setup(&d, &v);
    feed(&d, &v, l0, sizeof l0);
    vs_goto(&v, 0, 1);
    feed(&d, &v, l1, sizeof l1);
    feed(&d, &v, g20, sizeof g20);
    tt_byte(&d, &v, 9);
    CHECK(row_is(&v, 0, "ab"));
    CHECK(row_is(&v, 1, "fgh"));
    feed(&d, &v, g01, sizeof g01);
    tt_byte(&d, &v, 10);
    CHECK(row_is(&v, 0, "ab"));
    CHECK(row_is(&v, 1, ""));
    /* ins.line puis del.line */
    vs_init(&v);
    feed(&d, &v, l0, sizeof l0);
    vs_goto(&v, 0, 1);
    feed(&d, &v, l1, sizeof l1);
    feed(&d, &v, g01, sizeof g01);
    tt_byte(&d, &v, 11);
    CHECK(row_is(&v, 0, "abcde"));
    CHECK(row_is(&v, 1, ""));
    CHECK(row_is(&v, 2, "fgh"));
    tt_byte(&d, &v, 12);
    CHECK(row_is(&v, 1, "fgh"));
    CHECK(row_is(&v, 2, ""));
}

void t_tt_inconnu(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {200, 18, 'A'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(d.unknown == 1);
    CHECK(v.c[0][0] == 'A');
}

void t_tt_longueur_absurde(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {8, 0xFF,0xFF,0xFF,0x7F, 18, 'B'};
    static const unsigned char n[] = {8, 0xFF,0xFF,0xFF,0xFF, 18, 'C'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(d.bad == 1);
    CHECK(v.c[0][0] == 'B');
    feed(&d, &v, n, sizeof n);
    CHECK(d.bad == 2);
    CHECK(v.c[0][1] == 'C');
}

void t_tt_setpoll(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {25, 1,0,0,0, 18, 'C'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    CHECK(v.c[0][0] == 'C');
}

void t_tt_inschar(void)
{
    static vscr v;
    tt_dec d;
    static const unsigned char s[] = {8, 2,0,0,0, 'a','b'};
    static const unsigned char g[] = {5, 0,0,0,0, 0,0,0,0};
    static const unsigned char z[] = {6, 'Z'};
    setup(&d, &v);
    feed(&d, &v, s, sizeof s);
    feed(&d, &v, g, sizeof g);
    feed(&d, &v, z, sizeof z);
    CHECK(row_is(&v, 0, "Zab"));
    tt_byte(&d, &v, 7);
    CHECK(row_is(&v, 0, "ab"));
}

static void send_str(tt_dec *d, vscr *v, const char *s)
{
    int n = (int)strlen(s), i;
    tt_byte(d, v, 8);
    tt_byte(d, v, (unsigned char)(n & 0xFF));
    tt_byte(d, v, (unsigned char)(n >> 8));
    tt_byte(d, v, 0);
    tt_byte(d, v, 0);
    for (i = 0; i < n; i++) tt_byte(d, v, (unsigned char)s[i]);
}

void t_tt_crlf_defilement(void)
{
    static vscr v;
    tt_dec d;
    char b[16];
    int i;
    setup(&d, &v);
    send_str(&d, &v, "a\r\nb");
    CHECK(row_is(&v, 0, "a"));
    CHECK(row_is(&v, 1, "b"));
    setup(&d, &v);
    for (i = 0; i < 30; i++) {
        sprintf(b, "L%02d\r\n", i);
        send_str(&d, &v, b);
    }
    CHECK(row_is(&v, 0, "L06"));
    CHECK(row_is(&v, 23, "L29"));
    CHECK(row_is(&v, 24, ""));
    CHECK(v.y == 24 && v.x == 0);
}

void t_vs_long(void)
{
    static vscr v;
    tt_dec d;
    static char big[3001];
    memset(big, 'x', 3000);
    big[3000] = '\0';
    setup(&d, &v);
    send_str(&d, &v, big);
    CHECK(v.x >= 0 && v.x < VS_W);
    CHECK(v.y >= 0 && v.y < VS_H);
}

void t_vs_find(void)
{
    static vscr v;
    const char *s = "Hit any key";
    vs_init(&v);
    vs_goto(&v, 0, 24);
    while (*s) vs_put(&v, (unsigned char)*s++);
    CHECK(vs_find(&v, "hit ANY key") == 24);
    CHECK(vs_find(&v, "absent") == -1);
}

void t_vs_nul(void)
{
    static vscr v;
    char row[VS_W + 1];
    vs_init(&v);
    vs_put(&v, 'A');
    vs_put(&v, 0);
    vs_put(&v, 'B');
    vs_put(&v, 127);
    vs_put(&v, 'C');
    vs_goto(&v, 0, 1);
    vs_put(&v, 'x');
    vs_goto(&v, 0, 1);
    vs_ins_char(&v, 1);
    vs_row(&v, 0, row);
    CHECK(strcmp(row, "A B C") == 0);
    vs_row(&v, 1, row);
    CHECK(strcmp(row, " x") == 0);
}
