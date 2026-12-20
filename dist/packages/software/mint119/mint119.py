src("freemint-latest-tt_falcon_clones.zip")
copy("mint/1-19-*/*", "c:/mint/1-19-cur/")
copy("guides/*.*", "c:/guides/")

src("freemint-latest-02060.zip")
copy("mint/1-19-cur", "c:/mint/")
delete("c:/mint/1-19-cur/040sp.prg")
delete("c:/mint/1-19-cur/mint03*.prg")
delete("c:/mint/1-19-cur/mint040.prg")
delete("c:/mint/1-19-cur/mintara.prg")
delete("c:/mint/1-19-cur/mintmil.prg")
delete("c:/mint/1-19-cur/aranym")
delete("c:/mint/1-19-cur/ct60")
delete("c:/mint/1-19-cur/falcon")
delete("c:/mint/1-19-cur/hades")
delete("c:/mint/1-19-cur/milan")
delete("c:/mint/1-19-cur/tt")
rename("c:/mint/1-19-cur/sys-root", "c:/mint/sys")
rename("c:/mint/sys/opt/gem/qed", "c:/tools/qed")
for f in ["cops", "fsetter", "gemkfat", "gluestik", "mgw", "nohog2", "toswin2"]:
    rename("c:/mint/sys/opt/gem/" + f, "c:/mint/tools/" + f)
rename("c:/mint/sys/opt/gem/teradesk", "c:/mint/teradesk")
delete("c:/mint/sys/opt")

dst("c:/mint/1-19-cur")
for f, to in [("asix.xix",     "asix.xix"),
              ("audiodev.xdd", "audiodev.xdd"),
              ("flop_raw.xdd", "flop_raw.xdd"),
              ("isofs.xfx",    "isofs.xfs"),
              ("minix.xfx",    "minix.xfs"),
              ("nfstderr.xdx", "nfstderr.xdd"),
              ("picowifi.xix", "picowifi.xix")]:
    copy("mint/1-19-cur/" + f, "drivers/" + to)
    delete(f)

src("/sw/isa/drivers/ne2000/ethernec")
copy("ENEH.MIF", "drivers/eneh.xif")

src(".")
copy("mint.cnf")
copy("xaaes.cnf", "xaaes/")
copy("toswin2.cfg", "c:/gemsys/home/")
copy("qed.cfg", "c:/tools/qed/")
run("python3", "dist/packages/software/mint119/nologo.py", "dist/out/drive_c/mint/1-19-cur/xaaes/xaaes.rsc")

src("netconf.zip")
copy("mint/sys", "c:/mint/")
copy("mint/setup/*", "c:/mint/setup/netconf/")
src(".")
copy("network.cnf", "c:/mint/")
copy("sys.cnf", "c:/mint/")
copy("desktop.cnf", "c:/mint/")

src("shutdown.zip")
copy("mint/bin/shutdown/*", "c:/mint/setup/shutdown/")

src("KeyEdit-1.4.zip")
copy("*", "c:/mint/setup/keyedit/")
copy("keyedit.hyp", "c:/guides/")
