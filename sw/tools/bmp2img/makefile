NAME = bmp2img

BIN = $(NAME).tos
PRJ = purec.prj

INSTALL_ROOT = c:/tools
INSTALL_BINS = $(BIN)

OBJS = main.o bmp.o pal.o ximg.o dither.o

HOST = $(NAME)
CLEAN = $(HOST)

ROOTDIR = ../..
include $(ROOTDIR)/Makefile.cmn

.PHONY: host
host:
	cc -O2 -Wno-format -o $(HOST) $(OBJS:.o=.c)
