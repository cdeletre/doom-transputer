# ncmcfg : configuration du reseau d'un MultiCluster-2 par le NCM.
# Tests du coeur portable (C89) .

CC     ?= cc
CFLAGS ?= -std=c89 -pedantic -Wall -Wextra -Werror -O2
OUT    := build

CORE   := dsc.c chan.c route.c ncm.c plan.c relay.c vscr.c tt.c journal.c intr.c verif.c
SIM    := link_sim.c fakencm.c replay.c con_sim.c
MONI   := moni.c
TESTS  := tests/test_main.c tests/test_dsc.c tests/test_chan.c tests/test_route.c tests/test_ncm.c tests/test_relay.c tests/test_tt.c tests/test_journal.c tests/test_fakemoni.c tests/test_moni.c tests/test_verif.c

# OpenWatcom v2 (hors depot) pour l'executable DOS 16 bits.
WATCOM ?= $(HOME)/opt/openwatcom
DOSEXE := ../../build/ncmcfg/ncmcfg.exe
DOSSRC := main.c $(CORE) $(MONI) link_c012.c port_dos.c con_dos.c
WINEXE := ../../build/ncmcfg/ncmcfgw.exe
WINC89 := main.c $(CORE) $(MONI) link_c012.c
WINSRC := $(WINC89) port_win.c con_win.c

.PHONY: all check clean dos win

all: $(OUT)/test_ncmcfg $(OUT)/ncmcfg_sim

$(OUT)/ncmcfg_sim: main.c $(CORE) $(MONI) $(SIM) dsc.h chan.h route.h ncmlink.h ncm.h fakencm.h plan.h relay.h journal.h replay.h intr.h con.h moni.h vscr.h tt.h verif.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DNCMCFG_SIM -o $@ main.c $(CORE) $(MONI) $(SIM)

$(OUT)/test_ncmcfg: $(CORE) $(MONI) $(SIM) $(TESTS) dsc.h chan.h route.h ncmlink.h ncm.h fakencm.h plan.h relay.h vscr.h tt.h journal.h replay.h intr.h con.h moni.h vscr.h tt.h verif.h tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(CORE) $(MONI) $(SIM) $(TESTS)

# Verifie : les tests passent ; le coeur compile en C89 avec char non signe
# (Helios), avec gcc (CC) et avec clang.
check: $(OUT)/test_ncmcfg $(OUT)/ncmcfg_sim
	./$(OUT)/test_ncmcfg
	$(CC) -std=c89 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o $(OUT)/test_asan $(CORE) $(MONI) $(SIM) $(TESTS) && ./$(OUT)/test_asan
	sh tests/test_main.sh $(OUT)/ncmcfg_sim
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only $(CORE) $(MONI) $(SIM)
	$(CC) $(CFLAGS) -funsigned-char -DNCMCFG_SIM -fsyntax-only main.c
	clang $(CFLAGS) -funsigned-char -fsyntax-only $(CORE) $(MONI) $(SIM)
	clang $(CFLAGS) -funsigned-char -DNCMCFG_SIM -fsyntax-only main.c
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only link_c012.c
	$(CC) $(CFLAGS) -funsigned-char -D__TRAN -Ifake_helios -fsyntax-only main.c link_hel.c
	clang $(CFLAGS) -funsigned-char -D__TRAN -Ifake_helios -fsyntax-only main.c link_hel.c
	@if [ -x $(WATCOM)/binl64/wcl ]; then $(MAKE) dos; \
	 else echo "OpenWatcom absent ($(WATCOM)) : executable DOS non construit"; fi
	@if [ -x $(WATCOM)/binl64/wcl386 ]; then $(MAKE) win; \
	 else echo "OpenWatcom absent ($(WATCOM)) : executable Windows non construit"; fi
	@echo "check ncmcfg : OK"

# Executable DOS 16 bits, modele large, C89 strict (-za), avertissements
# bloquants (-we). Sortie : build/ncmcfg/ncmcfg.exe a la racine du depot.
dos: $(DOSEXE)

$(DOSEXE): $(DOSSRC) dsc.h chan.h route.h ncmlink.h ncm.h plan.h relay.h vscr.h tt.h journal.h link_c012.h port.h intr.h con.h moni.h
	@mkdir -p $(OUT)/dos $(dir $(DOSEXE))
	WATCOM=$(WATCOM) INCLUDE=$(WATCOM)/h PATH=$(WATCOM)/binl64:$$PATH \
	  wcl -q -bt=dos -ml -za -w4 -we -ox -fo=$(OUT)/dos/ -fe=$(DOSEXE) $(DOSSRC)

# Executable Windows console 32 bits (98, NT, XP). -za refuse windows.h
# (champs de bits) : port_win.c et con_win.c sont compiles a part par wcc386
# sans -za ; le reste est en C89 strict (-za). Sortie :
# build/ncmcfg/ncmcfgw.exe.
win: $(WINEXE)

WINENV := WATCOM=$(WATCOM) INCLUDE=$(WATCOM)/h:$(WATCOM)/h/nt PATH=$(WATCOM)/binl64:$$PATH
WINHDR := dsc.h chan.h route.h ncmlink.h ncm.h plan.h relay.h vscr.h tt.h journal.h link_c012.h port.h intr.h con.h moni.h

$(WINEXE): $(WINSRC) $(WINHDR)
	@mkdir -p $(OUT)/win $(dir $(WINEXE))
	$(WINENV) wcc386 -q -bt=nt -w4 -we -ox -fo=$(OUT)/win/port_win.obj port_win.c
	$(WINENV) wcc386 -q -bt=nt -w4 -we -ox -fo=$(OUT)/win/con_win.obj con_win.c
	$(WINENV) wcl386 -q -bt=nt -l=nt -za -w4 -we -ox -fo=$(OUT)/win/ -fe=$(WINEXE) \
	  $(WINC89) $(OUT)/win/port_win.obj $(OUT)/win/con_win.obj

clean:
	rm -rf $(OUT)
