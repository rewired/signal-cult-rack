SC_KIT_DIR := ../../..
include $(SC_KIT_DIR)/mk/signal-cult.mk
all: plugin.dll
plugin.dll: probe.cpp $(wildcard ../../include/sc/*.hpp)
	$(CXX) -std=c++17 -O1 -Wall -Wextra -Wno-unused-parameter -D_USE_MATH_DEFINES $(FLAGS) -isystem $(RACK_DIR)/include -isystem $(RACK_DIR)/dep/include -shared $< -L$(RACK_DIR) -lRack -lopengl32 -o $@
