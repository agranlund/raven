
dst("d:/apps/games/gnuboy")
github("agranlund/gnuboy", "latest", "gnuboy.zip")

copy("gnuboy/gnuboy.prg")
copy("gnuboy/readme", "readme.txt")

src("poke97.zip")
copy("*", "roms/")

src("tcfos.zip")
copy("*", "roms/")
