/* i_dlink.c -- the central logic node's traffic on links in dumb mode
 * (Helios), out of Helios: LOGIC's snapshots to the render nodes and
 * their returns, through relays that pass on what is not theirs; and the
 * primitives i_send.c shares for the images (a link in dumb mode is set
 * up once, one whole message at a time on it, one sync per direction).
 * Strict C89. This file includes no DOOM header: Helios and DOOM both
 * define "byte" and "boolean".
 *
 * A message: 'DLNK', node (32 bits LE), n (32 bits LE), then the n bytes
 * given to I_LinkWrite for that node's descriptor; n = 0: that node's
 * stream has ended. Before the first one, each direction of a link
 * carries STRIPMSG_SYNC once (what Helios left there is skipped).
 *
 * Options:
 *   LOGIC:       -nodelink i L  render node i's descriptors are link L;
 *                several nodes on one link: a relay and the nodes behind
 *   render node: -snaplink L k  its descriptors are link L, it is node k
 *                -snapfwd C j   node j is behind link C: its snapshots go
 *                on there; its returns come back with its images, which
 *                -forward C passes on (I_DLinkPassUp)
 * Elsewhere than on Helios, nothing is ever on a dumb link.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stripmsg.h"

#define DLNK_HDR	12
#define DLNK_MAXNODES	32
#define DLNK_MAXSLOTS	4	/* LOGIC: -nodedepth, at most 4 (d_logic.c) */

void	I_DLinkInit (long maxmsg, int snapin, int retout, int tonode0,
		     int fromnode0);
int	I_DLinkRead (int fd, void* buf, long len);
int	I_DLinkWrite (int fd, const void* buf, long len);
void	I_DLinkEnd (void);
void	I_DLinkNodeEnd (void);
int	I_DLinkIsMsg (const unsigned char* p);
long	I_DLinkMsgLen (const unsigned char* p);
int	I_DLinkPassUp (const unsigned char* msg, long n);
int	I_DumbLink (int link);
int	I_DumbSyncOut (int link);
int	I_DumbSyncIn (int link);
int	I_DumbIn (int link, void* p, long n);
int	I_DumbInWait (int link, void* p, long n);
int	I_DumbOut (int link, const void* p, long n);

static unsigned long GetLE (const unsigned char* p)
{
    return p[0] | ((unsigned long) p[1] << 8) | ((unsigned long) p[2] << 16)
	| ((unsigned long) p[3] << 24);
}

/* a message of the format above? */
int I_DLinkIsMsg (const unsigned char* p)
{
    return p[0] == 'D' && p[1] == 'L' && p[2] == 'N' && p[3] == 'K';
}

/* the n of a message header */
long I_DLinkMsgLen (const unsigned char* p)
{
    return (long) GetLE (p + 8);
}

#ifdef __TRAN
#include <helios.h>
#include <codes.h>
#include <link.h>
#include <sem.h>
#include <process.h>
#include <syslib.h>

extern int	myargc;
extern char**	myargv;

#define TIMEOUT	(600 * OneSec)
/* the syncs wait longer: at the start, the far end may still be loading */
/*  the WAD through Helios (R_Init, more than 600 s on 12 emulated nodes). */
/*  A timeout is at most 2^31 us: tried again, a partial sync is skipped */
/*  by the reader (I_DumbSyncIn) */
#define SYNCTRIES	6

static void PutLE (unsigned char* p, unsigned long v)
{
    p[0] = (unsigned char) (v & 255);
    p[1] = (unsigned char) ((v >> 8) & 255);
    p[2] = (unsigned char) ((v >> 16) & 255);
    p[3] = (unsigned char) ((v >> 24) & 255);
}


static int		used[4], syncout[4];
static Semaphore	lock[4];	/* one whole message at a time */

/* link in dumb mode and allocated to us, once */
int I_DumbLink (int link)
{
    LinkInfo	info;
    LinkConf	conf;

    if (link < 0 || link > 3)
	return 0;
    if (used[link])
	return 1;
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
    if (AllocLink (link) < Err_Null)
	return 0;
    InitSemaphore (&lock[link], 1);
    used[link] = 1;
    return 1;
}

int I_DumbIn (int link, void* p, long n)
{
    return n == 0 || LinkIn (n, link, p, TIMEOUT) == Err_Null;
}

