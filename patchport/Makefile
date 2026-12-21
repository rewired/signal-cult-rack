RACK_DIR ?= .deps/Rack-SDK
VST3_SDK_DIR ?= .deps/vst3sdk
SC_KIT_DIR ?= ../shared/kit

SOURCES += src/plugin.cpp
DISTRIBUTABLES += res licenses vst-worker.exe LICENSE LICENSE-vst3-sdk.txt NOTICE.md
EXTRA_CXXFLAGS += -std=c++17 -I$(VST3_SDK_DIR)
EXTRA_LDFLAGS += -lole32 -lversion

include $(SC_KIT_DIR)/mk/signal-cult.mk

VST_HOSTING := public.sdk/source/vst/hosting
VST_SOURCES := \
	pluginterfaces/base/coreiids.cpp \
	pluginterfaces/base/funknown.cpp \
	public.sdk/source/common/commonstringconvert.cpp \
	public.sdk/source/common/threadchecker_win32.cpp \
	public.sdk/source/common/memorystream.cpp \
	public.sdk/source/common/commoniids.cpp \
	public.sdk/source/vst/utility/stringconvert.cpp \
	public.sdk/source/vst/vstinitiids.cpp \
	$(VST_HOSTING)/module.cpp \
	$(VST_HOSTING)/module_win32.cpp \
	$(VST_HOSTING)/hostclasses.cpp \
	$(VST_HOSTING)/pluginterfacesupport.cpp \
	$(VST_HOSTING)/processdata.cpp \
	$(VST_HOSTING)/parameterchanges.cpp \
	$(VST_HOSTING)/connectionproxy.cpp \
	$(VST_HOSTING)/eventlist.cpp
VST_OBJECTS := $(addprefix build/vst3/,$(VST_SOURCES:.cpp=.o))

include $(RACK_DIR)/plugin.mk

all: vst-worker.exe
dist: vst-worker.exe

build/vst3/%.o: $(VST3_SDK_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -DNDEBUG -I$(VST3_SDK_DIR) -MMD -MP -c $< -o $@

build/worker.o: src/vst_worker.cpp src/worker_messages.hpp src/worker_processing.hpp src/bridge_protocol.hpp src/vst_editor.hpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -DNDEBUG -I$(VST3_SDK_DIR) -c $< -o $@

vst-worker.exe: build/worker.o $(VST_OBJECTS)
	$(CXX) -municode -static -s $^ -lole32 -lshell32 -luuid -luser32 -lavrt -o $@

-include $(VST_OBJECTS:.o=.d)

# Run with the Rack application directory on PATH for libRack.dll.
.PHONY: regression
regression: build/patchport-regression.exe
	./build/patchport-regression.exe

build/patchport-regression.exe: tests/regression.cpp src/plugin.cpp $(wildcard src/*.hpp)
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -O2 -march=nehalem -D_USE_MATH_DEFINES -DNDEBUG -I$(SC_KIT_DIR)/cpp/include -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include -I$(VST3_SDK_DIR) $< -L$(RACK_DIR) -lRack -lole32 -lversion -o $@
