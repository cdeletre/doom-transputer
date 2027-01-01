/* i_send.c -- strip stream to the GDS-II, sent in the background. Strict C89.
 *
 * A ring of message buffers (2 to I_SENDMAX). The renderer fills one
 * (I_SendBuffer) and queues it (I_SendQueue); on Helios a writer process
 * (Fork) writes them to the link while the next frames are rendered, so a
 * strip no longer stops the renderer, and with more than two buffers a
 * node can run a few frames ahead: the strips of the four nodes do not
 * cost the same from frame to frame, and the GDS-II waits for all four.
 * Elsewhere, I_SendQueue writes at once. This file includes no DOOM header: Helios and DOOM both
 * define "byte" and "boolean".
 */
#include <stdlib.h>
#include <unistd.h>

#define I_SENDMAX	8

int		I_SendOpen (int fd, long size, int nbuf);
int		I_SendUseLink (int link, const char* sync, int n);
int		I_SendLinkEnd (int n);
unsigned char*	I_SendBuffer (void);
void		I_SendQueue (long len);
int		I_SendFlush (void);

static int		sfd = -1;
static unsigned char*	buf[I_SENDMAX];
static long		len[I_SENDMAX];
static int		nbufs;
static int		cur;		/* buffer the renderer fills next */
static int		failed;

static int WriteAll (int fd, const unsigned char* p, long n)
{
    long	k;

    while (n > 0)
    {
	k = (long) write (fd, (char *) p, (unsigned int) n);
	if (k <= 0)
	    return 0;
	p += k;
	n -= k;
    }
    return 1;
}

#ifdef __TRAN
#include <sem.h>
#include <process.h>

static Semaphore	freeb;		/* buffers the renderer may fill */
static Semaphore	ready;		/* buffers queued for the writer */

#include <helios.h>
#include <codes.h>
#include <link.h>

static int		slink = -1;	/* -stripdumb: a link in dumb mode */

/* the link in dumb mode (linkdumb put it there) and allocated to us */
static int UseLink (int link)
{
    LinkInfo	info;
    LinkConf	conf;

    if (LinkData (link, &info) < Err_Null)
	return 0;
    if (info.Mode != Link_Mode_Dumb)
    {
	conf.Flags = info.Flags;
	conf.Id = info.Id;
	conf.Mode = Link_Mode_Dumb;
	conf.State = Link_State_Dumb;
	if (Configure (conf) < Err_Null)
	    return 0;
    }
    return AllocLink (link) >= Err_Null;
}

static void Writer (void)
{
    int		k = 0;

    for (;;)
    {
	Wait (&ready);
	if (!failed && (slink >= 0
			? LinkOut (len[k], slink, buf[k], 600 * OneSec)
			  != Err_Null
			: !WriteAll (sfd, buf[k], len[k])))
	    failed = 1;
	Signal (&freeb);
	k = (k + 1) % nbufs;
    }
}
#endif

/* -stripdumb: before I_SendOpen, the stream goes on this link, in dumb */
/*  mode, instead of a file descriptor (Helios only); the n bytes of sync */
/*  are sent on it at once. Returns 0 if the link cannot be had. */
int I_SendUseLink (int link, const char* sync, int n)
{
#ifdef __TRAN
    if (!UseLink (link)
	|| LinkOut (n, link, (void *) sync, 600 * OneSec) != Err_Null)
	return 0;
    slink = link;
    return 1;
#else
    (void) link;
    (void) sync;
    (void) n;
    return 0;
#endif
}

/* after I_SendFlush, on the link of I_SendUseLink: n zero bytes, the */
/*  end of the stream. Returns 1 without such a link, 0 if it fails. */
int I_SendLinkEnd (int n)
{
#ifdef __TRAN
    static char	zeros[64];

    if (slink < 0)
	return 1;
    if (n > (int) sizeof zeros)
	return 0;
    return LinkOut (n, slink, zeros, 60 * OneSec) == Err_Null;
#else
    (void) n;
    return 1;
#endif
}

/* nbuf buffers of size bytes (nbuf clamped to 1..I_SENDMAX). Returns 0 */
/*  if out of memory (or the writer cannot start). */
int I_SendOpen (int fd, long size, int nbuf)
{
    int		i;

    sfd = fd;
    nbufs = nbuf < 1 ? 1 : nbuf > I_SENDMAX ? I_SENDMAX : nbuf;
    for (i = 0; i < nbufs; i++)
    {
	buf[i] = (unsigned char *) malloc ((size_t) size);
	if (!buf[i])
	    return 0;
    }
#ifdef __TRAN
    InitSemaphore (&freeb, nbufs);
    InitSemaphore (&ready, 0);
    if (!Fork (2000, (VoidFnPtr) Writer, 0))
	return 0;
#endif
    return 1;
}

/* A free buffer (waits for the writer if both are queued); NULL after */
/*  a write error. Each call must be followed by one I_SendQueue. */
unsigned char* I_SendBuffer (void)
{
#ifdef __TRAN
    Wait (&freeb);
#endif
    return failed ? NULL : buf[cur];
}

/* Sends the first n bytes of the buffer I_SendBuffer returned. */
void I_SendQueue (long n)
{
    len[cur] = n;
#ifdef __TRAN
    cur = (cur + 1) % nbufs;
    Signal (&ready);
#else
    if (!WriteAll (sfd, buf[cur], n))
	failed = 1;
    cur = (cur + 1) % nbufs;
#endif
}

/* Waits until everything queued is written; returns 0 after an error. */
int I_SendFlush (void)
{
#ifdef __TRAN
    int		i;

    for (i = 0; i < nbufs; i++)
	Wait (&freeb);
    for (i = 0; i < nbufs; i++)
	Signal (&freeb);
#endif
    return !failed;
}
