# ------------------------------------------------------------------- 
# Raven distribution builder
# ------------------------------------------------------------------- 

DATE			= $(shell date +%Y%m%d)
RELEASE_TAG		= Raven.$(DATE)
RELEASE_DESC	= Raven.$(DATE)
RELEASE_ZIP		= raven_$(DATE).zip

# ------------------------------------------------------------------- 

# Common firmwares
FW_SIMMPROG		= ravenprog.uf2

# Raven.A1 firmwares
FW_NESSI_A1		= nessi_251029.jed
FW_NARNIA_A1	= narnia_240422.jed
FW_IKSI_A1		= iksi_260106.jed
FW_CKBD_A1		= ckbd_a1.bin
FW_EIFFEL_A1	= eiffel_1.10.2-raven_A1.hex

# Raven.A2 firmwares
FW_NESSI_A2		= nessi_260804.jed
FW_NARNIA_A2	= narnia_240422.jed
FW_IKSI_A2		= iksi_260106.jed
FW_CKBD_A2		= ckbd_a2.bin

# ------------------------------------------------------------------- 

ATARIDIR	= /Volumes/SHARE/asus/raven
ROOTDIR		= ..
DISTDIR		= $(ROOTDIR)/dist
SUPPDIR		= $(DISTDIR)/3rdparty
OUTDIR		= $(DISTDIR)/raven
HWDIR		= $(OUTDIR)/hardware
FWDIR		= $(OUTDIR)/firmware
ROMDIR		= $(OUTDIR)/roms
SRECDIR		= $(ROMDIR)/srec
SWDIR		= $(OUTDIR)/software
COPY		= cp -p
MKDIR		= mkdir -p

SWDIR_AUTO		= $(SWDIR)/auto
SWDIR_CPX		= $(SWDIR)/cpx
SWDIR_NOVA		= $(SWDIR)/nova
SWDIR_RVSND		= $(SWDIR)/rvsnd
SWDIR_TOOLS		= $(SWDIR)/tools
SWDIR_RTOOLS	= $(SWDIR)/raven
SWDIR_ISA		= $(SWDIR)/raven/drivers

$(MAKE) = make -j 16


.phony: release release-test
.phony: setup clean copy backup upload
.phony: copydocs copyroms copyfw

release: setup copy zipit backup upload

release-test: setup copy zipit

setup: clean
	$(MKDIR) $(OUTDIR)
	$(MAKE) -C tools

clean:
	rm -r -f $(OUTDIR)
	rm -f *.zip	

copy: copydocs copyhw copyfw copyroms copysw

copydocs:
	$(COPY) $(ROOTDIR)/doc/raven_a1.pdf $(OUTDIR)/manual.pdf
	$(COPY) $(DISTDIR)/license.gpl $(OUTDIR)/license.gpl
	$(COPY) $(DISTDIR)/release_history.txt $(OUTDIR)/history.txt

copyroms:
	$(MKDIR) $(ROMDIR)
	$(MKDIR) $(SWDIR_RTOOLS)
	$(MKDIR) $(SWDIR_RTOOLS)/tos404

	$(COPY) $(DISTDIR)/readme_rom.txt $(ROMDIR)/readme.txt

	$(MAKE) -C $(ROOTDIR)/sw/rom clean
	$(MAKE) -C $(ROOTDIR)/sw/rom tos4
	$(COPY) $(ROOTDIR)/sw/rom/rom_tos4.bin $(ROMDIR)/
	$(COPY) $(ROOTDIR)/sw/rom/tos404/bin/tos404.prg $(SWDIR_RTOOLS)/tos404/
	$(COPY) $(ROOTDIR)/sw/rom/tos404/bin/aes340.prg $(SWDIR_RTOOLS)/tos404/
	$(COPY) $(DISTDIR)/readme_tos404.txt $(SWDIR_RTOOLS)/tos404/readme.txt

	$(MAKE) -C $(ROOTDIR)/sw/rom clean
	$(MAKE) -C $(ROOTDIR)/sw/rom tos-dbg
	$(COPY) $(ROOTDIR)/sw/rom/rom_dbg.bin $(ROMDIR)/

	$(MAKE) -C $(ROOTDIR)/sw/rom clean
	$(MAKE) -C $(ROOTDIR)/sw/rom tos
	$(MAKE) -C $(ROOTDIR)/sw/rom emucon
	$(COPY) $(ROOTDIR)/sw/rom/rom_tos.bin $(ROMDIR)/

	$(MAKE) -C $(ROOTDIR)/sw/rom mon
	$(COPY) $(ROOTDIR)/sw/rom/rom_mon.bin $(ROMDIR)/

	$(MKDIR) $(SRECDIR)
	$(MAKE) -C $(ROOTDIR)/sw/rom/srec clean
	$(MAKE) -C $(ROOTDIR)/sw/rom/srec all
	$(COPY) $(ROOTDIR)/sw/rom/srec/selftest/selftest.s19 $(SRECDIR)/

