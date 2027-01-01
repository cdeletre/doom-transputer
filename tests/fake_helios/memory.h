/* Substitut minimal de <memory.h> (Helios) : AllocFast. */
#ifndef __memory_h
#define __memory_h
#include <helios.h>
typedef struct Pool { void *Head, *Tail; } Pool;
typedef struct Carrier {
	unsigned char	*Addr;
	word		Size;
} Carrier;
Carrier *AllocFast (word, Pool *);
#endif
