# pspy : ispy/mtest (philpem) avec mode Parsytec. Tests sous Linux.

CC     ?= cc
CFLAGS ?= -O2 -Wall
DEFLINK := -DDEFAULTLINK=\"/dev/link0\"
OUT    := build

NCM     := ../ncmcfg
LINKSRC := link_fake.c fakemc2.c $(NCM)/dsc.c $(NCM)/route.c
HDR     := $(wildcard *.h) $(NCM)/dsc.h $(NCM)/route.h

# OpenWatcom v2 (hors depot) pour pspy.exe et mtest.exe (DOS 16 bits, modele large).
# -za99 (C99 strict) garde MSDOS defini par -bt=dos (verifie : sans -za99 ou
# avec -za99 oui, avec -za seul non) : check.c accepte '/' comme marque
# d'option sous MSDOS (/pa, /r, /d). Lien par defaut : B004 en 0x150.
WATCOM  ?= $(HOME)/opt/openwatcom
DOSDIR  := ../../build/pspy
WCL     := WATCOM=$(WATCOM) INCLUDE=$(WATCOM)/h PATH=$(WATCOM)/binl64:$$PATH wcl
WCLFLAGS := -q -bt=dos -ml -za99 -w3 -ox -k8192 '-dDEFAULTLINK="\#150"' -I$(NCM)
DOSLINK := link_b004.c delai.c $(NCM)/port_dos.c $(NCM)/dsc.c $(NCM)/route.c
MTLINK  := link_b004.c delai.c $(NCM)/port_dos.c
DOSHDR  := $(HDR) $(NCM)/port.h

.PHONY: all check clean dos

TESTSRC := tests/test_main.c tests/test_fake.c tests/test_fake_ispy.c \
           tests/test_parsytec.c tests/test_lex.c tests/test_dsccmp.c tests/test_delai.c tests/test_plage.c delai.c parsytec.c plage.c dsccmp.c cklib.c link_fake.c \
           fakemc2.c $(NCM)/dsc.c $(NCM)/route.c

all: $(OUT)/pspy_sim $(OUT)/mtest_sim $(OUT)/test_pspy $(OUT)/test_b004

$(OUT)/test_pspy: $(TESTSRC) $(HDR) tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(NCM) -o $@ $(TESTSRC)

# link_b004.c avec un C012 et une horloge simules (programme a part)
$(OUT)/test_b004: tests/test_b004.c link_b004.c delai.c $(HDR) $(NCM)/port.h tests/test_main.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(NCM) -o $@ tests/test_b004.c delai.c

$(OUT)/pspy_sim: check.c cklib.c parsytec.c plage.c dsccmp.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -I$(NCM) -o $@ check.c cklib.c parsytec.c plage.c dsccmp.c $(LINKSRC)

$(OUT)/mtest_sim: mtest.c cklib.c $(LINKSRC) $(HDR)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(DEFLINK) -I$(NCM) -o $@ mtest.c cklib.c $(LINKSRC)

$(DOSDIR)/pspy.exe: check.c cklib.c parsytec.c plage.c dsccmp.c $(DOSLINK) $(DOSHDR)
	@mkdir -p $(DOSDIR) $(OUT)/dosobj
	$(WCL) $(WCLFLAGS) -fe=$@ -fo=$(OUT)/dosobj/ check.c cklib.c parsytec.c plage.c dsccmp.c $(DOSLINK)
	@rm -f *.err

$(DOSDIR)/mtest.exe: mtest.c cklib.c $(MTLINK) $(DOSHDR)
	@mkdir -p $(DOSDIR) $(OUT)/dosobj
	$(WCL) $(WCLFLAGS) -fe=$@ -fo=$(OUT)/dosobj/ mtest.c cklib.c $(MTLINK)
	@rm -f *.err

dos: $(DOSDIR)/pspy.exe $(DOSDIR)/mtest.exe

check: $(OUT)/pspy_sim $(OUT)/mtest_sim $(OUT)/test_pspy $(OUT)/test_b004 $(if $(wildcard $(WATCOM)/binl64/wcl),dos)
	sh tests/test_pspy.sh $(OUT)/pspy_sim
	PSPY_SORTIE=$(OUT)/sortie_pspy.txt PSPY_SORTIE_D=$(OUT)/sortie_d.txt ./$(OUT)/test_pspy
	./$(OUT)/test_b004
	@echo "check pspy : OK"

clean:
	rm -rf $(OUT)
