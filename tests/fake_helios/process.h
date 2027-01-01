/* Substitut minimal de <process.h> (Helios) pour verifier sur PC que
 * gds/helios/gdsrecv.c compile. Meme prototype de Fork que l'original. */
#ifndef __process_h
#define __process_h
#include <helios.h>
extern long Fork (long stacksize, VoidFnPtr fn, long argsize, ...);
#endif
