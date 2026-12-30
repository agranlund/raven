
Soft-loadable Falcon TOS 4.04 components for Raven
As an alterntive to flashing rom_tos4.bin to rom.

- tos404.prg
Soft-loads TOS4 and pmmu maps it to $E00000, then reboots into it.
> Put this first in the auto folder as it re-runs the auto folder itself.

- aes340.prg
This is only the AES + Desktop parts of TOS4 as standalone prg.
Only useful if you have EmuTOS in rom and want to keep
EmuTOS as the kernel but use the TOS4 desktop.
> Put this last in the auto folder. nothing after it will run.
