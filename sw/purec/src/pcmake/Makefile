PCROOT = ../..
include $(PCROOT)/Makefile.pc

CROSS_PREFIX = m68k-atari-mint-

CC_HOST = gcc
CC_MINT = $(CROSS_PREFIX)gcc

WARNINGS = -Wall -Wextra -Wstrict-prototypes -Wmissing-prototypes
# Use -DDISABLE_NATFEATS=1 to disable NATFEATS at compile time.
CFLAGS = -Os -fomit-frame-pointer $(WARNINGS) # -DDISABLE_NATFEATS=1
LDFLAGS_MINT = -s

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


OBJDIR_HOST = obj
OBJDIR_MINT = obj.68k

OBJS_HOST = $(addprefix $(OBJDIR_HOST)/, $(OBJS))
OBJS_MINT = $(addprefix $(OBJDIR_MINT)/, $(OBJS))

$(TARGET_HOST): $(OBJS_HOST)
	$(CC_HOST) $(CFLAGS) -o $@ $(OBJS_HOST)

$(TARGET_MINT): $(OBJS_MINT)
	$(CC_MINT) $(CFLAGS) $(LDFLAGS_MINT) -o $@ $(OBJS_MINT)

$(OBJDIR_HOST)/%.o: %.c
	@mkdir -p $(OBJDIR_HOST)
	$(CC_HOST) $(CFLAGS) -c -o $@ $<

$(OBJDIR_MINT)/%.o: %.c
	@mkdir -p $(OBJDIR_MINT)
	$(CC_MINT) $(CFLAGS) -c -o $@ $<

$(OBJS_HOST) $(OBJS_MINT): pcmake.h memdebug.h list.h getopt.h warnings.h

clean::
	rm -rf $(OBJDIR_HOST) $(OBJDIR_MINT)
	rm -f *.o *.pdb *pcmake *.ttp