/* the same for the start of a message: its first byte may come late (a */
/*  node behind still starting), waited for SYNCTRIES times TIMEOUT */
int I_DumbInWait (int link, void* p, long n)
{
    int		t;

    if (n == 0)
	return 1;
    for (t = 0; t < SYNCTRIES; t++)
	if (LinkIn (1, link, p, TIMEOUT) == Err_Null)
	    return I_DumbIn (link, (unsigned char *) p + 1, n - 1);
    return 0;
}

static volatile int	outst[4];

static int Out2 (int link, const void* a, long na, const void* b, long nb)
{
    int		ok;

    outst[link] = 1;
    Wait (&lock[link]);
    outst[link] = 2;
    ok = LinkOut (na, link, (void *) a, TIMEOUT) == Err_Null
	&& (nb == 0 || LinkOut (nb, link, (void *) b, TIMEOUT) == Err_Null);
    outst[link] = 0;
    Signal (&lock[link]);
    return ok;
}

int I_DumbOut (int link, const void* p, long n)
{
    return Out2 (link, p, n, p, 0);
}

/* the sync, the first time this link is written to */
int I_DumbSyncOut (int link)
{
    int		ok = 1;

    if (!I_DumbLink (link))
	return 0;
    Wait (&lock[link]);
    if (!syncout[link])
    {
	int	t;

	for (t = 0, ok = 0; !ok && t < SYNCTRIES; t++)
	    ok = LinkOut (STRIPMSG_SYNCLEN, link, STRIPMSG_SYNC, TIMEOUT)
		== Err_Null;
	syncout[link] = 1;
    }
    Signal (&lock[link]);
    return ok;
}

/* skips to the sync (once per link, by its only reader) */
int I_DumbSyncIn (int link)
{
    unsigned char	c;
    int			k = 0, t = 0;

    while (k < STRIPMSG_SYNCLEN)
    {
	if (!I_DumbIn (link, &c, 1))
	{
	    if (++t < SYNCTRIES)
		continue;
	    return 0;
	}
	if (c == (unsigned char) STRIPMSG_SYNC[k])
	    k++;
	else
	    k = c == (unsigned char) STRIPMSG_SYNC[0];
    }
    return 1;
}

/* one render node's stream: whole messages (header included), in up to */
/*  nslot slots. A render node: one slot, allocated once. LOGIC: one slot */
/*  per snapshot in flight (-nodedepth), each allocated at the size of the */
/*  return that fills it: with one slot, a second return arriving before */
/*  LOGIC read the first would stop its Reader, and with it the returns */
/*  of every node on that link, the one LOGIC waits for among them. */
typedef struct
{
    int			link;
    int			local;	/* read here; else passed on down link */
    unsigned char*	slot[DLNK_MAXSLOTS];
    long		slen[DLNK_MAXSLOTS];
    int			nslot, head, tail;
    int			dyn;	/* slots malloc'd per message (LOGIC) */
    unsigned char*	buf;	/* the message I_DLinkRead reads */
    long		len, pos;
    int			have;	/* the reader (I_DLinkRead) holds buf */
    int			ended;
    Semaphore		full, empty;
} chan_t;

static chan_t*		chans[DLNK_MAXNODES];

/* -dlinkdebug: every minute, what each process waits for (Watch) */
static volatile int	rdst[4], rdnode[4];	/* Reader: 1 header, 2 its */
static volatile long	rdmsgs[4];		/*  chan free, 3 body, 9 end */
static volatile int	psst[DLNK_MAXNODES];	/* Passer: 1 a message, 2 */
static volatile long	psmsgs[DLNK_MAXNODES];	/*  out, 9 end */
static volatile int	waitfd = -1;		/* I_DLinkRead waiting */
static long		maxlen;
static int		islogic, self = -1, uplink = -1;
static int		fd_snapin, fd_retout, fd_tonode0, fd_fromnode0;
static int		nexpect[4];	/* ends each reader waits for */
static Semaphore	done;		/* a reader or passer has ended */
static int		nprocs;
static volatile int	dfailed;
static int		debug;		/* -dlinkdebug */
static int		nodedepth = 1;	/* LOGIC: -nodedepth */

