# FFmpeg CLI and development-library package for Neutrino.

SHELL := /bin/bash

PACKAGE ?= ffmpeg
NEUTRINO_ROOT ?= ../../neutrino
include ../userspace-support/target.mk
NEUTRINO_JOBS ?= 4
FFMPEG_THREAD_MODE ?= pthread

SOURCE_DIR ?= src
PACKAGE_DIR ?= package

FFMPEG_BUILD_DIR := $(BUILD_DIR)/ffmpeg
FFMPEG_PROGRAMS := ffmpeg ffplay ffprobe
PROGRAM_TARGETS := $(addprefix $(OUT_DIR)/,$(addsuffix .elf,$(FFMPEG_PROGRAMS)))
FFMPEG_LIBRARY_DIRS := libavcodec libavdevice libavfilter libavformat \
                       libavutil libswresample libswscale
PACKAGE_ROOT := $(BUILD_DIR)/pkgroot
PACKAGE_ZIP := $(OUT_DIR)/$(PACKAGE).zip

NEUTRINO_USERSPACE := $(abspath $(NEUTRINO_ROOT)/userspace)
NEUTRINO_CONFIGURE := $(NEUTRINO_USERSPACE)/newlib-port/configure-ffmpeg.sh
SDL2_ROOT ?= ../sdl2/$(OUT_DIR)/usr
SDL2_STAGE := $(abspath $(SDL2_ROOT))
SDL2_CONFIG := $(abspath ../sdl2/tools/sdl2-config-cross)
BEARSSL_ROOT ?= ../bearssl
BEARSSL_STAGE := $(abspath $(BEARSSL_ROOT))
BEARSSL_LIBRARY_DIR := $(abspath $(dir $(BEARSSL_LIBRARY)))
ZLIB_ROOT ?= ../zlib/$(OUT_DIR)
ZLIB_STAGE := $(abspath $(ZLIB_ROOT))
NEUTRINO_TARGET_ROOT := $(NEUTRINO_SYSROOT)/$(NEUTRINO_TARGET)
NEUTRINO_SDK_FILES := $(NEUTRINO_TARGET_ROOT)/lib/crt0.o \
                       $(NEUTRINO_TARGET_ROOT)/lib/libneutrino.a \
                       $(NEUTRINO_TARGET_ROOT)/lib/libc.a \
                       $(NEUTRINO_TARGET_ROOT)/lib/libm.a
READELF ?= $(PACKAGE_TOOL_PREFIX)-readelf
NM ?= $(PACKAGE_TOOL_PREFIX)-nm
ZIP ?= zip

.PHONY: all configure compile verify package clean check-source check-sdk check-zlib

all: compile

configure: check-source check-sdk check-sdl check-bearssl check-zlib | $(BUILD_DIR)
	ARCH=$(ARCH) NEUTRINO_SYSROOT=$(NEUTRINO_SYSROOT) NEUTRINO_TARGET=$(NEUTRINO_TARGET) BEARSSL_ROOT=$(BEARSSL_STAGE) BEARSSL_LIBRARY_DIR=$(BEARSSL_LIBRARY_DIR) SDL2_ROOT=$(SDL2_STAGE) SDL2_CONFIG=$(SDL2_CONFIG) ZLIB_ROOT=$(ZLIB_STAGE) \
		bash $(NEUTRINO_CONFIGURE) \
		$(abspath $(SOURCE_DIR)) $(abspath $(FFMPEG_BUILD_DIR)) \
		$(FFMPEG_THREAD_MODE)

compile: configure | $(OUT_DIR)
	$(MAKE) -C $(FFMPEG_BUILD_DIR) ARCH=$(if $(filter x86_64,$(ARCH)),x86,$(ARCH)) -j$(NEUTRINO_JOBS) $(FFMPEG_PROGRAMS)
	@for program in $(FFMPEG_PROGRAMS); do \
		cp "$(FFMPEG_BUILD_DIR)/$$program" "$(OUT_DIR)/$$program.elf"; \
	done
	rm -rf $(OUT_DIR)/include $(OUT_DIR)/library
	$(MAKE) -C $(FFMPEG_BUILD_DIR) ARCH=$(if $(filter x86_64,$(ARCH)),x86,$(ARCH)) install-headers \
		DESTDIR=$(abspath $(OUT_DIR))
	@for directory in $(FFMPEG_LIBRARY_DIRS); do \
		major="$$(find "$(FFMPEG_BUILD_DIR)/$$directory" -maxdepth 1 \
			-type f -name 'lib*.so.*' -print -quit)"; \
		if [[ -z "$$major" ]]; then \
			echo "Missing shared library for $$directory" >&2; \
			exit 1; \
		fi; \
		soname="$$(basename "$$major")"; \
		linker_name="$${soname%%.so.*}.so"; \
		install -m 0644 "$$major" "$(OUT_DIR)/library/$$soname"; \
		install -m 0644 "$$major" "$(OUT_DIR)/library/$$linker_name"; \
	done

