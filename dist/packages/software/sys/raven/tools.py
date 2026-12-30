dst("c:/raven")
src("/sw/tools", build=True)
copy("mon/mon.tos")
copy("mon/readme.txt", "mon.txt")
copy("cacheon/cacheon.prg")
copy("cacheoff/cacheoff.prg")
copy("resetnvm/resetnvm.prg")
copy("flash/flash.ttp")
copy("serial.cpx/serial.cpx", "c:/cpx/")

dst("c:/tools/bmp2img")
copy("bmp2img/bmp2img.tos")
copy("bmp2img/readme.txt")

dst("c:/tools/fpu_emu")
copy("fpu_emu/fpemu.prg")
copy("fpu_emu/fpemu.txt")

dst("c:/tools/uiptools")
copy("uiptools/uip.tos")
copy("uiptools/uip.txt")

dst("c:/tools/ymodem")
copy("ymodem/ymodem.tos")
copy("ymodem/readme.txt")

dst("c:/tools/terminal")
copy("terminal/terminal.prg")
copy("terminal/readme.txt")
