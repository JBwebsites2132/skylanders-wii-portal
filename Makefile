# Build boot.dol with devkitPro (devkitPPC + libogc + libfat).  Windows: open the "MSYS2" shell that
# the devkitPro installer adds, cd to this folder, run:  make
ifeq ($(strip $(DEVKITPPC)),)
$(error Set DEVKITPPC - install devkitPro with the Wii package group)
endif
include $(DEVKITPPC)/wii_rules
LIBOGC_INC := $(DEVKITPRO)/libogc/include
LIBOGC_LIB := $(DEVKITPRO)/libogc/lib/wii
CFLAGS  := -O2 -Wall $(MACHDEP) -I$(LIBOGC_INC) -Icore
LDFLAGS := $(MACHDEP) -L$(LIBOGC_LIB)
OBJS    := wii/main.o core/launcher_core.o
all: boot.dol
boot.elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -lfat -lwiiuse -lbte -logc -lm -o $@
boot.dol: boot.elf
	elf2dol boot.elf boot.dol
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@
clean:
	rm -f $(OBJS) boot.elf boot.dol
