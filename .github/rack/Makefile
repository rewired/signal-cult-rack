SOURCES += probe.cpp
EXTRA_CXXFLAGS += -std=c++17
include $(RACK_DIR)/arch.mk
ifdef ARCH_MAC
SOURCES += renderer.mm
LDFLAGS += -framework AppKit -framework OpenGL
else
LDFLAGS += -lGL
endif
include $(RACK_DIR)/plugin.mk