static chan_t* NewChan (int node, int link, int local)
{
    chan_t*	c;

    if (node < 0 || node >= DLNK_MAXNODES || chans[node]
	|| !I_DumbLink (link))
	return NULL;
    c = (chan_t *) malloc (sizeof (chan_t));
    if (!c)
	return NULL;
    c->dyn = islogic;
    c->nslot = islogic ? nodedepth : 1;
    c->head = c->tail = 0;
    c->slot[0] = NULL;
    if (!c->dyn)
    {
	c->slot[0] = (unsigned char *) malloc ((size_t) maxlen);
	if (!c->slot[0])
	    return NULL;
    }
    c->buf = NULL;
    c->link = link;
    c->local = local;
    c->len = c->pos = 0;
    c->have = c->ended = 0;
    InitSemaphore (&c->full, 0);
    InitSemaphore (&c->empty, c->nslot);
    chans[node] = c;
    return c;
}

/* every message arriving on link, to its node's channel */
static void Reader (int link)
{
    unsigned char	h[DLNK_HDR];
    unsigned char*	b;
    int			ends = 0, node = -1, i;
    long		n = -1;
    chan_t*		c;
    const char*		why = "no sync";

    if (!I_DumbSyncIn (link))
	goto fail;
    while (ends < nexpect[link])
    {
	why = "nothing";
	rdst[link] = 1;
	if (!I_DumbInWait (link, h, DLNK_HDR))
	    goto fail;
	why = "not a message";
	if (!I_DLinkIsMsg (h))
	    goto fail;
	why = "bad node or size";
	node = (int) GetLE (h + 4);
	n = (long) GetLE (h + 8);
	c = node >= 0 && node < DLNK_MAXNODES ? chans[node] : NULL;
	if (!c || n < 0 || DLNK_HDR + n > maxlen
	    || (islogic && c->link != link))
	    goto fail;
	rdst[link] = 2;
	rdnode[link] = node;
	Wait (&c->empty);
	why = "no memory";
	b = c->dyn ? (unsigned char *) malloc ((size_t) (DLNK_HDR + n))
	    : c->slot[c->tail];
	if (!b)
	    goto fail;
	memcpy (b, h, DLNK_HDR);
	why = "truncated";
	rdst[link] = 3;
	if (!I_DumbIn (link, b + DLNK_HDR, n))
	    goto fail;
	c->slot[c->tail] = b;
	c->slen[c->tail] = DLNK_HDR + n;
	c->tail = (c->tail + 1) % c->nslot;
	rdmsgs[link]++;
	Signal (&c->full);
	if (n == 0)
	    ends++;
    }
    rdst[link] = 9;
    Signal (&done);
    return;
fail:
    fprintf (stderr, "I_DLink: link %d, %s (%s, node %d, n %ld, %d of %d"
	     " ends)\n", link, why, islogic ? "LOGIC" : "render node", node,
	     n, ends, nexpect[link]);
    dfailed = 1;
    for (i = 0; i < DLNK_MAXNODES; i++)
	if (chans[i])
	    Signal (&chans[i]->full);
    Signal (&done);
}

/* a node behind this one: its messages from LOGIC, on down its link */
static void Passer (int node)
{
    chan_t*	c = chans[node];
    int		end;

    if (I_DumbSyncOut (c->link))
	for (;;)
	{
	    psst[node] = 1;
	    Wait (&c->full);
	    if (dfailed)
		break;
	    c->buf = c->slot[c->head];
	    c->len = c->slen[c->head];
	    c->head = (c->head + 1) % c->nslot;
	    end = c->len == DLNK_HDR;
	    psst[node] = 2;
	    psmsgs[node]++;
	    if (!I_DumbOut (c->link, c->buf, c->len))
	    {
		fprintf (stderr, "I_DLink: cannot pass node %d's message on"
			 " link %d\n", node, c->link);
		dfailed = 1;
	    }
	    Signal (&c->empty);
	    if (dfailed || end)
		break;
	}
    psst[node] = 9;
    Signal (&done);
}

void	I_SendWatch (char* s);	/* i_send.c: the relays' state */

