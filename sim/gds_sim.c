/*
 * gds_sim.c -- PC simulator of the GDS-II side of the distributed renderer.
 *
 * Starts one DOOM render node per strip (separate processes, same demo,
 * so they run the game in lockstep exactly like the transputer nodes),
 * receives each node's strip through a pipe (stand-in for a transputer
 * link), assembles the 640x200 image, applies the vertical x2.4 scaling to
 * 640x480 exactly as the GDS-II will, and logs a CRC per frame in the same
 * format as the reference renderer (-framelog), so the two can be diffed.
 *
 * Usage:
 *   gds_sim [-framelog f] [-dumpdir d] [-dumpevery n] [-quiet]
 *           [-group k] -strips 0:106,106:214,214:320 -- <node program> <args...>
 *
 * -group k: k groups of nodes, each with all the strips; frame f comes
 * from group f % k (the nodes get -interleave k g), and the view pixels a
 * node reports undrawn keep the previous frame, as on the GDS-II.
 *
 * -logic n: a central logic node (the node program with -logic n) and n
 * render-only nodes (-renderonly), see LogicMain and src/d_logic.c; no
 * -strips then.
 *
 * PC only (POSIX fork/pipe/exec); not part of the transputer build.
 */
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/resource.h>

#include "crc32.h"
#include "gds_scale.h"
#include "stripmsg.h"

#define MAXNODES	32
#define NODEFD		3	/* fd number the node writes its strip to */

typedef struct
{
    int		x0, x1;
    int		fd;
    pid_t	pid;
    double	bytes;		/* total bytes received from this node */
    long	maxframe;	/* largest single message, bytes */
    int		group;		/* -group: frames f with f % groups == group */
} node_t;

static node_t	nodes[MAXNODES];
static int	numnodes;
static int	groups = 1;
static unsigned char	prevwide[GDS_OUT_W * GDS_SRC_H];
static unsigned char	holes[4 * STRIPMSG_MAXHOLES];

static unsigned char	wide[GDS_OUT_W * GDS_SRC_H];
static unsigned char	screen[GDS_OUT_W * GDS_OUT_H];
static unsigned char	palette[768];
static unsigned char	msgpal[768];
static unsigned char	rowbuf[GDS_OUT_W * GDS_SRC_H];

static int ReadAll (int fd, void* buf, long len)
{
    unsigned char* p = (unsigned char*) buf;
    long	n;

    while (len > 0)
    {
	n = (long) read (fd, p, (size_t) len);
	if (n == 0)
	    return 0;		/* end of stream */
	if (n < 0)
	{
	    perror ("read");
	    exit (2);
	}
	p += n;
	len -= n;
    }
    return 1;
}

static void ParseStrips (const char* s)
{
    char*	copy = malloc (strlen (s) + 1);
    char*	tok;
    int		x0, x1;

    strcpy (copy, s);
    numnodes = 0;
    for (tok = strtok (copy, ","); tok; tok = strtok (NULL, ","))
    {
	if (sscanf (tok, "%d:%d", &x0, &x1) != 2 || numnodes >= MAXNODES)
	{
	    fprintf (stderr, "bad -strips element '%s'\n", tok);
	    exit (2);
	}
	nodes[numnodes].x0 = x0;
	nodes[numnodes].x1 = x1;
	numnodes++;
    }
    free (copy);
}

