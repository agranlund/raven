src("dist")
copy("release_history.txt", "/history.txt")

src("dist/loose")
copy("*", "/")
copy("firmware/readme.txt", "/firmware/a1/")
copy("firmware/readme.txt", "/firmware/a2/")
delete("/firmware/readme.txt")

eol("c:/")
