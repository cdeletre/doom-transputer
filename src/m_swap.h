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
/* DESCRIPTION: */
/*	Endianess handling, swapping 16bit and 32bit. */
/* */
/*----------------------------------------------------------------------------- */


#ifndef __M_SWAP__
#define __M_SWAP__


#ifdef __GNUG__
#pragma interface
#endif


/* Endianess handling. */
/* WAD files are stored little endian. */
#ifdef __BIG_ENDIAN__
short	SwapSHORT(short);
long	SwapLONG(long);
#define SHORT(x)	((short)SwapSHORT((unsigned short) (x)))
#define LONG(x)         ((long)SwapLONG((unsigned long) (x)))
#else
#define SHORT(x)	(x)
#define LONG(x)         (x)
#endif

/* Little-endian reads from WAD data at any address, one byte at a time.
   A T800 has no unaligned or 16-bit loads: a word read at an address
   that is not a multiple of 4 silently returns the wrong word. Use these
   for WAD structures that are not guaranteed to be aligned (TEXTURE1/2
   entries) instead of dereferencing a struct pointer. */
int	M_ReadShortLE (const void* p);	/* signed 16 bits */
int	M_ReadLongLE (const void* p);	/* signed 32 bits */




#endif
/*----------------------------------------------------------------------------- */
/* */
/* $Log:$ */
/* */
/*----------------------------------------------------------------------------- */