static void StartNode (node_t* n, int idx, int argc, char** argv, int quiet)
{
    int		pfd[2];
    char**	args;
    char	sx0[16], sx1[16], sfd[16], sk[16], sg[16];
    int		i, k;

    if (pipe (pfd) < 0)
    {
	perror ("pipe");
	exit (2);
    }
    n->pid = fork ();
    if (n->pid < 0)
    {
	perror ("fork");
	exit (2);
    }
    if (n->pid == 0)
    {
	/* child: the strip goes to fd NODEFD */
	close (pfd[0]);
	if (pfd[1] != NODEFD)
	{
	    dup2 (pfd[1], NODEFD);
	    close (pfd[1]);
	}
	if (quiet || idx > 0)
	{
	    int devnull = open ("/dev/null", O_WRONLY);
	    if (devnull >= 0)
	    {
		dup2 (devnull, 1);
		close (devnull);
	    }
	}
	args = malloc (sizeof (char*) * (argc + 8));
	k = 0;
	for (i = 0; i < argc; i++)
	    args[k++] = argv[i];
	sprintf (sx0, "%d", n->x0);
	sprintf (sx1, "%d", n->x1);
	sprintf (sfd, "%d", NODEFD);
	args[k++] = "-strip";
	args[k++] = sx0;
	args[k++] = sx1;
	args[k++] = "-stripfd";
	args[k++] = sfd;
	if (groups > 1)
	{
	    sprintf (sk, "%d", groups);
	    sprintf (sg, "%d", n->group);
	    args[k++] = "-interleave";
	    args[k++] = sk;
	    args[k++] = sg;
	}
	args[k] = NULL;
	execv (args[0], args);
	perror ("execv");
	_exit (127);
    }
    close (pfd[1]);
    n->fd = pfd[0];
}

static void DumpPPM (const char* dir, long frame)
{
    char	name[512];
    FILE*	f;
    long	i;
    unsigned char rgb[3];

    sprintf (name, "%s/frame%06ld.ppm", dir, frame);
    f = fopen (name, "wb");
    if (!f)
    {
	perror (name);
	exit (2);
    }
    fprintf (f, "P6\n%d %d\n255\n", GDS_OUT_W, GDS_OUT_H);
    for (i = 0; i < (long) GDS_OUT_W * GDS_OUT_H; i++)
    {
	rgb[0] = palette[screen[i]*3];
	rgb[1] = palette[screen[i]*3+1];
	rgb[2] = palette[screen[i]*3+2];
	fwrite (rgb, 1, 3, f);
    }
    fclose (f);
}

/* ------------------------------------------------------------------ */
/* -logic N: a central logic node and N render-only nodes             */
/*                                                                    */
/* LOGIC sends one message per displayed frame: an image (drawn by    */
/* itself), or "delegated to node i" (STRIPMSG_DELEGATE, x0 = i), and */
/* then the image is read on node i's link.  STRIPMSG_WANTSCREEN asks */
/* for the displayed 320x200 image back (wipe start screen).  Links:  */
/* see src/d_logic.c.                                                  */
/* ------------------------------------------------------------------ */

#define LMAX	32		/* -logic: most render nodes */

typedef struct
{
    pid_t	pid;
    int		fd;		/* gds_sim reads its images here */
    double	bytes;
    long	frames;
    long	maxframe;
} lnode_t;

/* fork and exec argv, with srcfd[k] as file descriptor dstfd[k] and no */
/*  other descriptor above 2 */
static pid_t Spawn (char** argv, const int* srcfd, const int* dstfd, int nfd,
		    int quiet)
{
    pid_t	pid = fork ();
    int		tmp[4 + 2*LMAX];
    int		k, fd, keep;

    if (pid < 0)
    {
	perror ("fork");
	exit (2);
    }
    if (pid)
	return pid;
    for (k = 0; k < nfd; k++)
    {
	tmp[k] = fcntl (srcfd[k], F_DUPFD, 900);
	if (tmp[k] < 0)
	{
	    perror ("fcntl");
	    _exit (127);
	}
    }
    for (k = 0; k < nfd; k++)
	dup2 (tmp[k], dstfd[k]);
    for (fd = 3; fd < 1024; fd++)
    {
	keep = 0;
	for (k = 0; k < nfd; k++)
	    if (dstfd[k] == fd)
		keep = 1;
	if (!keep)
	    close (fd);
    }
    if (quiet)
    {
	int devnull = open ("/dev/null", O_WRONLY);
	if (devnull >= 0)
	{
	    dup2 (devnull, 1);
	    close (devnull);
	}
    }
    execv (argv[0], argv);
    perror ("execv");
    _exit (127);
    return 0;
}

