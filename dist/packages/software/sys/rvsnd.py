src("/sw/rvsnd", build=True)

dst("c:/rvsnd")
copy("core/rvsnd.prg")
copy("ctrl/rvsctrl.prg")
copy("readme.txt")
copy("rvsnd.inf", "c:/rvsnd.inf")

dst("c:/rvsnd/chip")
copy("driver/chip/opl/*.rvs")

dst("c:/rvsnd/midi")
copy("driver/midi/opl/*.rvs")
copy("driver/midi/mpu401/*.rvs")
copy("driver/midi/raven/*.rvs")

dst("c:/rvsnd/sound")
copy("driver/sound/sb/*.rvs")
copy("driver/sound/gus/*.rvs")
