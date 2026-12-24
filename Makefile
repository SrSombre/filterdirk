# Filterdirk: plugin build for VCV Rack 2.
#
#   make              build the plugin (needs the Rack SDK, see RACK_DIR)
#   make install      package it and copy it into Rack's plugin folder
#   make test         offline unit tests; needs only a C++ compiler
#   make SELFTEST=1   build with the in-Rack measuring hooks that test/verify.py uses
#                     (run `make clean` when switching between the two kinds of build)

TEST_FLAGS = -std=c++11 -O2 -Wall -Wextra

ifeq ($(MAKECMDGOALS),test)

# Deliberately independent of the Rack SDK, so this runs on a bare checkout and in CI.
test:
	@mkdir -p build
	$(CXX) $(TEST_FLAGS) -o build/engine_test test/engine_test.cpp
	./build/engine_test
.PHONY: test

else

# Where the Rack SDK lives. Download it from https://vcvrack.com/downloads and
# unpack it here, or point RACK_DIR at it.
RACK_DIR ?= ./Rack-SDK

SOURCES += $(wildcard src/*.cpp)
FLAGS += -Isrc

ifdef SELFTEST
SOURCES += $(wildcard test/selftest/*.cpp)
FLAGS += -DFD_SELFTEST
endif

DISTRIBUTABLES += res presets patches
DISTRIBUTABLES += LICENSE LICENSING.md

include $(RACK_DIR)/plugin.mk

endif
