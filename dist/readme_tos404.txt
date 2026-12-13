
Raven TOS 4.04

- rom_tos4.bin
This is a full Raven rom binary, with TOS4 instead of EmuTOS.
To be flashed onto the ROM simm.

- tos404.prg
Soft-loads TOS4 and pmmu maps it to $E00000, then reboots into it.
> Put this first in the auto folder. it will re-run the auto folder itself.

- aes340.prg
This is only the AES + Desktop parts of TOS4 as standalone prg.
Keeps the rom version of Bios + Gemdos meaning this does not require
any particular IDE interface or harddisk driver if you have EmuTOS in rom.
> Put this last in the auto folder. nothing after it will run.


Requirements:
(tos404.prg / rom_tos4.bin)

- Atari TOS requires some kind of hard disk driver installed on the boot partition.
I have been using HDDriver successfully but perhaps other ones work fine too.

- Unlike EmuTOS, TOS4.04 itself and the Atari HDD driver will assume a
standard Atari IDE interface with Motorola byte order.

Raven rev.A2 has this kind already but the older rev.A1 boards come
with a little endian Intel style interface.
To run TOS4.04 on those boards you are going to need some kind of
byteswap cable or adapter. For example this one:
https://github.com/agranlund/raven/tree/main/hw/raven/upgrades/ideswap
