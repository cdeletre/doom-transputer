/* Boucle du moniteur : ecran du NCM -> console, touches -> NCM.
 * Licence MIT (voir LICENSE). */
#include "moni.h"
#include "ncm.h"
#include "tt.h"
#include "con.h"
#include "intr.h"

/* Traite un octet de l'ecran ; renvoie 1 si le NCM a termine. */
static int feed(tt_dec *d, vscr *v, unsigned char b)
{
    int r = tt_byte(d, v, b);
    if (r == TT_BEEP) con_beep();
    return r == TT_TERM;
}

static void paint(vscr *v)
{
    int y;
    for (y = 0; y < VS_H; y++)
        if (v->dirty[y]) {
            con_row(y, v->c[y]);
            v->dirty[y] = 0;
        }
    con_cursor(v->x, v->y);
}

int moni_run(ncm_link *l, vscr *v, long contact_ms)
{
    static tt_dec d;
    unsigned char b;
    int rc, k, res = MONI_EIO;

    intr_arm();
    vs_init(v);
    tt_init(&d);
    if (ncm_send_word(l, 13L) != NCM_OK) goto fin;
    rc = l->in(l, &b, 1, contact_ms);
    if (rc == -2) { res = MONI_NOCONTACT; goto fin; }
    if (rc != 0) goto fin;
    if (feed(&d, v, b)) { paint(v); res = MONI_NCM; goto fin; }
    for (;;) {
        int term = 0;
        while ((rc = l->in(l, &b, 1, 0L)) == 0)
            if (feed(&d, v, b)) { term = 1; break; }
        if (!term && rc != -2) goto fin;
        paint(v);
        if (term) { res = MONI_NCM; goto fin; }
        if (intr_hit()) { res = MONI_LOCAL; goto fin; }
        k = con_key();
        if (k == CON_F10 || k == 3) { res = MONI_LOCAL; goto fin; }
        if ((k >= 32 && k <= 126) || k == 8 || k == 13 || k == 27)
            if (ncm_send_word(l, (long)k) != NCM_OK) goto fin;
    }
fin:
    intr_disarm();
    return res;
}
