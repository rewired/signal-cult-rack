RACK_DIR ?= $(CURDIR)/../../..
CXX ?= g++
TEST_BIN := test_kit.exe

INCLUDES := -D_USE_MATH_DEFINES -I../include -isystem $(RACK_DIR)/include -isystem $(RACK_DIR)/dep/include
WARN := -Wall -Wextra -Werror -Wno-unused-parameter

.PHONY: test test-cpp17 test-cpp20 clean

test: test-cpp17 test-cpp20

test-cpp17:
	$(CXX) -std=c++17 $(WARN) -O2 $(INCLUDES) -c test_kit.cpp -o test_kit_17.o
	$(CXX) -std=c++17 $(WARN) -O2 -DSC_KIT_PURE_RUN $(INCLUDES) test_kit.cpp -o $(TEST_BIN)
	./$(TEST_BIN)
	rm -f test_kit_17.o $(TEST_BIN)

test-cpp20:
	$(CXX) -std=gnu++20 -fno-char8_t -fno-finite-math-only $(WARN) -O2 $(INCLUDES) -c test_kit.cpp -o test_kit_20.o
	$(CXX) -std=gnu++20 -fno-char8_t -fno-finite-math-only $(WARN) -O2 -DSC_KIT_PURE_RUN $(INCLUDES) test_kit.cpp -o $(TEST_BIN)
	./$(TEST_BIN)
	rm -f test_kit_20.o $(TEST_BIN)

clean:
	rm -f test_kit_17.o test_kit_20.o $(TEST_BIN)
