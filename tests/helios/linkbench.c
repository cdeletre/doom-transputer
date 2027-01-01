/*
 * linkbench.c -- the processor time that receiving costs under Helios,
 * through a pipe or through a link in "dumb" mode. Helios C, strict C89.
 *
 *   linkbench pipe send N     writes N blocks of 64000 bytes on fd 4
 *   linkbench pipe recv N     reads them from fd 4
 *   linkbench dumb send N L   the same on link L in dumb mode (LinkOut)
 *   linkbench dumb recv N L   (LinkIn)
 *
 * The receiver counts, in a process of its own, how much processor time
 * is left over while it receives, against 1 s counted beforehand with
 * nothing else to do: what is not left over is the cost of receiving.
 * A link is set to dumb mode as pa_c.c does it (Configure, AllocLink);
 * the receiver first, then the sender 1 s later, which sends 2 s later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <helios.h>
#include <codes.h>
#include <syslib.h>
#include <link.h>
#include <process.h>
#include <asm.h>

#define BLOCK	64000L

static volatile unsigned long	spins;

static void Spinner (void)
{
    for (;;)
	spins++;
}

static unsigned long Ticks (void)
{
    return (unsigned long) (unsigned int) ldtimer_ ();
}

static double Secs (unsigned long t0)
{
    return (double) ((Ticks () - t0) & 0xffffffffUL)
	/ (ldpri_ () ? 15625.0 : 1000000.0);
}

static int Dumb (int link)
{
    LinkInfo	info;
    LinkConf	conf;

    if (LinkData (link, &info) < Err_Null)
	return 0;
    conf.Flags = info.Flags;
    conf.Id = info.Id;
    conf.Mode = Link_Mode_Dumb;
    conf.State = Link_State_Dumb;
    if (Configure (conf) < Err_Null)
	return 0;
    return AllocLink (link) >= Err_Null;
}

static int ReadAll (int fd, char* p, long n)
{
    long	k;

    while (n > 0)
    {
	k = (long) read (fd, p, (unsigned) n);
	if (k <= 0)
	    return 0;
	p += k;
	n -= k;
    }
    return 1;
}

static int WriteAll (int fd, char* p, long n)
{
    long	k;

    while (n > 0)
    {
	k = (long) write (fd, p, (unsigned) n);
	if (k <= 0)
	    return 0;
	p += k;
	n -= k;
    }
    return 1;
}

int main (int argc, char** argv)
{
    int			dumb, recv, link = -1;
    long		n, i;
    char*		buf;
    unsigned long	t0, s0;
    double		idle, secs, left;

    if (argc < 4 || (strcmp (argv[1], "pipe") && strcmp (argv[1], "dumb"))
	|| (strcmp (argv[2], "send") && strcmp (argv[2], "recv")))
    {
	fprintf (stderr, "usage: linkbench pipe|dumb send|recv N [link]\n");
	return 1;
    }
    dumb = !strcmp (argv[1], "dumb");
    recv = !strcmp (argv[2], "recv");
    n = atol (argv[3]);
    if (dumb)
    {
	if (argc < 5)
	    return 1;
	link = atoi (argv[4]);
    }
    buf = (char *) malloc ((size_t) BLOCK);
    if (!buf)
	return 2;
    memset (buf, 0x5a, (size_t) BLOCK);

    if (!recv)
    {
	if (dumb)
	{
	    Delay ((word) 1000000);
	    if (!Dumb (link))
	    {
		fprintf (stderr, "linkbench: link %d not set to dumb\n", link);
		return 3;
	    }
	    Delay ((word) 2000000);
	}
	for (i = 0; i < n; i++)
	    if (dumb ? LinkOut (BLOCK, link, buf, 30000000) != Err_Null
		: !WriteAll (4, buf, BLOCK))
	    {
		fprintf (stderr, "linkbench: send failed at block %ld\n", i);
		return 4;
	    }
	return 0;
    }

    if (dumb && !Dumb (link))
    {
	fprintf (stderr, "linkbench: link %d not set to dumb\n", link);
	return 3;
    }
    if (!Fork (1000, (VoidFnPtr) Spinner, 0))
	return 2;
    Delay ((word) 100000);
    t0 = Ticks ();
    s0 = spins;
    Delay ((word) 1000000);
    idle = (double) (spins - s0) / Secs (t0);

    /* the first block arrives whenever the sender starts: not counted */
    if (dumb ? LinkIn (BLOCK, link, buf, 30000000) != Err_Null
	: !ReadAll (4, buf, BLOCK))
    {
	fprintf (stderr, "linkbench: nothing received\n");
	return 4;
    }
    t0 = Ticks ();
    s0 = spins;
    for (i = 1; i < n; i++)
	if (dumb ? LinkIn (BLOCK, link, buf, 30000000) != Err_Null
	    : !ReadAll (4, buf, BLOCK))
	{
	    fprintf (stderr, "linkbench: receive failed at block %ld\n", i);
	    return 4;
	}
    secs = Secs (t0);
    left = (double) (spins - s0) / secs / idle;
    printf ("linkbench %s: %ld blocks of %ld bytes in %.2f s, %.2f Mo/s, "
	    "%.0f%% of the processor left over, %.1f ms used per block\n",
	    argv[1], n - 1, BLOCK, secs, (n - 1) * BLOCK / secs / 1e6,
	    100.0 * left, 1000.0 * secs * (1.0 - left) / (n - 1));
    return 0;
}
