/* Substitut minimal de <sem.h> (Helios) pour verifier sur PC que
 * gds/helios/gdsrecv.c compile. Memes prototypes que l'original. */
#ifndef __sem_h
#define __sem_h
typedef struct Semaphore {
	long	Count;
	void	*Head;
	void	*Tail;
} Semaphore;
void InitSemaphore (Semaphore *, long);
void Wait (Semaphore *);
void Signal (Semaphore *);
int TestWait (Semaphore *);
#endif
