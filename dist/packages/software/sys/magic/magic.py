# -------------------------------------------------------------------
# MagiC 6.20
# -------------------------------------------------------------------
src("magicmac-latest.zip")
copy("en/GEMSYS/MAGIC", "c:/gemsys/")
copy("en/GEMSYS/GEMDESK", "c:/gemsys/")
copy("en/GEMSYS/HOME", "c:/gemsys/")
copy("en/GEMSYS/GEMSCRAP", "c:/gemsys/")
copy("en/GEMSYS/mfa2.SYS", "c:/gemsys/")
copy("en/GEMSYS/off002.OSD", "c:/gemsys/")
copy("en/EXTRAS/MAGICCFG", "c:/gemsys/magic/")
copy("en/EXTRAS/MAGICCFG/magiccfg.hyp", "c:/guides/")
copy("en/AUTO/magxboot.prg", "c:/gemsys/magic/")
delete("c:/gemsys/magic/xtension/hide2")
delete("c:/gemsys/magic/xtension/themes")
delete("c:/gemsys/magic/xtension/winframe.inf")
rename("c:/gemsys/magic/xtension/ramdisk.xfx", "c:/gemsys/magic/xtension/hide/ramdisk.xfs")
rename("c:/gemsys/magic/xtension/spinmagc.xfx", "c:/gemsys/magic/xtension/hide/spinmagc.xfs")

src(".")
copy("raven/en/magic.ram",  "c:/")
copy("magx.inf",            "c:/")
copy("*.cpx",               "c:/cpx/")
copy("ramdisk.inf",         "c:/gemsys/magic/xtension/")
copy("raven/de",            "c:/gemsys/magic/")
copy("raven/en",            "c:/gemsys/magic/")
copy("raven/fr",            "c:/gemsys/magic/")
copy("raven/shutdown.prg",  "c:/gemsys/gemdesk/")

# -------------------------------------------------------------------
# MagiCnet
# -------------------------------------------------------------------
src("magxnet/magxnet.zip")

copy("MAGXNET/net_conf/*",					"c:/gemsys/magic/start/")
copy("MAGXNET/xtension/magx_sld.ovl",		"c:/gemsys/magic/xtension/")
copy("MAGXNET/xtension/sockets.dev", 		"c:/gemsys/magic/xtension/")
copy("MAGXNET/xtension/slip.mif",			"c:/gemsys/magic/xtension/hide/")

copy("MAGXNET/tool/*.ttp",					"c:/gemsys/magic/bin/")
copy("MAGXNET/tool/tools.txt",				"c:/gemsys/magic/bin/net.txt")
copy("MAGXNET/tool/ping/ping.ttp", 			"c:/gemsys/magic/bin/ping.ttp")
copy("MAGXNET/tool/ping/readme", 			"c:/gemsys/magic/bin/ping.txt")
copy("MAGXNET/etc/*",						"c:/gemsys/magic/etc/")
rename("c:/gemsys/magic/etc/protocols",		"c:/gemsys/magic/etc/protocol")
rename("c:/gemsys/magic/etc/host.conf",		"c:/gemsys/magic/etc/host.con")
rename("c:/gemsys/magic/etc/resolv.conf",	"c:/gemsys/magic/etc/resolv.con")
delete("c:/gemsys/magic/etc/domainname")
delete("c:/gemsys/magic/etc/ppp")

src("magxnet/gluestik.zip")
copy("GlueSTiK/GLUESTIK.PRG", 				"c:/gemsys/magic/start/gluestik.prg")

src("./magxnet")
copy("magx_rc.net", 						"c:/gemsys/magic/start/")
copy("resolv.conf",							"c:/gemsys/magic/etc/resolv.con")
copy("hostname", 							"c:/gemsys/magic/etc/")

src("/sw/isa/drivers/ne2000/ethernec")
copy("ENEH.MIF", 							"c:/gemsys/magic/xtension/eneh.mif")

patch("c:/gemsys/magic/start/magxconf.prg",
	desc    = "silent_fail",
	find    = "4e b9 00 00 04 5a  3f 00  20 39 00 00 50 66",
	replace = "4e b9 00 00 04 5a  42 67  20 39 00 00 50 66")
