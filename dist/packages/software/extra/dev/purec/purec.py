src("purec.zip")
dst("d:/dev/purec")
copy("purec/**")

src(".")
copy("pc.cfg")
copy("pcc.cfg")

# sfp004 probe in all pure c binaries is handled globally by software/patches.py

# pc: "run program" crash catcher, bus/address error entries drop 8 bytes (68000 frame) before rte
patch("pc.prg",
    desc    = "crashcatcher_frame",
    find    = "0112 0000 504f 70dd 6000 009c 504f 70dc 6000",
    replace = "0112 0000 4e71 70dd 6000 009c 4e71 70dc 6000",
    count   = 1)

# pd: movec caar / isp / msp does not exist on 060
patch("pd.prg", desc="movec_caar", find="4e7a 8802", replace="91c8 4e71", count=1)
patch("pd.prg", desc="movec_isp",  find="4e7a 8804", replace="91c8 4e71", count=1)
patch("pd.prg", desc="movec_msp",  find="4e7a 8803", replace="91c8 4e71", count=1)

# pd: exception frame size table, format 3 and 4
patch("pd.prg",
    desc    = "frame_sizes",
    find    = "0008 0008 000c 0000 0000 0000 0000 0000 003a 0014 0020 005c 0000 0000 0000 0000",
    replace = "0008 0008 000c 000c 0010 0000 0000 0000 003a 0014 0020 005c 0000 0000 0000 0000",
    count   = 1)

# pd: memory probe bus error handler, 060 format 4 frame
patch("pd.prg",
    desc    = "probe_buserr",
    find    = "4e73 23ef 0010 ???????? 082f 0004 0006 6716 3f57 0054 2f79 ???????? 0056 426f 005a 4fef 0054 4e73"
              "3f57 0018 2f79 ???????? 001a 426f 001e 4fef 0018 4e73",
    replace = "4e73 23ef 0008 ???????? 082f 0004 0006 6716 3f57 0054 2f79 ???????? 0056 426f 005a 4fef 0054 4e73"
              "3f57 0008 2f79 ???????? 000a 426f 000e 4fef 0008 4e73",
    count   = 1)

# pd: 030 cacr cache flush -> cpusha bc
patch("pd.prg",
    desc    = "cache_flush",
    find    = "4e7a 0002 807c 0808 4e7b 0002",
    replace = "f4f8 4e71 4e71 4e71 4e71 4e71",
    count   = 12)

# pd: gfxcard support, colour driver draw directly to screen instead of offscreen buffer
patch("pd.prg",
    desc    = "no_offscreen",
    find    = "2f0a 594f 2448 2010 6710 227c ffff ffff 2040 70ff 4eb9 ???????? 43d7",
    replace = "2f0a 594f 2448 2010 6010 227c ffff ffff 2040 70ff 4eb9 ???????? 43d7",
    count   = 1)

# pd: workaround for tos 4.04 aes bug, wind_new() reallocs aes window tables owned by pd
patch("pd.prg",
    desc    = "no_wind_new",
    find    = "0c79 0140 ???????? 6d24 207c 0000 0001 4eb9 ???????? 4a80 6608 4eb9 ???????? 4e75"
              "41f9 ???????? 4eb9 ???????? 4e75",
    replace = "4e75 0140 ???????? 6d24 207c 0000 0001 4eb9 ???????? 4a80 6608 4eb9 ???????? 4e75"
              "41f9 ???????? 4eb9 ???????? 4e75",
    count   = 1)
