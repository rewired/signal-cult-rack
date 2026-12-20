RACK_DIR ?= .deps/Rack-SDK
SC_KIT_DIR ?= shared/kit

include $(RACK_DIR)/arch.mk

SOURCES += src/plugin.cpp
SOURCES += src/media_decode.cpp
SOURCES += src/media_ffmpeg.cpp src/shaders.cpp
DISTRIBUTABLES += res licenses LICENSE NOTICES.md
EXTRA_CXXFLAGS += -std=c++17
ifdef ARCH_WIN
SOURCES += src/sharing_spout.cpp $(filter-out vendor/spout/gl/SpoutSender.cpp,$(wildcard vendor/spout/gl/*.cpp))
EXTRA_LDFLAGS += -ld3d11 -ldxgi -lgdi32 -lcomctl32 -lversion -lwinmm -luser32 -lshell32 -ladvapi32 -lshlwapi -lpsapi
EXTRA_LDFLAGS += -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid
endif

include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk

.PHONY: test-native
test-native:
	$(CXX) -std=c++17 tests/resolution.cpp -o build/resolution
	./build/resolution
	$(CXX) -std=c++17 tests/process_posix.cpp -o build/process-test
	./build/process-test
