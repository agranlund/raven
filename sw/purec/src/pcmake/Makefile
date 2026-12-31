PCROOT = ../..
include $(PCROOT)/Makefile.pc

ifeq ($(cross),y)
CROSS_PREFIX = m68k-atari-mint-
endif

CC_HOST = gcc
CC_MINT = $(CROSS_PREFIX)gcc

WARNINGS = -Wall -Wextra -Wstrict-prototypes -Wmissing-prototypes
# Use -DDISABLE_NATFEATS=1 to disable NATFEATS at compile time.
CFLAGS = -Os -fomit-frame-pointer $(WARNINGS) # -DDISABLE_NATFEATS=1
LDFLAGS_HOST =
LDFLAGS_MINT = -s

UNAME_S := $(shell uname -s)
ifneq ($(UNAME_S), Darwin)
	LDFLAGS_HOST += -s
endif

TARGET_HOST = m68k-atari-mint-pcmake
TARGET_MINT = pcmake.ttp

ifeq ($(cross),y)
all: $(TARGET_HOST) $(TARGET_MINT)
else
all: $(TARGET_MINT)
endif


OBJS = \
	pcmake.o \
	prj.o \
	exec.o \
	fixline.o \
	asopts.o \
	ccopts.o \
	ldopts.o \
	utils.o \
	list.o \
	getopt.o


OBJS_HOST = $(addprefix obj.host/, $(OBJS))
OBJS_MINT = $(addprefix obj/, $(OBJS))

$(TARGET_HOST): $(OBJS_HOST)
	$(CC_HOST) $(CFLAGS) $(LDFLAGS_HOST) -o $@ $(OBJS_HOST)

$(TARGET_MINT): $(OBJS_MINT)
	$(CC_MINT) $(CFLAGS) $(LDFLAGS_MINT) -o $@ $(OBJS_MINT)

obj.host/%.o: %.c
	@mkdir -p obj.host
	$(CC_HOST) $(CFLAGS) -c -o $@ $<

obj/%.o: %.c
	@mkdir -p obj
	$(CC_MINT) $(CFLAGS) -c -o $@ $<

$(OBJS_HOST) $(OBJS_MINT): pcmake.h memdebug.h list.h getopt.h warnings.h

clean::
	rm -rf obj obj.host
	rm -f *.o *.pdb *pcmake *.ttp
