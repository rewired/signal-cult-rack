SC_KIT_DIR := shared/kit
SOURCES := src/plugin.cpp
PARTS := audio video link
PYTHON ?= python3
EXTRA_CXXFLAGS += -std=c++17
LDFLAGS += $(foreach part,$(PARTS),@$(part)/build/component.rsp)
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
include $(SC_KIT_DIR)/mk/compiler-warnings.mk

SUBARGS = RACK_DIR=$(abspath $(RACK_DIR)) SC_KIT_DIR=$(abspath $(SC_KIT_DIR))
.PHONY: $(PARTS) deps-parts clean-parts package-assets manifest
$(PARTS):
	$(MAKE) -C $@ -f Makefile -f ../component.mk $(SUBARGS) PART=$@ component
$(TARGET): | $(PARTS)
.PHONY: $(TARGET)
dep: deps-parts
deps-parts:
	$(MAKE) -C video $(SUBARGS) dep
	$(MAKE) -C link $(SUBARGS) dep
cleandep: clean-parts
clean-parts:
	$(MAKE) -C video $(SUBARGS) cleandep
	$(MAKE) -C link $(SUBARGS) cleandep

DISTRIBUTABLES += res LICENSE NOTICES.md licenses examples
ifdef ARCH_MAC
SYPHON ?= $(if $(filter Darwin,$(shell uname -s)),1,0)
ifeq ($(SYPHON),1)
DISTRIBUTABLES += video/dep/syphon-$(if $(ARCH_ARM64),arm64,x86_64)/Syphon.framework/Versions/A video/dep/syphon-$(if $(ARCH_ARM64),arm64,x86_64)/Syphon-License.txt
endif
endif

manifest:
	$(PYTHON) assemble.py manifest
package-assets: $(PARTS) sc-sync-brand sc-sync-panel-icons
	$(PYTHON) assemble.py stage $(ARCH_NAME)
dist: package-assets
clean: clean-products
.PHONY: clean-products
clean-products:
	$(MAKE) -C audio $(SUBARGS) clean
	$(MAKE) -C video $(SUBARGS) clean
	$(MAKE) -C link $(SUBARGS) clean

# Windows-only test hosts replace the Video registration unit, keeping the
# combined manifest, resources and all other objects identical to the plugin.
ifdef ARCH_WIN
PROBES := take TakeLab-plugin graph qaVideo vector-probe
PROBE_DLLS := $(addprefix video/build/,$(addsuffix .dll,$(PROBES)))
video/build/take.dll: PROBE_FLAGS = -DSC_TAKE_LAB -DSC_TAKE_TEST
video/build/TakeLab-plugin.dll: PROBE_FLAGS = -DSC_TAKE_LAB
video/build/take.dll video/build/TakeLab-plugin.dll: PROBE_SOURCE = video/src/plugin.cpp
video/build/graph.dll: PROBE_SOURCE = video/tools/graph_plugin.cpp
video/build/qaVideo.dll: PROBE_SOURCE = video/tests/performance.cpp
video/build/vector-probe.dll: PROBE_SOURCE = video/tests/vector_rack.cpp
video/build/vector-probe.dll: PROBE_LINK_FLAGS = -Wl,--strip-debug
.PHONY: $(PROBE_DLLS)
$(PROBE_DLLS): build/src/plugin.cpp.o package-assets
	$(CXX) $(CXXFLAGS) -O1 -g0 -DSC_COMBINED $(PROBE_FLAGS) -c $(PROBE_SOURCE) -o $@.o
	sed 's|^video/build/src/combined.cpp.o|$@.o|' video/build/component.rsp > $@.rsp
	$(CXX) -o $@ $< $(PROBE_LINK_FLAGS) $(subst @video/build/component.rsp,@$@.rsp,$(LDFLAGS))
endif
