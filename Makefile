CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -g -Iinclude
SAN      = -fsanitize=address,undefined

# Headers in include/ and every subfolder (include/ds, include/core, include/parser, ...)
HEADERS  = $(wildcard include/*.h) $(wildcard include/*/*.h)

# main.cpp + every .cpp inside a subfolder of src/ (src/core, src/query, ...).
# Nobody has to edit this file when they add a new .cpp or .h.
SRCS     = src/main.cpp $(wildcard src/*/*.cpp)

# Every tests/test_*.cpp is its own test program (also picked up automatically).
TEST_NAMES = $(patsubst tests/%.cpp,%,$(wildcard tests/test_*.cpp))

.PHONY: all test clean $(TEST_NAMES)

all: realSearch

realSearch: $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

# build/<test> (normal) and build/<test>_san (AddressSanitizer + UBSan)

build/%_san: tests/%.cpp $(wildcard src/core/*.cpp) $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SAN) -o $@ $< $(wildcard src/core/*.cpp)

build/%: tests/%.cpp $(wildcard src/core/*.cpp) $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ $< $(wildcard src/core/*.cpp)


# make test_parser        -> build and run just that test (normal + sanitizer)
$(TEST_NAMES): %: build/% build/%_san
	./build/$@
	./build/$@_san

# make test               -> every test
test: $(TEST_NAMES)

clean:
	rm -rf build realSearch