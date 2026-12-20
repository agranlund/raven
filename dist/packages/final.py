copy("/dist/release_history.txt", "/history.txt")
copy("licenses", "/")

# crlf for human readable text, mint is unix and stays lf
eol("c:/**/*.txt",  skip=["c:/mint"])
eol("c:/**/*.md",   skip=["c:/mint"])
eol("c:/**/readme", skip=["c:/mint"])
eol("c:/**/copying", skip=["c:/mint"])
junk("/")
