# pspy : ispy/mtest (philpem) avec mode Parsytec. Tests sous Linux.

CC     ?= cc
CFLAGS ?= -O2 -Wall
DEFLINK := -DDEFAULTLINK=\"/dev/link0\"
OUT    := build

LINKSRC := link_null.c
HDR     := $(wildcard *.h)

.PHONY: all check clean

NCM     := ../ncmcfg
TESTSRC := tests/test_main.c tests/test_fake.c fakemc2.c $(NCM)/dsc.c $(NCM)/route.c

all: $(OUT)/pspy_sim $(OUT)/mtest_sim $(OUT)/test_pspy

$(OUT)/test_pspy: $(TESTSRC) $(HDR) tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(NCM) -o $@ $(TESTSRC)

$(OUT)/pspy_sim: check.c cklib.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -o $@ check.c cklib.c $(LINKSRC)

$(OUT)/mtest_sim: mtest.c cklib.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -o $@ mtest.c cklib.c $(LINKSRC)

check: $(OUT)/pspy_sim $(OUT)/mtest_sim $(OUT)/test_pspy
	./$(OUT)/test_pspy
	sh tests/test_pspy.sh $(OUT)/pspy_sim
	@echo "check pspy : OK"

clean:
	rm -rf $(OUT)
