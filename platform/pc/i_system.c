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
