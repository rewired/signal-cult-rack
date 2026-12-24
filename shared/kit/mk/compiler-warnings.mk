# Include after Rack's plugin.mk. Keep the Shared Kit on the normal include
# path so diagnostics in our headers fail the same builds as our sources.
# -MMD omits system headers. Keep SDK and submodule updates in Make's .d files.
FLAGS := $(subst -MMD,-MD,$(filter-out -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include,$(FLAGS)))
FLAGS += -isystem $(RACK_DIR)/include -isystem $(RACK_DIR)/dep/include
SC_CLANG := $(findstring clang,$(shell $(CXX) --version))
ifeq ($(SC_CLANG),)
FLAGS := $(filter-out -Wno-vla-extension,$(FLAGS))
endif

# The SDK compiles standalone modules and component.mk builds combined.cpp.o.
# HarfBuzz is a translation unit containing only the upstream amalgamation.
SC_PROJECT_OBJECTS := $(filter-out build/src/harfbuzz.cpp.o,$(filter build/src/%,$(OBJECTS))) build/src/combined.cpp.o
# Rack already enables -Wall -Wextra. Enforce this in local and CI builds alike.
$(SC_PROJECT_OBJECTS): FLAGS += -Werror
$(OBJECTS) build/src/combined.cpp.o: Makefile $(SC_KIT_DIR)/mk/compiler-warnings.mk