verify: compile
	python3 ../userspace-support/check-elf.py --readelf=$(READELF) $(ARCH) $(PROGRAM_TARGETS) $(OUT_DIR)/library/*.so.*
	@needed_count="$$($(READELF) -d $(OUT_DIR)/ffmpeg.elf | grep -c '(NEEDED)')"; \
	if [[ "$$needed_count" -ne 9 ]]; then \
		echo "Expected seven FFmpeg libraries plus BearSSL and zlib, got $$needed_count dependencies" >&2; \
		exit 1; \
	fi
	@for elf in $(PROGRAM_TARGETS); do \
		$(READELF) -d "$$elf" | awk '/\(NEEDED\)/ { \
			name=$$NF; gsub(/^\[/, "", name); gsub(/\]$$/, "", name); print name \
		}' | while read -r needed; do \
			if [[ ! -f "$(OUT_DIR)/library/$$needed" && \
			      ! -f "$(SDL2_STAGE)/library/$$needed" && \
			      ! -f "$(BEARSSL_LIBRARY_DIR)/$$needed" && \
			      ! -f "$(ZLIB_STAGE)/library/$$needed" ]]; then \
				echo "Missing packaged dependency $$needed for $$elf" >&2; \
				exit 1; \
			fi; \
		done; \
	done
	@definitions="$$(mktemp)"; undefined="$$(mktemp)"; \
	trap 'rm -f "$$definitions" "$$undefined"' EXIT; \
	for elf in $(PROGRAM_TARGETS) $(OUT_DIR)/library/*.so.* $(SDL2_STAGE)/library/*.so.* $(BEARSSL_LIBRARY_DIR)/*.so.* $(ZLIB_STAGE)/library/*.so.*; do \
		$(NM) -D --defined-only "$$elf"; \
	done | awk '{ print $$3 }' | sed 's/@.*//' | sort -u > "$$definitions"; \
	for elf in $(PROGRAM_TARGETS) $(OUT_DIR)/library/*.so.* $(SDL2_STAGE)/library/*.so.* $(BEARSSL_LIBRARY_DIR)/*.so.* $(ZLIB_STAGE)/library/*.so.*; do \
		$(NM) -D --undefined-only "$$elf"; \
	done | awk '{ print $$2 }' | sed 's/@.*//' | sort -u > "$$undefined"; \
	unresolved="$$(comm -23 "$$undefined" "$$definitions")"; \
	if [[ -n "$$unresolved" ]]; then \
		echo "Unresolved packaged symbols:" >&2; \
		echo "$$unresolved" >&2; \
		exit 1; \
	fi

package: verify $(PACKAGE_DIR)/manifest.toml | $(OUT_DIR)
	rm -rf $(PACKAGE_ROOT)
	mkdir -p $(PACKAGE_ROOT)/binary $(PACKAGE_ROOT)/config \
		$(PACKAGE_ROOT)/include $(PACKAGE_ROOT)/library $(PACKAGE_ROOT)/scripts
	for program in $(FFMPEG_PROGRAMS); do \
		cp "$(OUT_DIR)/$$program.elf" "$(PACKAGE_ROOT)/binary/$$program.elf"; \
	done
	cp -a $(OUT_DIR)/include/. $(PACKAGE_ROOT)/include/
	cp -a $(OUT_DIR)/library/. $(PACKAGE_ROOT)/library/
	cp $(PACKAGE_DIR)/manifest.toml $(PACKAGE_ROOT)/manifest.toml
	rm -f $(PACKAGE_ZIP)
	cd $(PACKAGE_ROOT) && $(ZIP) -0 -r "$(abspath $(PACKAGE_ZIP))" \
		manifest.toml binary config include library scripts

check-source:
	@if [[ ! -x "$(SOURCE_DIR)/configure" ]]; then \
		echo "FFmpeg source checkout not found under $(SOURCE_DIR)." >&2; \
		exit 1; \
	fi

check-sdk:
	@if [[ ! -f "$(NEUTRINO_CONFIGURE)" ]]; then \
		echo "Neutrino FFmpeg toolchain helper is missing: $(NEUTRINO_CONFIGURE)" >&2; \
		exit 1; \
	fi
	@for file in $(NEUTRINO_SDK_FILES); do \
		if [[ ! -f "$$file" ]]; then \
			echo "Neutrino Newlib SDK is missing: $$file" >&2; \
			echo "Run: make -C $(NEUTRINO_USERSPACE) newlib-sdk" >&2; \
			exit 1; \
		fi; \
	done

check-sdl:
	@test -f "$(SDL2_STAGE)/include/SDL2/SDL.h" || { \
		echo "Build the sibling sdl2 package first: make -C ../sdl2" >&2; exit 1; \
	}
	@test -f "$(SDL2_STAGE)/library/libSDL2.so" || { \
		echo "Missing staged Neutrino libSDL2.so" >&2; exit 1; \
	}
	@chmod +x $(SDL2_CONFIG)

check-bearssl:
	@test -f "$(BEARSSL_STAGE)/include/bearssl/bearssl.h" || { \
		echo "Missing sibling BearSSL headers" >&2; exit 1; \
	}
	@test -f "$(BEARSSL_LIBRARY_DIR)/libbearssl.so" || { \
		echo "Build the sibling bearssl package first: make -C ../bearssl" >&2; exit 1; \
	}

check-zlib:
	@if [[ ! -f "$(ZLIB_STAGE)/include/zlib.h" || \
	       ! -f "$(ZLIB_STAGE)/library/libz.so" ]]; then \
		$(MAKE) -C ../zlib ARCH=$(ARCH) BUILD_DIR=$(BUILD_DIR) OUT_DIR=$(OUT_DIR); \
	fi
	@test -f "$(ZLIB_STAGE)/include/zlib.h" || { \
		echo "Missing sibling zlib headers" >&2; exit 1; \
	}
	@test -f "$(ZLIB_STAGE)/library/libz.so" || { \
		echo "Missing sibling libz.so" >&2; exit 1; \
	}

$(BUILD_DIR) $(OUT_DIR):
	mkdir -p $@


clean:
	rm -rf $(BUILD_DIR) $(OUT_DIR)
