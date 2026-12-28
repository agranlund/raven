
NAME = rvbios

LOGO_BMP = rvlogo_2bpp.bmp

BIN = $(NAME).prg
PRJ = $(NAME).prj

INSTALL_ROOT = c:/auto
INSTALL_BINS = $(BIN)

PRGFLAGS = -S --mno-fastram --mno-fastalloc

OBJS = \
	main.o \
	utils.o \
	trap14.o \
	xbios.o \
	eiffel.o \
	dsp.o \
	dsplod.o \
	ide.o \
	idedrv.o \
	hdd.o \
	sp060.o \
	logo.o \
	setup/setup.o \
	setup/form_vt.o \
	setup/misc.o \
	setup/f_cpu.o \
	setup/f_nova.o \
	setup/f_nvram.o \
	setup/f_debug.o \
	setup/f_exit.o \
	../rvnova/loader/rvnova.o \
	../dsp/boot.a56 \
	#

ROOTDIR = ..
include $(ROOTDIR)/Makefile.cmn

.PHONY: logo
logo: clean
	gcc genlogo.c -o genlogo.exe
	cp $(LOGO_BMP) logo.bmp
	./genlogo.exe
	xxd -i logo.bin > logo.c
	rm -f ./genlogo.exe ./logo.bmp ./logo.bin
