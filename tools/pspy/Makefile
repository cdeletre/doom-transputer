# pspy : ispy/mtest (philpem) avec mode Parsytec. Tests sous Linux.

CC     ?= cc
CFLAGS ?= -O2 -Wall
DEFLINK := -DDEFAULTLINK=\"/dev/link0\"
OUT    := build

LINKSRC := link_null.c
HDR     := $(wildcard *.h)

.PHONY: all check clean

all: $(OUT)/pspy_sim $(OUT)/mtest_sim

$(OUT)/pspy_sim: check.c cklib.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -o $@ check.c cklib.c $(LINKSRC)

$(OUT)/mtest_sim: mtest.c cklib.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -o $@ mtest.c cklib.c $(LINKSRC)

check: $(OUT)/pspy_sim $(OUT)/mtest_sim
	sh tests/test_pspy.sh $(OUT)/pspy_sim
	@echo "check pspy : OK"

clean:
	rm -rf $(OUT)
