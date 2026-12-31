/* stripmsg.c -- see stripmsg.h. Strict C89. */
#include "stripmsg.h"

static void Put32 (unsigned char* p, unsigned long v)
{
    p[0] = (unsigned char) (v & 0xFF);
    p[1] = (unsigned char) ((v >> 8) & 0xFF);
    p[2] = (unsigned char) ((v >> 16) & 0xFF);
    p[3] = (unsigned char) ((v >> 24) & 0xFF);
}

static unsigned long Get32 (const unsigned char* p)
{
    return (unsigned long) p[0] | ((unsigned long) p[1] << 8)
	| ((unsigned long) p[2] << 16) | ((unsigned long) p[3] << 24);
}

void StripMsg_PutHeader (unsigned char* buf, long frame, int x0, int width,
			 int haspalette)
{
    Put32 (buf, STRIPMSG_MAGIC);
    Put32 (buf + 4, (unsigned long) frame);
    Put32 (buf + 8, (unsigned long) x0);
    Put32 (buf + 12, (unsigned long) width);
    Put32 (buf + 16, haspalette ? STRIPMSG_PALETTE : 0UL);
}

int StripMsg_GetHeader (const unsigned char* buf, stripmsg_t* msg)
{
    if (Get32 (buf) != STRIPMSG_MAGIC)
	return 0;
    msg->frame = (long) Get32 (buf + 4);
    msg->x0 = (int) Get32 (buf + 8);
    msg->width = (int) Get32 (buf + 12);
    msg->flags = (int) Get32 (buf + 16);
    return 1;
}
