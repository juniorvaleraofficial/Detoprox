# Detoprox — build mínimo. Requiere: g++/clang++ (C++17), libsqlite3-dev, python3 (solo para tests).
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pthread
LDLIBS   ?= -lsqlite3
PREFIX   ?= /usr/local

HEADERS := $(wildcard src/*.hpp)

all: build/dpx

build/dpx: src/main.cpp $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@ $(LDLIBS)

build/test_core: tests/test_core.cpp src/dtp.hpp src/fmt.hpp src/json.hpp src/platform.hpp src/expr.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_core.cpp -o $@

test: build/dpx build/test_core
	./build/test_core
	python3 tests/e2e.py build/dpx
	@if command -v node >/dev/null 2>&1; then node editors/vscode/test/test.js build/dpx; else echo "(node no disponible: se omite la prueba de la extensión)"; fi

templates:
	python3 scripts/gen_templates.py

wasm:
	bash wasm/build_wasm.sh

install: build/dpx
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 build/dpx $(DESTDIR)$(PREFIX)/bin/dpx

clean:
	rm -rf build

.PHONY: all test templates wasm install clean
