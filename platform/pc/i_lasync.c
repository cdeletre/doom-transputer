/* i_lasync.c -- link writes that do not stop the writer. Strict C89.
 *
 * LOGIC (d_logic.c) sends each snapshot to a render node that may still
 * be busy with its image: a Helios pipe write waits for its reader. Here
 * a write is handed to a writer process (Fork), one per slot (render
 * node), and LOGIC goes on with the game. Elsewhere (the PC), the write
 * is done at once. This file includes no DOOM header: Helios and DOOM
 * both define "byte" and "boolean" (as i_send.c).
 */
#include <unistd.h>

#define I_ASYNCMAX	32

int	I_LinkWriteAsync (int slot, int fd, const void* buf, long len);
int	I_LinkAsyncWait (int slot);
int	I_DLinkWrite (int fd, const void* buf, long len);

static int WriteAll (int fd, const unsigned char* p, long n)
{
    long	k;
    int		r = I_DLinkWrite (fd, p, n);

    if (r >= 0)
	return r;

    while (n > 0)
    {
	k = (long) write (fd, (char *) p, (unsigned int) n);
	if (k <= 0)
	    return 0;
	p += k;
	n -= k;
    }
    return 1;
}

typedef struct
{
    int				fd;
    const unsigned char*	buf;
    long			len;
    int				failed;
    int				busy;	/* a write handed over, not waited for */
#ifdef __TRAN
    int				started;
#endif
} aslot_t;

static aslot_t	slots[I_ASYNCMAX];

#ifdef __TRAN
#include <sem.h>
#include <process.h>

static Semaphore	go[I_ASYNCMAX];		/* a write to do */
static Semaphore	done[I_ASYNCMAX];	/* that write done */

static void Writer (int k)
{
    aslot_t*	s = &slots[k];

    for (;;)
    {
	Wait (&go[k]);
	if (!s->failed && !WriteAll (s->fd, s->buf, s->len))
	    s->failed = 1;
	Signal (&done[k]);
    }
}
#endif

/* Waits for the slot's last write; returns 0 if a write of the slot */
/*  failed. */
int I_LinkAsyncWait (int slot)
{
    aslot_t*	s;

    if (slot < 0 || slot >= I_ASYNCMAX)
	return 0;
    s = &slots[slot];
#ifdef __TRAN
    if (s->busy)
	Wait (&done[slot]);
#endif
    s->busy = 0;
    return !s->failed;
}

/* Hands len bytes of buf to the slot's writer; buf must stay unchanged */
/*  until I_LinkAsyncWait (slot). Returns 0 after a failed write. */
int I_LinkWriteAsync (int slot, int fd, const void* buf, long len)
{
    aslot_t*	s;

    if (!I_LinkAsyncWait (slot))
	return 0;
    s = &slots[slot];
    s->fd = fd;
    s->buf = (const unsigned char *) buf;
    s->len = len;
#ifdef __TRAN
    if (!s->started)
    {
	InitSemaphore (&go[slot], 0);
	InitSemaphore (&done[slot], 0);
	if (!Fork (2000, (VoidFnPtr) Writer, sizeof (int), slot))
	    return 0;
	s->started = 1;
    }
    s->busy = 1;
    Signal (&go[slot]);
    return 1;
#else
    if (!WriteAll (fd, s->buf, len))
	s->failed = 1;
    return !s->failed;
#endif
}
