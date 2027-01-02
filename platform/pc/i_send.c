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
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define I_SENDMAX	8

int		I_SendOpen (int fd, long size, int nbuf);
int		I_SendUseLink (int link);
int		I_SendLinkEnd (int n);
int		I_SendForward (int link, int nodes);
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

#include "stripmsg.h"

/* i_dlink.c: links in dumb mode, shared with LOGIC's traffic */
int	I_DumbLink (int link);
int	I_DumbSyncOut (int link);
int	I_DumbSyncIn (int link);
int	I_DumbIn (int link, void* p, long n);
int	I_DumbInWait (int link, void* p, long n);
int	I_DumbOut (int link, const void* p, long n);
int	I_DLinkIsMsg (const unsigned char* p);
long	I_DLinkMsgLen (const unsigned char* p);
int	I_DLinkPassUp (const unsigned char* msg, long n);

static int		slink = -1;	/* -stripdumb: a link in dumb mode */
/* -forward: images to pass on, from up to 3 links */
#define FWLINKS	3
static int		nfw;
static int		flink[FWLINKS];
static int		fwnodes[FWLINKS];	/* render nodes behind it */
static unsigned char*	fwbuf[FWLINKS];
static Semaphore	fwdone;		/* one forwarded stream has ended */
/* -dlinkdebug (i_dlink.c Watch): 1 header, 2 body, 3 out, 4 up, 9 end */
static volatile int	fwst[FWLINKS], fwends[FWLINKS];
static volatile long	fwmsgs[FWLINKS];
static volatile int	wrst;		/* Writer: 1 a buffer, 2 out */
static volatile long	wrmsgs;
/* the largest image passed on: -logic nodes send them not doubled */
#define FWMAX	(STRIPMSG_HDRSIZE + 768 + 4 + 4L*STRIPMSG_MAXHOLES \
		 + STRIPMSG_PIXBYTES (STRIPMSG_SINGLE, 320))
#define DLNK_HDR	12	/* i_dlink.c */


static int Out (unsigned char* p, long n)
{
    return I_DumbOut (slink, p, n);
}

/* -forward: the images of the render nodes behind link flink[k] (in */
/*  dumb mode, the same stream as ours), message by message onto our link */
/*  to the GDS-II, between our own; their zero headers too, which end */
/*  their streams for the GDS-II: after fwnodes[k] of them, that is all */
#define In(p, n)	I_DumbIn (link, (p), (n))

static void Forwarder (int k)
{
    unsigned char	*p;
    int			i, link = flink[k], ends = 0;
    long		n = 0, holes;
    stripmsg_t		msg;
    const char*		why = "no sync";

    if (!I_DumbSyncIn (link))	/* what Helios left on the link */
	goto end;
    while (ends < fwnodes[k])
    {
	p = fwbuf[k];
	fwst[k] = 1;
	why = "nothing";
	/* its returns to LOGIC come on this link too (i_dlink.c); the */
	/*  first byte may come late (that node still starting) */
	if (!I_DumbInWait (link, p, DLNK_HDR))
	    goto end;
	if (I_DLinkIsMsg (p))
	{
	    n = I_DLinkMsgLen (p);
	    fwst[k] = 4;
	    why = "bad return";
	    if (n < 0 || DLNK_HDR + n > FWMAX || !In (p + DLNK_HDR, n))
		goto end;
	    why = "cannot pass a return up";
	    if (!I_DLinkPassUp (p, DLNK_HDR + n))
	    {
		failed = 1;
		goto end;
	    }
	    continue;
	}
	fwst[k] = 2;
	why = "truncated header";
	if (!In (p + DLNK_HDR, STRIPMSG_HDRSIZE - DLNK_HDR))
	    goto end;
	for (i = 0; i < STRIPMSG_HDRSIZE && !p[i]; i++)
	    ;
	if (i == STRIPMSG_HDRSIZE)
	{
	    why = "cannot pass an end on";
	    if (!Out (p, STRIPMSG_HDRSIZE))
	    {
		failed = 1;
		goto end;
	    }
	    ends++;
	    fwends[k] = ends;
	    continue;
	}
	why = "not a strip message";
	if (!StripMsg_GetHeader (p, &msg))
	    goto end;
	why = "truncated image";
	n = STRIPMSG_HDRSIZE;
	if ((msg.flags & STRIPMSG_PALETTE) && !In (p + n, 768))
	    goto end;
	n += msg.flags & STRIPMSG_PALETTE ? 768 : 0;
	if (msg.flags & STRIPMSG_HOLES)
	{
	    if (!In (p + n, 4))
		goto end;
	    holes = p[n] | ((long) p[n+1] << 8);
	    n += 4;
	    if (holes > STRIPMSG_MAXHOLES || !In (p + n, 4 * holes))
		goto end;
	    n += 4 * holes;
	}
	why = "image too big";
	if (n + STRIPMSG_PIXBYTES (msg.flags, msg.width) > FWMAX)
	    goto end;
	why = "truncated image";
	if (!In (p + n, STRIPMSG_PIXBYTES (msg.flags, msg.width)))
	    goto end;
	n += STRIPMSG_PIXBYTES (msg.flags, msg.width);
	fwst[k] = 3;
	fwmsgs[k]++;
	why = "cannot pass an image on";
	if (!Out (p, n))
	{
	    failed = 1;
	    goto end;
	}
    }
    why = NULL;
end:
    if (why)
	fprintf (stderr, "I_SendForward: link %d, %s (%ld bytes, %d of %d "
		 "ends, %ld images)\n", link, why, n, ends, fwnodes[k],
		 fwmsgs[k]);
    fwst[k] = 9;
    Signal (&fwdone);
}
#undef In

