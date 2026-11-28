# rvsnd
Sound HAL for Atari compatibles

Work in progress sound framework and drivers.
Initializes cards, creates and exposes individual drivers to central
sound system.

Mixers, Midi in/out, and pcm playback through Falcon xbios api.
Identifies itself with McSn + GSXB cookie.


Install:
- put rvsnd.prg in c:\auto
- put rvsnd.inf in root of c:\
- rvsnd.inf contains settings which can be edited with a text editor of choice

Remove the old standalone drivers from your auto folder if you have them:
- mpu401.prg
- oplmidi.prg
- ultrinit.prg


You can use rvsctrl.prg on the commandline to view and change settings.
They are not saved. for that you need to manually edit rvsnd.inf.
This is temporary until a proper GUI application has been made.

The gsxbmixer application should work with rvsnd:
https://assemsoft.atari.org/gsxb/index.html


todo: proper documentation...
