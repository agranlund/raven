
copy("sys/loose/xboot/**",			"c:/xboot/", required=False)

src("c:/")
copy("tools/sys/xboot32e/xboot.prg",	"c:/_auto/", required=False)
copy("gemsys/magic/magxboot.prg",	"c:/_auto/", required=False)
copy("nova/rvnova.prg",				"c:/_auto/", required=False)
copy("tools/sys/nvdi/nvdi.prg",			"c:/_auto/", required=False)
copy("raven/drivers/isa_bios.prg",	"c:/_auto/", required=False)
copy("rvsnd/rvsnd.prg",				"c:/_auto/", required=False)
copy("mint/1-19-cur/mint060.prg",	"c:/_auto/", required=False)
copy("tools/disk/fat32/fat32.prg",		"c:/_auto/", required=False)

# purec float lib: rts the Supexec'd sfp004 probe so the flag stays 0 (same as fpupatch)
patch("*:/",
    desc    = "sfp004",
    find    = "41fa 0028 7008 2240 2011 2288 4279 ???????? 41d7 ???? 0003 fa42 33fc 8000 ????????"
              "33fc ffff ???????? 4fd0 2280 4e75  2f0a 487a ffcc 3f3c 0026 4e4e",
    replace = "41fa 0028 7008 2240 2011 2288 4279 ???????? 41d7 ???? 0003 fa42 33fc 8000 ????????"
              "33fc ffff ???????? 4fd0 2280 4e75  4e75 487a ffcc 3f3c 0026 4e4e",
    required = False)

# crlf for human readable text, mint can stay lf
eol("*:/**/*.txt",  skip=["c:/mint"])
eol("*:/**/*.md",   skip=["c:/mint"])
eol("*:/**/readme", skip=["c:/mint"])
eol("*:/**/copying", skip=["c:/mint"])

#copy("raven.txt", "/software/", required=False)
