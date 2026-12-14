/* Tests de la table des canaux. */
#include "../chan.h"
#include "test_main.h"

static void un(int proc, int plink, int ncu_a, int chan_a)
{
    int ncu = -9, chan = -9;
    int r = chan_of(proc, plink, &ncu, &chan);
    CHECK(r == 0);
    CHECK(ncu == ncu_a);
    CHECK(chan == chan_a);
}

void t_chan_fig42(void)
{
    int ncu = -9, chan = -9;
    un(0, 0, 0, 0);   un(1, 0, 0, 16); un(2, 0, 0, 32); un(3, 0, 0, 48);
    un(28, 0, 0, 13); un(29, 0, 0, 29); un(30, 0, 0, 45); un(31, 0, 0, 61);
    un(0, 2, 0, 2);   un(28, 2, 0, 15); un(31, 2, 0, 63);
    un(0, 1, 1, 0);   un(31, 1, 1, 61); un(31, 3, 1, 63);
    CHECK(chan_of(0, 4, &ncu, &chan) == -1);
    CHECK(chan_of(0, -1, &ncu, &chan) == -1);
}

void t_chan_special(void)
{
    un(1100, 0, 0, 72);
    un(1100, 3, 1, 73);
    un(1700, 2, 0, 85);
    un(1800, 1, 1, 86);
}

void t_chan_user(void)
{
    int ncu = -9, chan = -9;
    CHECK(chan_user(1, &ncu, &chan) == 0 && ncu == 0 && chan == 64);
    CHECK(chan_user(8, &ncu, &chan) == 0 && ncu == 0 && chan == 71);
    CHECK(chan_user(9, &ncu, &chan) == -1);
    CHECK(chan_user(0, &ncu, &chan) == -1);
}

void t_chan_hors_mc32(void)
{
    int ncu, chan;
    CHECK(chan_of(32, 0, &ncu, &chan) == -1);
    CHECK(chan_of(40, 0, &ncu, &chan) == -1);
    CHECK(chan_of(1150, 0, &ncu, &chan) == -1);
    CHECK(chan_of(1900, 0, &ncu, &chan) == -1);
    CHECK(chan_of(1000, 0, &ncu, &chan) == -1);
    CHECK(chan_of(10000, 0, &ncu, &chan) == -1);
    CHECK(chan_of(-1, 0, &ncu, &chan) == -1);
}

void t_chan_injectif(void)
{
    char vu[2][96];
    int i, p, l, ncu, chan, n = 0;
    for (i = 0; i < 2; i++) for (p = 0; p < 96; p++) vu[i][p] = 0;
    for (i = 0; i < 40; i++) {
        int proc = i < 32 ? i : 1100 + 100 * (i - 32);
        for (l = 0; l < 4; l++) {
            CHECK(chan_of(proc, l, &ncu, &chan) == 0);
            CHECK(ncu >= 0 && ncu <= 1 && chan >= 0 && chan <= 87);
            if (ncu >= 0 && ncu <= 1 && chan >= 0 && chan <= 87) {
                CHECK(vu[ncu][chan] == 0);
                vu[ncu][chan] = 1;
                n++;
            }
        }
    }
    CHECK(n == 160);
}

void t_chan_inv(void)
{
    int i, l, u, ncu, chan, p, pl;
    for (i = 0; i < 40; i++) {
        int proc = i < 32 ? i : 1100 + 100 * (i - 32);
        for (l = 0; l < 4; l++) {
            CHECK(chan_of(proc, l, &ncu, &chan) == 0);
            p = pl = -9;
            CHECK(chan_inv(ncu, chan, &p, &pl) == 0);
            CHECK(p == proc && pl == l);
        }
    }
    for (u = 1; u <= 8; u++) {
        p = pl = -9;
        CHECK(chan_inv(0, 63 + u, &p, &pl) == 1);
        CHECK(p == u);
    }
    CHECK(chan_inv(0, 88, &p, &pl) == -1);
    CHECK(chan_inv(0, 72 + 16, &p, &pl) == -1);
    CHECK(chan_inv(1, 64, &p, &pl) == -1);
    CHECK(chan_inv(2, 0, &p, &pl) == -1);
    CHECK(chan_inv(0, 200, &p, &pl) == -1);
}
