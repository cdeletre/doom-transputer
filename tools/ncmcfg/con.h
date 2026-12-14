/* Console du moniteur (une implantation par systeme). C89 strict.
 * Licence MIT (voir LICENSE). */
#ifndef CON_H
#define CON_H

#define CON_NONE (-1)
#define CON_F10  (-2)
#define CON_EXT  (-3)   /* autre touche etendue */

int  con_open(void);
void con_close(void);
void con_row(int y, const char *s);          /* s : VS_W caracteres */
void con_cursor(int x, int y);
int  con_key(void);                          /* CON_NONE, CON_F10, CON_EXT ou 0..255 */
void con_beep(void);
void con_sim_script(const char *keys);       /* con_sim.c seulement */

#endif
