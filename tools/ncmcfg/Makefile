# ncmcfg : configuration du reseau d'un MultiCluster-2 par le NCM.
# Tests du coeur portable (C89) ; voir README pour les versions DOS/Helios.

CC     ?= cc
CFLAGS ?= -std=c89 -pedantic -Wall -Wextra -Werror -O2
OUT    := build

CORE   := dsc.c
TESTS  := tests/test_main.c tests/test_dsc.c

.PHONY: all check clean

all: $(OUT)/test_ncmcfg

$(OUT)/test_ncmcfg: $(CORE) $(TESTS) dsc.h tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(CORE) $(TESTS)

# Verifie : les tests passent ; le coeur compile en C89 avec char non signe
# (Helios), avec gcc (CC) et avec clang.
check: $(OUT)/test_ncmcfg
	./$(OUT)/test_ncmcfg
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only $(CORE)
	clang $(CFLAGS) -funsigned-char -fsyntax-only $(CORE)
	@echo "check ncmcfg : OK"

clean:
	rm -rf $(OUT)
