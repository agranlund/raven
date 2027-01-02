NAME = network

BIN = $(NAME).bin
PRJ = $(NAME).prj

POST = cat $(NAME).hdr $(NAME).bin > $(NAME).cpx
CLEAN = $(NAME).cpx

INSTALL_ROOT = c:/raven
INSTALL_BINS = $(BIN)

OBJS = cpxstart.o network.o

ROOTDIR = ../..
include $(ROOTDIR)/Makefile.cmn

.PHONY: header

header:
	perl genhdr.pl -o network.hdr network.cph
