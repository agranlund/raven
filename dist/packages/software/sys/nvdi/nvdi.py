src("nvdi.zip")
copy("nvdi/gemsys/**", "c:/gemsys/")
copy("nvdi/tool/**", "c:/tools/sys/nvdi/")
copy("nvdi/auto/**", "c:/tools/sys/nvdi/")

patch("c:/tools/sys/nvdi/nvdi.prg",
    desc    = "username",
    find    = "33 47 44 ff 42 4e 4c 4f 40 4d 58 df df df df df",
    replace = "df df df df df df df df df df df df df df df df", count=1)
patch("c:/tools/sys/nvdi/nvdi.prg",
    desc    = "username_checksum",
    find    = "11 02 e5 5b f7 7b 00 03 a2 9e",
    replace = "11 02 fb 9f 42 0b 00 03 a2 9e", count=1)
patch("c:/tools/sys/nvdi/nvdi.prg",
    desc    = "banner_gdospath",
    find    = "67 16 4d f9 00 04 c7 76 61 60",
    replace = "67 16 60 20 00 04 c7 76 61 60", count=1)
patch("c:/tools/sys/nvdi/nvdi.prg",
    desc    = "banner_user",
    find    = "61 50 4d f9 00 04 c7 82 61 48",
    replace = "61 50 60 08 00 04 c7 82 61 48", count=1)

src("fonts.zip")
copy("fonts", "c:/gemsys/")

src(".")
copy("assign.sys", "c:/")
copy("nvdi.inf", "c:/")
