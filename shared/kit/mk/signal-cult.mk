# Shared Signal Cult Kit Makefile fragment
# Include from any plugin Makefile AFTER setting RACK_DIR and BEFORE $(RACK_DIR)/plugin.mk:
#   SC_KIT_DIR ?= shared/kit
#   include $(SC_KIT_DIR)/mk/signal-cult.mk

SC_KIT_DIR ?= shared/kit

# Rack SDK defaults to macOS 10.9. The shared UI uses modern C++ facilities.
# Preserve an explicit deployment target supplied by the builder.
ifeq ($(origin MAC_SDK_FLAGS), undefined)
override MAC_SDK_FLAGS := -mmacosx-version-min=11.0
endif
FLAGS += -I$(SC_KIT_DIR)/cpp/include
ifeq ($(SC_KIT_DIR),shared/kit)
DISTRIBUTABLES += $(SC_KIT_DIR)/assets/brand/Signal-Cult.txt
else
SC_BRAND_NOTICE := res/brand/Signal-Cult.txt
DISTRIBUTABLES += $(SC_BRAND_NOTICE)
endif

SC_BRAND_FILES := Oxanium-SemiBold.ttf signal-cult-dark.svg signal-cult-light.svg signal-cult-favicon-dark.svg signal-cult-favicon-light.svg
SC_BRAND_TARGETS := $(addprefix res/brand/,$(SC_BRAND_FILES))

res/brand/%: $(SC_KIT_DIR)/assets/brand/%
	@mkdir -p res/brand
	cp -f $< $@

.PHONY: sc-sync-brand sc-check-kit
sc-sync-brand: $(SC_BRAND_TARGETS) $(SC_BRAND_NOTICE)

sc-check-kit:
	@test -f $(SC_KIT_DIR)/cpp/include/sc/ui.hpp || (echo "Missing shared/kit in the Signal Cult checkout" >&2; exit 1)

all: sc-check-kit sc-sync-brand
dist: sc-check-kit sc-sync-brand
