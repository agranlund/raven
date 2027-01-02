src("thing127.zip")
dst("c:/gemsys/thing")
copy("thing127/thing/*")
copy("thing127/thing/icons.*", "icons/thing/")
copy("thing127/images")
copy("thing127/doc")
copy("thing127/doc/thing.*", "c:/guides/")
copy("thing127/gemsys/*", "c:/gemsys/")

src(".")
copy("THING.RSC")
copy("THING.INF")
copy("06400480.I04")
copy("12800720.I08")
copy("raven.img", "images/")

# firebee thing icons
src("icons/acp_thng.zip")
copy("*", "icons/")

# default icon set
#copy("/dist/out/software/drive_c/gemsys/thing/icons/neo/icons.*")
copy("/dist/out/software/drive_c/gemsys/thing/icons/acp_thng/icons.*")
