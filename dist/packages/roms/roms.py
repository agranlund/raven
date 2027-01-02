dst("/roms")
copy("readme.txt")

src("/sw/rom")
make("/sw/rom", "clean")
make("/sw/rom", "tos4")
copy("rom_tos4.bin")

make("/sw/rom", "clean")
make("/sw/rom", "tos-dbg")
copy("rom_dbg.bin")

make("/sw/rom", "clean")
make("/sw/rom", "tos")
make("/sw/rom", "emucon")
copy("rom_tos.bin")

make("/sw/rom", "mon")
copy("rom_mon.bin")

dst("c:/tools/sys/emucon2")
copy("emucon2.tos")
copy("emutos/cli/readme.txt")

dst("/roms/srec")
make("/sw/rom/srec", "clean")
make("/sw/rom/srec", "all")
copy("srec/selftest/selftest.s19")
