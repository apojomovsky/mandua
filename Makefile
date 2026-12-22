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

.PHONY: help image bootstrap configure build run tui test lint format tidy docs check clean
help:
	@printf '%s\n' 'tui        Open the terminal app (NOTES=dir, default ~/mandua-notes)' \
	  'bootstrap  Install repository hooks and set the author email' \
	  'build      Configure and build incrementally in Docker' \
	  'run        Run the development CLI in Docker (ARGS="...")' \
	  'test       Build and run tests in Docker' \
	  'lint       Check C++ formatting in Docker' \
	  'format     Reformat C++ sources' \
	  'tidy       Run clang-tidy and naming checks in Docker' \
	  'docs       Check public API documentation in Docker' \
	  'check      Run formatting, documentation and tests' \
	  'clean      Remove project build output (retains dependency cache)' \
	  'image      Build the development image if absent'

image:
	@docker image inspect $(IMAGE) >/dev/null 2>&1 || docker build -t $(IMAGE) .

bootstrap:
	git config --local user.email apojomovsky@gmail.com
	git config --local core.hooksPath .githooks

configure: .build/build.ninja

.build/build.ninja: CMakeLists.txt vcpkg.json Dockerfile | image
	@mkdir -p .build .cache/downloads .cache/vcpkg
	$(DOCKER_RUN) cmake -S . -B .build -G Ninja \
	  -DCMAKE_BUILD_TYPE=Debug \
	  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
	  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	@touch $@

build: configure
	$(DOCKER_RUN) cmake --build .build

tui: build
	@mkdir -p "$(NOTES)"
	@docker run --rm -it $(DOCKER_OPTIONS) -v "$(abspath $(NOTES)):/notes" \
	  -e TERM -e COLORTERM -e LANG=C.UTF-8 $(IMAGE) .build/mandua-tui /notes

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

check: lint docs test tidy

clean:
	rm -rf -- .build
