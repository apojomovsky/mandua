SHELL := /bin/sh
IMAGE := mandua-dev:$(shell sha256sum Dockerfile | cut -c1-16)
UID_VALUE := $(shell id -u)
GID_VALUE := $(shell id -g)
DOCKER_OPTIONS = --user $(UID_VALUE):$(GID_VALUE) \
	-e HOME=/tmp -e VCPKG_DOWNLOADS=/workspace/.cache/downloads \
	-e VCPKG_DEFAULT_BINARY_CACHE=/workspace/.cache/vcpkg \
	-v "$(CURDIR):/workspace" -w /workspace
DOCKER_RUN = docker run --rm $(DOCKER_OPTIONS) $(IMAGE)

NOTES ?= $(HOME)/mandua-notes
# Optimised by default: typing latency in a Debug build is very noticeable.
BUILD_TYPE ?= RelWithDebInfo

.PHONY: help image bootstrap configure build run tui gui mcp-config gui-test test lint format tidy docs check clean FORCE
help:
	@printf '%s\n' 'gui        Open the desktop app (NOTES=dir, default ~/mandua-notes)' \
	  'tui        Open the terminal app (NOTES=dir, default ~/mandua-notes)' \
	  'mcp-config Print the MCP client configuration (NOTES=dir)' \
	  'bootstrap  Install repository hooks and set the author email' \
	  'build      Configure and build incrementally in Docker (BUILD_TYPE=Debug to debug)' \
	  'run        Run the development CLI in Docker (ARGS="...")' \
	  'test       Build and run tests in Docker' \
	  'gui-test   Drive the desktop app on a virtual display' \
	  'lint       Check C++ formatting in Docker' \
	  'format     Reformat C++ sources' \
	  'tidy       Run clang-tidy and naming checks in Docker' \
	  'docs       Check public API documentation in Docker' \
	  'check      Run formatting, documentation, tests, tidy and the GUI test' \
	  'clean      Remove project build output (retains dependency cache)' \
	  'image      Build the development image if absent, removing older ones'

image:
	@docker image inspect $(IMAGE) >/dev/null 2>&1 || { docker build -t $(IMAGE) . && \
	  { docker images mandua-dev --format '{{.Repository}}:{{.Tag}}' | \
	  grep -vx '$(IMAGE)' | xargs -r docker rmi || true; }; }

bootstrap:
	git config --local user.email apojomovsky@gmail.com
	git config --local core.hooksPath .githooks

configure: .build/build.ninja

.build/build-type: FORCE
	@mkdir -p .build
	@echo '$(BUILD_TYPE)' | cmp -s - $@ || echo '$(BUILD_TYPE)' >$@

.build/build.ninja: .build/build-type Makefile CMakeLists.txt vcpkg.json Dockerfile | image
	@mkdir -p .build .cache/downloads .cache/vcpkg
	$(DOCKER_RUN) cmake -S . -B .build -G Ninja \
	  -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
	  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	@touch $@

build: configure
	$(DOCKER_RUN) cmake --build .build

gui: build
	@test -n "$$DISPLAY" || { echo 'make gui needs an X display (DISPLAY is unset).' >&2; exit 1; }
	@mkdir -p "$(NOTES)"
	@auth="$${XAUTHORITY:-$$HOME/.Xauthority}"; \
	  if [ -f "$$auth" ]; then set -- -v "$$auth:/tmp/xauthority:ro" -e XAUTHORITY=/tmp/xauthority; fi; \
	  docker run --rm --init $(DOCKER_OPTIONS) "$$@" -v "$(abspath $(NOTES)):/notes" \
	  -v /tmp/.X11-unix:/tmp/.X11-unix -e DISPLAY --hostname "$$(uname -n)" --network none \
	  -e LANG=C.UTF-8 -e NO_AT_BRIDGE=1 $(IMAGE) .build/mandua-gui /notes

tui: build
	@mkdir -p "$(NOTES)"
	@docker run --rm -it $(DOCKER_OPTIONS) -v "$(abspath $(NOTES)):/notes" \
	  -e TERM -e COLORTERM -e LANG=C.UTF-8 $(IMAGE) .build/mandua-tui /notes

mcp-config: build
	@mkdir -p "$(NOTES)"
	@printf '{\n  "mcpServers": {\n    "mandua": {\n      "command": "%s",\n      "args": ["%s"]\n    }\n  }\n}\n' \
	  "$(CURDIR)/scripts/mcp.sh" "$(abspath $(NOTES))"

run: build
	docker run --rm -i $(DOCKER_OPTIONS) $(IMAGE) .build/mandua $(ARGS)

test: build
	$(DOCKER_RUN) ctest --test-dir .build --output-on-failure

lint: image
	$(DOCKER_RUN) sh -c 'find include src tests -type f \( -name "*.cc" -o -name "*.h" \) -exec clang-format --dry-run --Werror {} +'
	@if grep -rnE '\\(brief|param|return|throws)' include src tests; then echo 'Use @ for Doxygen commands.' >&2; exit 1; fi

format: image
	$(DOCKER_RUN) sh -c 'find include src tests -type f \( -name "*.cc" -o -name "*.h" \) -exec clang-format -i {} +'

docs: image
	@mkdir -p .build/docs
	$(DOCKER_RUN) doxygen Doxyfile

tidy: build
	$(DOCKER_RUN) sh -c 'run-clang-tidy -p .build -quiet "/workspace/(src|tests)/"'

gui-test: build
	@rm -rf .build/screenshots
	docker run --rm --init $(DOCKER_OPTIONS) -e LANG=C.UTF-8 -e NO_AT_BRIDGE=1 $(IMAGE) \
	  timeout 120 xvfb-run -a -s "-screen 0 1280x800x24" \
	  sh tests/gui_smoke.sh .build/mandua-gui .build/screenshots

check: lint docs test tidy gui-test

clean:
	rm -rf -- .build
