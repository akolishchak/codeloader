CXX := clang++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic
CONFIG ?= debug

.PHONY: all debug release boot_payload payload target test clean

all: debug

debug: build/debug/codeloader build/debug/boot_payload.dylib build/debug/payload.dylib build/debug/target build/debug/target_64e

release: build/release/codeloader build/release/boot_payload.dylib build/release/payload.dylib build/release/target build/release/target_64e

boot_payload: build/$(CONFIG)/boot_payload.dylib

payload: build/$(CONFIG)/payload.dylib

target: build/$(CONFIG)/target

build/debug/codeloader: src/main.cpp src/context.h build/debug/boot_payload.dylib
	mkdir -p build/debug
	$(CXX) $(CXXFLAGS) -arch arm64e -O0 -g src/main.cpp build/debug/boot_payload.dylib -Wl,-rpath,@executable_path -o $@

build/release/codeloader: src/main.cpp src/context.h build/release/boot_payload.dylib
	mkdir -p build/release
	$(CXX) $(CXXFLAGS) -arch arm64e -O2 -DNDEBUG src/main.cpp build/release/boot_payload.dylib -Wl,-rpath,@executable_path -o $@

build/debug/boot_payload.dylib: src/boot_payload.cpp src/context.h
	mkdir -p build/debug
	$(CXX) $(CXXFLAGS) -arch arm64e -O0 -g -dynamiclib $< -Wl,-install_name,@rpath/boot_payload.dylib -o $@

build/release/boot_payload.dylib: src/boot_payload.cpp src/context.h
	mkdir -p build/release
	$(CXX) $(CXXFLAGS) -arch arm64e -O2 -DNDEBUG -dynamiclib $< -Wl,-install_name,@rpath/boot_payload.dylib -o $@

build/debug/payload.dylib: src/payload.cpp
	mkdir -p build/debug
	$(CXX) $(CXXFLAGS) -arch arm64e -O0 -g -dynamiclib $< -Wl,-install_name,@rpath/payload.dylib -o $@

build/release/payload.dylib: src/payload.cpp
	mkdir -p build/release
	$(CXX) $(CXXFLAGS) -arch arm64e -O2 -DNDEBUG -dynamiclib $< -Wl,-install_name,@rpath/payload.dylib -o $@

build/debug/target: src/target.cpp
	mkdir -p build/debug
	$(CXX) $(CXXFLAGS) -O0 -g $< -o $@

build/release/target: src/target.cpp
	mkdir -p build/release
	$(CXX) $(CXXFLAGS) -O2 -DNDEBUG $< -o $@

build/debug/target_64e: src/target.cpp
	mkdir -p build/debug
	$(CXX) $(CXXFLAGS) -arch arm64e -O0 -g $< -o $@

build/release/target_64e: src/target.cpp
	mkdir -p build/release
	$(CXX) $(CXXFLAGS) -arch arm64e -O2 -DNDEBUG $< -o $@

clean:
	rm -rf build
