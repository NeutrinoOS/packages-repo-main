# Graphical browser linked against the Newlib runtime required by FFmpeg's
# shared libraries.

SHELL := /bin/bash

PACKAGE := graphical-browser
PROGRAM := browser
NEUTRINO_ROOT ?= ../../neutrino
NEUTRINO_TARGET ?= x86_64-elf
NEUTRINO_RELEASE ?= 0
NEUTRINO_SYSROOT ?= $(abspath $(NEUTRINO_ROOT)/userspace/build/newlib-pie-sysroot)
NEUTRINO_TARGET_ROOT := $(NEUTRINO_SYSROOT)/$(NEUTRINO_TARGET)

CXX := $(NEUTRINO_TARGET)-g++
COMPILER_INCLUDE := $(shell $(CXX) -print-file-name=include)
BUILD_DIR ?= build
OUT_DIR ?= out
PACKAGE_DIR ?= package

SOURCES := src/browser.cpp src/html.cpp src/css.cpp src/renderer.cpp src/image.cpp
PROGRAM_OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/src/%.o,$(SOURCES))
SUPPORT_OBJECTS := $(BUILD_DIR)/support/neutrino.o
OBJECTS := $(PROGRAM_OBJECTS) $(SUPPORT_OBJECTS)
DEPENDENCY_FILES := $(OBJECTS:.o=.d)
TARGET := $(OUT_DIR)/$(PROGRAM).elf
PACKAGE_ROOT := $(BUILD_DIR)/pkgroot
PACKAGE_ZIP := $(OUT_DIR)/$(PACKAGE).zip

NEWLIB_CRT0 := $(NEUTRINO_TARGET_ROOT)/lib/crt0.o
NEWLIB_LIBNEUTRINO := $(NEUTRINO_TARGET_ROOT)/lib/libneutrino.a
NEWLIB_LIBC := $(NEUTRINO_TARGET_ROOT)/lib/libc.a
NEWLIB_LIBM := $(NEUTRINO_TARGET_ROOT)/lib/libm.a
NEWLIB_LIBS := -Wl,--start-group $(NEWLIB_LIBNEUTRINO) $(NEWLIB_LIBC) \
	$(NEWLIB_LIBM) -lgcc -Wl,--end-group

FFMPEG_ROOT := ../ffmpeg
FFMPEG_OUTPUT := $(FFMPEG_ROOT)/$(OUT_DIR)
FFMPEG_INCLUDE := $(FFMPEG_OUTPUT)/include
FFMPEG_LIBS := $(FFMPEG_OUTPUT)/library/libavformat.so.63 \
	$(FFMPEG_OUTPUT)/library/libavcodec.so.63 \
	$(FFMPEG_OUTPUT)/library/libswscale.so.10 \
	$(FFMPEG_OUTPUT)/library/libavutil.so.61
NETWORK_LIBS := ../libnet/library/libnet.so.0 ../bearssl/library/libbearssl.so.0
ZLIB_OUTPUT := ../zlib/$(OUT_DIR)
ZLIB_LIBRARY := $(ZLIB_OUTPUT)/library/libz.so.1
READELF := $(NEUTRINO_TARGET)-readelf
NM := $(NEUTRINO_TARGET)-nm

CXXFLAGS ?= -std=c++20 -O2 -ffreestanding -fno-builtin -fno-stack-protector \
	-nostdlib -nostdinc -m64 -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
	-mno-avx -mno-avx512f -fPIE -fno-gnu-unique -fno-exceptions -fno-rtti \
	-Wall -Wextra -D_DEFAULT_SOURCE \
	-I../userspace-support -I../userspace-support/helpers \
	-I../userspace-support/crt -I../userspace-support/libc/include \
	-I../console-tools/include -I../network-tools/auth \
	-I../network-tools/helpers -I../network-tools/net \
	-I../bearssl/include/bearssl -I../libnet/include -I$(FFMPEG_INCLUDE) \
	-I$(NEUTRINO_ROOT)/shared/include -isystem $(NEUTRINO_SYSROOT)/include \
	-isystem $(NEUTRINO_TARGET_ROOT)/include -isystem $(COMPILER_INCLUDE)
LDFLAGS ?= -pie -Wl,--no-dynamic-linker,-z,noexecstack,-E

.PHONY: all verify package clean ffmpeg-dependency libnet-dependency bearssl-dependency \
	newlib-dependency zlib-dependency

all: $(TARGET)

newlib-dependency:
	$(MAKE) -C $(NEUTRINO_ROOT)/userspace NEUTRINO_RELEASE=$(NEUTRINO_RELEASE) newlib-sdk

zlib-dependency: newlib-dependency
	$(MAKE) -C ../zlib BUILD_DIR=$(BUILD_DIR) OUT_DIR=$(OUT_DIR) \
		NEUTRINO_SYSROOT=$(NEUTRINO_SYSROOT)