static void Writer (void)
{
    int		k = 0;

    for (;;)
    {
	wrst = 1;
	Wait (&ready);
	wrst = 2;
	wrmsgs++;
	if (!failed && (slink >= 0 ? !Out (buf[k], len[k])
			: !WriteAll (sfd, buf[k], len[k])))
	    failed = 1;
	Signal (&freeb);
	k = (k + 1) % nbufs;
    }
}
#endif

/* -dlinkdebug: the state of the writer and of the forwarders, for the */
/*  line i_dlink.c prints every minute */
void I_SendWatch (char* s)
{
#ifdef __TRAN
    int		k, n;

    n = sprintf (s, " wr %d/%ld%s fw", wrst, wrmsgs, failed ? " FAILED" : "");
    for (k = 0; k < nfw; k++)
	n += sprintf (s + n, " %d:%d/%ld/%d", flink[k], fwst[k], fwmsgs[k],
		      fwends[k]);
#else
    s[0] = 0;
#endif
}

/* -stripdumb: before I_SendOpen, the stream goes on this link, in dumb */
/*  mode, instead of a file descriptor (Helios only); the sync is sent */
/*  on it at once. Returns 0 if the link cannot be had. */
int I_SendUseLink (int link)
{
#ifdef __TRAN
    if (!I_DumbSyncOut (link))
	return 0;
    slink = link;
    return 1;
#else
    (void) link;
    return 0;
#endif
}

/* after I_SendFlush, on the link of I_SendUseLink: n zero bytes, the */
/*  end of the stream. Returns 1 without such a link, 0 if it fails. */
int I_SendLinkEnd (int n)
{
#ifdef __TRAN
    static unsigned char zeros[64];

    if (slink < 0)
	return 1;
    if (n > (int) sizeof zeros)
	return 0;
    while (nfw > 0)		/* the nodes behind us have ended first */
    {
	Wait (&fwdone);
	nfw--;
    }
    return Out (zeros, n);
#else
    (void) n;
    return 1;
#endif
}

/* -forward L [n], after I_SendUseLink: pass on the images arriving on */
/*  link L in dumb mode, from the n render nodes behind it (-stripdumb; */
/*  one relay may pass on those of others). Up to FWLINKS links. Returns */
/*  0 if the link cannot be had. */
int I_SendForward (int link, int nodes)
{
#ifdef __TRAN
    if (slink < 0 || nfw >= FWLINKS || nodes < 1 || !I_DumbLink (link))
	return 0;
    fwbuf[nfw] = (unsigned char *) malloc ((size_t) FWMAX);
    if (!fwbuf[nfw])
	return 0;
    if (!nfw)
	InitSemaphore (&fwdone, 0);
    flink[nfw] = link;
    fwnodes[nfw] = nodes;
    if (!Fork (2000, (VoidFnPtr) Forwarder, sizeof (int), nfw))
	return 0;
    nfw++;
    return 1;
#else
    (void) link;
    (void) nodes;
    return 0;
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
