dst("/firmware/a1")
copy("readme.txt")

src("/hw/simm/programmer/firmware/build")
copy("ravenprog.uf2")

src("/fw/a1")
copy("nessi/nessi_251029.jed")
copy("narnia/narnia_240422.jed")
copy("iksi/iksi_260106.jed")

src("/fw/ckbd")
copy("ckbd_a1.bin")
copy("ckbd_wch.ini")

src("/fw/eiffel")
make("/fw/eiffel")
copy("eiffel_1.10.2-raven_A1.hex", "eiffel.hex")