static void Pipe (int* p)
{
    if (pipe (p) < 0)
    {
	perror ("pipe");
	exit (2);
    }
}

/* the rest of an image message (palette, holes, pixels) into wide[] */
static int ReadImage (int fd, const stripmsg_t* msg, lnode_t* src)
{
    long	len = STRIPMSG_HDRSIZE, nh = 0, h;
    int		y;

    if (msg->flags & STRIPMSG_PALETTE)
    {
	if (!ReadAll (fd, palette, 768))
	    return 0;
	len += 768;
    }
    if (msg->flags & STRIPMSG_HOLES)
    {
	unsigned char c[4];
	if (!ReadAll (fd, c, 4))
	    return 0;
	nh = c[0] | ((long) c[1] << 8);
	if (nh > STRIPMSG_MAXHOLES || !ReadAll (fd, holes, 4*nh))
	    return 0;
	len += 4 + 4*nh;
    }
    if (msg->x0 != 0 || msg->width != GDS_SRC_W
	|| !ReadAll (fd, rowbuf, STRIPMSG_PIXBYTES (msg->flags, msg->width)))
	return 0;
    len += STRIPMSG_PIXBYTES (msg->flags, msg->width);
    src->bytes += (double) len;
    src->frames++;
    if (len > src->maxframe)
	src->maxframe = len;
    for (y = 0; y < GDS_SRC_H; y++)
	if (msg->flags & STRIPMSG_SINGLE)
	    GDS_DoubleH (rowbuf + (long) y*msg->width,
			 wide + (long) y*GDS_OUT_W, msg->width);
	else
	    memcpy (wide + (long) y*GDS_OUT_W, rowbuf + (long) y*2*msg->width,
		    2*msg->width);
    for (h = 0; h < nh; h++)
    {
	long o = (long) holes[4*h+2] * GDS_OUT_W
	    + 2L * (holes[4*h] | (holes[4*h+1] << 8));
	wide[o] = prevwide[o];
	wide[o+1] = prevwide[o+1];
    }
    return 1;
}

/* the displayed image, 320x200 (every other pixel of wide[]) */
static void Src320 (unsigned char* src320)
{
    int		y, i;

    for (y = 0; y < GDS_SRC_H; y++)
	for (i = 0; i < GDS_SRC_W; i++)
	    src320[y*GDS_SRC_W + i] = wide[(long) y*GDS_OUT_W + 2*i];
}


