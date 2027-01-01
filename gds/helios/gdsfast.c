/*
 * gdsfast.c -- gdsrecv's strip placement run from the GDS-II's on-chip RAM.
 * Helios only (AccelerateCode, AllocFast, Accelerate). Strict C89.
 *
 * Doubling the strips (STRIPMSG_SINGLE) is the GDS-II's main work: from
 * external memory, the word loop of GDS_DoubleH costs about 55 cycles per
 * pixel, because the code, the stack and the locals are all fetched with
 * wait states. GdsFast_Init copies the gds_scale.c module into on-chip RAM
 * and keeps a small on-chip block for the stack of each placement.
 */
#include <helios.h>
#include <memory.h>
#include <nonansi.h>
#include <task.h>
#include <stdio.h>

#include "gds_scale.h"
#include "gdsfast.h"

#define STACKBYTES	512	/* PlaceStripSingle and DoubleH need far less */

typedef struct
{
    const unsigned char* strip;
    int			x0, width;
    unsigned char*	dst;
    long		pitch;
} place_t;

static Carrier*	fast;

static void Place (place_t* p)
{
    GDS_PlaceStripSingle (p->strip, p->x0, p->width, p->dst, p->pitch);
}

void GdsFast_Init (void)
{
    word	e = AccelerateCode ((VoidFnPtr) GDS_PlaceStripSingle);

    fast = AllocFast (STACKBYTES, &MyTask->MemPool);
    printf ("gdsrecv: gds_scale module %s, %s on-chip stack\n",
	    e < 0 ? "in external memory" : "in on-chip RAM",
	    fast ? "with an" : "without");
}

void GdsFast_PlaceStripSingle (const unsigned char* strip, int x0, int width,
			       unsigned char* dst, long dst_pitch)
{
    place_t	p;

    if (!fast)
    {
	GDS_PlaceStripSingle (strip, x0, width, dst, dst_pitch);
	return;
    }
    p.strip = strip;
    p.x0 = x0;
    p.width = width;
    p.dst = dst;
    p.pitch = dst_pitch;
    Accelerate (fast, (VoidFnPtr) Place, sizeof (place_t *), &p);
}
