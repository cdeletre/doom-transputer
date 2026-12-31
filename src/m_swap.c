/* Emacs style mode select   -*- C++ -*- */
/*----------------------------------------------------------------------------- */
/* */
/* $Id:$ */
/* */
/* Copyright (C) 1993-1996 by id Software, Inc. */
/* */
/* This source is available for distribution and/or modification */
/* only under the terms of the DOOM Source Code License as */
/* published by id Software. All rights reserved. */
/* */
/* The source is distributed in the hope that it will be useful, */
/* but WITHOUT ANY WARRANTY; without even the implied warranty of */
/* FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License */
/* for more details. */
/* */
/* $Log:$ */
/* */
/* DESCRIPTION: */
/*	Endianess handling, swapping 16bit and 32bit. */
/* */
/*----------------------------------------------------------------------------- */

static const char
rcsid[] = "$Id: m_bbox.c,v 1.1 1997/02/03 22:45:10 b1 Exp $";


#ifdef __GNUG__
#pragma implementation "m_swap.h"
#endif
#include "m_swap.h"


int M_ReadShortLE (const void* p)
{
    const unsigned char*	b = (const unsigned char *) p;
    int				v = b[0] | (b[1] << 8);

    /* sign-extend without relying on an implementation-defined cast */
    if (v & 0x8000)
	v -= 0x10000;
    return v;
}

int M_ReadLongLE (const void* p)
{
    const unsigned char*	b = (const unsigned char *) p;
    unsigned long		v;

    v = (unsigned long) b[0]
	| ((unsigned long) b[1] << 8)
	| ((unsigned long) b[2] << 16)
	| ((unsigned long) b[3] << 24);
    /* two's complement on every target we build for (int is 32 bits) */
    return (int) v;
}

/* Not needed with big endian. */
#ifndef __BIG_ENDIAN__

/* Swap 16bit, that is, MSB and LSB byte. */
unsigned short SwapSHORT(unsigned short x)
{
    /* No masking with 0xFF should be necessary. */
    return (x>>8) | (x<<8);
}

/* Swapping 32bit. */
unsigned long SwapLONG( unsigned long x)
{
    return
	(x>>24)
	| ((x>>8) & 0xff00)
	| ((x<<8) & 0xff0000)
	| (x<<24);
}


#endif


