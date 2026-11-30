GRIMACE ?= $(HOME)/Development/misc/grimace
GRIMPALM ?= $(HOME)/Development/misc/grimpalm
DOTS_BADGEWARE ?= $(HOME)/Development/dots/dots-badgeware
CC_HOST ?= cc
SHOTS ?= build/shots
SEEDED_REFERENCE = 432122453321312521534454443321212133
CORE = $(wildcard core/*.c)
VERSION := $(shell git describe --tags --always --dirty 2>/dev/null || echo dev)

TOOLCHAIN = -DCMAKE_TOOLCHAIN_FILE=$(GRIMACE)/cmake/toolchain.cmake -DGRIMACE_ARCH=mips -DGRIMACE_CE_VERSION=3

.PHONY: all be300 aero pocketpc palm palm-probe palm-icon check-mips dist packages cabs host shots shots-landscape shots-vga shots-grey levels font icon clean

all: be300 pocketpc

be300:
	cmake -S . -B build/be300 $(TOOLCHAIN) -DGRIMACE_DEVICE=casio_be300
	cmake --build build/be300

aero:
	cmake -S . -B build/aero -DCMAKE_TOOLCHAIN_FILE=$(GRIMACE)/cmake/toolchain.cmake -DGRIMACE_ARCH=mips -DGRIMACE_CE_VERSION=2.11 -DGRIMACE_DEVICE=compaq_aero_1520
	cmake --build build/aero

pocketpc:
	cmake -S . -B build/pocketpc $(TOOLCHAIN) -DGRIMACE_PLATFORM=pocketpc
	cmake --build build/pocketpc

palm:
	cmake -S palm -B build/palm -DCMAKE_TOOLCHAIN_FILE=$(GRIMPALM)/cmake/toolchain.cmake -DGRIMPALM_DEVICE=t3
	cmake --build build/palm

palm-probe:
	cmake -S palm -B build/palm-probe -DCMAKE_TOOLCHAIN_FILE=$(GRIMPALM)/cmake/toolchain.cmake -DGRIMPALM_DEVICE=t3 -DDOTS_STARTUP_ALERTS=ON
	cmake --build build/palm-probe

packages: be300 pocketpc
	node tools/cbea.mjs build/be300/Dots.exe build/Dots.BE-300.cbea
	cmake --build build/pocketpc --target packages

cabs:
	for arch in mips sh3 arm; do \
		cmake -S . -B build/$$arch-ce3 -DCMAKE_TOOLCHAIN_FILE=$(GRIMACE)/cmake/toolchain.cmake -DGRIMACE_ARCH=$$arch -DGRIMACE_CE_VERSION=3 && \
		cmake --build build/$$arch-ce3 --target packages || exit 1; \
	done
	cmake -S . -B build/mips-ce211-palmsize -DCMAKE_TOOLCHAIN_FILE=$(GRIMACE)/cmake/toolchain.cmake -DGRIMACE_ARCH=mips -DGRIMACE_CE_VERSION=2.11 -DGRIMACE_PLATFORM=palmsize
	cmake --build build/mips-ce211-palmsize --target packages
	mkdir -p build/cabs
	cp build/*-ce3/packages/*.cab build/mips-ce211-palmsize/packages/*.cab build/cabs/

dist: packages cabs palm
	rm -rf build/dist build/zip
	mkdir -p build/dist "build/zip/Dots-$(VERSION)"
	cp build/Dots.BE-300.cbea build/cabs/*.cab build/dist/
	cp build/mips-ce3/packages/*-setup.exe build/sh3-ce3/packages/*-setup.exe build/arm-ce3/packages/*-setup.exe build/mips-ce211-palmsize/packages/*-setup.exe build/dist/
	cp build/be300/Dots.exe build/dist/Dots-BE-300.exe
	cp build/mips-ce3/Dots.exe build/dist/Dots-mips-ce3.exe
	cp build/sh3-ce3/Dots.exe build/dist/Dots-sh3-ce3.exe
	cp build/arm-ce3/Dots.exe build/dist/Dots-arm-ce3.exe
	cp build/mips-ce211-palmsize/Dots.exe build/dist/Dots-mips-ce211-palmsize.exe
	cp build/palm/Dots.prc build/dist/Dots.prc
	cd "build/zip/Dots-$(VERSION)" && mkdir "Casio BE-300" "MIPS CE 3.0" "SH3 CE 3.0" "ARM CE 3.0" "Palm-size PC MIPS" "Palm OS 5"
	cp build/be300/Dots.exe "build/zip/Dots-$(VERSION)/Casio BE-300/"
	cp build/mips-ce3/Dots.exe "build/zip/Dots-$(VERSION)/MIPS CE 3.0/"
	cp build/sh3-ce3/Dots.exe "build/zip/Dots-$(VERSION)/SH3 CE 3.0/"
	cp build/arm-ce3/Dots.exe "build/zip/Dots-$(VERSION)/ARM CE 3.0/"
	cp build/mips-ce211-palmsize/Dots.exe "build/zip/Dots-$(VERSION)/Palm-size PC MIPS/"
	cp build/palm/Dots.prc "build/zip/Dots-$(VERSION)/Palm OS 5/"
	cp assets/LICENSE-MonaSans "build/zip/Dots-$(VERSION)/LICENSE-MonaSans.txt"
	sed 's/$$/\r/' tools/zip-readme.txt > "build/zip/Dots-$(VERSION)/README.txt"
	cd build/zip && zip -qr "../dist/Dots-$(VERSION).zip" "Dots-$(VERSION)"
	ls -la build/dist

LLVM_BIN ?= $(firstword $(wildcard $(GRIMACE)/llvm/bin) $(wildcard /opt/homebrew/opt/llvm/bin))

check-mips:
	mkdir -p build/check
	$(LLVM_BIN)/llvm-mc -triple=mipsel-unknown-none -mcpu=mips2 -filetype=obj tools/check_mips_hilo_test.s -o build/check/test.o 2>/dev/null
	$(LLVM_BIN)/ld.lld -m elf32ltsmip --emit-relocs -Ttext=0x11000 -Tbss=0x30000 -e __start build/check/test.o -o build/check/test.elf
	! LLVM_BIN=$(LLVM_BIN) python3 tools/check_mips_hilo.py build/check/test.elf > /dev/null
	for elf in build/be300/dots.elf build/aero/dots.elf build/pocketpc/dots.elf build/mips-ce3/dots.elf build/mips-ce211-palmsize/dots.elf; do \
		if [ -f $$elf ]; then echo $$elf; LLVM_BIN=$(LLVM_BIN) python3 tools/check_mips_hilo.py $$elf || exit 1; fi; \
	done

host: build/host/dots

build/host/dots: $(CORE) $(wildcard core/*.h) host/main.c host/png.c host/png.h
	mkdir -p build/host
	$(CC_HOST) -std=c99 -O2 -Wall -Wextra -DSEEDED_REFERENCE='"$(SEEDED_REFERENCE)"' -DDOTS_VERSION='"$(VERSION)"' -o $@ $(CORE) host/main.c host/png.c

shots: host
	mkdir -p $(SHOTS)/portrait
	build/host/dots 240 320 $(SHOTS)/portrait

shots-landscape: host
	mkdir -p $(SHOTS)/landscape
	build/host/dots 320 240 $(SHOTS)/landscape

shots-vga: host
	mkdir -p $(SHOTS)/vga
	build/host/dots 480 640 $(SHOTS)/vga

shots-grey: host
	mkdir -p $(SHOTS)/grey2 $(SHOTS)/grey4
	build/host/dots 240 320 $(SHOTS)/grey2 2
	build/host/dots 240 320 $(SHOTS)/grey4 4

levels:
	python3 tools/gen_levels.py $(DOTS_BADGEWARE)/dots/levels.py core/levels_data.c

font:
	python3 tools/gen_font.py assets/MonaSans-Medium.af core/font_data.c

icon:
	python3 tools/gen_icon.py ce/dots.ico

palm-icon:
	python3 palm/make_icons.py

clean:
	rm -rf build
