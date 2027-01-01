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
 * PC only (POSIX fork/pipe/exec); not part of the transputer build.
 */
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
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
	else
	{
	    fprintf (stderr, "unknown option %s\n", argv[i]);
	    return 2;
	}
    }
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
