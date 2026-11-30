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

# Web UI sources: everything except the two main() files (web_main.cpp sits directly in src/).
WEB_SRCS = $(filter-out src/main.cpp src/web_main.cpp,$(wildcard src/*.cpp src/*/*.cpp src/*/*/*.cpp))

# ---- Platform settings (Windows via MinGW/MSYS2 vs Linux/macOS) ----
ifeq ($(OS),Windows_NT)
  SHELL   = cmd.exe
  EXE     = .exe
  WEBLIBS = -lws2_32
  MKBUILD = if not exist build mkdir build
  RUNPATH = $(subst /,\,build/$(1)$(EXE))
  RUNSAN  = @rem sanitizer run skipped: MinGW has no AddressSanitizer
  SAN_DEP =
  CLEAN   = if exist build rmdir /s /q build & if exist realSearch.exe del /q realSearch.exe & if exist realSearch_web.exe del /q realSearch_web.exe
else
  EXE     =
  WEBLIBS =
  MKBUILD = mkdir -p build
  RUNPATH = ./build/$(1)$(EXE)
  RUNSAN  = ./build/$@_san
  SAN_DEP = build/%_san
  CLEAN   = rm -rf build realSearch realSearch_web
endif

.PHONY: all test clean web $(TEST_NAMES)

all: realSearch$(EXE)

realSearch$(EXE): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

# Web UI:  make web   then run   ./realSearch_web dataset   (Windows: .\realSearch_web.exe dataset)
web: src/web_main.cpp $(WEB_SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -O2 -o realSearch_web$(EXE) src/web_main.cpp $(WEB_SRCS) $(WEBLIBS)

# build/<test> (normal) and build/<test>_san (AddressSanitizer + UBSan, Linux/macOS only)

build/%_san$(EXE): tests/%.cpp $(wildcard src/core/*.cpp) $(HEADERS)
	@$(MKBUILD)
	$(CXX) $(CXXFLAGS) $(SAN) -o $@ $< $(wildcard src/core/*.cpp)

build/%$(EXE): tests/%.cpp $(wildcard src/core/*.cpp) $(HEADERS)
	@$(MKBUILD)
	$(CXX) $(CXXFLAGS) -o $@ $< $(wildcard src/core/*.cpp)

# make test_parser        -> build and run just that test (plus the sanitizer build on Linux/macOS)
$(TEST_NAMES): %: build/%$(EXE) $(if $(SAN_DEP),$(SAN_DEP)$(EXE))
	$(call RUNPATH,$@)
	$(RUNSAN)

# make test               -> every test
test: $(TEST_NAMES)

clean:
	$(CLEAN)