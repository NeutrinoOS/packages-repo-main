# Target selection shared by freestanding programs and libraries.
# Include before deriving object paths or assigning compiler flags.
ifndef NEUTRINO_PACKAGE_TARGET_INCLUDED
NEUTRINO_PACKAGE_TARGET_INCLUDED := 1
PACKAGE_TARGET_MK := $(lastword $(MAKEFILE_LIST))
ARCH ?= x86_64
ifeq ($(ARCH),aarch64)
ifneq ($(filter default undefined,$(origin CC)),)
CC := aarch64-linux-gnu-gcc
endif
ifneq ($(filter default undefined,$(origin CXX)),)
CXX := aarch64-linux-gnu-g++
endif
PACKAGE_ARCH_FLAGS := -mno-outline-atomics
PACKAGE_LINK_FLAGS := -Wl,-z,max-page-size=4096
else ifeq ($(ARCH),x86_64)
CC ?= gcc
CXX ?= g++
PACKAGE_ARCH_FLAGS := -m64 -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mno-avx -mno-avx512f
PACKAGE_LINK_FLAGS :=
else
$(error Unsupported package ARCH '$(ARCH)')
endif
NEUTRINO_ROOT ?= ../../neutrino
NEUTRINO_TARGET ?= $(ARCH)-elf
PACKAGE_TOOL_PREFIX := $(if $(filter aarch64,$(ARCH)),aarch64-linux-gnu,x86_64-elf)
NEUTRINO_SYSROOT ?= $(abspath $(NEUTRINO_ROOT)/userspace/$(if $(filter x86_64,$(ARCH)),build,build-$(ARCH))/newlib-pie-sysroot)
BUILD_DIR ?= $(if $(filter x86_64,$(ARCH)),build,build-$(ARCH))
OUT_DIR ?= $(if $(filter x86_64,$(ARCH)),out,out-$(ARCH))
PACKAGE_LIBRARY_DIR = $(if $(filter x86_64,$(ARCH)),library,$(OUT_DIR)/library)
# Dependency paths use the target's canonical output, independently of the
# consuming package's OUT_DIR. Explicit library overrides remain supported.
PACKAGE_DEPENDENCY_BUILD_DIR := $(if $(filter x86_64,$(ARCH)),build,build-$(ARCH))
PACKAGE_DEPENDENCY_OUT_DIR := $(if $(filter x86_64,$(ARCH)),out,out-$(ARCH))
PACKAGE_DEPENDENCY_LIBRARY_DIR := $(if $(filter x86_64,$(ARCH)),library,out-$(ARCH)/library)
LIBNET_LIBRARY ?= ../libnet/$(PACKAGE_DEPENDENCY_LIBRARY_DIR)/libnet.so.0
BEARSSL_LIBRARY ?= ../bearssl/$(PACKAGE_DEPENDENCY_LIBRARY_DIR)/libbearssl.so.0
endif
