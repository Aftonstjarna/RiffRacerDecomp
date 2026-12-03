CXX ?= g++
CXXFLAGS ?= -O2 -g
override CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror
AR ?= ar
OUT ?= ../../../build/subsystems

OBJS := $(OUT)/trackgen.o $(OUT)/render.o

.PHONY: all test clean
all: $(OUT)/libsubsystems.a $(OUT)/test-trackgen $(OUT)/test-render

$(OUT):
	mkdir -p "$@"

$(OUT)/trackgen.o: trackgen/trackgen.cpp trackgen/trackgen.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/render.o: render/render.cpp render/render.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/libsubsystems.a: $(OBJS)
	rm -f "$@"
	$(AR) rcs "$@" $^

$(OUT)/test-trackgen: trackgen/test_trackgen.cpp $(OUT)/libsubsystems.a trackgen/trackgen.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-render: render/test_render.cpp $(OUT)/libsubsystems.a render/render.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@

test: all
	$(OUT)/test-trackgen
	$(OUT)/test-render

clean:
	rm -rf "$(OUT)"
