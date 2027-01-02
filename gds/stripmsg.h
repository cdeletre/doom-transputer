/*
 * stripmsg.h -- message sent by a render node to the GDS-II for each frame.
 *
 *   header (STRIPMSG_HDRSIZE bytes, 32-bit little-endian fields):
 *     magic 'DSTR', frame number, x0 (source column), width (source
 *     columns), flags (bit 0: a 768-byte palette follows the header;
 *     bit 1: pixels not doubled)
 *   [palette, 768 bytes RGB, already gamma-corrected]
 *   [with STRIPMSG_HOLES (frames interleaved between nodes): a 32-bit
 *     count n, then n times x, y (16 bits each, screen coordinates): the
 *     view pixels the renderer left undrawn, which keep the colour of the
 *     previous frame; the GDS-II takes it from the previous page]
 *   pixels: 200 rows of 2*width bytes (strip doubled horizontally), or
 *     with STRIPMSG_SINGLE 200 rows of width bytes, which the GDS-II
 *     doubles while placing them (half the link traffic, and the render
 *     node no longer spends time doubling)
 *
 * Strict C89; the same layout will be used on the transputer links.
 */
#ifndef STRIPMSG_H
#define STRIPMSG_H

#define STRIPMSG_MAGIC		0x52545344UL	/* "DSTR" */
#define STRIPMSG_HDRSIZE	20

/* On a link in dumb mode (-stripdumb, gdsrecv -dumb), the render node
   first sends these 8 bytes: gdsrecv skips whatever came before them (the
   link's last Helios traffic, a probe of an idle link). No byte repeats
   the first one, so a plain scan finds them. */
#define STRIPMSG_SYNC		"DOOMSYNC"
#define STRIPMSG_SYNCLEN	8
/* and, when it ends, STRIPMSG_HDRSIZE zero bytes: the end of the stream,
   which a dumb link does not show otherwise */
#define STRIPMSG_PALETTE	1
#define STRIPMSG_SINGLE		2
#define STRIPMSG_HOLES		4
/* central logic node (-logic): header only, x0 = render node drawing */
/*  this frame (its image follows on that node's link) */
#define STRIPMSG_DELEGATE	8
/* -logic: LOGIC asks for the displayed 320x200 image back */
#define STRIPMSG_WANTSCREEN	16
/* -logic, a render node on a dumb link shared with others (-stripnode i): */
/*  x0 = i, the render node that drew the frame (the image is full width) */
#define STRIPMSG_FROM		32
#define STRIPMSG_MAXHOLES	512

/* bytes of pixels in a message with these flags */
#define STRIPMSG_PIXBYTES(flags, width) \
    ((((flags) & STRIPMSG_SINGLE) ? 1L : 2L) * (width) * 200L)

typedef struct
{
    long	frame;
    int		x0;
    int		width;
    int		flags;
} stripmsg_t;

/* flags: STRIPMSG_PALETTE, STRIPMSG_SINGLE, STRIPMSG_HOLES */
void StripMsg_PutHeader (unsigned char* buf, long frame, int x0, int width,
			 int flags);
/* returns 0 if the magic is wrong */
int StripMsg_GetHeader (const unsigned char* buf, stripmsg_t* msg);

#endif
