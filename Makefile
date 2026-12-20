SC_KIT_DIR := shared/kit
SOURCES := src/plugin.cpp
PARTS := audio video link
PYTHON ?= python3
EXTRA_CXXFLAGS += -std=c++17
LDFLAGS += $(foreach part,$(PARTS),@$(part)/build/component.rsp)
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk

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
package-assets: $(PARTS) sc-sync-brand
	$(PYTHON) assemble.py stage $(ARCH_NAME)
dist: package-assets
clean: clean-products
.PHONY: clean-products
clean-products:
	$(MAKE) -C audio $(SUBARGS) clean
	$(MAKE) -C video $(SUBARGS) clean
	$(MAKE) -C link $(SUBARGS) clean