static int LogicMain (int nrender, FILE* framelog, const char* dumpdir,
		      int dumpevery, int quiet, int nodeargc, char** nodeargv)
{
    int		l2g[2], g2l[2], l2n[LMAX][2], n2l[LMAX][2], n2g[LMAX][2];
    int		src[4 + 2*LMAX], dst[4 + 2*LMAX];
    lnode_t	logic, rn[LMAX];
    char**	args;
    char	sn[16];
    int		i, k, status;
    long	frame = 0, wants = 0;
    unsigned char hdr[STRIPMSG_HDRSIZE];
    unsigned char src320[GDS_SRC_W * GDS_SRC_H];
    unsigned long crc320, crc640;
    stripmsg_t	msg, nmsg;
    struct rusage ru;
    unsigned char credit = 1;
    int		credok = 1;

    signal (SIGPIPE, SIG_IGN);	/* a credit after LOGIC's end */
    if (nrender < 1 || nrender > LMAX)
    {
	fprintf (stderr, "bad -logic %d (1 to %d render nodes)\n", nrender, LMAX);
	return 2;
    }
    memset (&logic, 0, sizeof (logic));
    memset (rn, 0, sizeof (rn));
    Pipe (l2g);
    Pipe (g2l);
    for (i = 0; i < nrender; i++)
    {
	Pipe (l2n[i]);
	Pipe (n2l[i]);
	Pipe (n2g[i]);
    }
    args = malloc (sizeof (char*) * (nodeargc + 8));

    /* LOGIC */
    for (k = 0; k < nodeargc; k++)
	args[k] = nodeargv[k];
    sprintf (sn, "%d", nrender);
    args[k++] = "-logic";
    args[k++] = sn;
    args[k++] = "-stripfd";
    args[k++] = "3";
    args[k] = NULL;
    src[0] = l2g[1];  dst[0] = 3;
    src[1] = g2l[0];  dst[1] = 4;
    for (i = 0; i < nrender; i++)
    {
	src[2+2*i] = l2n[i][1];  dst[2+2*i] = 5 + 2*i;
	src[3+2*i] = n2l[i][0];  dst[3+2*i] = 6 + 2*i;
    }
    logic.pid = Spawn (args, src, dst, 2 + 2*nrender, quiet);
    logic.fd = l2g[0];

    /* render nodes */
    for (k = 0; k < nodeargc; k++)
	args[k] = nodeargv[k];
    args[k++] = "-renderonly";
    args[k++] = "-stripfd";
    args[k++] = "3";
    args[k] = NULL;
    for (i = 0; i < nrender; i++)
    {
	src[0] = n2g[i][1];  dst[0] = 3;
	src[1] = l2n[i][0];  dst[1] = 4;
	src[2] = n2l[i][1];  dst[2] = 5;
	rn[i].pid = Spawn (args, src, dst, 3, 1);
	rn[i].fd = n2g[i][0];
    }

    /* keep only gds_sim's own ends */
    close (l2g[1]);
    close (g2l[0]);
    for (i = 0; i < nrender; i++)
    {
	close (l2n[i][0]);
	close (l2n[i][1]);
	close (n2l[i][0]);
	close (n2l[i][1]);
	close (n2g[i][1]);
    }

    for (;;)
    {
	lnode_t*	from;
	int		fd;

	if (!ReadAll (logic.fd, hdr, STRIPMSG_HDRSIZE))
	    break;		/* LOGIC has ended */
	if (!StripMsg_GetHeader (hdr, &msg))
	{
	    fprintf (stderr, "LOGIC: bad message magic at frame %ld\n", frame);
	    return 3;
	}
	if (msg.flags & STRIPMSG_WANTSCREEN)
	{
	    Src320 (src320);
	    if (write (g2l[1], src320, sizeof (src320))
		!= (ssize_t) sizeof (src320))
	    {
		perror ("screen back to LOGIC");
		return 3;
	    }
	    wants++;
	    continue;
	}
	if (msg.frame != frame)
	{
	    fprintf (stderr, "LOGIC: got frame %ld, expected %ld\n",
		     msg.frame, frame);
	    return 3;
	}
	from = &logic;
	fd = logic.fd;
	if (msg.flags & STRIPMSG_DELEGATE)
	{
	    if (msg.x0 < 0 || msg.x0 >= nrender)
	    {
		fprintf (stderr, "LOGIC: frame %ld delegated to node %d\n",
			 frame, msg.x0);
		return 3;
	    }
	    from = &rn[msg.x0];
	    fd = from->fd;
	    if (!ReadAll (fd, hdr, STRIPMSG_HDRSIZE)
		|| !StripMsg_GetHeader (hdr, &nmsg) || nmsg.frame != frame)
	    {
		fprintf (stderr, "render node %d: no image for frame %ld\n",
			 msg.x0, frame);
		return 3;
	    }
	    msg = nmsg;
	}
	memcpy (prevwide, wide, sizeof (wide));
	if (!ReadImage (fd, &msg, from))
	{
	    fprintf (stderr, "bad image for frame %ld (%s)\n", frame,
		     from == &logic ? "LOGIC" : "render node");
	    return 3;
	}

	GDS_ScaleV (wide, screen, GDS_OUT_W);
	if (framelog)
	{
	    Src320 (src320);
	    crc320 = CRC32_Update (0, src320, (long) GDS_SRC_W*GDS_SRC_H);
	    crc320 = CRC32_Update (crc320, palette, 768);
	    crc640 = CRC32_Update (0, screen, (long) GDS_OUT_W*GDS_OUT_H);
	    crc640 = CRC32_Update (crc640, palette, 768);
	    fprintf (framelog, "%ld %08lx %08lx\n", frame, crc320, crc640);
	}
	if (dumpdir && frame % dumpevery == 0)
	    DumpPPM (dumpdir, frame);
	frame++;
	/* one byte per frame done: LOGIC stays a few frames ahead (as */
	/*  gdsrecv -logic; d_logic.c, GdsWindow); none once LOGIC is gone */
	if (credok && write (g2l[1], &credit, 1) != 1)
	    credok = 0;
    }
    if (framelog)
	fclose (framelog);
    close (g2l[1]);
    for (i = 0; i < nrender; i++)
	close (rn[i].fd);	/* a node still writing an image stops */

    printf ("\n=== gds_sim -logic: %ld frames, %d render nodes, %ld screens "
	    "sent back ===\n", frame, nrender, wants);
    printf ("node      frames  bytes/frame  max bytes  CPU user s\n");
    status = 0;
    for (i = -1; i < nrender; i++)
    {
	lnode_t*	n = i < 0 ? &logic : &rn[i];
	double		cpu = 0;
	int		st;

	if (wait4 (n->pid, &st, 0, &ru) > 0)
	{
	    cpu = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6;
	    /* LOGIC ends a -timedemo through I_Error (exit status 255), */
	    /*  -quitafter with 0; a signal is a crash */
	    if (i >= 0 && !(WIFEXITED (st) && WEXITSTATUS (st) == 0))
	    {
		fprintf (stderr, "render node %d: abnormal end (status %d)\n",
			 i, st);
		status = 3;
	    }
	    if (i < 0 && !(WIFEXITED (st) && (WEXITSTATUS (st) == 0
					     || WEXITSTATUS (st) == 255)))
	    {
		fprintf (stderr, "LOGIC: abnormal end (status %d)\n", st);
		status = 3;
	    }
	}
	printf ("%-8s  %6ld  %11.0f  %9ld  %10.2f\n",
		i < 0 ? "LOGIC" : (sprintf (sn, "%d", i), sn), n->frames,
		n->frames ? n->bytes / n->frames : 0, n->maxframe, cpu);
    }
    return status;
}

