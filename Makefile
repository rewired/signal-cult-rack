RACK_DIR ?= .deps/Rack-SDK
SC_KIT_DIR ?= shared/kit

SOURCES += src/plugin.cpp
SOURCES += src/media_decode.cpp
SOURCES += src/media_ffmpeg.cpp src/shaders.cpp
DISTRIBUTABLES += res vendor/spout/SpoutLibrary.dll licenses LICENSE NOTICES.md
EXTRA_CXXFLAGS += -std=c++17
EXTRA_LDFLAGS += -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid

include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
