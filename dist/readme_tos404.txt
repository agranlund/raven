
Atari Falcon TOS 4.04 for Raven

- rom_tos4.bin
This is a full Raven rom binary, with Atari TOS 4.04 instead of EmuTOS.
To be flashed onto the ROM simm.

- tos404.prg
Soft-loads TOS4 and pmmu maps it to $E00000, then reboots into it.
> Put this first in the auto folder. it will re-run the auto folder itself.

- aes340.prg
This is only the AES + Desktop parts of TOS4 as standalone prg.
Only useful if you are running EmuTOS in rom and want to keep
EmuTOS as the kernel but use the TOS4 desktop.
> Put this last in the auto folder. nothing after it will run.
