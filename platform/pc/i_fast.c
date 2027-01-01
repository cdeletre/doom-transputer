/* i_fast.c -- run a function with its stack in the transputer's on-chip
 * RAM (Helios AllocFast + Accelerate). Elsewhere, a plain call. Strict C89.
 *
 * On a T800 the 4 KB of on-chip RAM has no wait states; external DRAM
 * costs extra cycles on every access, and all C locals live in memory.
 * This file includes no DOOM header: Helios and DOOM both define "byte".
 */
#include <stdio.h>
#include <string.h>

int I_FastCall (void (*fn) (void *), void *arg, int bytes);
int I_FastCode (void (*fn) (void));

#ifdef __TRAN
#include <helios.h>
#include <memory.h>
#include <nonansi.h>
#include <task.h>

static Carrier	*fast;
static int	tried, check, deepest, inside;

/* Prints the deepest use of the block so far (check mode). */
static void scan (void)
{
    int		i = 0, j, k;

    while (i < fast->Size && fast->Addr[i] == 0xA5)
	i++;
    if (fast->Size - i <= deepest)
	return;
    deepest = (int) fast->Size - i;
    printf ("I_FastCall: stack use %d of %d bytes, changed:", deepest, (int) fast->Size);
    for (j = 0; j < fast->Size; )
    {
	while (j < fast->Size && fast->Addr[j] == 0xA5)
	    j++;
	k = j;
	/* a run of 16 equal bytes ends a changed range (untouched 0xA5) */
	while (j < fast->Size && (fast->Addr[j] != 0xA5 || (j + 16 < fast->Size
		&& memcmp (fast->Addr + j, fast->Addr + j + 1, 15) != 0)))
	    j++;
	if (j > k)
	    printf (" %d-%d", k, j - 1);
    }
    printf ("\n");
}

/* Returns the number of on-chip bytes used (0: plain call). */
/* bytes < 0: same with -bytes, and prints the deepest stack use so far */
/*  (the block is filled with 0xA5 and scanned after each call). */
int I_FastCall (void (*fn) (void *), void *arg, int bytes)
{
    if (!tried)
    {
	tried = 1;
	if (bytes < 0)
	{
	    check = 1;
	    bytes = -bytes;
	}
	for (; bytes >= 256 && fast == NULL; bytes -= 256)
	    fast = AllocFast (bytes, &MyTask->MemPool);
	if (fast)
	    printf ("I_FastCall: %d bytes of on-chip RAM at %p\n",
		    (int) fast->Size, (void *) fast->Addr);
	else
	    printf ("I_FastCall: no on-chip RAM\n");
	if (fast && check)
	    memset (fast->Addr, 0xA5, (size_t) fast->Size);
    }
    /* already on the on-chip stack (nested call): a second Accelerate */
    /*  would restart at the top of the same block */
    if (!fast || inside)
    {
	fn (arg);
	if (fast && check)
	    scan ();
	return 0;
    }
    inside = 1;
    Accelerate (fast, (VoidFnPtr) fn, sizeof (void *), arg);
    inside = 0;
    if (check)
	scan ();
    return (int) fast->Size;
}

/* Copies the module (source file) holding fn into on-chip RAM; later */
/*  calls and function pointers taken after this reach the copy. */
/*  Returns 1 if done. */
int I_FastCode (void (*fn) (void))
{
    word e = AccelerateCode ((VoidFnPtr) fn);

    printf ("I_FastCode: %s (%lx)\n", e < 0 ? "failed" : "module in on-chip RAM", (long) e);
    return e >= 0;
}
#else
int I_FastCode (void (*fn) (void))
{
    (void) fn;
    return 0;
}

int I_FastCall (void (*fn) (void *), void *arg, int bytes)
{
    (void) bytes;
    fn (arg);
    return 0;
}
#endif
