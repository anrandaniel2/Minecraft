# Obsidian build wrapper.
#   make            configure + build with CMake when available,
#                   otherwise compile the core directly with g++
#   make test       build + run the test suite
#   make demo       run the headless demo
#   make preview    build, export a mesh snapshot, serve preview/ on :8000
#   make clean
CXX ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -pthread -Isrc

SRCS := $(shell find src -name '*.cpp' ! -name 'main.cpp' ! -name 'platform_sdl.cpp')
TEST_SRCS := $(shell find tests -name '*.cpp' 2>/dev/null)

.PHONY: all test demo preview clean cmake-build

all: build/obsidian

build/obsidian: $(SRCS) src/app/main.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRCS) src/app/main.cpp -o $@

build/obsidian_tests: $(SRCS) $(TEST_SRCS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRCS) $(TEST_SRCS) -o $@

test: build/obsidian_tests
	./build/obsidian_tests

demo: build/obsidian
	./build/obsidian --demo --radius 2 --ticks 200

preview: build/obsidian
	mkdir -p preview
	./build/obsidian --demo --radius 3 --ticks 120 --export preview/snapshot.json
	python3 -m http.server 8000 --bind 0.0.0.0 --directory preview

clean:
	rm -rf build cmake-build
