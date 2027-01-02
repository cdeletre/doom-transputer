/*
 * i_link.c -- PC stand-in for the transputer links between the central
 * logic node and the render nodes (d_logic.c): file descriptors set up
 * by gds_sim (pipes); on Helios, pipes too, or links in dumb mode
 * (i_dlink.c).
 */
#define _POSIX_C_SOURCE 200112L

#include <unistd.h>
#include <errno.h>
#include <signal.h>

#include "doomtype.h"
#include "i_video.h"

/* a peer that has stopped must not kill this node (SIGPIPE): the write */
/*  fails instead */
static void NoSigpipe (void)
{
    static int	done = 0;

    if (!done)
    {
	done = 1;
	signal (SIGPIPE, SIG_IGN);
    }
}

int I_LinkWrite (int fd, const void* buf, long len)
{
    const unsigned char*	p = (const unsigned char*) buf;
    long			k;
    int				r = I_DLinkWrite (fd, buf, len);

    if (r >= 0)
	return r;
    NoSigpipe ();
    while (len > 0)
    {
	k = (long) write (fd, (char *) p, (unsigned int) len);
	if (k < 0 && errno == EINTR)
	    continue;
	if (k <= 0)
	    return 0;
	p += k;
	len -= k;
    }
    return 1;
}

int I_LinkRead (int fd, void* buf, long len)
{
    unsigned char*	p = (unsigned char*) buf;
    long		k;
    int			r = I_DLinkRead (fd, buf, len);

    if (r >= 0)
	return r;
    while (len > 0)
    {
	k = (long) read (fd, (char *) p, (unsigned int) len);
	if (k < 0 && errno == EINTR)
	    continue;
	if (k <= 0)
	    return 0;
	p += k;
	len -= k;
    }
    return 1;
}
