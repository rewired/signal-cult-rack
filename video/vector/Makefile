CXX ?= g++
.DEFAULT_GOAL := test
SC_KIT_DIR ?= ../../shared/kit
.PHONY: test test-mapping
test-mapping:
	@mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -pedantic -O2 -Iinclude -I$(SC_KIT_DIR)/cpp/include tests/mapping.cpp -o build/mapping
	./build/mapping

test:
	@mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -Werror -pedantic -O2 -Iinclude tests/core.cpp -o build/core17
	./build/core17
	$(CXX) -std=c++20 -Wall -Wextra -Werror -pedantic -O2 -Iinclude tests/core.cpp -o build/core20
	./build/core20