int main (int argc, char** argv)
{
    FILE*	framelog = NULL;
    const char*	dumpdir = NULL;
    int		dumpevery = 35;
    int		quiet = 0;
    int		i, n, y, nodeargc = 0;
    char**	nodeargv = NULL;
    long	frame = 0;
    int		covered[GDS_SRC_W];
    stripmsg_t	msg;
    unsigned char hdr[STRIPMSG_HDRSIZE];
    unsigned char src320[GDS_SRC_W * GDS_SRC_H];
    unsigned long crc320, crc640;
    int		ended;
    int		pergroup, first, g;
    long	h, nh;
    int		status;
    struct rusage ru;
    double	total;
    int		logicnodes = 0;

    for (i = 1; i < argc; i++)
    {
	if (!strcmp (argv[i], "--"))
	{
	    nodeargc = argc - i - 1;
	    nodeargv = argv + i + 1;
	    break;
	}
	else if (!strcmp (argv[i], "-framelog") && i+1 < argc)
	{
	    framelog = fopen (argv[++i], "w");
	    if (!framelog)
	    {
		perror (argv[i]);
		return 2;
	    }
	}
	else if (!strcmp (argv[i], "-dumpdir") && i+1 < argc)
	    dumpdir = argv[++i];
	else if (!strcmp (argv[i], "-dumpevery") && i+1 < argc)
	    dumpevery = atoi (argv[++i]);
	else if (!strcmp (argv[i], "-strips") && i+1 < argc)
	    ParseStrips (argv[++i]);
	else if (!strcmp (argv[i], "-quiet"))
	    quiet = 1;
	else if (!strcmp (argv[i], "-group") && i+1 < argc)
	    groups = atoi (argv[++i]);
	else if (!strcmp (argv[i], "-logic") && i+1 < argc)
	    logicnodes = atoi (argv[++i]);
	else
	{
	    fprintf (stderr, "unknown option %s\n", argv[i]);
	    return 2;
	}
    }
    if (dumpevery < 1)
	dumpevery = 1;
    if (logicnodes && nodeargc)
	return LogicMain (logicnodes, framelog, dumpdir, dumpevery, quiet,
			  nodeargc, nodeargv);
    if (!numnodes || !nodeargc)
    {
	fprintf (stderr, "usage: gds_sim [-framelog f] [-dumpdir d] "
		 "[-dumpevery n] [-quiet] -strips 0:106,106:214,214:320 "
		 "-- node_program args...\n");
	return 2;
    }
    if (dumpevery < 1)
	dumpevery = 1;

    /* the strips must tile the 320 columns exactly */
    memset (covered, 0, sizeof (covered));
    for (n = 0; n < numnodes; n++)
	for (i = nodes[n].x0; i < nodes[n].x1; i++)
	    if (i >= 0 && i < GDS_SRC_W)
		covered[i]++;
    for (i = 0; i < GDS_SRC_W; i++)
	if (covered[i] != 1)
	{
	    fprintf (stderr, "strips do not tile column %d exactly\n", i);
	    return 2;
	}
    /* -group k: the strips again for each group */
    if (groups < 1 || groups * numnodes > MAXNODES)
    {
	fprintf (stderr, "bad -group %d (at most %d nodes)\n", groups, MAXNODES);
	return 2;
    }
    for (n = numnodes; n < groups * numnodes; n++)
    {
	nodes[n] = nodes[n % numnodes];
	nodes[n].group = n / numnodes;
    }
    pergroup = numnodes;
    numnodes *= groups;

    for (n = 0; n < numnodes; n++)
	StartNode (&nodes[n], n, nodeargc, nodeargv, quiet);

    /* frame loop: one message per node per frame, in node order */
    for (;;)
    {
	ended = 0;
	g = (int) (frame % groups);
	first = g * pergroup;
	memcpy (prevwide, wide, sizeof (wide));
	for (n = first; n < first + pergroup; n++)
	{
	    long	len;

	    if (!ReadAll (nodes[n].fd, hdr, STRIPMSG_HDRSIZE))
	    {
		ended++;
		continue;
	    }
	    if (!StripMsg_GetHeader (hdr, &msg))
	    {
		fprintf (stderr, "node %d: bad message magic\n", n);
		return 3;
	    }
	    if (msg.frame != frame || msg.x0 != nodes[n].x0
		|| msg.width != nodes[n].x1 - nodes[n].x0)
	    {
		fprintf (stderr, "node %d: got frame %ld x0 %d w %d, expected "
			 "frame %ld x0 %d w %d (lockstep lost)\n", n, msg.frame,
			 msg.x0, msg.width, frame, nodes[n].x0,
			 nodes[n].x1 - nodes[n].x0);
		return 3;
	    }
	    len = STRIPMSG_HDRSIZE;
	    if (msg.flags & STRIPMSG_PALETTE)
	    {
		if (!ReadAll (nodes[n].fd, msgpal, 768))
		    return 3;
		len += 768;
		if (n == first)
		    memcpy (palette, msgpal, 768);
		else if (memcmp (palette, msgpal, 768))
		{
		    fprintf (stderr, "node %d: palette differs from node %d "
			     "at frame %ld\n", n, first, frame);
		    return 3;
		}
	    }
	    nh = 0;
	    if (msg.flags & STRIPMSG_HOLES)
	    {
		unsigned char c[4];
		if (!ReadAll (nodes[n].fd, c, 4))
		    return 3;
		nh = c[0] | ((long) c[1] << 8);
		if (nh > STRIPMSG_MAXHOLES || !ReadAll (nodes[n].fd, holes, 4*nh))
		    return 3;
		len += 4 + 4*nh;
	    }
	    if (!ReadAll (nodes[n].fd, rowbuf,
			  STRIPMSG_PIXBYTES (msg.flags, msg.width)))
		return 3;
	    len += STRIPMSG_PIXBYTES (msg.flags, msg.width);
	    nodes[n].bytes += (double) len;
	    if (len > nodes[n].maxframe)
		nodes[n].maxframe = len;

	    /* place the strip in the 640x200 line buffer */
	    for (y = 0; y < GDS_SRC_H; y++)
		if (msg.flags & STRIPMSG_SINGLE)
		    GDS_DoubleH (rowbuf + (long) y*msg.width,
				 wide + (long) y*GDS_OUT_W + 2*msg.x0, msg.width);
		else
		    memcpy (wide + (long) y*GDS_OUT_W + 2*msg.x0,
			    rowbuf + (long) y*2*msg.width, 2*msg.width);
	    /* undrawn view pixels: the previous frame's colour */
	    for (h = 0; h < nh; h++)
	    {
		long o = (long) holes[4*h+2] * GDS_OUT_W
		    + 2L * (holes[4*h] | (holes[4*h+1] << 8));
		wide[o] = prevwide[o];
		wide[o+1] = prevwide[o+1];
	    }
	}
	if (ended == pergroup)
	    break;
	if (ended)
	{
	    fprintf (stderr, "%d node(s) stopped before the others at frame "
		     "%ld (lockstep lost)\n", ended, frame);
	    return 3;
	}

	/* GDS-II work: vertical x2.4 into the (simulated) VRAM */
	GDS_ScaleV (wide, screen, GDS_OUT_W);

	if (framelog)
	{
	    /* rebuild the 320x200 image (every other pixel) for the CRC */
	    for (y = 0; y < GDS_SRC_H; y++)
		for (i = 0; i < GDS_SRC_W; i++)
		    src320[y*GDS_SRC_W + i] = wide[(long) y*GDS_OUT_W + 2*i];
	    crc320 = CRC32_Update (0, src320, (long) GDS_SRC_W*GDS_SRC_H);
	    crc320 = CRC32_Update (crc320, palette, 768);
	    crc640 = CRC32_Update (0, screen, (long) GDS_OUT_W*GDS_OUT_H);
	    crc640 = CRC32_Update (crc640, palette, 768);
	    fprintf (framelog, "%ld %08lx %08lx\n", frame, crc320, crc640);
	}
	if (dumpdir && frame % dumpevery == 0)
	    DumpPPM (dumpdir, frame);
	frame++;
    }

    if (framelog)
	fclose (framelog);

    /* report: link traffic and node CPU time */
    printf ("\n=== gds_sim: %ld frames, %d nodes ===\n", frame, numnodes);
    printf ("node strip    bytes/frame  MB/s@30fps  MB/s@35fps  "
	    "link load@35 (1.8 MB/s)  CPU user s\n");
    total = 0;
    for (n = 0; n < numnodes; n++)
    {
	double	perframe = frame ? nodes[n].bytes / frame : 0;
	double	cpu = 0;

	if (wait4 (nodes[n].pid, &status, 0, &ru) > 0)
	    cpu = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6;
	total += perframe;
	printf ("%-4d %3d-%-3d  %11.0f  %10.2f  %10.2f  %22.0f%%  %10.2f\n",
		n, nodes[n].x0, nodes[n].x1, perframe, perframe*30/1e6,
		perframe*35/1e6, 100.0*perframe*35/1.8e6, cpu);
    }
    printf ("total          %11.0f  %10.2f  %10.2f\n",
	    total, total*30/1e6, total*35/1e6);
    return 0;
}