/* -dlinkdebug: every 60 s, one line of what this node waits for */
static void Watch (void)
{
    static char	s[512];
    int		t, l, i, n;

    for (t = 1; ; t++)
    {
	Delay (60 * OneSec);
	n = sprintf (s, "DLW %s%d %dmin wait%d rd", islogic ? "L" : "n",
		     islogic ? 0 : self, t, waitfd);
	for (l = 0; l < 4; l++)
	    if (nexpect[l])
		n += sprintf (s + n, " %d:%d/%d/%ld", l, rdst[l], rdnode[l],
			      rdmsgs[l]);
	n += sprintf (s + n, " ps");
	for (i = 0; i < DLNK_MAXNODES; i++)
	    if (chans[i] && !chans[i]->local)
		n += sprintf (s + n, " %d:%d/%ld", i, psst[i], psmsgs[i]);
	n += sprintf (s + n, " out %d%d%d%d", outst[0], outst[1], outst[2],
		      outst[3]);
	I_SendWatch (s + n);
	fprintf (stderr, "%s\n", s);
    }
}

static int Start (VoidFnPtr fn, int arg)
{
    if (!Fork (2000, fn, sizeof (int), arg))
	return 0;
    nprocs++;
    return 1;
}

/* maxmsg: the largest n; the descriptors d_logic.c reads and writes */
void I_DLinkInit (long maxmsg, int snapin, int retout, int tonode0,
		  int fromnode0)
{
    int		p, i, l;

    fd_snapin = snapin;
    fd_retout = retout;
    fd_tonode0 = tonode0;
    fd_fromnode0 = fromnode0;
    maxlen = DLNK_HDR + maxmsg;
    InitSemaphore (&done, 0);
    for (p = 1; p < myargc; p++)
	if (!strcmp (myargv[p], "-dlinkdebug"))
	    debug = 1;
	else if (!strcmp (myargv[p], "-nodedepth") && p < myargc - 1)
	{
	    nodedepth = atoi (myargv[p+1]);
	    if (nodedepth < 1 || nodedepth > DLNK_MAXSLOTS)
		nodedepth = 1;	/* d_logic.c refuses it */
	}
    for (p = 1; p < myargc - 2; p++)
    {
	if (!strcmp (myargv[p], "-nodelink"))
	{
	    islogic = 1;
	    i = atoi (myargv[p+1]);
	    l = atoi (myargv[p+2]);
	    if (!NewChan (i, l, 1))
		goto fail;
	    nexpect[l]++;
	}
	else if (!strcmp (myargv[p], "-snaplink"))
	{
	    uplink = atoi (myargv[p+1]);
	    self = atoi (myargv[p+2]);
	    if (!NewChan (self, uplink, 1))
		goto fail;
	    nexpect[uplink]++;
	}
    }
    if (!islogic && uplink < 0)
	return;
    for (p = 1; p < myargc - 2; p++)
	if (!strcmp (myargv[p], "-snapfwd"))
	{
	    l = atoi (myargv[p+1]);
	    i = atoi (myargv[p+2]);
	    if (uplink < 0 || !NewChan (i, l, 0) || !Start ((VoidFnPtr) Passer, i))
		goto fail;
	    nexpect[uplink]++;
	}
    /* the readers first: a sync only goes once the other end reads */
    /*  (LOGIC and a relay each wait for the other's) */
    for (l = 0; l < 4; l++)
	if (nexpect[l] && !Start ((VoidFnPtr) Reader, l))
	    goto fail;
    for (l = 0; l < 4; l++)
	if (nexpect[l] && (islogic || l == uplink) && !I_DumbSyncOut (l))
	    goto fail;
    if (islogic)
	atexit (I_DLinkEnd);
    if (debug)
	Fork (2000, (VoidFnPtr) Watch, 0);
    return;
fail:
    fprintf (stderr, "I_DLinkInit: the dumb links cannot be set up\n");
    exit (1);
}

static chan_t* ChanOf (int fd, int reading)
{
    int		i;

    if (islogic)
    {
	i = fd - (reading ? fd_fromnode0 : fd_tonode0);
	if (i < 0 || i % 2)
	    return NULL;
	i /= 2;
	return i < DLNK_MAXNODES ? chans[i] : NULL;
    }
    if (self >= 0 && fd == (reading ? fd_snapin : fd_retout))
	return chans[self];
    return NULL;
}

