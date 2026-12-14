CXX ?= g++
CXXFLAGS ?= -O2 -g
override CXXFLAGS += -std=c++17 -Wall -Wextra -Wpedantic -Werror
AR ?= ar
OUT ?= ../../../build/subsystems

OBJS := $(OUT)/trackgen.o $(OUT)/render.o $(OUT)/vfs.o $(OUT)/resource.o \
        $(OUT)/decode_worker.o $(OUT)/network.o $(OUT)/vehicle.o \
        $(OUT)/ui.o $(OUT)/input_font.o $(OUT)/worker.o $(OUT)/core.o
TESTS := $(OUT)/test-trackgen $(OUT)/test-render $(OUT)/test-vfs \
         $(OUT)/test-resource $(OUT)/test-decode-worker $(OUT)/test-network \
         $(OUT)/test-vehicle $(OUT)/test-ui $(OUT)/test-input-font \
         $(OUT)/test-worker $(OUT)/test-core

.PHONY: all test clean
all: $(OUT)/libsubsystems.a $(OUT)/trackgen-oracle $(TESTS)

$(OUT):
	mkdir -p "$@"

$(OUT)/trackgen.o: trackgen/trackgen.cpp trackgen/trackgen.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/render.o: render/render.cpp render/render.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/vfs.o: vfs/vfs.cpp vfs/vfs.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/resource.o: resource/resource.cpp resource/resource.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/decode_worker.o: decode_worker/decode_worker.cpp decode_worker/decode_worker.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/network.o: network/network.cpp network/network.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/vehicle.o: vehicle/vehicle.cpp vehicle/vehicle.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/ui.o: ui/ui.cpp ui/ui.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/input_font.o: input_font/input_font.cpp input_font/input_font.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/worker.o: worker/worker.cpp worker/worker.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/core.o: core/core.cpp core/core.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/libsubsystems.a: $(OBJS)
	rm -f "$@"
	$(AR) rcs "$@" $^

$(OUT)/trackgen-oracle: trackgen/parity_oracle.cpp $(OUT)/libsubsystems.a trackgen/trackgen.hpp decode_worker/decode_worker.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-trackgen: trackgen/test_trackgen.cpp $(OUT)/libsubsystems.a trackgen/trackgen.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-render: render/test_render.cpp $(OUT)/libsubsystems.a render/render.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-vfs: vfs/test_vfs.cpp $(OUT)/libsubsystems.a vfs/vfs.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@

$(OUT)/test-resource: resource/test_resource.cpp $(OUT)/libsubsystems.a resource/resource.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-decode-worker: decode_worker/test_decode_worker.cpp $(OUT)/libsubsystems.a decode_worker/decode_worker.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-network: network/test_network.cpp $(OUT)/libsubsystems.a network/network.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@

$(OUT)/test-vehicle: vehicle/test_vehicle.cpp $(OUT)/libsubsystems.a vehicle/vehicle.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-ui: ui/test_ui.cpp $(OUT)/libsubsystems.a ui/ui.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-input-font: input_font/test_input_font.cpp $(OUT)/libsubsystems.a input_font/input_font.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@

$(OUT)/test-worker: worker/test_worker.cpp $(OUT)/libsubsystems.a worker/worker.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

$(OUT)/test-core: core/test_core.cpp $(OUT)/libsubsystems.a core/core.hpp common/types.hpp Makefile | $(OUT)
	$(CXX) $(CXXFLAGS) $< $(OUT)/libsubsystems.a -o $@ -lm

test: all
	$(OUT)/test-trackgen
	$(OUT)/test-render
	$(OUT)/test-vfs
	$(OUT)/test-resource
	$(OUT)/test-decode-worker
	$(OUT)/test-network
	$(OUT)/test-vehicle
	$(OUT)/test-ui
	$(OUT)/test-input-font
	$(OUT)/test-worker
	$(OUT)/test-core

clean:
	rm -rf "$(OUT)"
