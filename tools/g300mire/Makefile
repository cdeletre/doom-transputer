# Mire G300 : version PC simulee et verifications.
# La version transputer se compile sous Helios (voir README.md).

CC     ?= cc
CFLAGS ?= -std=c89 -pedantic -Wall -Wextra -Werror -O2
OUT    := build

.PHONY: all sim check clean

all: sim

sim: $(OUT)/g300mire_sim

$(OUT)/g300mire_sim: g300mire.c
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DG300_SIM -o $@ g300mire.c

# Verifie :
#  - la version materielle compile en C89 avec char non signe (Helios),
#    y compris la branche __TRAN (timer transputer, <asm.h> simule) ;
#  - tous les profils respectent les contraintes du manuel ;
#  - la sequence d'ecriture des registres en VESA est celle attendue ;
#  - les options -a, -g, -R, -r, -d et -c s'executent sans erreur.
check: $(OUT)/g300mire_sim
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only g300mire.c
	$(CC) $(CFLAGS) -funsigned-char -fsyntax-only -D__TRAN -Ifake_helios g300mire.c
	cd $(OUT) && ./g300mire_sim -l > profiles.txt
	@! grep -q ECHEC $(OUT)/profiles.txt
	cd $(OUT) && ./g300mire_sim vesa > /dev/null
	cmp $(OUT)/g300_regs.log vesa_regs.expected
	cd $(OUT) && for p in vga35 eizo30 eizo35 ext32; do \
	    ./g300mire_sim $$p > /dev/null || exit 1; done
	cd $(OUT) && ./g300mire_sim -a -g > /dev/null
	grep -q '^W 160 00000011$$' $(OUT)/g300_regs.log
	grep -q '^W 1a0 00000005$$' $(OUT)/g300_regs.log
	cd $(OUT) && ./g300mire_sim -R > /dev/null
	grep -q '^W 12b 00000095$$' $(OUT)/g300_regs.log
	cd $(OUT) && ./g300mire_sim -r -d 2 -c 2 > /dev/null
	@echo "check g300mire : OK"

clean:
	rm -rf $(OUT)
