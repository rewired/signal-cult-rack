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

SC_PANEL_ICON_FILES := folder_open refresh save upload_file download close library_books search \
	edit content_copy add tune open_in_new more_horiz expand_more delete animation category palette \
	link link_off sync info warning fit_screen open_in_full chevron_left chevron_right restart_alt play_arrow pause arrow_forward arrow_back
SC_PANEL_ICON_TARGETS := $(addprefix res/panel-icons/,$(addsuffix .svg,$(SC_PANEL_ICON_FILES)))
SC_PANEL_ICON_NOTICES := res/panel-icons/LICENSE res/panel-icons/NOTICE
res/panel-icons/%: $(SC_KIT_DIR)/assets/manual-icons/%
	@mkdir -p $(@D)
	cp -f $< $@

.PHONY: sc-sync-panel-icons
sc-sync-panel-icons: $(SC_PANEL_ICON_TARGETS) $(SC_PANEL_ICON_NOTICES)

sc-check-kit:
	@test -f $(SC_KIT_DIR)/cpp/include/sc/ui.hpp || (echo "Missing shared/kit in the Signal Cult checkout" >&2; exit 1)

all: sc-check-kit sc-sync-brand sc-sync-panel-icons
dist: sc-check-kit sc-sync-brand sc-sync-panel-icons
