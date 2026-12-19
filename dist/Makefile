.PHONY: all release-test release publish clean

PYTHON = python3

all:
	$(PYTHON) build.py

release-test: all

release:
	$(PYTHON) build.py --release

publish:
	$(PYTHON) build.py --publish

clean:
	$(PYTHON) build.py --clean