/* -1: fd is not on a dumb link; 0: the stream has ended (or failed) */
int I_DLinkRead (int fd, void* buf, long len)
{
    chan_t*		c = ChanOf (fd, 1);
    unsigned char*	p = (unsigned char *) buf;
    long		k;

    if (!c)
	return -1;
    while (len > 0)
    {
	if (c->ended || dfailed)
	    return 0;
	if (!c->have)
	{
	    waitfd = fd;
	    Wait (&c->full);
	    waitfd = -1;
	    if (dfailed)
		return 0;
	    c->buf = c->slot[c->head];
	    c->len = c->slen[c->head];
	    c->head = (c->head + 1) % c->nslot;
	    c->have = 1;
	    c->pos = DLNK_HDR;
	    if (c->len == DLNK_HDR)
	    {
		c->ended = 1;	/* buf kept: nothing more comes */
		return 0;
	    }
	}
	k = c->len - c->pos < len ? c->len - c->pos : len;
	memcpy (p, c->buf + c->pos, (size_t) k);
	c->pos += k;
	p += k;
	len -= k;
	if (c->pos == c->len)
	{
	    c->have = 0;
	    if (c->dyn)
		free (c->buf);
	    c->buf = NULL;
	    Signal (&c->empty);
	}
    }
    return 1;
}

/* the node of fd, as one message: on LOGIC, to the render node; on a */
/*  render node, its return to LOGIC */
static int Send (int node, int link, const void* buf, long len)
{
    unsigned char	h[DLNK_HDR];

    h[0] = 'D'; h[1] = 'L'; h[2] = 'N'; h[3] = 'K';
    PutLE (h + 4, (unsigned long) node);
    PutLE (h + 8, (unsigned long) len);
    return Out2 (link, h, DLNK_HDR, buf, len);
}

int I_DLinkWrite (int fd, const void* buf, long len)
{
    chan_t*	c = ChanOf (fd, 0);

    if (!c)
	return -1;
    if (dfailed)
	return 0;
    return Send (islogic ? (fd - fd_tonode0) / 2 : self, c->link, buf, len);
}

/* a relay: the message (header included) of a node behind it, up to LOGIC */
int I_DLinkPassUp (const unsigned char* msg, long n)
{
    return uplink >= 0 && !dfailed && I_DumbOut (uplink, msg, n);
}

/* LOGIC (at exit, after its last returns): the end to every node; a */
/*  render node (before its images end): its end to LOGIC. Then waits */
/*  for the readers and passers: none may be left in LinkIn at exit. */
void I_DLinkEnd (void)
{
    static int	ended;
    int		i;

    if (ended || (!islogic && self < 0))
	return;
    ended = 1;
    if (islogic)
    {
	for (i = 0; i < DLNK_MAXNODES; i++)
	    if (chans[i])
		Send (i, chans[i]->link, "", 0);
    }
    else if (!Send (self, uplink, "", 0))
	fprintf (stderr, "I_DLink: render node %d cannot send its end\n", self);
    for (i = 0; i < nprocs; i++)
	Wait (&done);
    if (debug || dfailed)
	fprintf (stderr, "I_DLink: %s %d has ended%s\n",
		 islogic ? "LOGIC" : "render node", self,
		 dfailed ? ", after an error" : "");
}

/* I_DLinkEnd on a render node only (LOGIC's comes at exit, after its */
/*  last returns) */
void I_DLinkNodeEnd (void)
{
    if (!islogic)
	I_DLinkEnd ();
}

#else	/* no dumb link elsewhere */

void I_DLinkInit (long maxmsg, int snapin, int retout, int tonode0,
		  int fromnode0)
{
    (void) maxmsg; (void) snapin; (void) retout; (void) tonode0;
    (void) fromnode0;
}

int I_DLinkRead (int fd, void* buf, long len)
{
    (void) fd; (void) buf; (void) len;
    return -1;
}

int I_DLinkWrite (int fd, const void* buf, long len)
{
    (void) fd; (void) buf; (void) len;
    return -1;
}

void I_DLinkEnd (void)
{
}

void I_DLinkNodeEnd (void)
{
}

int I_DLinkPassUp (const unsigned char* msg, long n)
{
    (void) msg; (void) n;
    return 0;
}

#endif
