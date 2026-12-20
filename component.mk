# Loaded after the product Makefile. Keep its compiler and platform options.
# Keep the registration unit distinct from standalone development builds.
COMPONENT_OBJECTS = $(filter-out build/src/plugin.cpp.o,$(OBJECTS)) build/src/combined.cpp.o
-include build/src/combined.cpp.d
build/src/combined.cpp.o: src/plugin.cpp ../component.mk
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -DSC_COMBINED -c -o $@ $<
.PHONY: component
component: $(COMPONENT_OBJECTS)
	@mkdir -p build
	@printf '%s\n' $(addprefix $(PART)/,$(COMPONENT_OBJECTS)) > build/component.rsp
	@printf '%s\n' $(EXTRA_LDFLAGS) $(LINK_LIBS) | sed 's|^-Fdep/|-Fvideo/dep/|;s|@loader_path/dep/|@loader_path/video/dep/|' >> build/component.rsp

ifeq ($(PART),link)
ifndef ARCH_WIN
component: OpenSSL-license.txt
endif
endif
