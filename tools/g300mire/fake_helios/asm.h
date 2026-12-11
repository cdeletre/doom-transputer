/* Substitut minimal de <asm.h> (Helios) pour verifier sur PC que la
 * branche transputer de g300mire.c compile. Memes macros que l'original. */
#ifndef __asm_h
#define __asm_h
extern int _operate(int op, ...);
#define ldpri_()   _operate(0x1e)
#define ldtimer_() _operate(0x22)
#endif