ffmpeg-dependency: newlib-dependency zlib-dependency
	$(MAKE) -C $(FFMPEG_ROOT) BUILD_DIR=$(BUILD_DIR) OUT_DIR=$(OUT_DIR) \
		NEUTRINO_SYSROOT=$(NEUTRINO_SYSROOT) SDL2_ROOT=../sdl2/$(OUT_DIR)/usr \
		ZLIB_ROOT=../zlib/$(OUT_DIR)

libnet-dependency:
	$(MAKE) -C ../libnet

bearssl-dependency:
	$(MAKE) -C ../bearssl

$(TARGET): $(OBJECTS) ffmpeg-dependency libnet-dependency bearssl-dependency | $(OUT_DIR)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(NEWLIB_CRT0) $(OBJECTS) \
		$(FFMPEG_LIBS) $(ZLIB_LIBRARY) $(NETWORK_LIBS) $(NEWLIB_LIBS) -o $@

$(BUILD_DIR)/src/image.o: ffmpeg-dependency

verify: $(TARGET)
	@test "$$($(READELF) -h $(TARGET) | awk '/Type:/ { print $$2 }')" = DYN
	@for library in libavformat.so.63 libavcodec.so.63 libswscale.so.10 libavutil.so.61 libz.so.1 \
		libnet.so.0 libbearssl.so.0; do \
		$(READELF) -d $(TARGET) | grep -q "Shared library: \[$$library\]" || { \
			echo "Missing browser dependency $$library" >&2; exit 1; \
		}; \
	done
	@for decoder in PNG MJPEG GIF WEBP WEBP_ANIM; do \
		grep -q "^#define CONFIG_$${decoder}_DECODER 1$$" \
			$(FFMPEG_ROOT)/$(BUILD_DIR)/ffmpeg/config_components.h || { \
			echo "FFmpeg decoder is disabled: $$decoder" >&2; exit 1; \
		}; \
	done
	@for demuxer in GIF WEBP_ANIM; do \
		grep -q "^#define CONFIG_$${demuxer}_DEMUXER 1$$" \
			$(FFMPEG_ROOT)/$(BUILD_DIR)/ffmpeg/config_components.h || { \
			echo "FFmpeg demuxer is disabled: $$demuxer" >&2; exit 1; \
		}; \
	done
	@grep -q '^#define CONFIG_GIF_PARSER 1$$' \
		$(FFMPEG_ROOT)/$(BUILD_DIR)/ffmpeg/config_components.h || { \
		echo "FFmpeg parser is disabled: GIF" >&2; exit 1; \
	}
	@definitions="$$(mktemp)"; undefined="$$(mktemp)"; \
	trap 'rm -f "$$definitions" "$$undefined"' EXIT; \
	for elf in $(TARGET) $(FFMPEG_LIBS) $(ZLIB_LIBRARY) $(NETWORK_LIBS); do \
		$(NM) -D --defined-only "$$elf"; \
	done | awk '{ print $$3 }' | sed 's/@.*//' | sort -u > "$$definitions"; \
	for elf in $(TARGET) $(FFMPEG_LIBS) $(ZLIB_LIBRARY) $(NETWORK_LIBS); do \
		$(NM) -D --undefined-only "$$elf"; \
	done | awk '{ print $$2 }' | sed 's/@.*//' | sort -u > "$$undefined"; \
	unresolved="$$(comm -23 "$$undefined" "$$definitions")"; \
	if [[ -n "$$unresolved" ]]; then \
		echo "Unresolved packaged browser symbols:" >&2; echo "$$unresolved" >&2; exit 1; \
	fi

package: verify $(PACKAGE_DIR)/manifest.toml | $(OUT_DIR)
	rm -rf $(PACKAGE_ROOT)
	mkdir -p $(PACKAGE_ROOT)/binary $(PACKAGE_ROOT)/config $(PACKAGE_ROOT)/scripts
	cp $(TARGET) $(PACKAGE_ROOT)/binary/$(PROGRAM).elf
	cp $(PACKAGE_DIR)/manifest.toml $(PACKAGE_ROOT)/manifest.toml
	if [[ -d "$(PACKAGE_DIR)/config" ]]; then cp -a "$(PACKAGE_DIR)/config/." "$(PACKAGE_ROOT)/config/"; fi
	rm -f $(PACKAGE_ZIP)
	cd $(PACKAGE_ROOT) && zip -0 -r "$(abspath $(PACKAGE_ZIP))" manifest.toml binary config scripts

$(BUILD_DIR)/src/%.o: src/%.cpp Makefile | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/support/neutrino.o: ../userspace-support/libc/neutrino.cpp Makefile | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR) $(OUT_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR) $(OUT_DIR)

-include $(DEPENDENCY_FILES)
