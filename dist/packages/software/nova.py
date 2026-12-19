#            zip                       folder  name
cards = [
            ("TT_ET4000T0_V300.zip",   "t0",   "et4000.t0"),
            ("TT_ET4000T3_V300.zip",   "t3",   "et4000.t3"),
            ("TT_ET4000T4_V300.zip",   "t4",   "et4000.t4"),
            ("TT_ET4000T8_V300.zip",   "t8",   "et4000.t8"),
            ("TT_ET4000W32_V301.zip",  "tt",   "et4000.w32"),
            ("TT_Mach32_V301.zip",     "tt",   "mach32"),
            ("TT_Mach64_V303.zip",     "m64",  "mach64"),
]

dst("c:/nova")
for zip, folder, name in cards:
    src("dist/3rdparty/nova/" + zip)
    copy(folder, name)

    # remove 68030 cache functions, used by isa bus delay code
    patch(name + "/auto/emulator.prg",
        find    = "30 28 00 88  b0 7c 00 14  6d 16  4e 7a 00 02  22 00  c2 bc ff ff fe fe  82 bc 00 00 08 08  4e 7b 10 02  4e 75"
                  "32 28 00 88  b2 7c 00 14  6d 04  4e 7b 00 02  4e 75",
        replace = "4e 75 00 88  b0 7c 00 14  6d 16  4e 7a 00 02  22 00  c2 bc ff ff fe fe  82 bc 00 00 08 08  4e 7b 10 02  4e 75"
                  "4e 75 00 88  b2 7c 00 14  6d 04  4e 7b 00 02  4e 75")

src("dist/3rdparty/nova.bib")
copy("*")

src("dist/3rdparty/nova/vme8_0.zip")
copy("vme.8/cpx/*")

src("dist/3rdparty/nova/XMENU_ENG.zip")
copy("*")

src("dist/3rdparty/nova/SAVEOFF.zip")
copy("*")

src("dist/3rdparty/nova/NOVA_COL_171.zip")
copy("nova_coe.prg", "c:/nova_col.acc")

src("dist/3rdparty/nova")
copy("NOVA_COL.INF", "c:/")
copy("STA_VDI.INF",  "c:/auto/")