copyfw:
	$(MKDIR) $(FWDIR)
	$(COPY) $(ROOTDIR)/hw/simm/programmer/firmware/build/$(FW_SIMMPROG) $(FWDIR)/
	$(MKDIR) $(FWDIR)/a1
	$(COPY) $(DISTDIR)/readme_fw.txt $(FWDIR)/readme.txt
	$(COPY) $(ROOTDIR)/fw/a1/Nessi/$(FW_NESSI_A1) $(FWDIR)/a1/
	$(COPY) $(ROOTDIR)/fw/a1/Narnia/$(FW_NARNIA_A1) $(FWDIR)/a1/
	$(COPY) $(ROOTDIR)/fw/a1/Iksi/$(FW_IKSI_A1) $(FWDIR)/a1/
	$(COPY) $(ROOTDIR)/fw/ckbd/$(FW_CKBD_A1) $(FWDIR)/a1/
	$(COPY) $(ROOTDIR)/fw/ckbd/ckbd_wch.ini $(FWDIR)/a1/
	$(MAKE) -C $(ROOTDIR)/fw/eiffel
	$(COPY) $(ROOTDIR)/fw/eiffel/$(FW_EIFFEL_A1) $(FWDIR)/a1/eiffel.hex
	$(MKDIR) $(FWDIR)/a2
	$(COPY) $(ROOTDIR)/fw/a2/Nessi/$(FW_NESSI_A2) $(FWDIR)/a2/
	$(COPY) $(ROOTDIR)/fw/a2/Narnia/$(FW_NARNIA_A2) $(FWDIR)/a2/
	$(COPY) $(ROOTDIR)/fw/a2/Iksi/$(FW_IKSI_A2) $(FWDIR)/a2/
	$(COPY) $(ROOTDIR)/fw/ckbd/$(FW_CKBD_A2) $(FWDIR)/a2/
	$(COPY) $(ROOTDIR)/fw/ckbd/ckbd_wch.ini $(FWDIR)/a2/

copyhw:
	$(MKDIR) $(HWDIR)
	$(COPY) $(ROOTDIR)/hw/raven/a1/production/raven-a1_gerber.zip $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a1/production/raven-a1_bom.md $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a1/production/raven-a1_ibom.html $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a1/production/raven-a1_sch.pdf $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a1/production/raven-a1_brd.pdf $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a2/production/raven-a2_gerber.zip $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a2/production/raven-a2_bom.md $(HWDIR)/
	$(COPY) $(ROOTDIR)/hw/raven/a2/production/raven-a2_ibom.html $(HWDIR)/
#	$(COPY) $(ROOTDIR)/hw/raven/a2/production/raven-a2_sch.pdf $(HWDIR)/
#	$(COPY) $(ROOTDIR)/hw/raven/a2/production/raven-a2_brd.pdf $(HWDIR)/


