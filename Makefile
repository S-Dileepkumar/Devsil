.DEFAULT_GOAL := all

CMAKE ?= cmake
CTEST ?= ctest
BUILD_DIR ?= build
BUILD_TYPE ?= Release
JOBS ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
PREFIX ?= /usr/local
CMAKE_ARGS ?=
SIM ?= native
INPUT ?=
ARGS ?=
COVERAGE_DB ?= coverage.db
COVERAGE_HTML ?=

.PHONY: all help configure build test install clean run sim coverage

all: build

help:
	@printf '%s\n' \
		'DevSil Make targets:' \
		'  make [build]       Configure and build DevSil (default)' \
		'  make configure     Configure the CMake build directory' \
		'  make test          Build and run the CTest suite' \
		'  make install       Build and install DevSil under PREFIX' \
		'  make run INPUT=... Build and run DevSil with ARGS' \
		'  make sim INPUT=... Build and simulate with SIM (default: native)' \
		'  make coverage INPUT=... Run native simulation and write HTML coverage' \
		'  make clean         Remove generated build products' \
		'' \
		'Variables: BUILD_DIR, BUILD_TYPE, JOBS, PREFIX, CMAKE_ARGS, SIM, INPUT, ARGS,' \
		'           COVERAGE_DB (default: coverage.db), COVERAGE_HTML (optional override)'

configure:
	@command -v "$(CMAKE)" >/dev/null 2>&1 || { \
		printf 'CMake not found (command: %s). Install CMake 3.22 or newer and retry.\n' "$(CMAKE)" >&2; \
		exit 127; \
	}
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)" $(CMAKE_ARGS)

build: configure
	$(CMAKE) --build "$(BUILD_DIR)" --parallel "$(JOBS)"

test: build
	@command -v "$(CTEST)" >/dev/null 2>&1 || { \
		printf 'CTest not found (command: %s). Check your CMake installation.\n' "$(CTEST)" >&2; \
		exit 127; \
	}
	$(CTEST) --test-dir "$(BUILD_DIR)" --output-on-failure

install: build
	$(CMAKE) --install "$(BUILD_DIR)" --prefix "$(PREFIX)"

clean:
	@if [ -d "$(BUILD_DIR)" ]; then \
		$(CMAKE) --build "$(BUILD_DIR)" --target clean; \
	else \
		printf 'No build directory at %s; nothing to clean.\n' "$(BUILD_DIR)"; \
	fi

run:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) $(ARGS)

sim:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) --sim "$(SIM)" $(ARGS)

coverage:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) --sim native --coverage --coverage-output "$(COVERAGE_DB)" $(if $(strip $(COVERAGE_HTML)),--coverage-html "$(COVERAGE_HTML)") $(ARGS)
