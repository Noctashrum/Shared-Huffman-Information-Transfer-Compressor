CXX := g++
CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -Wpedantic -finput-charset=UTF-8 -fexec-charset=UTF-8 -Isrc -MMD -MP
LDFLAGS := -static -s -Wl,--no-insert-timestamp
LDLIBS := -lbcrypt
COMMON := $(addprefix build/,tree.o bits.o archive.o codec.o format.o pipeline.o windows.o collection.o service.o)
.PHONY: all test large desktop many cross profile-legacy
all: shit.exe shitcore.dll

build:
	if not exist build mkdir build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/unit.o: tests/unit.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/cli-version.o: src/version.rc | build
	windres --codepage=65001 -O coff $< -o $@

build/dll-version.o: src/version.rc | build
	windres --codepage=65001 -DSHIT_DLL -O coff $< -o $@

shit.exe: $(COMMON) build/main.o build/cli-version.o
	$(CXX) $(LDFLAGS) -municode $^ $(LDLIBS) -o $@

shitcore.dll: $(COMMON) build/api.o build/dll-version.o
	$(CXX) $(LDFLAGS) -shared $^ $(LDLIBS) -o $@

build/unit.exe: $(COMMON) build/unit.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

test: all build/unit.exe
	build\unit.exe
	python -X utf8 tests/integration.py

large: all
	python -X utf8 tests/large.py

many: all
	python -X utf8 tests/many.py

desktop: all
	pwsh -NoProfile -File desktop/Build.ps1 -Test

-include $(wildcard build/*.d)

build/micro.o: tests/micro.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/micro.exe: $(COMMON) build/micro.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
.PHONY: micro
micro: build/micro.exe
	build\micro.exe

build/trace.o: tests/trace.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/trace.exe: $(COMMON) build/trace.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
cross: all build/trace.exe
	python -X utf8 tests/source_cross.py

build/profile_v1.o: tests/profile_v1.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/profile_v1.exe: $(COMMON) build/profile_v1.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
profile-legacy: build/profile_v1.exe
	build\profile_v1.exe
