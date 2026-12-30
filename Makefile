# DevSil's user-facing build and simulation shortcuts.
# Run `make help` for a short command summary; see README.md for examples.
.DEFAULT_GOAL := all

# Tool commands are overridable for custom installations and CI environments.
CMAKE ?= cmake
CTEST ?= ctest

# Build configuration. Use a separate BUILD_DIR to keep multiple configs.
BUILD_DIR ?= build
BUILD_TYPE ?= Release
JOBS ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

# Install destination and extra CMake configure options.
PREFIX ?= /usr/local
CMAKE_ARGS ?=

# Simulation inputs. INCDIRS is a space-separated list of include directories;
# directory names containing spaces are not supported by this convenience list.
SIM ?= native
INPUT ?=
ARGS ?=

# Coverage output paths. Leave COVERAGE_HTML empty to use the HTML path DevSil
# derives from COVERAGE_DB by replacing its extension with .html.
INCDIRS ?=
COVERAGE_DB ?= coverage.db
COVERAGE_HTML ?=
AXI3_DURATION ?= 400
MIN_FUNCTIONAL_COVERAGE ?= 0

# Reusable CLI arguments assembled from the include and coverage settings above.
INCLUDE_FLAGS = $(foreach dir,$(INCDIRS),-I "$(dir)")
COVERAGE_FLAGS = --sim native --coverage --coverage-output "$(COVERAGE_DB)" \
	$(if $(strip $(COVERAGE_HTML)),--coverage-html "$(COVERAGE_HTML)")

# Tell make these are actions, not files to create.
.PHONY: all help configure build test install clean run sim coverage axi3-sanity

# Default action: configure and build the project.
all: build

# Print available targets and commonly changed variables.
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
		'  make axi3-sanity   Run the AXI3 VIP sanity example and reports' \
		'  make clean         Remove generated build products' \
		'' \
		'Variables: BUILD_DIR, BUILD_TYPE, JOBS, PREFIX, CMAKE_ARGS, SIM, INPUT, INCDIRS, ARGS,' \
		'           COVERAGE_DB (default: coverage.db), COVERAGE_HTML (optional override),' \
		'           AXI3_DURATION (default: 400), MIN_FUNCTIONAL_COVERAGE (default: 0)'

# Configure CMake and report clearly when the required tool is missing.
configure:
	@command -v "$(CMAKE)" >/dev/null 2>&1 || { \
		printf 'CMake not found (command: %s). Install CMake 3.22 or newer and retry.\n' "$(CMAKE)" >&2; \
		exit 127; \
	}
	$(CMAKE) -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)" $(CMAKE_ARGS)

# Build the configured tree using the requested parallel job count.
build: configure
	$(CMAKE) --build "$(BUILD_DIR)" --parallel "$(JOBS)"

# Build and execute every test registered with CTest.
test: build
	@command -v "$(CTEST)" >/dev/null 2>&1 || { \
		printf 'CTest not found (command: %s). Check your CMake installation.\n' "$(CTEST)" >&2; \
		exit 127; \
	}
	$(CTEST) --test-dir "$(BUILD_DIR)" --output-on-failure

# Install the built program and supporting files under PREFIX.
install: build
	$(CMAKE) --install "$(BUILD_DIR)" --prefix "$(PREFIX)"

# Remove compiled products but keep the CMake configuration and user files.
clean:
	@if [ -d "$(BUILD_DIR)" ]; then \
		$(CMAKE) --build "$(BUILD_DIR)" --target clean; \
	else \
		printf 'No build directory at %s; nothing to clean.\n' "$(BUILD_DIR)"; \
	fi

# Build, then run DevSil's analysis mode on INPUT.
run:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) $(INCLUDE_FLAGS) $(ARGS)

# Build, then simulate INPUT with the selected SIM backend.
sim:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) $(INCLUDE_FLAGS) --sim "$(SIM)" $(ARGS)

# Run native simulation with coverage collection and generate an offline report.
# Use ARGS for simulator flags; set COVERAGE_HTML to override the default report path.
coverage:
	@test -n "$(INPUT)" || { printf 'Set INPUT to one or more RTL source files.\n' >&2; exit 2; }
	+$(MAKE) build
	"$(BUILD_DIR)/src/DevSil" $(INPUT) $(INCLUDE_FLAGS) $(COVERAGE_FLAGS) $(ARGS)

# Build DevSil, then run the complete AXI3 protocol VIP sanity environment.
axi3-sanity: build
	+$(MAKE) -C example/sanity_checks test \
		DEV_SIL=../../$(BUILD_DIR)/src/DevSil \
		DURATION="$(AXI3_DURATION)" \
		MIN_FUNCTIONAL_COVERAGE="$(MIN_FUNCTIONAL_COVERAGE)"
