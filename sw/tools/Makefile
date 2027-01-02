
FOLDERS = \
	bmp2img \
	cacheoff \
	cacheon \
	dsp \
	eiffel \
	fat32 \
	flash \
	fpu_emu \
	fpu_off \
	mon \
	network.cpx \
	patch_xc \
	resetnvm \
	serial.cpx \
	terminal \
	uiptools \
	ymodem \
	#

all:
	for dir in $(FOLDERS); do \
		make -C $$dir ; \
	done

clean:
	for dir in $(FOLDERS); do \
		make -C $$dir clean ; \
	done
