RACK_DIR ?= .deps/Rack-SDK
SC_KIT_DIR ?= ../shared/kit

include $(RACK_DIR)/arch.mk

SOURCES += src/plugin.cpp src/typography.cpp src/harfbuzz.cpp src/glb.cpp
build/src/glb.cpp.o: CXXFLAGS += -fno-unsafe-math-optimizations
build/src/glb.cpp.o build/src/sharing_spout.cpp.o build/src/typography.cpp.o: CXXFLAGS += -isystem vendor
SOURCES += $(wildcard vendor/libtess2/Source/*.c) vendor/SheenBidi/Source/SheenBidi.c
build/vendor/libtess2/Source/%.c.o: CFLAGS += -Ivendor/libtess2/Include -fno-unsafe-math-optimizations
build/vendor/SheenBidi/Source/SheenBidi.c.o: CFLAGS += -Ivendor/SheenBidi/Headers -DSB_CONFIG_UNITY
build/src/typography.cpp.o: CXXFLAGS += -isystem vendor/SheenBidi/Headers
build/src/harfbuzz.cpp.o: CXXFLAGS += -O1 -g0 -fno-unsafe-math-optimizations -fvisibility=hidden
ifdef ARCH_WIN
build/src/harfbuzz.cpp.o: CXXFLAGS += -Wa,-mbig-obj
EXTRA_LDFLAGS += -ldwrite
endif
ifdef ARCH_MAC
EXTRA_LDFLAGS += -framework CoreText -framework CoreFoundation
endif
SOURCES += src/media_decode.cpp
SOURCES += src/media_ffmpeg.cpp src/shaders.cpp src/shader_file.cpp
DISTRIBUTABLES += res licenses LICENSE NOTICES.md
EXTRA_CXXFLAGS += -std=c++17
ifdef ARCH_WIN
SOURCES += src/sharing_spout.cpp $(filter-out vendor/spout/gl/SpoutSender.cpp,$(wildcard vendor/spout/gl/*.cpp))
EXTRA_LDFLAGS += -ld3d11 -ldxgi -lgdi32 -lcomctl32 -lversion -lwinmm -luser32 -lshell32 -ladvapi32 -lshlwapi -lpsapi
EXTRA_LDFLAGS += -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid
endif

ifdef ARCH_LIN
PIPEWIRE ?= 1
ifeq ($(PIPEWIRE),1)
SOURCES += src/sharing_pipewire.cpp
EXTRA_CXXFLAGS += -DSC_PIPEWIRE
EXTRA_LDFLAGS += -ldl
# Host pkg-config can succeed even when the Library compiler uses a bare sysroot.
# Probe before including SDK flags that generate dependency files (-MD).
PW_CFLAGS := $(shell pkg-config --cflags libpipewire-0.3 2>/dev/null)
PW_SYSTEM := $(shell pkg-config --exists libpipewire-0.3 egl gbm 2>/dev/null && \
	$(CXX) $(CXXFLAGS) $(EXTRA_FLAGS) $(EXTRA_CXXFLAGS) $(PW_CFLAGS) -E -x c++ \
	-include EGL/egl.h -include EGL/eglext.h -include gbm.h -include pipewire/pipewire.h \
	-include spa/param/video/format-utils.h /dev/null >/dev/null 2>&1 && echo yes)
ifneq ($(PW_SYSTEM),yes)
PW_CFLAGS := -isystem dep/pipewire/usr/include -isystem dep/pipewire/usr/include/pipewire-0.3 -isystem dep/pipewire/usr/include/spa-0.2
DEPS += dep/pipewire/.headers-v2
dep/pipewire/.headers-v2: tools/pipewire_headers.sh
	bash $<
	touch $@
build/src/sharing_pipewire.cpp.o: dep/pipewire/.headers-v2
endif
build/src/sharing_pipewire.cpp.o: CXXFLAGS += $(PW_CFLAGS)
endif
endif

ifdef ARCH_MAC
# Rack and the Syphon adapter share a native OpenGL context on macOS.
EXTRA_CXXFLAGS += -DGL_SILENCE_DEPRECATION
# Native builds use Xcode. Keep Linux-hosted Rack cross builds dependency-free.
SYPHON ?= $(if $(filter Darwin,$(shell uname -s)),1,0)
ifeq ($(SYPHON),1)
SYPHON_ARCH := $(if $(ARCH_ARM64),arm64,x86_64)
SYPHON_DIR := dep/syphon-$(SYPHON_ARCH)
SYPHON_LIB := $(SYPHON_DIR)/Syphon.framework/Versions/A
DEPS += $(SYPHON_DIR)/.ready
SOURCES += src/sharing_syphon.mm
EXTRA_CXXFLAGS += -DSC_SYPHON
EXTRA_LDFLAGS += -F$(SYPHON_DIR) -framework Cocoa -framework OpenGL -framework Syphon -Wl,-rpath,@loader_path/$(SYPHON_DIR)
DISTRIBUTABLES += $(SYPHON_LIB)/Syphon $(SYPHON_LIB)/Resources $(SYPHON_LIB)/_CodeSignature $(SYPHON_DIR)/Syphon-License.txt
$(SYPHON_DIR)/.ready: tools/build_syphon.sh
	bash $< $(SYPHON_ARCH)
	touch $@
build/src/sharing_syphon.mm.o: $(SYPHON_DIR)/.ready
build/src/sharing_syphon.mm.o: CXXFLAGS += -fobjc-arc -fblocks -F$(SYPHON_DIR)

.PHONY: test-syphon
build/syphon-smoke: $(SYPHON_DIR)/.ready src/sharing_syphon.mm tests/syphon_smoke.mm src/video_sharing.hpp
	mkdir -p build
	xcrun clang++ -arch $(SYPHON_ARCH) -std=c++17 -fobjc-arc -fblocks -F$(SYPHON_DIR) \
		-framework Cocoa -framework OpenGL -framework IOSurface -framework Syphon -Wl,-rpath,@loader_path/../$(SYPHON_DIR) \
		src/sharing_syphon.mm tests/syphon_smoke.mm -o build/syphon-smoke
test-native: check-syphon
.PHONY: check-syphon
check-syphon: build/syphon-smoke
	@./build/syphon-smoke || { result=$$?; if [ "$$result" = 2 ]; then echo "Syphon pixel test skipped (OpenGL IOSurface import unavailable)"; else exit $$result; fi; }
test-syphon: build/syphon-smoke
	./build/syphon-smoke
endif
endif

include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
include $(SC_KIT_DIR)/mk/compiler-warnings.mk

# Known third-party diagnostics. Keep control-flow warnings in Spout visible.
# Use SC_VENDOR_WARNINGS=1 on a clean build to audit these exceptions.
ifneq ($(SC_VENDOR_WARNINGS),1)
build/src/harfbuzz.cpp.o: CXXFLAGS += -w
build/vendor/spout/gl/%.cpp.o: CXXFLAGS += -Wno-unknown-pragmas -Wno-unused-variable
build/vendor/spout/gl/Spout.cpp.o: CXXFLAGS += -Wno-comment
build/vendor/spout/gl/SpoutGL.cpp.o: CXXFLAGS += -Wno-missing-field-initializers
build/vendor/spout/gl/SpoutGLextensions.cpp.o build/vendor/spout/gl/SpoutUtils.cpp.o: CXXFLAGS += -Wno-cast-function-type
build/vendor/spout/gl/SpoutUtils.cpp.o: CXXFLAGS += -Wno-unused-function
build/vendor/SheenBidi/Source/SheenBidi.c.o: CFLAGS += -Wno-implicit-fallthrough
ifeq ($(SC_CLANG),)
build/vendor/libtess2/Source/tess.c.o: CFLAGS += -Wno-clobbered
endif
endif

# Test-only Rack binary, never included in dist.
build/vector-probe.dll: build/tests/vector_rack.cpp.o $(filter-out build/src/plugin.cpp.o,$(OBJECTS))
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

-include build/tests/vector_rack.cpp.d

.PHONY: test-glb
test-glb:
	mkdir -p build
	$(CXX) -std=c++17 -fno-unsafe-math-optimizations -isystem vendor tests/glb.cpp src/glb.cpp -o build/glb-test
	./build/glb-test

.PHONY: test-shader-rite
test-shader-rite:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -pthread tests/shader_rite.cpp src/shader_file.cpp -o build/shader-rite-test
	./build/shader-rite-test

.PHONY: test-sdf-contours
test-sdf-contours:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/sdf_contours.cpp -o build/sdf-contours-test
	./build/sdf-contours-test

.PHONY: test-vector-mesh
test-vector-mesh: $(filter build/vendor/libtess2/%,$(OBJECTS))
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Ivector/include tests/vector_mesh.cpp $^ -o build/vector-mesh-test
	./build/vector-mesh-test

.PHONY: test-svg-document
test-svg-document: $(filter build/vendor/libtess2/%,$(OBJECTS))
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -O2 -Ivector/include -isystem $(RACK_DIR)/dep/include tests/svg_document.cpp $^ -o build/svg-document-test
	./build/svg-document-test

.PHONY: test-text-cue
test-text-cue:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/text_cue.cpp -o build/text-cue-test
	./build/text-cue-test

.PHONY: test-vector-scan
test-vector-scan:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/vector_scan.cpp -o build/vector-scan-test
	./build/vector-scan-test

.PHONY: test-native
test-native: test-vector-scan test-sdf-contours test-glb test-shader-rite test-vector-mesh test-svg-document test-text-cue
	$(CXX) -std=c++17 tests/resolution.cpp -o build/resolution
	./build/resolution
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/vector_motion.cpp -o build/vector-motion-test
	./build/vector-motion-test
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/graticule_selector.cpp -o build/graticule-test
	./build/graticule-test
	$(CXX) -std=c++17 -O2 -pthread tests/latest_frame.cpp -o build/latest-frame-test
	./build/latest-frame-test
ifndef ARCH_WIN
	$(CXX) -std=c++17 tests/process_posix.cpp -o build/process-test
	./build/process-test
endif

.PHONY: test-typography test-bidi
test-bidi:
	mkdir -p build
	$(CC) -std=c11 -Ivendor/SheenBidi/Headers tests/bidi.c -o build/bidi-test
	./build/bidi-test

test-typography: | sc-sync-brand test-bidi
test-typography: build/src/typography.cpp.o build/src/harfbuzz.cpp.o $(filter build/vendor/libtess2/% build/vendor/SheenBidi/%,$(OBJECTS))
	$(CXX) -std=c++17 tests/typography.cpp $^ $(if $(ARCH_WIN),-ldwrite) $(if $(ARCH_MAC),-framework CoreText -framework CoreFoundation) -o build/typography-test
	./build/typography-test

# Interactive desktop required. Put the Rack runtime directory on PATH.
ifdef ARCH_WIN
.PHONY: test-preview-window
test-preview-window: | sc-sync-brand
	mkdir -p build
	$(CXX) -std=c++17 -D_USE_MATH_DEFINES -I$(SC_KIT_DIR)/cpp/include -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include \
		tests/preview_window.cpp src/shaders.cpp -L$(RACK_DIR) -lRack -lopengl32 -o build/preview-check.exe
	./build/preview-check.exe
endif
