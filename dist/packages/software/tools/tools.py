src("autoexec-for-tos-main.zip")
dst("c:/tools/autoexec")
copy("autoexec-for-tos-main/autoexec.prg")
copy("autoexec-for-tos-main/readme.md")
src(".")
copy("autoexec.cnf")

src("Autosort.zip")
dst("c:/tools/autosort")
copy("autosort/autosort.prg")
copy("autosort/autosort.doc")

src("fpupatch.zip")
copy("fpupatch", "c:/tools/")

src("gsxbmix.zip")
copy("gsxbmix", "c:/tools/")

src("hypview.zip")
copy("hypview", "c:/tools/")
copy("hypview/doc/hypview.hyp", "c:/guides/")
copy("hypview/hyp_view.app", "c:/hyp_view.acc")
copy("hypview/hyp_view.rsc", "c:/")
copy("hypview/hyp_view.bgh", "c:/")
copy("hypview/hyp_view.cfg", "c:/")

src("qed397e.zip")
copy("qed", "c:/tools/qed.397")
copy("qed/hyp/qed.*", "c:/guides/")
src(".")
copy("DEFAULT.QED", "c:/tools/qed.397/")

src("setenv-main.zip")
dst("c:/tools/setenv")
copy("setenv-main/setenv.prg")
copy("setenv-main/readme.md")
src(".")
copy("setenv.txt")

src("setfl200.zip")
copy("setfl200/*", "c:/tools/setflags/")

src("xcontrol.zip")
copy("xcontrol", "c:/tools/")
copy("xcontrol/uk/general6.cpx", "c:/cpx/")
copy("xcontrol/uk/xcontrol.acc", "c:/")

src("xboot32E.zip")
dst("c:/tools/xboot32e")
copy("xboot.prg")
# remove 68030 cache functions
patch("xboot.prg",
    find    = "20 3c 00 00 39 19  4e 7b 00 02  4e 75  20 3c 00 00 08 08  4e 7b 00 02  4e 75",
    replace = "4e 75 00 00 39 19  4e 7b 00 02  4e 75  4e 75 00 00 08 08  4e 7b 00 02  4e 75")
