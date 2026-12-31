PCROOT = ../..
include $(PCROOT)/Makefile.pc

CROSS_PREFIX = m68k-atari-mint-

CC_HOST = gcc
CC_MINT = $(CROSS_PREFIX)gcc

WARNINGS = -Wall -Wextra -Wstrict-prototypes -Wmissing-prototypes
CFLAGS = -Os -fomit-frame-pointer $(WARNINGS)
LDFLAGS_MINT = -s

TARGET_HOST = m68k-atari-mint-patchsfp
TARGET_MINT = patchsfp.ttp

ifeq ($(cross),y)
all: $(TARGET_HOST) $(TARGET_MINT)
else
all: $(TARGET_MINT)
endif


OBJS = patchsfp.o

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

clean::
	rm -rf $(OBJDIR_HOST) $(OBJDIR_MINT)
	rm -f *.o *patchsfp *.ttp
