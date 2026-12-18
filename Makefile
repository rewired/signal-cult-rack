RACK_DIR ?= .deps/Rack-SDK

SOURCES += src/plugin.cpp
SOURCES += src/media_decode.cpp
SOURCES += src/media_ffmpeg.cpp src/shaders.cpp
DISTRIBUTABLES += res vendor/spout/SpoutLibrary.dll licenses LICENSE NOTICES.md
EXTRA_CXXFLAGS += -std=c++17
EXTRA_LDFLAGS += -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid

include $(RACK_DIR)/plugin.mk
