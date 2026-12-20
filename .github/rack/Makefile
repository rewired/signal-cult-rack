SOURCES += probe.cpp
EXTRA_CXXFLAGS += -std=c++17
include $(RACK_DIR)/arch.mk
ifdef ARCH_MAC
SOURCES += renderer.mm
LDFLAGS += -framework AppKit -framework OpenGL
else
LDFLAGS += -lGL
endif
SC_KIT_DIR := ../../kit
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
