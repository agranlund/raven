.PHONY: all nobuild image release-test release publish clean

PYTHON = python3

all:
	$(PYTHON) build.py

nobuild:
	$(PYTHON) build.py --nobuild

image:
	$(PYTHON) build.py --image

release-test: all

release:
	$(PYTHON) build.py --release

publish:
	$(PYTHON) build.py --publish

clean:
	$(PYTHON) build.py --clean
