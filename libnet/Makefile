# Neutrino networking and HTTP shared library.
#
# Provides libnet.so.0 with the stable net and http client/server APIs.
# Packaged headers live under include/neutrino/.

SHELL := /bin/bash

PACKAGE := libnet
SONAME := libnet.so.0
LINKER_NAME := libnet.so

CXX ?= g++
ZIP ?= zip

NEUTRINO_ROOT ?= ../../neutrino
SUPPORT_ROOT ?= ../userspace-support
include $(SUPPORT_ROOT)/target.mk
PACKAGE_DIR ?= package
INCLUDE_DIR := include
LIBRARY_DIR := $(PACKAGE_LIBRARY_DIR)

SOURCES := src/http.cpp src/http_client.cpp src/http_server.cpp src/net.cpp
OBJECTS := $(patsubst src/%.cpp,$(BUILD_DIR)/src/%.o,$(SOURCES))

LIBC_SOURCES := $(SUPPORT_ROOT)/libc/ctype.cpp $(SUPPORT_ROOT)/libc/string.cpp
LIBC_OBJECTS := $(patsubst $(SUPPORT_ROOT)/%.cpp,$(BUILD_DIR)/support/%.o,$(LIBC_SOURCES))

SHARED_LIBRARY := $(BUILD_DIR)/$(SONAME)
LOCAL_SHARED_LIBRARY := $(LIBRARY_DIR)/$(SONAME)
LOCAL_LINKER_NAME := $(LIBRARY_DIR)/$(LINKER_NAME)

PACKAGE_ROOT := $(BUILD_DIR)/pkgroot
PACKAGE_ZIP := $(OUT_DIR)/$(PACKAGE).zip

COMMON_ARCH_FLAGS := $(PACKAGE_ARCH_FLAGS)
COMMON_FREESTANDING_FLAGS := -ffreestanding -fno-builtin -fno-stack-protector -nostdlib
CXXFLAGS ?= -std=c++20 -O2 $(COMMON_FREESTANDING_FLAGS) $(COMMON_ARCH_FLAGS) -fPIC \
            -MMD -MP -fno-exceptions -fno-rtti -fno-gnu-unique -Wall -Wextra \
            -I$(INCLUDE_DIR) \
            -I$(SUPPORT_ROOT) \
            -I$(SUPPORT_ROOT)/crt \
            -I$(SUPPORT_ROOT)/helpers \
            -I$(SUPPORT_ROOT)/libc/include \
            -I$(NEUTRINO_ROOT)/shared/include
LDFLAGS ?= -shared -nostdlib $(PACKAGE_LINK_FLAGS) -Wl,-soname,$(SONAME),--no-undefined

.PHONY: all shared package clean

all: shared

shared: $(LOCAL_SHARED_LIBRARY) $(LOCAL_LINKER_NAME)

package: shared $(PACKAGE_DIR)/manifest.toml | $(OUT_DIR)
	python3 $(SUPPORT_ROOT)/check-elf.py $(ARCH) $(LOCAL_SHARED_LIBRARY)
	rm -rf $(PACKAGE_ROOT)
	mkdir -p $(PACKAGE_ROOT)/include/neutrino $(PACKAGE_ROOT)/library \
		$(PACKAGE_ROOT)/config $(PACKAGE_ROOT)/scripts
	cp $(INCLUDE_DIR)/neutrino/http.hpp $(PACKAGE_ROOT)/include/neutrino/http.hpp
	cp $(INCLUDE_DIR)/neutrino/net.hpp $(PACKAGE_ROOT)/include/neutrino/net.hpp
	cp $(LOCAL_SHARED_LIBRARY) $(PACKAGE_ROOT)/library/$(SONAME)
	cp $(LOCAL_LINKER_NAME) $(PACKAGE_ROOT)/library/$(LINKER_NAME)
	cp $(PACKAGE_DIR)/manifest.toml $(PACKAGE_ROOT)/manifest.toml
	rm -f $(PACKAGE_ZIP)
	cd $(PACKAGE_ROOT) && $(ZIP) -0 -r "$(abspath $(PACKAGE_ZIP))" \
		manifest.toml include library config scripts

$(BUILD_DIR)/src/%.o: src/%.cpp $(BUILD_DIR)/build-config | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/support/%.o: $(SUPPORT_ROOT)/%.cpp $(BUILD_DIR)/build-config | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(SHARED_LIBRARY): $(OBJECTS) $(LIBC_OBJECTS) $(BUILD_DIR)/build-config
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LIBC_OBJECTS) -lgcc -o $@

$(LOCAL_SHARED_LIBRARY): $(SHARED_LIBRARY) FORCE
	@mkdir -p $(LIBRARY_DIR)
	cp $< $@

$(LOCAL_LINKER_NAME): $(SHARED_LIBRARY) FORCE
	@mkdir -p $(LIBRARY_DIR)
	cp $< $@

$(BUILD_DIR) $(OUT_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR) $(OUT_DIR) $(LIBRARY_DIR)

.PHONY: FORCE
$(BUILD_DIR)/build-config: FORCE | $(BUILD_DIR)
	$(file >$(BUILD_DIR)/build-config.tmp,$(ARCH)|$(CXX)|$(CXXFLAGS)|$(LDFLAGS)|$(SOURCES)|$(LIBC_SOURCES))
	@cmp -s $@ $@.tmp && rm $@.tmp || mv $@.tmp $@

-include $(OBJECTS:.o=.d) $(LIBC_OBJECTS:.o=.d)

# Linux loader / qemu-user checks of pure protocol functions only.
.PHONY: check
check: shared
	python3 $(SUPPORT_ROOT)/check-elf.py $(ARCH) $(LOCAL_SHARED_LIBRARY)
	$(CXX) -I$(INCLUDE_DIR) tests/http.cpp -L$(LIBRARY_DIR) -lnet -Wl,-rpath,$(abspath $(LIBRARY_DIR)) -o $(BUILD_DIR)/http-check
	$(TEST_RUNNER) $(BUILD_DIR)/http-check
