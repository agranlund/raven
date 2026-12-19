src("dist/3rdparty/nova/TT_ET4000T8_V300.zip")
copy("t8", "c:/nova/svga")

src("sw/rvnova", build=True)
copy("driver/emulator.prg", "c:/nova/svga/auto/")
copy("tools/svga.bib",      "c:/nova/svga/auto/sta_vdi.bib")
copy("loader/rvnova.prg",   "c:/nova/")
copy("loader/rvnova.prg",   "c:/auto/")
copy("rvga.inf",            "c:/")
