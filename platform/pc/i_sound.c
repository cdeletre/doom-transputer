/*
 * i_sound.c -- silent sound/music driver (PC headless and early transputer
 * builds). Sound will be mixed on a node and streamed to the T225 board
 * (ENABLE_AUDIO), see the porting notes section 10.7.
 */
#include <stdio.h>

#include "doomdef.h"
#include "doomstat.h"
#include "w_wad.h"
#include "sounds.h"

#include "i_sound.h"

void I_InitSound (void) { }
void I_UpdateSound (void) { }
void I_SubmitSound (void) { }
void I_ShutdownSound (void) { }
void I_SetChannels (void) { }

int I_GetSfxLumpNum (sfxinfo_t* sfx)
{
    char	namebuf[9];

    sprintf (namebuf, "ds%s", sfx->name);
    return W_GetNumForName (namebuf);
}

int I_StartSound (int id, int vol, int sep, int pitch, int priority)
{
    vol = sep = pitch = priority = 0;
    return id;
}

void I_StopSound (int handle) { handle = 0; }
int I_SoundIsPlaying (int handle) { handle = 0; return 0; }
void I_UpdateSoundParams (int handle, int vol, int sep, int pitch)
{
    handle = vol = sep = pitch = 0;
}

void I_InitMusic (void) { }
void I_ShutdownMusic (void) { }
void I_SetMusicVolume (int volume) { snd_MusicVolume = volume; }
void I_PauseSong (int handle) { handle = 0; }
void I_ResumeSong (int handle) { handle = 0; }
int I_RegisterSong (void* data) { data = NULL; return 1; }
void I_PlaySong (int handle, int looping) { handle = looping = 0; }
void I_StopSong (int handle) { handle = 0; }
void I_UnRegisterSong (int handle) { handle = 0; }
