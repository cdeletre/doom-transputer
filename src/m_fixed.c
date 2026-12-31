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
/*	Fixed point implementation. */
/* */
/*----------------------------------------------------------------------------- */


static const char
rcsid[] = "$Id: m_bbox.c,v 1.1 1997/02/03 22:45:10 b1 Exp $";

#include "stdlib.h"

#include "doomtype.h"
#include "i_system.h"

#ifdef __GNUG__
#pragma implementation "m_fixed.h"
#endif
#include "m_fixed.h"




/*
 * FixedMul, C89 version (no long long).
 *
 * Bit-exact equivalent of the original
 *     return ((long long) a * (long long) b) >> FRACBITS;
 * The 64-bit product is built from 16-bit halves in unsigned 32-bit
 * arithmetic, then corrected to a signed product: for 32-bit two's
 * complement values, the signed product equals the unsigned product of
 * their bit patterns minus 2^32*(b if a<0) minus 2^32*(a if b<0).
 * The result is bits 16..47 of that product.
 *
 * On the transputer this function is meant to be replaced by the native
 * LMUL-based version (see TODO in the porting notes).
 */
#define FM_MASK32 0xFFFFFFFFUL

fixed_t
FixedMul
( fixed_t	a,
  fixed_t	b )
{
    unsigned long ua = ((unsigned long) a) & FM_MASK32;
    unsigned long ub = ((unsigned long) b) & FM_MASK32;
    unsigned long al = ua & 0xFFFFUL, ah = ua >> 16;
    unsigned long bl = ub & 0xFFFFUL, bh = ub >> 16;
    unsigned long ll, lh, hl, hh, mid, lo, hi, carry, res;

    ll = al * bl;
    lh = al * bh;
    hl = ah * bl;
    hh = ah * bh;

    /* (ah*2^16 + al) * (bh*2^16 + bl) = hh*2^32 + (lh+hl)*2^16 + ll */
    mid = (lh & FM_MASK32) + (hl & FM_MASK32);	/* may exceed 32 bits */
    carry = 0;
    if (mid > FM_MASK32 || mid < lh)		/* overflow on 32-bit longs */
	carry = 1;
    mid &= FM_MASK32;

    lo = (ll + ((mid & 0xFFFFUL) << 16)) & FM_MASK32;
    hi = hh + (mid >> 16) + (carry << 16);
    if (lo < ll)
	hi++;

    /* signed correction of the high word */
    if (a < 0)
	hi -= ub;
    if (b < 0)
	hi -= ua;
    hi &= FM_MASK32;

    res = ((lo >> 16) | (hi << 16)) & FM_MASK32;

    /* back to signed 32-bit without relying on implementation-defined
       conversion of out-of-range unsigned values */
    if (res & 0x80000000UL)
	return -(fixed_t)(FM_MASK32 - res) - 1;
    return (fixed_t) res;
}



/* */
/* FixedDiv, C version. */
/* */

fixed_t
FixedDiv
( fixed_t	a,
  fixed_t	b )
{
    if ( (abs(a)>>14) >= abs(b))
	return (a^b)<0 ? MININT : MAXINT;
    return FixedDiv2 (a,b);
}



fixed_t
FixedDiv2
( fixed_t	a,
  fixed_t	b )
{
#if 0
    long long c;
    c = ((long long)a<<16) / ((long long)b);
    return (fixed_t) c;
#endif

    double c;

    c = ((double)a) / ((double)b) * FRACUNIT;

    if (c >= 2147483648.0 || c < -2147483648.0)
	I_Error("FixedDiv: divide by zero");
    return (fixed_t) c;
}
