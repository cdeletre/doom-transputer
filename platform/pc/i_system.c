/*
 * i_system.c -- PC platform (headless reference / simulator node).
 *
 * The DOOM core is strict C89; this PC platform file may use POSIX
 * (gettimeofday) because it never runs on the transputer.
 */
#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/time.h>

#include "doomdef.h"
#include "m_misc.h"
#include "m_argv.h"
#include "i_video.h"
#include "i_sound.h"
#include "d_net.h"
#include "g_game.h"
#include "z_zone.h"

#include "i_system.h"

/* Zone size in MB, overridable with -mb <n> (useful to emulate 2 MB / 4 MB
   transputer nodes: the zone is what is left after code and Helios). */
static int	mb_used = 6;

static ticcmd_t	emptycmd;

void I_Tactile (int on, int off, int total)
{
    on = off = total = 0;
}

ticcmd_t* I_BaseTiccmd (void)
{
    return &emptycmd;
}

int I_GetHeapSize (void)
{
    return mb_used*1024*1024;
}

/* Largest block malloc gives now (to 1 KB), by bisection. */
static long LargestFree (void)
{
    long	lo = 0, hi = 64L << 20;
    void*	q;

    while (hi - lo > 1024)
    {
	long m = lo + (hi - lo) / 2;
	q = malloc ((size_t) m);
	if (q)
	{
	    free (q);
	    lo = m;
	}
	else
	    hi = m;
    }
    return lo;
}

/* -memreport: largest free block and total free memory, on stdout. */
/*  On a 2 MB grid node Helios itself needs some free memory while */
/*  DOOM runs (the network server starts netagent there). */
void I_MemReport (const char* when)
{
    static int	on = -1;
    long	total = 0;
    void*	head = NULL;
    void**	q;

    if (on < 0)
	on = M_CheckParm ("-memreport") != 0;
    if (!on)
	return;
    printf ("memreport %s: largest %ld KB", when, LargestFree () >> 10);
    /* total: chain 4 KB blocks, then give them back at once; at most */
    /*  64 MB, because on a PC (Linux) malloc does not fail: it would */
    /*  take all the RAM */
    while (total < (64L << 20) && (q = (void **) malloc (4096)) != NULL)
    {
	*q = head;
	head = q;
	total += 4096;
    }
    while (head)
    {
	q = (void **) head;
	head = *q;
	free (q);
    }
    printf (", total %ld KB\n", total >> 10);
    fflush (stdout);
}

byte* I_ZoneBase (int* size)
{
    byte*	zone;
    int		p;

    p = M_CheckParm ("-mb");
    if (p && p < myargc-1)
	mb_used = atoi (myargv[p+1]);

    p = M_CheckParm ("-zonekb");
    if (p && p < myargc-1)
	*size = atoi (myargv[p+1]) * 1024;
    else
	*size = mb_used*1024*1024;

    /* -zonefree n: the largest free block minus n KB, for what is */
    /*  allocated after the zone (lump directory, strip buffers) and */
    /*  for Helios itself; the free memory of a node varies a little */
    /*  from one boot to the next */
    p = M_CheckParm ("-zonefree");
    if (p && p < myargc-1)
    {
	*size = (int) (LargestFree () - atol (myargv[p+1]) * 1024L);
	if (*size < 64*1024)
	    I_Error ("I_ZoneBase: -zonefree %s leaves no zone", myargv[p+1]);
	printf ("I_ZoneBase: %i KB (-zonefree %s)\n", *size >> 10, myargv[p+1]);
    }

    zone = (byte *) malloc (*size);
    if (!zone)
	I_Error ("I_ZoneBase: can't allocate %i bytes", *size);
    return zone;
}

/* */
/* I_GetTime */
/* returns time in 1/35th second tics */
/* */
int I_GetTime (void)
{
    struct timeval	tp;
    static long		basetime = 0;
    long		newtics;
    static int		vtime = -1;
    static int		vclock = 0;

    /* -vtime: virtual clock, one tic per call. Makes screen wipes
       deterministic and removes their busy-wait (benchmarks, and the
       model for the transputer, where time comes from the master). */
    if (vtime < 0)
	vtime = M_CheckParm ("-vtime") ? 1 : 0;
    if (vtime)
	return vclock++;

    gettimeofday (&tp, NULL);
    if (!basetime)
	basetime = tp.tv_sec;
    newtics = (tp.tv_sec-basetime)*TICRATE + tp.tv_usec*TICRATE/1000000;
    return (int) newtics;
}

void I_Init (void)
{
    I_InitSound ();
}

void I_Quit (void)
{
    D_QuitNetGame ();
    I_ShutdownSound ();
    I_ShutdownMusic ();
    M_SaveDefaults ();
    I_ShutdownGraphics ();
    exit (0);
}

void I_WaitVBL (int count)
{
    count = 0;
}

void I_BeginRead (void)
{
}

void I_EndRead (void)
{
}

byte* I_AllocLow (int length)
{
    byte*	mem;

    mem = (byte *) malloc (length);
    if (!mem)
	I_Error ("I_AllocLow: can't allocate %i bytes", length);
    memset (mem, 0, length);
    return mem;
}

/* */
/* I_Error */
/* */
extern boolean demorecording;

void I_Error (char* error, ...)
{
    va_list	argptr;

    va_start (argptr, error);
    fprintf (stderr, "Error: ");
    vfprintf (stderr, error, argptr);
    fprintf (stderr, "\n");
    va_end (argptr);
    fflush (stderr);

    if (demorecording)
	G_CheckDemoStatus ();

    D_QuitNetGame ();
    I_ShutdownGraphics ();

    exit (-1);
}
