src("dist/3rdparty/autoexec-for-tos-main.zip")
dst("c:/tools/autoexec")
copy("autoexec-for-tos-main/autoexec.prg")
copy("autoexec-for-tos-main/readme.md")
src("dist/3rdparty")
copy("autoexec.cnf")

src("dist/3rdparty/Autosort.zip")
dst("c:/tools/autosort")
copy("autosort/autosort.prg")
copy("autosort/autosort.doc")

src("dist/3rdparty/fpupatch.zip")
copy("fpupatch", "c:/tools/")

src("dist/3rdparty/gsxbmix.zip")
copy("gsxbmix", "c:/tools/")

src("dist/3rdparty/setenv-main.zip")
dst("c:/tools/setenv")
copy("setenv-main/setenv.prg")
copy("setenv-main/readme.md")
src("dist/3rdparty")
copy("setenv.txt")

src("dist/3rdparty/setfl200.zip")
copy("setfl200/*", "c:/tools/setflags/")

src("dist/3rdparty/xcontrol.zip")
copy("xcontrol", "c:/tools/")
copy("xcontrol/uk/general6.cpx", "c:/cpx/")

src("dist/3rdparty/xboot32E.zip")
dst("c:/tools/xboot32e")
copy("xboot.prg")
# remove 68030 cache functions
patch("xboot.prg",
    find    = "20 3c 00 00 39 19  4e 7b 00 02  4e 75  20 3c 00 00 08 08  4e 7b 00 02  4e 75",
    replace = "4e 75 00 00 39 19  4e 7b 00 02  4e 75  4e 75 00 00 08 08  4e 7b 00 02  4e 75")
