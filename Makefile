SDK := $(DEVKITPRO)
PORT := $(SDK)/portlibs/switch
NX := $(SDK)/libnx
OUT := build/SwitchDisplay
CXX_NX := $(SDK)/devkitA64/bin/aarch64-none-elf-g++
ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

all: $(OUT).nro

$(OUT).elf: source/main.cpp source/*.hpp Makefile
	mkdir -p build
	$(CXX_NX) $(ARCH) -O2 -Wall -Wextra -std=gnu++17 -D__SWITCH__ -fno-exceptions -fno-rtti \
	  -isystem $(PORT)/include -isystem $(NX)/include -specs=$(NX)/switch.specs $< \
	  -L$(PORT)/lib -L$(NX)/lib -ljpeg -lopus -lavcodec -lswresample -lswscale -lavutil -ldav1d -lz -lnx -o $@

$(OUT).nro: $(OUT).elf
	nacptool --create "Switch Display" "datguycpp" 0.5.0 $(OUT).nacp
	elf2nro $< $@ --icon=$(NX)/default_icon.jpg --nacp=$(OUT).nacp

.PHONY: all test
test:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra tests/stream.cpp -o build/test
	build/test
	$(CXX) -std=c++17 -Wall -Wextra tests/audio.cpp -I$(OPUS_PREFIX)/include -L$(OPUS_PREFIX)/lib -lopus -o build/audio
	python3 tests/audio.py
	$(CXX) -std=c++17 -Wall -Wextra tests/discovery.cpp -o build/discovery
	python3 -B tests/discovery.py build/discovery
	$(CXX) -std=c++17 -Wall -Wextra tests/input.cpp -o build/input
	python3 -B tests/mouse.py build/input
	sh tests/live.sh
	sh tests/h264.sh
	$(CXX) -std=c++17 -Wall -Wextra -I$(JPEG_PREFIX)/include -L$(JPEG_PREFIX)/lib tests/video.cpp -ljpeg -o build/video
	build/video

JPEG_PREFIX ?= /opt/homebrew/opt/jpeg-turbo
OPUS_PREFIX ?= /opt/homebrew/opt/opus
