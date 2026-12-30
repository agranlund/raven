copy("/dist/release_history.txt", "/history.txt")
copy("licenses", "/")

# crlf for human readable text, mint is unix and stays lf
eol("*:/**/*.txt",  skip=["c:/mint"])
eol("*:/**/*.md",   skip=["c:/mint"])
eol("*:/**/readme", skip=["c:/mint"])
eol("*:/**/copying", skip=["c:/mint"])
junk("/")
