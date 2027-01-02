.PHONY: all nobuild image release-test release publish clean dejunk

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

# strip macOS junk (__MACOSX, .DS_Store, ._*) from all package zips
dejunk:
	@find packages -iname "*.zip" -exec sh -c 'zip -d "$$1" "__MACOSX/*" "*.DS_Store" "*.ds_store" "._*" "*/._*" 2>/dev/null | sed -n "s|^ *deleting: |$$1: |p"' _ {} \;
