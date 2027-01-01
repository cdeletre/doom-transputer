/* Substitut minimal de <nonansi.h> (Helios) : Accelerate, AccelerateCode. */
#ifndef __nonansi_h
#define __nonansi_h
#include <helios.h>
#include <memory.h>
word AccelerateCode (VoidFnPtr function);
word Accelerate (Carrier *fastram, VoidFnPtr function, word argsize, ...);
#endif
