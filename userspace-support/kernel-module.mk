# Shared freestanding kernel-driver build. Architecture selection belongs to
# the kernel port; device sources must use public driver/platform contracts.
SHELL := /bin/bash
.DEFAULT_GOAL := package
NEUTRINO_ROOT ?= ../../neutrino
ARCH ?= x86_64
MODULE_BUILD_MK := $(lastword $(MAKEFILE_LIST))
MODULE_PACKAGE_MK := $(firstword $(MAKEFILE_LIST))
include $(NEUTRINO_ROOT)/src/arch/$(ARCH)/arch.mk
CROSS ?= $(ARCH_CROSS)
CXX := $(if $(ARCH_CXX),$(ARCH_CXX),$(CROSS)g++)
BUILD_DIR ?= $(if $(filter x86_64,$(ARCH)),build,build-$(ARCH))
OUT_DIR ?= $(if $(filter x86_64,$(ARCH)),out,out-$(ARCH))
PACKAGE_ROOT := $(BUILD_DIR)/pkgroot
PACKAGE_ZIP := $(OUT_DIR)/$(PACKAGE).zip
MODULE_OUTPUT := $(OUT_DIR)/$(MODULE)
NEUTRINO_RELEASE ?= 0
ifneq ($(NEUTRINO_RELEASE),1)
MODULE_DEBUG_FLAGS := -g
endif
MODULE_CXXFLAGS := -std=c++20 $(MODULE_DEBUG_FLAGS) -ffreestanding -O2 -Wall -Wextra \
    -fno-exceptions -fno-rtti $(ARCH_CXXFLAGS) \
    -I$(NEUTRINO_ROOT)/shared/include -I$(NEUTRINO_ROOT)/src \
    -I$(NEUTRINO_ROOT)/src/arch/$(ARCH) \
    -I$(NEUTRINO_ROOT)/src/third_party/uacpi/include -Isrc \
    $(MODULE_DEFINES) $(EXTRA_CXXFLAGS)
.PHONY: package module clean check-driver-boundary
check-driver-boundary:
	cd $(NEUTRINO_ROOT) && scripts/check-architecture-boundary.sh $(ARCH) $(abspath $(dir $(MODULE_SOURCE)))
module: $(MODULE_OUTPUT)
$(MODULE_OUTPUT): $(MODULE_SOURCE) $(MODULE_HEADER) $(MODULE_BUILD_MK) $(MODULE_PACKAGE_MK) $(NEUTRINO_ROOT)/src/arch/$(ARCH)/arch.mk | check-driver-boundary
	@mkdir -p $(dir $@)
	$(CXX) $(MODULE_CXXFLAGS) -MMD -MP -c $(MODULE_SOURCE) -o $@
package: $(MODULE_OUTPUT) package/manifest.toml
	rm -rf $(PACKAGE_ROOT)
	mkdir -p $(PACKAGE_ROOT)/modules $(OUT_DIR)
	cp package/manifest.toml $(PACKAGE_ROOT)/manifest.toml
	cp $(MODULE_OUTPUT) $(PACKAGE_ROOT)/modules/$(MODULE)
	rm -f $(PACKAGE_ZIP)
	cd $(PACKAGE_ROOT) && zip -0 -r "$(abspath $(PACKAGE_ZIP))" manifest.toml modules
clean:
	rm -rf $(BUILD_DIR) $(OUT_DIR)
-include $(MODULE_OUTPUT:.ko=.d)