zipit:
	find raven -name ".DS_Store" -delete
	zip -r -o $(RELEASE_ZIP) raven/*

backup:
	$(COPY) $(RELEASE_ZIP) ../local/dist/

#upload: github_delete_release github_create_release
upload: github_create_release



.phony: github_delete_release
github_delete_release:
	-gh release delete $(RELEASE_TAG) --cleanup-tag -y

.phony: github_create_release
github_create_release:
	gh release create $(RELEASE_TAG) --notes-file "release_notes.txt"
	gh release upload $(RELEASE_TAG) $(RELEASE_ZIP) --clobber


copysw:
	$(MKDIR) $(SWDIR)
	$(MKDIR) $(SWDIR_AUTO)
	$(MKDIR) $(SWDIR_CPX)
	$(MKDIR) $(SWDIR_TOOLS)
	$(MKDIR) $(SWDIR_RTOOLS)
	$(MKDIR) $(SWDIR_ISA)

	# --------------------------------------------------
	# General stuff
	# --------------------------------------------------
	$(COPY) $(DISTDIR)/readme_sw.txt $(SWDIR)/raven.txt


	# --------------------------------------------------
	# RVBIOS
	# --------------------------------------------------
	$(MAKE) -C $(ROOTDIR)/sw/rvbios clean
	$(MAKE) -C $(ROOTDIR)/sw/rvbios
	#$(COPY) $(ROOTDIR)/sw/rvbios/rvbios.prg $(SWDIR_AUTO)/


	# --------------------------------------------------
	# RVSND
	# --------------------------------------------------
	$(MAKE) -C $(ROOTDIR)/sw/rvsnd clean
	$(MAKE) -C $(ROOTDIR)/sw/rvsnd

	$(MKDIR) $(SWDIR_RVSND)
	$(MKDIR) $(SWDIR_RVSND)/chip
	$(MKDIR) $(SWDIR_RVSND)/midi
	$(MKDIR) $(SWDIR_RVSND)/sound
	$(COPY) $(ROOTDIR)/sw/rvsnd/core/rvsnd.prg $(SWDIR_RVSND)
	$(COPY) $(ROOTDIR)/sw/rvsnd/ctrl/rvsctrl.prg $(SWDIR_RVSND)
	$(COPY) $(ROOTDIR)/sw/rvsnd/readme.txt $(SWDIR_RVSND)
	$(COPY) $(ROOTDIR)/sw/rvsnd/example.inf $(SWDIR_RVSND)/rvsnd.inf

	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/chip/opl/*.rvs $(SWDIR_RVSND)/chip
	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/midi/opl/*.rvs $(SWDIR_RVSND)/midi
	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/midi/mpu401/*.rvs $(SWDIR_RVSND)/midi
	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/midi/raven/*.rvs $(SWDIR_RVSND)/midi
	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/sound/sb/*.rvs $(SWDIR_RVSND)/sound
	$(COPY) $(ROOTDIR)/sw/rvsnd/driver/sound/gus/*.rvs $(SWDIR_RVSND)/sound


	# --------------------------------------------------
	# RVNOVA
	# --------------------------------------------------
	$(MAKE) -C $(ROOTDIR)/sw/rvnova clean
	$(MAKE) -C $(ROOTDIR)/sw/rvnova

	$(COPY) $(ROOTDIR)/sw/rvnova/loader/rvnova.prg $(SWDIR_AUTO)/
	$(COPY) $(ROOTDIR)/sw/rvnova/rvga.inf $(SWDIR)/


	# --------------------------------------------------
	# TOOLS
	# --------------------------------------------------
	$(MAKE) -C $(ROOTDIR)/sw/tools clean
	$(MAKE) -C $(ROOTDIR)/sw/tools

	$(COPY) $(ROOTDIR)/sw/tools/serial.cpx/serial.cpx $(SWDIR_CPX)/

	$(COPY) $(ROOTDIR)/sw/tools/mon/mon.tos $(SWDIR_RTOOLS)/
	$(COPY) $(ROOTDIR)/sw/tools/mon/readme.txt $(SWDIR_RTOOLS)/mon.txt
	$(COPY) $(ROOTDIR)/sw/tools/cacheon/cacheon.prg $(SWDIR_RTOOLS)/
	$(COPY) $(ROOTDIR)/sw/tools/cacheoff/cacheoff.prg $(SWDIR_RTOOLS)/
	$(COPY) $(ROOTDIR)/sw/tools/resetnvm/resetnvm.prg $(SWDIR_RTOOLS)/
	$(COPY) $(ROOTDIR)/sw/tools/flash/flash.ttp $(SWDIR_RTOOLS)/
#	$(COPY) $(ROOTDIR)/sw/tools/patch_xc/patch_xc.prg $(SWDIR_RTOOLS)/

	$(MKDIR) $(SWDIR_TOOLS)/fpu_emu
	$(COPY) $(ROOTDIR)/sw/tools/fpu_emu/fpemu.prg $(SWDIR_TOOLS)/fpu_emu/
	$(COPY) $(ROOTDIR)/sw/tools/fpu_emu/fpemu.txt $(SWDIR_TOOLS)/fpu_emu/
	$(MKDIR) $(SWDIR_TOOLS)/fat32
	$(COPY) $(ROOTDIR)/sw/tools/fat32/fat32.prg $(SWDIR_TOOLS)/fat32/
	$(COPY) $(ROOTDIR)/sw/tools/fat32/readme.txt $(SWDIR_TOOLS)/fat32/
	$(MKDIR) $(SWDIR_TOOLS)/ymodem
	$(COPY) $(ROOTDIR)/sw/tools/ymodem/ymodem.tos $(SWDIR_TOOLS)/ymodem/
	$(COPY) $(ROOTDIR)/sw/tools/ymodem/readme.txt $(SWDIR_TOOLS)/ymodem/

	$(MKDIR) $(SWDIR_TOOLS)/bmp2img
	$(COPY) $(ROOTDIR)/sw/tools/bmp2img/bmp2img.tos $(SWDIR_TOOLS)/bmp2img/
	$(COPY) $(ROOTDIR)/sw/tools/bmp2img/readme.txt $(SWDIR_TOOLS)/bmp2img/


	# --------------------------------------------------
	# DSP TOOLS
	# --------------------------------------------------
	$(MKDIR) $(SWDIR_TOOLS)/dsp
	$(MKDIR) $(SWDIR_TOOLS)/dsp/asm56k
	$(MAKE) -C $(ROOTDIR)/sw/dsp/asm56k clean
	$(MAKE) -C $(ROOTDIR)/sw/dsp/asm56k clean CROSS=yes
	$(MAKE) -C $(ROOTDIR)/sw/dsp/asm56k CROSS=yes
	$(COPY) $(ROOTDIR)/sw/dsp/asm56k/build/asm56k.ttp $(SWDIR_TOOLS)/dsp/asm56k/
	$(COPY) $(ROOTDIR)/sw/dsp/asm56k/tools/cldlod.ttp $(SWDIR_TOOLS)/dsp/asm56k/
	$(COPY) $(ROOTDIR)/sw/dsp/asm56k/tools/lod2p56.ttp $(SWDIR_TOOLS)/dsp/asm56k/
	$(COPY) $(ROOTDIR)/sw/dsp/asm56k/docs/readme.txt $(SWDIR_TOOLS)/dsp/asm56k/
	$(COPY) $(ROOTDIR)/sw/dsp/asm56k/COPYING $(SWDIR_TOOLS)/dsp/asm56k/
	$(COPY) $(ROOTDIR)/sw/dsp/dsp56303.inc $(SWDIR_TOOLS)/dsp/asm56k/
	$(MAKE) -C $(ROOTDIR)/sw/dsp/asm56k clean CROSS=yes
	$(MAKE) -C $(ROOTDIR)/sw/dsp/asm56k clean
	$(MKDIR) $(SWDIR_TOOLS)/dsp/dsptools
	unzip $(SUPPDIR)/dsptools.zip -d $(SWDIR_TOOLS)/dsp
	$(MKDIR) $(SWDIR_TOOLS)/dsp/dsptest
	$(COPY) $(ROOTDIR)/sw/tools/dsp/dsptest/dsptest.tos $(SWDIR_TOOLS)/dsp/dsptest/
	$(MKDIR) $(SWDIR_TOOLS)/dsp/dsprun
	$(COPY) $(ROOTDIR)/sw/tools/dsp/dsprun/dsprun.tos $(SWDIR_TOOLS)/dsp/dsprun/
	$(COPY) $(ROOTDIR)/sw/tools/dsp/dsprun/*.p56 $(SWDIR_TOOLS)/dsp/dsprun/

	# --------------------------------------------------
	# ISA BIOS
	# --------------------------------------------------
	$(MAKE) -C $(ROOTDIR)/sw/isa/isa_bios clean
	$(MAKE) -C $(ROOTDIR)/sw/isa/isa_bios
	$(COPY) $(ROOTDIR)/sw/isa/isa_bios/isa_bios.prg $(SWDIR_AUTO)/
	$(COPY) $(ROOTDIR)/sw/isa/isa_bios/isa_bios.inf $(SWDIR)/


	# --------------------------------------------------
	# ISA DRIVERS
	# --------------------------------------------------

		# --------------------------------------------------
		# FDC
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/fdc
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/fdc clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/fdc
		$(COPY) $(ROOTDIR)/sw/isa/drivers/fdc/fdc.prg $(SWDIR_ISA)/fdc/
		$(COPY) $(ROOTDIR)/sw/isa/drivers/fdc/readme.txt $(SWDIR_ISA)/fdc/

		# --------------------------------------------------
		# FMRADIO
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/fmradio
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/fmradio clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/fmradio
		$(COPY) $(ROOTDIR)/sw/isa/drivers/fmradio/fmradio.prg $(SWDIR_ISA)/fmradio/fmradio.prg
		$(COPY) $(ROOTDIR)/sw/isa/drivers/fmradio/fmradio.txt $(SWDIR_ISA)/fmradio/fmradio.txt

		# --------------------------------------------------
		# MPU401
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/mpu401
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/mpu401 clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/mpu401
		$(COPY) $(ROOTDIR)/sw/isa/drivers/mpu401/mpu401.prg $(SWDIR_ISA)/mpu401/mpu401.prg
		$(COPY) $(ROOTDIR)/sw/isa/drivers/mpu401/mpu401.txt $(SWDIR_ISA)/mpu401/mpu401.txt

		# --------------------------------------------------
		# OPL-MIDI
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/oplmidi
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/oplmidi clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/oplmidi
		$(COPY) $(ROOTDIR)/sw/isa/drivers/oplmidi/oplmidi.prg $(SWDIR_ISA)/oplmidi/oplmidi.prg
		$(COPY) $(ROOTDIR)/sw/isa/drivers/oplmidi/oplmidi.txt $(SWDIR_ISA)/oplmidi/oplmidi.txt

		# --------------------------------------------------
		# GUS
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/gus
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/gus clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/gus
		$(COPY) $(ROOTDIR)/sw/isa/drivers/gus/ultrinit.prg $(SWDIR_ISA)/gus/ultrinit.prg

		# --------------------------------------------------
		# PicoGUS
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/picogus
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/picogus/pgusinit -f Makefile-atari clean
		$(MAKE) -C $(ROOTDIR)/sw/isa/drivers/picogus/pgusinit -f Makefile-atari
		$(COPY) $(ROOTDIR)/sw/isa/drivers/picogus/pgusinit/pgusinit.prg $(SWDIR_ISA)/picogus/pgusinit.prg
		$(COPY) $(ROOTDIR)/sw/isa/drivers/picogus/pgusinit/README.md $(SWDIR_ISA)/picogus/readme.txt

		# --------------------------------------------------
		# NE2000
		# --------------------------------------------------
		$(MKDIR) $(SWDIR_ISA)/ne2000
		$(COPY) $(ROOTDIR)/sw/isa/drivers/ne2000/ethernec/ENEH.MIF $(SWDIR_ISA)/ne2000/eneh.xif
		$(COPY) $(ROOTDIR)/sw/isa/drivers/ne2000/ethernec/ENEH.STX $(SWDIR_ISA)/ne2000/eneh.stx
		$(COPY) $(ROOTDIR)/sw/isa/drivers/ne2000/ethernec/ETHERNE.TXT $(SWDIR_ISA)/ne2000/etherne.txt
		$(COPY) $(ROOTDIR)/sw/isa/drivers/ne2000/ethernec/COPYING.TXT $(SWDIR_ISA)/ne2000/copying.txt

		$(MAKE) -C $(ROOTDIR)/sw/tools/uiptools
		$(COPY) $(ROOTDIR)/sw/tools/uiptools/uip.tos $(SWDIR_ISA)/ne2000/uip.tos
		$(COPY) $(ROOTDIR)/sw/tools/uiptools/uip.txt $(SWDIR_ISA)/ne2000/uip.txt


	# --------------------------------------------------
	# Castaway
	# --------------------------------------------------
		$(MKDIR) $(SWDIR_RTOOLS)/castaway
		$(COPY) $(SUPPDIR)/castaway/* $(SWDIR_RTOOLS)/castaway/

		# todo: clean and recompile?
		#$(COPY) $(ROOTDIR)/../castaway/bin/* $(SWDIR_RTOOLS)/castaway/
		#$(COPY) $(ROOTDIR)/../castaway/readme.txt $(SWDIR_RTOOLS)/castaway/
		#$(COPY) $(ROOTDIR)/../castaway/license.txt $(SWDIR_RTOOLS)/castaway/


	# --------------------------------------------------
	# Eiffel
	# --------------------------------------------------
		$(MKDIR) $(SWDIR_RTOOLS)/eiffel
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/eiffelcf.app" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/copying" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/eiffel_g.rsc" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/doc/eiffel.hyp" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/doc/eiffel.ref" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/doc/authors.txt" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/doc/Technik.txt" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/french/*" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/german/*" -d $(SWDIR_RTOOLS)
		unzip -L $(SUPPDIR)/eiffel/eiffel1110.zip "eiffel/tab_keyb/*" -d $(SWDIR_RTOOLS)
		$(COPY) -R $(SUPPDIR)/eiffel/tab_keyb/* $(SWDIR_RTOOLS)/eiffel/tab_keyb/


	# --------------------------------------------------
	# NOVA
	# --------------------------------------------------
		$(MKDIR) $(SWDIR_NOVA)

		unzip $(SUPPDIR)/nova/TT_ET4000T0_V300.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/T0 $(SWDIR_NOVA)/ET4000.T0
		./tools/patch_nova $(SWDIR_NOVA)/ET4000.T0/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_ET4000T3_V300.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/T3 $(SWDIR_NOVA)/ET4000.T3
		./tools/patch_nova $(SWDIR_NOVA)/ET4000.T3/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_ET4000T4_V300.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/T4 $(SWDIR_NOVA)/ET4000.T4
		./tools/patch_nova $(SWDIR_NOVA)/ET4000.T4/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_ET4000T8_V300.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/T8 $(SWDIR_NOVA)/ET4000.T8
		./tools/patch_nova $(SWDIR_NOVA)/ET4000.T8/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_ET4000W32_V301.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/TT $(SWDIR_NOVA)/ET4000.W32
		./tools/patch_nova $(SWDIR_NOVA)/ET4000.W32/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_Mach32_V301.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/TT $(SWDIR_NOVA)/MACH32
		./tools/patch_nova $(SWDIR_NOVA)/MACH32/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_Mach64_V303.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/M64 $(SWDIR_NOVA)/MACH64
		./tools/patch_nova $(SWDIR_NOVA)/MACH64/AUTO/EMULATOR.PRG

		unzip $(SUPPDIR)/nova/TT_ET4000T8_V300.zip -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/T8 $(SWDIR_NOVA)/SVGA

		$(COPY) -r $(SUPPDIR)/nova.bib/* $(SWDIR_NOVA)/

		$(COPY) $(ROOTDIR)/sw/rvnova/driver/emulator.prg $(SWDIR_NOVA)/SVGA/AUTO/EMULATOR.PRG
		$(COPY) $(ROOTDIR)/sw/rvnova/tools/svga.bib $(SWDIR_NOVA)/SVGA/AUTO/STA_VDI.BIB

		unzip -j $(SUPPDIR)/nova/NOVA_COL_171.zip "NOVA_COE.PRG" -d $(SWDIR_NOVA)
		mv $(SWDIR_NOVA)/NOVA_COE.PRG $(SWDIR)/NOVA_COL.ACC
		unzip -j $(SUPPDIR)/nova/vme8_0.zip "VME.8/CPX/*" -d $(SWDIR_NOVA)
		unzip -L $(SUPPDIR)/nova/XMENU_ENG.zip -d $(SWDIR_NOVA)
		unzip -j $(SUPPDIR)/nova/SAVEOFF.zip -d $(SWDIR_NOVA)/

		$(COPY) $(SUPPDIR)/nova/NOVA_COL.INF $(SWDIR)/
		$(COPY) $(SUPPDIR)/nova/STA_VDI.INF $(SWDIR_AUTO)/sta_vdi.inf

	# --------------------------------------------------
	# MagiC
	# --------------------------------------------------
		find $(SUPPDIR)/magic -name ".DS_Store" -delete
		$(COPY) -Rv $(SUPPDIR)/magic $(SWDIR_RTOOLS)
		rm -f $(SWDIR_RTOOLS)/magic/en/README.TXT
		rm -f $(SWDIR_RTOOLS)/magic/de/README.TXT
		rm -f $(SWDIR_RTOOLS)/magic/fr/README.TXT

	# --------------------------------------------------
	# Additional support tools
	# --------------------------------------------------
		$(MKDIR) $(SWDIR_TOOLS)/autosort
		unzip -j -L $(SUPPDIR)/Autosort.zip "autosort/autosort.prg" -d $(SWDIR_TOOLS)/autosort/
		unzip -j -L $(SUPPDIR)/Autosort.zip "autosort/autosort.doc" -d $(SWDIR_TOOLS)/autosort/

		$(MKDIR) $(SWDIR_TOOLS)/autoexec
		unzip -j -L $(SUPPDIR)/autoexec-for-tos-main.zip "autoexec-for-tos-main/autoexec.prg" -d $(SWDIR_TOOLS)/autoexec/
		unzip -j -L $(SUPPDIR)/autoexec-for-tos-main.zip "autoexec-for-tos-main/readme.md" -d $(SWDIR_TOOLS)/autoexec/
		$(COPY) $(SUPPDIR)/autoexec.cnf $(SWDIR_TOOLS)/autoexec/

		$(MKDIR) $(SWDIR_TOOLS)/setenv
		unzip -j -L $(SUPPDIR)/setenv-main.zip "setenv-main/setenv.prg" -d $(SWDIR_TOOLS)/setenv/
		unzip -j -L $(SUPPDIR)/setenv-main.zip "setenv-main/readme.md" -d $(SWDIR_TOOLS)/setenv/
		$(COPY) $(SUPPDIR)/setenv.txt $(SWDIR_TOOLS)/setenv/

		$(MKDIR) $(SWDIR_TOOLS)/setflags
		unzip -j -L $(SUPPDIR)/setfl200.zip -d $(SWDIR_TOOLS)/setflags/
		mv $(SWDIR_TOOLS)/setflags/README $(SWDIR_TOOLS)/setflags/readme
		mv $(SWDIR_TOOLS)/setflags/SETFLAGS.APP $(SWDIR_TOOLS)/setflags/setflags.app

		unzip -L $(SUPPDIR)/fpupatch.zip -d $(SWDIR_TOOLS)/

		mkdir $(SWDIR_TOOLS)/xboot32e
		unzip -L $(SUPPDIR)/xboot32E.zip "xboot.prg" -d $(SWDIR_TOOLS)/xboot32e/
		./tools/patch_xboot $(SWDIR_TOOLS)/xboot32e/xboot.prg

		$(MKDIR) $(SWDIR_TOOLS)/emucon2
		$(COPY) $(ROOTDIR)/sw/rom/emucon2.tos $(SWDIR_TOOLS)/emucon2/
		$(COPY) $(ROOTDIR)/sw/rom/emutos/cli/readme.txt $(SWDIR_TOOLS)/emucon2/

		unzip -L $(SUPPDIR)/xcontrol.zip -d $(SWDIR_TOOLS)/
		unzip -L $(SUPPDIR)/gsxbmix.zip -d $(SWDIR_TOOLS)/

#		$(COPY) $(SWDIR_TOOLS)/xcontrol/uk/xcontrol.acc $(SWDIR)/
		$(COPY) $(SWDIR_TOOLS)/xcontrol/uk/general6.cpx $(SWDIR_CPX)/

#		$(COPY) $(SWDIR_TOOLS)/autoexec/autoexec.prg $(SWDIR_AUTO)/
#		$(COPY) $(SWDIR_TOOLS)/autoexec/autoexec.cfg $(SWDIR)/

#		$(COPY) $(SWDIR_TOOLS)/setenv/setenv.prg $(SWDIR_AUTO)/
#		$(COPY) $(SWDIR_TOOLS)/setenv/setenv.txt $(SWDIR)/
