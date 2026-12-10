/*
 * i_net.c -- single-machine "network" for the PC platform.
 *
 * Only the single-player setup is implemented. On the transputer the
 * render nodes do not use DOOM's packet network: they receive the
 * ticcmds from the master over a link (lockstep), see the porting notes.
 */
#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "m_argv.h"
#include "i_system.h"
#include "d_net.h"

#include "i_net.h"

void I_InitNetwork (void)
{
    int		i;

    doomcom = (doomcom_t *) malloc (sizeof (*doomcom));
    if (!doomcom)
	I_Error ("I_InitNetwork: out of memory");
    memset (doomcom, 0, sizeof (*doomcom));

    i = M_CheckParm ("-dup");
    if (i && i < myargc-1)
    {
	doomcom->ticdup = myargv[i+1][0]-'0';
	if (doomcom->ticdup < 1)
	    doomcom->ticdup = 1;
	if (doomcom->ticdup > 9)
	    doomcom->ticdup = 9;
    }
    else
	doomcom->ticdup = 1;

    doomcom->extratics = M_CheckParm ("-extratic") ? 1 : 0;

    if (M_CheckParm ("-net"))
	I_Error ("I_InitNetwork: -net is not supported on this platform");

    netgame = false;
    doomcom->id = DOOMCOM_ID;
    doomcom->numplayers = doomcom->numnodes = 1;
    doomcom->deathmatch = false;
    doomcom->consoleplayer = 0;
}

void I_NetCmd (void)
{
    I_Error ("I_NetCmd: no network on this platform");
}
