SC_KIT_DIR ?= ../shared/kit
SOURCES += src/plugin.cpp src/drift/plugin.cpp src/score/plugin.cpp src/filtercult/plugin.cpp
DISTRIBUTABLES += res licenses LICENSE NOTICES.md README.md README.de.md CHANGELOG.md examples/filtercult
EXTRA_CXXFLAGS += -std=c++17
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk

build/src/score/plugin.cpp.o: CXXFLAGS += -fno-finite-math-only

# Keep Drift's compiler flags. Filter Cult needs C++20 and finite-value checks.
build/src/filtercult/plugin.cpp.o: CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-finite-math-only

.PHONY: manual site
manual:
	python -X utf8 docs/build.py
site:
	python -X utf8 docs/build.py --site _site

.PHONY: test-native test-score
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

test-native: test-score
	$(CXX) -std=gnu++20 -fno-char8_t -O2 tests/filtercult/check.cpp -o build/check-filter
	./build/check-filter
	$(CXX) -std=c++17 $(FLAGS) -c tests/check.cpp -o build/check-drift.o
