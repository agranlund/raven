
data_dir = "d:/music"
apps_dir = "d:/apps/audio"

# -----------------------------------------------
# Plugins
# -----------------------------------------------
dst(f"{apps_dir}/plugins")
github("agranlund/atarisound")
copy("bin/**")


# -----------------------------------------------
# FalcAmp 1.20
# -----------------------------------------------
dst(f"{apps_dir}/falcamp")

src("falcamp120.zip")
copy("famp_120b/**")
delete("fampdata/plugins/*")
delete("docs/plugins/*")
delete("docs/faq.txt")
delete("src")
rename("famp.gtp", "famp.prg")
prgflags("famp.prg", "super")

github("agranlund/atarisound")
copy("bin/*.txt", "docs/plugins/")

dst("fampdata/plugins")
copy("bin/falcamp/*.plg")
rename("mp3_cpuh.plg", "mp3_cpuh.plx")
rename("mp3_dsp3.plg", "mp3_dsp3.plx")


# -----------------------------------------------
# Sndplay
# -----------------------------------------------
dst(f"{apps_dir}/sndplay")

src("snd151.zip")
copy("sndplay/snd_play.*")
copy("sndplay/changes", "changes.txt")
copy("sndplay/songs/*", f"{data_dir}/snd")

# -----------------------------------------------
# Data
# -----------------------------------------------
src("music.zip")
copy("music/**", f"{data_dir}/")
