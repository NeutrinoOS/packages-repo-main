# zlib shared and development-library package for Neutrino.

SHELL := /bin/bash

PACKAGE := zlib
VERSION := 1.3.2
NEUTRINO_ROOT ?= ../../neutrino
include ../userspace-support/target.mk

SOURCE_DIR ?= src
PACKAGE_DIR ?= package

NEUTRINO_USERSPACE := $(abspath $(NEUTRINO_ROOT)/userspace)
CC := $(abspath $(BUILD_DIR)/neutrino-cc)
AR := $(PACKAGE_TOOL_PREFIX)-ar
READELF := $(PACKAGE_TOOL_PREFIX)-readelf
NEUTRINO_TARGET_ROOT := $(NEUTRINO_SYSROOT)/$(NEUTRINO_TARGET)
NEWLIB_FILES := $(NEUTRINO_TARGET_ROOT)/lib/crt0.o \
	$(NEUTRINO_TARGET_ROOT)/lib/libneutrino.a \
	$(NEUTRINO_TARGET_ROOT)/lib/libc.a \
	$(NEUTRINO_TARGET_ROOT)/lib/libm.a

SOURCES := adler32.c compress.c crc32.c deflate.c gzclose.c gzlib.c gzread.c \
	gzwrite.c infback.c inffast.c inflate.c inftrees.c trees.c uncompr.c zutil.c
OBJECTS := $(addprefix $(BUILD_DIR)/,$(SOURCES:.c=.o))
SHARED_LIBRARY := $(OUT_DIR)/library/libz.so.$(VERSION)
STATIC_LIBRARY := $(OUT_DIR)/library/libz.a
PACKAGE_ROOT := $(BUILD_DIR)/pkgroot
PACKAGE_ZIP := $(OUT_DIR)/$(PACKAGE).zip

CFLAGS := -O2 -fPIC -MMD -MP -DZ_HAVE_UNISTD_H -I$(SOURCE_DIR)

.PHONY: all verify package clean check-source check-sdk

all: $(SHARED_LIBRARY) $(STATIC_LIBRARY) $(OUT_DIR)/include/zlib.h $(OUT_DIR)/include/zconf.h

$(SHARED_LIBRARY): $(OBJECTS) $(CC) | $(OUT_DIR)/library
	$(CC) -shared -Wl,-soname,libz.so.1 $(OBJECTS) -o $@
	cp $@ $(OUT_DIR)/library/libz.so.1
	cp $@ $(OUT_DIR)/library/libz.so

$(STATIC_LIBRARY): $(OBJECTS) | $(OUT_DIR)/library
	$(AR) rcs $@ $^

$(BUILD_DIR)/%.o: $(SOURCE_DIR)/%.c $(CC) Makefile | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT_DIR)/include/zlib.h: $(SOURCE_DIR)/zlib.h | $(OUT_DIR)/include
	cp $< $@

$(OUT_DIR)/include/zconf.h: $(SOURCE_DIR)/zconf.h Makefile | $(OUT_DIR)/include
	sed -e 's/^#if HAVE_UNISTD_H-0/#if 1/' \
	    -e 's/^#if HAVE_STDARG_H-0/#if 1/' $< > $@

verify: all
	python3 ../userspace-support/check-elf.py --readelf=$(READELF) $(ARCH) $(SHARED_LIBRARY)

package: verify $(PACKAGE_DIR)/manifest.toml | $(OUT_DIR)
	rm -rf $(PACKAGE_ROOT)
	mkdir -p $(PACKAGE_ROOT)/binary $(PACKAGE_ROOT)/config \
		$(PACKAGE_ROOT)/include $(PACKAGE_ROOT)/library $(PACKAGE_ROOT)/scripts
	cp $(OUT_DIR)/include/zlib.h $(OUT_DIR)/include/zconf.h $(PACKAGE_ROOT)/include/
	cp $(OUT_DIR)/library/libz.so $(OUT_DIR)/library/libz.so.1 \
		$(SHARED_LIBRARY) $(STATIC_LIBRARY) $(PACKAGE_ROOT)/library/
	cp $(PACKAGE_DIR)/manifest.toml $(PACKAGE_ROOT)/manifest.toml
	rm -f $(PACKAGE_ZIP)
	cd $(PACKAGE_ROOT) && zip -0 -r "$(abspath $(PACKAGE_ZIP))" \
		manifest.toml binary config include library scripts

check-source:
	@test -f $(SOURCE_DIR)/zlib.h || { \
		echo "zlib source checkout not found under $(SOURCE_DIR)" >&2; exit 1; \
	}

check-sdk:
	@for file in $(NEWLIB_FILES); do \
		test -f "$$file" || { echo "Neutrino Newlib SDK is missing: $$file" >&2; exit 1; }; \
	done

$(OBJECTS): | check-source check-sdk
.PHONY: FORCE
$(CC): FORCE
	python3 $(NEUTRINO_USERSPACE)/newlib-port/write-cc-launcher.py $@ --arch $(ARCH) --sysroot $(NEUTRINO_SYSROOT) --target $(NEUTRINO_TARGET) --compiler $(PACKAGE_TOOL_PREFIX)-gcc

-include $(OBJECTS:.o=.d)

$(BUILD_DIR) $(OUT_DIR) $(OUT_DIR)/include $(OUT_DIR)/library:
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR) $(OUT_DIR)
