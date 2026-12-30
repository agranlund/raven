
# -----------------------------------------------
# Plugins
# -----------------------------------------------
github("agranlund/atarisound")
copy("bin/**", "c:/tools/audio/plugins")

# -----------------------------------------------
# FalcAmp 1.20
# -----------------------------------------------
src("falcamp120.zip")
dst("c:/tools/audio/falcamp")
copy("famp_120b/**")
delete("fampdata/plugins/*")
delete("docs/plugins/*")
delete("docs/faq.txt")
delete("src")
rename("famp.gtp", "famp.prg")
prgflags("famp.prg", "super")

src("c:/tools/audio/plugins")
copy("*.txt", "docs/plugins/")

dst("fampdata/plugins")
copy("falcamp/*.plg")
rename("mp3_cpuh.plg", "mp3_cpuh.plx")
rename("mp3_dsp3.plg", "mp3_dsp3.plx")

# -----------------------------------------------
# Sndplay
# -----------------------------------------------
src("snd151.zip")
dst("c:/tools/audio/sndplay")
copy("sndplay/snd_play.*")
copy("sndplay/changes", "changes.txt")

# -----------------------------------------------
# GSXBMixer
# -----------------------------------------------
src("gsxbmix.zip")
copy("gsxbmix", "c:/tools/audio/")
