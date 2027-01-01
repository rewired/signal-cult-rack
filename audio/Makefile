SC_KIT_DIR ?= ../shared/kit
SOURCES += src/plugin.cpp src/drift/plugin.cpp src/score/plugin.cpp src/filtercult/plugin.cpp src/overchoir/plugin.cpp
SOURCES += src/nixie/plugin.cpp src/hotcathode/plugin.cpp
build/src/hotcathode/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
SOURCES += src/rotor/plugin.cpp
build/src/rotor/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
build/src/nixie/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
SOURCES += src/ampcone/plugin.cpp src/analog/plugin.cpp src/drums/plugin.cpp
build/src/drums/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
build/src/analog/plugin.cpp.o: CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-finite-math-only
build/src/ampcone/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
# The combined build registers the same instrument through the video node adapter.
ifneq ($(PART),audio)
SOURCES += src/strangepact/plugin.cpp
endif
SOURCES += src/tape/plugin.cpp src/tension/plugin.cpp src/revenant/plugin.cpp
build/src/tension/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only
DISTRIBUTABLES += res licenses LICENSE NOTICES.md README.md README.de.md CHANGELOG.md examples/filtercult
EXTRA_CXXFLAGS += -std=c++17
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
include $(SC_KIT_DIR)/mk/compiler-warnings.mk

build/src/revenant/plugin.cpp.o build/src/tape/plugin.cpp.o build/src/strangepact/plugin.cpp.o build/src/drift/plugin.cpp.o build/src/score/plugin.cpp.o build/src/overchoir/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only

# Filter Rite needs C++20 and finite-value checks.
build/src/filtercult/plugin.cpp.o: CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-finite-math-only

.PHONY: manual site
manual:
	python -X utf8 docs/build.py
site:
	python -X utf8 docs/build.py --site _site

.PHONY: test-native test-score build-drift-tests test-drift build-filtercult-tests test-filtercult
DRIFT_BINS := $(addprefix build/drift-tests/,check drift_regression scenes_sync)
FILTERCULT_BINS := $(addprefix build/filtercult-tests/,check extended sum dsp_verify regression)
RACK_RUNTIME ?= $(RACK_DIR)
RACK_TEST_FLAGS := -D_USE_MATH_DEFINES -O3 -funsafe-math-optimizations -fno-finite-math-only \
	-I$(SC_KIT_DIR)/cpp/include -isystem $(RACK_DIR)/include -isystem $(RACK_DIR)/dep/include
ifdef ARCH_MAC
RACK_TEST_FLAGS += $(MAC_SDK_FLAGS) -Wl,-rpath,"$(RACK_RUNTIME)"
RACK_TEST_ENV := DYLD_LIBRARY_PATH="$(RACK_RUNTIME)"
endif
ifdef ARCH_LIN
RACK_TEST_ENV := LD_LIBRARY_PATH="$(RACK_RUNTIME):$$LD_LIBRARY_PATH"
endif

# Use the host compiler for the native tests. Windows needs Rack Free on PATH at runtime.
build/check-overchoir-poly $(DRIFT_BINS): RACK_TEST_FLAGS += -std=c++17
$(FILTERCULT_BINS): RACK_TEST_FLAGS += -std=gnu++20 -fno-char8_t
$(DRIFT_BINS): build/drift-tests/%: tests/%.cpp
$(FILTERCULT_BINS): build/filtercult-tests/%: tests/filtercult/%.cpp
build/check-overchoir-poly: tests/overchoir_poly.cpp
build/check-overchoir-poly $(DRIFT_BINS) $(FILTERCULT_BINS):
	@mkdir -p $(@D)
	$(CXX) $(RACK_TEST_FLAGS) -MMD -MP -MF $@.d -MT $@ $< -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o $@
-include $(addsuffix .d,$(DRIFT_BINS) $(FILTERCULT_BINS))

build-drift-tests: $(DRIFT_BINS)
build-filtercult-tests: $(FILTERCULT_BINS)
test-drift: build-drift-tests
	@set -e; for test in $(DRIFT_BINS); do $(RACK_TEST_ENV) ./$$test; done
test-filtercult: build-filtercult-tests
	@set -e; for test in $(FILTERCULT_BINS); do $(RACK_TEST_ENV) ./$$test; done

