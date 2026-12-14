/* Ctrl-C : SIGINT leve un drapeau (C89 pur, DOS, Helios, Linux).
 * Licence MIT (voir LICENSE). */
#include <signal.h>
#include "intr.h"

static volatile sig_atomic_t g_hit = 0;
static void (*g_prev)(int) = SIG_DFL;
static int g_armed = 0;

static void on_int(int sig)
{
    (void)sig;
    g_hit = 1;
    signal(SIGINT, on_int);   /* certains systemes rearment le defaut */
}

void intr_arm(void)
{
    g_hit = 0;
    if (!g_armed) {
        g_prev = signal(SIGINT, on_int);
        g_armed = 1;
    }
}

void intr_disarm(void)
{
    if (g_armed) {
        signal(SIGINT, g_prev);
        g_armed = 0;
    }
}

int intr_hit(void)
{
    return g_hit ? 1 : 0;
}
