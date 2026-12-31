
PCROOT = ..
include $(PCROOT)/Makefile.pc

PUREC  = crosstos/abin/pc
DEVPAC = crosstos/abin/devpac

ifeq ($(cross),y)
PATCHSFP = patchsfp/m68k-atari-mint-patchsfp
else
PATCHSFP = patchsfp/patchsfp.ttp
endif

.PHONY: patchsfp purec pcmake libs clean distclean
all: patchsfp purec pcmake libs

patchsfp:
	make -C patchsfp cross=$(cross)
	cp $(PATCHSFP) ../

purec:
ifeq ($(cross),y)
	make -C crosstos
	cp crosstos/dist/pc/m68k-atari-tos-pc-pcc ../
	cp crosstos/dist/pc/m68k-atari-tos-pc-pasm ../
	cp crosstos/dist/pc/m68k-atari-tos-pc-plink ../
	cp crosstos/dist/devpac/m68k-atari-tos-devpac-gen ../
else
	cp -f $(PUREC)/pcc.ttp ../
	cp -f $(PUREC)/pasm.ttp ../
	cp -f $(PUREC)/plink.ttp ../
	cp -f $(DEVPAC)/bin030/gen030.ttp ../gen.ttp
	$(PATCHSFP) ../pcc.ttp
	$(PATCHSFP) ../pasm.ttp
	$(PATCHSFP) ../plink.ttp
	$(PATCHSFP) ../gen.ttp
endif

pcmake:
	make -C pcmake cross=$(cross)
ifeq ($(cross),y)
	cp pcmake/m68k-atari-mint-pcmake ../
else
	cp pcmake/pcmake.ttp ../
endif

libs:
	mkdir -p ../lib
	cp -f -r $(PUREC)/lib/pcstdlib.lib ../lib/
	$(PATCHSFP) ../lib/pcstdlib.lib
	cp -f -r $(PUREC)/lib/pcfltlib.lib ../lib/
	make -C pctoslib cross=$(cross)
	make -C pcgemlib cross=$(cross)
	make -C pclnalib cross=$(cross)
	make -C pcsyslib cross=$(cross)
	make -C pcstart cross=$(cross)

clean:
ifeq ($(cross),y)
	make -C crosstos clean
endif
	make -C patchsfp clean cross=$(cross)
	make -C pcmake clean cross=$(cross)
	make -C pctoslib clean
	make -C pcgemlib clean
	make -C pclnalib clean
	make -C pcsyslib clean
	make -C pcstart clean

distclean: clean
	rm -f ../pc.prg
	rm -f ../pcc.ttp
	rm -f ../pasm.ttp
	rm -f ../plink.ttp
	rm -f ../gen.ttp
	rm -f ../pcmake.ttp
	rm -f ../patchsfp.ttp
	rm -f ../m68k-atari-tos-pc-pcc
	rm -f ../m68k-atari-tos-pc-pasm
	rm -f ../m68k-atari-tos-pc-plink
	rm -f ../m68k-atari-tos-devpac-gen
	rm -f ../m68k-atari-mint-pcmake
	rm -f ../m68k-atari-mint-patchsfp
	rm -f ../lib/*
