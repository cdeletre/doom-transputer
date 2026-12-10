/* crc32.c -- CRC-32 (IEEE 802.3), strict C89. Start with crc = 0. */
#include "crc32.h"

static unsigned long	crctable[256];
static int		crcinit = 0;

static void CRC32_Init (void)
{
    unsigned long c;
    int		n, k;

    for (n = 0; n < 256; n++)
    {
	c = (unsigned long) n;
	for (k = 0; k < 8; k++)
	    c = (c & 1) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
	crctable[n] = c;
    }
    crcinit = 1;
}

unsigned long CRC32_Update (unsigned long crc, const unsigned char* buf, long len)
{
    if (!crcinit)
	CRC32_Init ();
    crc = crc ^ 0xFFFFFFFFUL;
    while (len-- > 0)
	crc = crctable[(crc ^ *buf++) & 0xFF] ^ (crc >> 8);
    return (crc ^ 0xFFFFFFFFUL) & 0xFFFFFFFFUL;
}
