# ncmcfg : configuration du reseau d'un MultiCluster-2 par le NCM.
# Tests du coeur portable (C89) .

CC     ?= cc
CFLAGS ?= -std=c89 -pedantic -Wall -Wextra -Werror -O2
OUT    := build

CORE   := dsc.c chan.c route.c ncm.c
SIM    := link_sim.c fakencm.c
TESTS  := tests/test_main.c tests/test_dsc.c tests/test_chan.c tests/test_route.c tests/test_ncm.c

.PHONY: all check clean

all: $(OUT)/test_ncmcfg

$(OUT)/test_ncmcfg: $(CORE) $(SIM) $(TESTS) dsc.h chan.h route.h link.h ncm.h fakencm.h tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(CORE) $(SIM) $(TESTS)

# Verifie : les tests passent ; le coeur compile en C89 avec char non signe
# (Helios), avec gcc (CC) et avec clang.
check: $(OUT)/test_ncmcfg
	./$(OUT)/test_ncmcfg
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only $(CORE) $(SIM)
	clang $(CFLAGS) -funsigned-char -fsyntax-only $(CORE) $(SIM)
	@echo "check ncmcfg : OK"

clean:
	rm -rf $(OUT)