test-score:
	@mkdir -p build
	$(CXX) -std=c++17 -O2 tests/score.cpp -o build/check-score
	./build/check-score
	$(CXX) -std=c++17 -O2 tests/score_language.cpp -o build/check-score-language
	./build/check-score-language
	$(CXX) -std=c++17 -O2 tests/score_modes.cpp -o build/check-score-modes
	./build/check-score-modes
	$(CXX) -std=c++17 -O2 tests/score_transport.cpp -o build/check-score-transport
	./build/check-score-transport
	$(CXX) -std=c++17 -O2 tests/score_fuzz.cpp -o build/check-score-fuzz
	./build/check-score-fuzz
	$(CXX) -std=c++17 -O2 tests/score_regression.cpp -o build/check-score-regression
	./build/check-score-regression

.PHONY: test-overchoir
-include build/check-overchoir-poly.d
test-overchoir: build/check-overchoir-poly
	$(RACK_TEST_ENV) ./build/check-overchoir-poly
	@mkdir -p build
	$(CXX) -std=c++17 -O3 tests/overchoir.cpp -o build/check-overchoir
	./build/check-overchoir

.PHONY: test-ampcone
test-ampcone:
	@mkdir -p build
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 tests/ampcone.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-ampcone
	$(RACK_TEST_ENV) ./build/check-ampcone


.PHONY: test-tension
test-tension:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/tension.cpp -o build/check-tension
	./build/check-tension

.PHONY: test-tape
test-tape:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -fno-finite-math-only tests/tape.cpp -o build/check-tape
	./build/check-tape
	$(CXX) -std=c++17 -O3 -fno-finite-math-only tests/tape_physics.cpp -o build/check-tape-physics
	./build/check-tape-physics
	$(CXX) -std=c++17 -O3 -fno-finite-math-only tests/tape_saw.cpp -o build/check-tape-saw
	./build/check-tape-saw

.PHONY: test-strangepact
test-strangepact:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -fno-finite-math-only tests/strangepact.cpp -o build/check-strangepact
	./build/check-strangepact

.PHONY: test-strangepact-rack
test-strangepact-rack:
	@mkdir -p build
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 tests/strangepact_rack.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-strangepact-rack
	$(RACK_TEST_ENV) ./build/check-strangepact-rack


.PHONY: benchmark-effects
benchmark-effects:
	mkdir -p build
	$(CXX) -std=c++17 -O3 -fno-finite-math-only tests/benchmark-effects.cpp -o build/benchmark-effects
	./build/benchmark-effects

.PHONY: test-ambience-rack
test-ambience-rack:
	@mkdir -p build
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 -Wall -Wextra -Werror tests/ambience_rack.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-ambience-rack
	$(RACK_TEST_ENV) ./build/check-ambience-rack

.PHONY: test-revenant
test-revenant:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -ffast-math -fno-finite-math-only tests/revenant.cpp -o build/check-revenant
	./build/check-revenant

.PHONY: test-tubes
test-tubes:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/tubes.cpp -o build/check-tubes
	./build/check-tubes
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/basic.cpp -o build/check-basic
	./build/check-basic
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/ecc83.cpp -o build/check-ecc83
	./build/check-ecc83
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/power.cpp -o build/check-power
	./build/check-power

.PHONY: test-tube-distortion
test-tube-distortion:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/distortion.cpp -o build/check-distortion
	./build/check-distortion

.PHONY: test-hot-cathode
test-hot-cathode:
	@mkdir -p build
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 -Wall -Wextra -Werror tests/hotcathode.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-hot-cathode
	$(RACK_TEST_ENV) ./build/check-hot-cathode

.PHONY: test-nixie
test-nixie:
	@mkdir -p build
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 -Wall -Wextra -Werror tests/nixie.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-nixie
	$(RACK_TEST_ENV) ./build/check-nixie

.PHONY: test-rotor
test-rotor:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror -fno-finite-math-only tests/rotor.cpp -o build/check-rotor
	./build/check-rotor
	$(CXX) $(RACK_TEST_FLAGS) -std=c++17 -Wall -Wextra -Werror tests/rotor_rack.cpp -L"$(RACK_RUNTIME)" -L$(RACK_DIR) -lRack -pthread -o build/check-rotor-rack
	$(RACK_TEST_ENV) ./build/check-rotor-rack

.PHONY: test-analog
test-analog:
	@mkdir -p build
	$(CXX) -std=c++20 -O3 -Wall -Wextra -Werror tests/analog.cpp -o build/check-analog
	./build/check-analog

.PHONY: test-drums
test-drums:
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra -Werror tests/drums.cpp -o build/check-drums
	./build/check-drums

test-native: test-drums test-analog test-ambience-rack test-rotor test-hot-cathode test-tubes test-tube-distortion test-nixie test-revenant test-score test-drift test-filtercult test-overchoir test-ampcone test-tape test-tension test-strangepact test-strangepact-rack
