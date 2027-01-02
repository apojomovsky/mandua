SHELL := /bin/sh
IMAGE := mandua-dev:$(shell cat docker/dev.Dockerfile $$(find engine -type f | LC_ALL=C sort) | sha256sum | cut -c1-16)
BUILD_FILES := core/CMakeLists.txt $(wildcard apps/*/CMakeLists.txt)
UID_VALUE := $(shell id -u)
GID_VALUE := $(shell id -g)
# Containers do not see the history of a worktree.
COMMIT = $(shell git show -s --format='%h (%cs)' 2>/dev/null)$(shell git diff --quiet HEAD 2>/dev/null || echo ', modified')
COMMIT_TIME = $(shell git show -s --format=%ct 2>/dev/null)
DOCKER_OPTIONS = --user $(UID_VALUE):$(GID_VALUE) \
	-e HOME=/tmp -e VCPKG_DOWNLOADS=/workspace/.cache/downloads \
	-e VCPKG_DEFAULT_BINARY_CACHE=/workspace/.cache/vcpkg \
	-e MANDUA_COMMIT="$(COMMIT)" -e MANDUA_COMMIT_TIME="$(COMMIT_TIME)" -e CCACHE_DIR=/workspace/.cache/ccache -e CCACHE_MAXSIZE=1G -e CCACHE_COMPILERCHECK=content \
	-v "$(CURDIR):/workspace" -w /workspace
DOCKER_RUN = docker run --rm $(DOCKER_OPTIONS) $(IMAGE)

# The folder that `mandua folder` chose, as the installed program does.
REMEMBERED := $(shell sed -n 's/^notes=//p' "$${XDG_CONFIG_HOME:-$$HOME/.config}/mandua/config" 2>/dev/null)
NOTES ?= $(or $(REMEMBERED),$(HOME)/mandua-notes)
PREFIX ?= $(HOME)/.local
# Connections of the user, for the programs in containers.
STATE_DIR := $(or $(XDG_STATE_HOME),$(HOME)/.local/state)/mandua
KEEP_STATE = -e XDG_STATE_HOME=/state -v "$(STATE_DIR):/state/mandua"
# Folders the desktop app may read files from, mounted read-only.
FILES ?= $(wildcard $(HOME)/Downloads $(HOME)/Pictures)
SERVER_DATA ?= $(HOME)/mandua-server-data
SERVER_IMAGE ?= mandua-server:latest
# Taken from the command line only, as shells may set some of these names.
comma := ,
given = $(if $(filter command%,$(origin $1)),$($1))
SERVER_RUN = SERVER_IMAGE='$(SERVER_IMAGE)' TARGET='$(call given,HOST)' \
	DATA='$(call given,DIR)' ADDRESS='$(call given,ADDRESS)' \
	PORT='$(call given,PORT)' LISTEN='$(call given,LISTEN)' \
	FILE='$(call given,FILE)' NOTES='$(abspath $(NOTES))' \
	CONNECT='make -s sync-setup NOTES="$(abspath $(NOTES))"' sh scripts/server.sh
AGENT_IMAGE ?= mandua-agent:latest
AGENT_RUN = AGENT_IMAGE='$(AGENT_IMAGE)' TARGET='$(call given,HOST)' \
	DIR='$(call given,DIR)' READ_ONLY='$(call given,READ_ONLY)' \
	SETUP='$(call given,SETUP)' YES='$(call given,YES)' sh scripts/agent.sh
SERVER_COMMANDS = $(addprefix server-,install code backup restore uninstall)
# Reaches a server on this machine or the network; prompts need a terminal.
SYNC_RUN = docker run --rm -i $$([ -t 0 ] && echo -t) $(DOCKER_OPTIONS) \
	--network host -v "$(abspath $(NOTES)):/notes" $(KEEP_STATE) \
	-e MANDUA_CODE -e MANDUA_TOKEN -e MANDUA_PASSPHRASE $(IMAGE) .build/mandua /notes sync
# Optimised by default: typing latency in a Debug build is very noticeable.
BUILD_TYPE ?= RelWithDebInfo

# The Android app has an image of its own, made from the other one.
ANDROID_IMAGE := mandua-android:$(shell cat docker/dev.Dockerfile $$(find engine -type f | LC_ALL=C sort) docker/android.Dockerfile | sha256sum | cut -c1-16)
ANDROID_OPTIONS = $(DOCKER_OPTIONS) -v "$(CURDIR)/.build/passwd:/etc/passwd:ro" \
	-e GRADLE_USER_HOME=/workspace/.cache/gradle -e ANDROID_USER_HOME=/workspace/.cache/android \
	-e XDG_RUNTIME_DIR=/tmp -e ANDROID_EMULATOR_HOME=/workspace/.cache/android -e ANDROID_AVD_HOME=/workspace/.cache/android/avd
ANDROID_RUN = docker run --rm --init $(ANDROID_OPTIONS) $(ANDROID_IMAGE)
# The emulator needs the virtualization of the processor.
ANDROID_PHONE = --device /dev/kvm --group-add $$(stat -c %g /dev/kvm)
ANDROID_APK := .build/android/apk/mandua.apk
HAS_ANDROID_IMAGE = docker image inspect $(ANDROID_IMAGE) >/dev/null 2>&1
KTFMT = docker run --rm $(DOCKER_OPTIONS) $(ANDROID_IMAGE) java -jar /opt/ktfmt.jar --kotlinlang-style --quiet
KOTLIN_FILES = find apps -name build -prune -o -type f \( -name "*.kt" -o -name "*.kts" \) -print
WINDOWS_IMAGE := mandua-windows:$(shell cat docker/dev.Dockerfile $$(find engine -type f | LC_ALL=C sort) docker/windows.Dockerfile | sha256sum | cut -c1-16)
GRADLE = $(ANDROID_RUN) sh apps/android/scripts/gradle.sh .build/android

GUI_PANES := $(addprefix gui-panes-,split sidebar drop restore many)
GUI_SMOKE := $(addprefix gui-smoke-,notes vim workbench preview attachments links)
GUI_FOLDERS := $(addprefix gui-folders-,files move group sort)
# Their notes are in memory, so that a busy disk does not delay the tests.
# The programs that the tests of the desktop open; memory-test has others.
PROGRAMS := .build
GUI_RUN = docker run --rm --init --tmpfs /tmp:exec,mode=1777 \
	$(DOCKER_OPTIONS) -e LANG=C.UTF-8 \
	-e NO_AT_BRIDGE=1 -e GTK_CSD=0 $(CHECKING) $(IMAGE) timeout 180 xvfb-run -a -s "-screen 0 1280x800x24"

.PHONY: windows-image windows-trial windows-tests help install uninstall program-test print-image print-images image bootstrap configure build run tui gui mcp-config sync sync-setup server-image server server-test $(SERVER_COMMANDS) agent-image agent-install agent-uninstall agent-test always-on-test install-test gui-test gui-smoke $(GUI_SMOKE) gui-finder gui-history gui-search gui-sync gui-format gui-code gui-diagrams gui-reading gui-pictures gui-scroll gui-spanish gui-export gui-tables gui-tasks gui-task-open gui-places gui-welcome gui-menus gui-buttons gui-title gui-names gui-phone gui-server gui-trash gui-tray gui-login gui-reminders $(GUI_FOLDERS) $(GUI_PANES) sketches sync-test android-image android-native android android-apk android-bundle android-reset android-check android-unit-test android-phone-test android-phone-alone android-phone-reminders android-phone-editor android-phone-connected pictures pictures-desktop pictures-terminal pictures-phone release release-test release-files-test release-publish test coverage memory-test protocol-test lint texts format format-staged format-test tidy docs check clean FORCE
help:
	@printf '%s\n' 'install    Install the program for this user (PREFIX=dir, default ~/.local)' \
	  'uninstall  Remove it, keeping notes and preferences' \
	  'gui        Open the desktop app (NOTES=dir, default the folder of mandua folder; FILES="dirs")' \
	  'tui        Open the terminal app (NOTES=dir)' \
	  'android    Open the Android app in an emulated phone' \
	  'android-apk      Build the Android app to install it on a phone' \
	  'memory-test      Look for mistakes with memory in the unit tests and in some of the desktop' \
	  'protocol-test    Check the model of adding and removing devices, after changing how it works' \
	  'coverage   Measure how much of the core the unit tests run, into .build/site/coverage' \
	  'windows-trial    Build a trial of the desktop app for Windows or Wine' \
	  'android-bundle   Build the Android app for the Play Store' \
	  'android-reset    Forget the emulated phone with its notes' \
	  'android-check    Run every test of the Android app' \
	  'android-image    Build its image if absent, which accepts the licences of the Android SDK' \
	  'release    Build the files that people download, into .build/release' \
	  'release-test     Try them on several distributions, and the app on Android' \
	  'release-publish  Put them on GitHub, asking first' \
	  'pictures   Take the pictures of the documentation again' \
	  'mcp-config Print the MCP client configuration (NOTES=dir, READ_ONLY=1)' \
	  'agent-install    Let agents of a computer use the notes (HOST=you@host, DIR=, READ_ONLY=1, SETUP=1, YES=1)' \
	  'agent-uninstall  Remove that, keeping the notes (HOST=)' \
	  'sync-setup Connect notes to a server by its code (NOTES=dir; or URL=..., ALLOW_HTTP=1)' \
	  'sync       Synchronize notes with their server (NOTES=dir)' \
	  'server     Run a server here for this computer only (SERVER_DATA=dir)' \
	  'server-install   Install or update a server (HOST=you@host, DIR=, ADDRESS=, PORT=, LISTEN=)' \
	  'server-code      Print the connection code of that server (HOST=)' \
	  'server-backup    Bring a copy of its data here (HOST=, FILE=)' \
	  'server-restore   Put a copy back in place (HOST=, FILE=)' \
	  'server-uninstall Remove the server, keeping its data (HOST=)' \
	  'server-image Build the deployable server image' \
	  'server-test  Install, update, restore and remove a throwaway server here' \
	  'program-test Install the program into a throwaway home directory and use it' \
	  'agent-test   The same with what agents use' \
	  'always-on-test   Set up an always-on device as the app does, in a throwaway computer with SSH' \
	  'bootstrap  Install repository hooks and set the author email' \
	  'build      Configure and build incrementally in Docker (BUILD_TYPE=Debug to debug)' \
	  'run        Run the development CLI in Docker (ARGS="...")' \
	  'test       Build and run tests in Docker (TESTS=regex for some)' \
	  'gui-test   Drive the desktop app on a virtual display' \
	  'sketches   Take pictures of the drawings of connecting devices, to look at them' \
	  'sync-test  Drive the server and two devices end to end' \
	  'lint       Check C++ formatting, texts and personal details in Docker' \
	  'format     Reformat C++ and Kotlin sources; the Git hook does it by itself' \
	  'tidy       Run clang-tidy and naming checks in Docker (FILES="regex..." for some)' \
	  'docs       Check public API documentation in Docker' \
	  'check      Run formatting, documentation, tests, tidy and the smoke tests' \
	  'clean      Remove project build output (retains dependency cache)' \
	  'image      Build the development image if absent, removing older ones'

image:
	@docker image inspect $(IMAGE) >/dev/null 2>&1 || { docker build -t $(IMAGE) -f docker/dev.Dockerfile engine && \
	  { sh scripts/old_images.sh mandua-dev | xargs -r docker rmi || true; }; }

# Builds an image with the diagram engine that was compiled apart, as that takes many
# minutes: $(call with_engine,android|windows,image,folder to keep the engine in).
with_engine = engine=$$(sh scripts/engine_image.sh $1 $(IMAGE) $3) && \
	  docker build -t $2 --build-arg BASE=$(IMAGE) --build-arg ENGINE=$(IMAGE) \
	    --build-arg ENGINES="$$engine" - <docker/$1.Dockerfile

# .cache keeps the engine for GitHub, which forgets its images.
android-image: image
	@$(HAS_ANDROID_IMAGE) || { \
	  $(call with_engine,android,$(ANDROID_IMAGE),.cache/engines) && \
	  { sh scripts/old_images.sh mandua-android | xargs -r docker rmi || true; }; }

# Compiles for Windows. Its image is made from the development image.
windows-image: image
	@docker image inspect $(WINDOWS_IMAGE) >/dev/null 2>&1 || { \
	  $(call with_engine,windows,$(WINDOWS_IMAGE)) && \
	  { sh scripts/old_images.sh mandua-windows | xargs -r docker rmi || true; }; }

# A trial of the desktop app for Windows, in .build/windows-trial.
windows-trial: windows-image .build/stage
	docker run --rm $(DOCKER_OPTIONS) $(WINDOWS_IMAGE) sh scripts/windows.sh

# The tests of the core for Windows, in .build/windows-tests/run. They have to run there.
windows-tests: windows-image
	docker run --rm $(DOCKER_OPTIONS) $(WINDOWS_IMAGE) sh scripts/windows.sh tests

bootstrap:
	git config --local core.hooksPath .githooks

configure: .build/build.ninja

.build/build-type: FORCE
	@mkdir -p .build
	@echo '$(BUILD_TYPE)' | cmp -s - $@ || echo '$(BUILD_TYPE)' >$@

.build/build.ninja: .build/build-type Makefile CMakeLists.txt vcpkg.json docker/dev.Dockerfile $(wildcard engine/* engine/reach/* engine/reach/*/*) $(BUILD_FILES) | image
	@mkdir -p .build .cache/downloads .cache/vcpkg
	$(DOCKER_RUN) cmake -S . -B .build -G Ninja \
	  -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
	  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
	  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	@touch $@

# Whoever only installs, or makes the app for Windows, does not wait for the tests. Those that stage.sh takes, with their libraries.
INSTALLED = mandua mandua-tui mandua-gui mandua-pdf mandua-mcp mandua-server mandua-remind
ONLY = $(if $(filter-out install windows-trial,$(MAKECMDGOALS)),,--target $(INSTALLED))

build: configure
	$(DOCKER_RUN) cmake --build .build $(ONLY)

# The app asks the file manager through a proxy that forwards nothing else.
gui: build
	@test -n "$$DISPLAY" || { echo 'make gui needs an X display (DISPLAY is unset).' >&2; exit 1; }
	@mkdir -p "$(NOTES)" "$(STATE_DIR)"
	@auth="$${XAUTHORITY:-$$HOME/.Xauthority}"; \
	  if [ -f "$$auth" ]; then set -- -v "$$auth:/tmp/xauthority:ro" -e XAUTHORITY=/tmp/xauthority; fi; \
	  bus=$$(mktemp -d); trap 'rm -rf -- "$$bus"; kill $$proxy 2>/dev/null || true' EXIT; \
	  if command -v xdg-dbus-proxy >/dev/null && [ -n "$$DBUS_SESSION_BUS_ADDRESS" ]; then \
	    xdg-dbus-proxy "$$DBUS_SESSION_BUS_ADDRESS" "$$bus/socket" --filter \
	      $(addprefix --call=org.freedesktop.FileManager1=org.freedesktop.FileManager1.,\
	      $(addsuffix @/org/freedesktop/FileManager1,ShowItems ShowFolders)) & proxy=$$!; \
	  fi; \
	  set -- "$$@" -v "$$bus:/run/mandua" -e MANDUA_SESSION_BUS=unix:path=/run/mandua/socket \
	    -e MANDUA_HOST_NOTES="$(abspath $(NOTES))" -e MANDUA_HOST_HOME="$(HOME)"; \
	  for dir in $(abspath $(FILES)); do set -- "$$@" -v "$$dir:$$dir:ro"; done; \
	  docker run --rm --init $(DOCKER_OPTIONS) $(KEEP_STATE) "$$@" -v "$(abspath $(NOTES)):/notes" \
	  -e MANDUA_FILES="$(firstword $(abspath $(FILES)))" \
	  -v /tmp/.X11-unix:/tmp/.X11-unix -e DISPLAY --hostname "$$(uname -n)" \
	  --network host \
	  -e LANG=C.UTF-8 -e NO_AT_BRIDGE=1 $(IMAGE) .build/mandua-gui /notes

tui: build
	@mkdir -p "$(NOTES)" "$(STATE_DIR)"
	@set --; for dir in $(abspath $(FILES)); do set -- "$$@" -v "$$dir:$$dir:ro"; done; \
	  docker run --rm --init -it $(DOCKER_OPTIONS) $(KEEP_STATE) "$$@" -v "$(abspath $(NOTES)):/notes" \
	  --network host \
	  -e MANDUA_HOST_NOTES="$(abspath $(NOTES))" -e MANDUA_HOST_HOME="$(HOME)" \
	  -e MANDUA_FILES="$(firstword $(abspath $(FILES)))" \
	  -e TERM -e COLORTERM -e LANG=C.UTF-8 $(IMAGE) .build/mandua-tui /notes

mcp-config: build
	@mkdir -p "$(NOTES)" "$(STATE_DIR)"
	@printf '{\n  "mcpServers": {\n    "mandua": {\n      "command": "%s",\n      "args": ["%s"%s]\n    }\n  }\n}\n' \
	  "$(CURDIR)/scripts/mcp.sh" "$(abspath $(NOTES))" \
	  '$(if $(call given,READ_ONLY),$(comma) "--read-only")'

sync: build
	@mkdir -p "$(NOTES)" "$(STATE_DIR)"
	@$(SYNC_RUN)

sync-setup: build
	@mkdir -p "$(NOTES)" "$(STATE_DIR)"
	@$(SYNC_RUN) setup $(if $(URL),"$(URL)") $(if $(ALLOW_HTTP),--allow-http)

# Replaces the previous image so rebuilding does not fill the disk.
server-image: build
	@mkdir -p .build/server/lib
	$(DOCKER_RUN) sh -c 'for name in mandua-server lib/libmandua.so; do llvm-strip-22 -o .build/server/$$name .build/$${name##*/}; done; cp /opt/reach/lib/libmandua_reach.so .build/server/lib/'
	@old=$$(docker image inspect -f '{{.Id}}' $(SERVER_IMAGE) 2>/dev/null); \
	  docker build -q -t $(SERVER_IMAGE) -f docker/server.Dockerfile .build/server && \
	  new=$$(docker image inspect -f '{{.Id}}' $(SERVER_IMAGE)) && \
	  { [ -z "$$old" ] || [ "$$old" = "$$new" ] || docker rmi "$$old" >/dev/null 2>&1 || true; }

server: server-image
	@mkdir -p "$(SERVER_DATA)"
	@set -- docker run --rm --init --user $(UID_VALUE):$(GID_VALUE) \
	    -v "$(abspath $(SERVER_DATA)):/data"; \
	  { sleep 2; echo "Connection code: $$("$$@" --entrypoint mandua-server \
	    $(SERVER_IMAGE) /data code --address 127.0.0.1)"; } & \
	  "$$@" -p 127.0.0.1:8787:8787 $(SERVER_IMAGE)

server-install: server-image
	@$(SERVER_RUN) install

server-code server-backup server-restore server-uninstall: server-%:
	@$(SERVER_RUN) $*

# Keeps the version that agents of this computer use, which has another name.
agent-image: build
	@mkdir -p .build/agent/lib .build/agent/fonts
	$(DOCKER_RUN) sh -c 'for name in mandua mandua-mcp mandua-pdf lib/libmandua.so lib/libmandua_diagram.so; do llvm-strip-22 -o .build/agent/$$name .build/$${name##*/}; done; cp /opt/merman/lib/libmerman_ffi.so /opt/reach/lib/libmandua_reach.so .build/agent/lib/; cp /opt/fonts/* .build/agent/fonts/'
	@old=$$(docker image inspect -f '{{.Id}}' $(AGENT_IMAGE) 2>/dev/null); \
	  docker build -q -t $(AGENT_IMAGE) -f docker/agent.Dockerfile .build/agent && \
	  new=$$(docker image inspect -f '{{.Id}}' $(AGENT_IMAGE)) && \
	  { [ -z "$$old" ] || [ "$$old" = "$$new" ] || \
	    [ "$$(docker image inspect -f '{{len .RepoTags}}' "$$old" 2>/dev/null)" != 0 ] || \
	    docker rmi "$$old" >/dev/null 2>&1 || true; }

agent-install: agent-image
	@$(AGENT_RUN) install

agent-uninstall:
	@$(AGENT_RUN) uninstall

.build/stage: build FORCE
	$(DOCKER_RUN) sh scripts/stage.sh .build .build/stage

install: .build/stage
	@sh scripts/install.sh install .build/stage "$(PREFIX)"

uninstall:
	@sh scripts/install.sh uninstall "$(PREFIX)"

# Both use Docker on this machine, under names of its own.
server-test: build
	@sh apps/server/tests/server_install.sh

agent-test: build
	@sh apps/mcp/tests/agent_install.sh

# Sets up an always-on device in a container that passes for another computer.
ALWAYS_ON_SYSTEM ?= debian
always-on-test: .build/stage | .build/passwd
	@sh tests/always_on.sh $(IMAGE) $(ALWAYS_ON_SYSTEM)

# Installs into a throwaway home directory and runs there, without Docker.
program-test: .build/stage
	@sh tests/program.sh

install-test: build .build/stage
	@$(MAKE) --no-print-directory -j3 server-test agent-test program-test

run: build
	docker run --rm -i $(DOCKER_OPTIONS) $(IMAGE) .build/mandua $(ARGS)

# In memory, as for the desktop app.
test: build | .build/passwd
	docker run --rm --init --tmpfs /tmp:exec,mode=1777 $(DOCKER_OPTIONS) \
	  -v "$(CURDIR)/.build/passwd:/etc/passwd:ro" $(IMAGE) \
	  ctest --test-dir .build --output-on-failure --no-tests=error -j8 $(if $(TESTS),-R '$(TESTS)')

# With the other compiler: ours has no library for this in the image. Its own build, as it is slower,
# so the tests that measure time are left out. Only our code goes without optimizing: with Debug the
# libraries would too, and making a key of a passphrase takes half a minute then.
coverage: configure | .build/passwd
	$(DOCKER_RUN) cmake -S . -B .build/coverage -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
	  -DCMAKE_C_FLAGS_RELWITHDEBINFO='-O0 -g' -DCMAKE_CXX_FLAGS_RELWITHDEBINFO='-O0 -g' -DMANDUA_GUI=OFF \
	  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_CXX_FLAGS='--coverage -fprofile-update=atomic -w' \
	  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DVCPKG_MANIFEST_INSTALL=OFF \
	  -DVCPKG_INSTALLED_DIR=/workspace/.build/vcpkg_installed \
	  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake
	$(DOCKER_RUN) cmake --build .build/coverage
	$(DOCKER_RUN) find .build/coverage -name '*.gcda' -delete
	docker run --rm --init --tmpfs /tmp:exec,mode=1777 $(DOCKER_OPTIONS) \
	  -v "$(CURDIR)/.build/passwd:/etc/passwd:ro" $(IMAGE) \
	  ctest --test-dir .build/coverage --output-on-failure --no-tests=error -j8 -LE time -E 'is fast$$'
	$(DOCKER_RUN) python3 scripts/coverage.py .build/coverage .build/site/coverage "$(COMMIT)"

# The tests with programs that tell of any mistake with memory, even if nothing seems to fail. GCC
# compiles them, as it brings what that needs. Without the test that limits the memory of the
# program that reminds, and without looking for what is never freed, as GTK keeps a lot. Other
# undefined behaviour is only printed, so a program stops there, for its test to fail. Not `vptr`:
# wxDynamicCast converts a pointer before it asks what it is.
MEMORY := .build/memory
MEMORY_OPTIONS = -e ASAN_OPTIONS=detect_leaks=0:log_path=/workspace/$(MEMORY)/reports/memory \
	  -e UBSAN_OPTIONS=print_stacktrace=1 -e MANDUA_ROUNDS=20
memory-test: configure | .build/passwd
	@rm -rf $(MEMORY)/reports && mkdir -p $(MEMORY)/reports
	$(DOCKER_RUN) cmake -S . -B $(MEMORY) -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
	  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
	  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=undefined -fno-omit-frame-pointer -w' \
	  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DVCPKG_MANIFEST_INSTALL=OFF \
	  -DVCPKG_INSTALLED_DIR=/workspace/.build/vcpkg_installed \
	  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake
	$(DOCKER_RUN) cmake --build $(MEMORY)
	failed=; \
	docker run --rm --init --tmpfs /tmp:exec,mode=1777 $(DOCKER_OPTIONS) $(MEMORY_OPTIONS) \
	  -v "$(CURDIR)/.build/passwd:/etc/passwd:ro" $(IMAGE) \
	  ctest --test-dir $(MEMORY) --output-on-failure --no-tests=error -j8 -LE time \
	  -E 'is fast$$|reminders with no app open' || failed=1; \
	$(MAKE) --no-print-directory -k -j4 PROGRAMS=$(MEMORY) CHECKING='$(MEMORY_OPTIONS)' \
	  $(GUI_SMOKE) $(GUI_FOLDERS) $(GUI_PANES) gui-finder gui-history gui-search gui-sync gui-tables gui-tasks gui-task-open gui-trash || failed=1; \
	for report in $(MEMORY)/reports/*; do [ ! -f "$$report" ] || { cat "$$report"; failed=1; }; done; \
	[ -z "$$failed" ]

# Only by hand, as its image takes long and the protocol seldom changes.
PROTOCOL_IMAGE := mandua-protocol:$(shell sha256sum docker/protocol.Dockerfile | cut -c1-16)
protocol-test:
	@docker image inspect $(PROTOCOL_IMAGE) >/dev/null 2>&1 || \
	  docker build -t $(PROTOCOL_IMAGE) - <docker/protocol.Dockerfile
	docker run --rm --init --network none -v "$(CURDIR):/workspace:ro" -w /workspace \
	  $(PROTOCOL_IMAGE) sh tests/protocol.sh specs/models/devices.pv

lint: image
	sh scripts/privacy.sh files
	$(DOCKER_RUN) sh -c 'find core apps -type f \( -name "*.cc" -o -name "*.h" \) -exec clang-format --dry-run --Werror {} +'
	$(DOCKER_RUN) python3 scripts/texts.py
	@if grep -rnE '\\(brief|param|return|throws)' core apps --include="*.cc" --include="*.h"; then echo 'Use @ for Doxygen commands.' >&2; exit 1; fi

# Puts new texts in the files of translations, and takes out those that nothing shows.
texts: image
	$(DOCKER_RUN) python3 scripts/texts.py --update

# Kotlin too, if the image that has its formatter is there.
format: image
	$(DOCKER_RUN) sh -c 'find core apps -type f \( -name "*.cc" -o -name "*.h" \) -exec clang-format -i {} +'
	@! $(HAS_ANDROID_IMAGE) || $(KOTLIN_FILES) | xargs $(KTFMT)

# Run by the hook, on what is about to be committed.
format-staged: image
	@if $(HAS_ANDROID_IMAGE); then KOTLIN='$(KTFMT)'; else KOTLIN=; fi; export KOTLIN; \
	  CPP='$(DOCKER_RUN) clang-format -i' sh scripts/format.sh

# In a repository of its own.
format-test: image
	$(DOCKER_RUN) sh tests/format.sh

# In a repository of its own.
privacy-test: image
	$(DOCKER_RUN) sh tests/privacy.sh

docs: image
	@mkdir -p .build/docs
	$(DOCKER_RUN) doxygen Doxyfile

# FILES counts only if somebody gives it: what it has by itself is for the desktop app.
tidy: TIDY_FILES = $(if $(filter file,$(origin FILES)),,$(FILES))
# Several with spaces between them are a choice.
tidy: SPACE := $(subst ,, )
tidy: TIDY_PATTERN = $(if $(TIDY_FILES),($(subst $(SPACE),|,$(strip $(TIDY_FILES)))),(core|apps)/)
# Of what the build makes it only reads two headers.
tidy: configure
	@if grep -Eq '"file": "/workspace/$(TIDY_PATTERN)' .build/compile_commands.json; then \
	  $(DOCKER_RUN) sh -c 'cmake --build .build --target mandua_build_info mandua_translations && run-clang-tidy -p .build -quiet "/workspace/$(TIDY_PATTERN)"'; \
	elif git ls-files '*.cc' | grep -Eq '^$(TIDY_PATTERN)'; then \
	  echo 'Not analysed, as Linux does not compile it: $(TIDY_PATTERN)'; \
	else echo 'No source matches $(TIDY_PATTERN)' >&2; exit 1; fi

# Each part has its own container and display, so they run side by side.
gui-test: build
	@rm -rf .build/screenshots
	@$(MAKE) --no-print-directory -j16 $(GUI_SMOKE) gui-finder gui-history gui-search gui-sync gui-format gui-code gui-diagrams gui-reading gui-pictures gui-scroll gui-spanish gui-export gui-tables gui-tasks gui-task-open gui-places gui-welcome gui-menus gui-buttons gui-title gui-names gui-phone gui-server gui-trash gui-tray gui-login gui-reminders $(GUI_FOLDERS) $(GUI_PANES)

# Nothing is checked here, so it is no part of gui-test.
sketches: configure
	$(DOCKER_RUN) cmake --build .build --target mandua_sketches
	@mkdir -p .build/screenshots/sketches
	$(GUI_RUN) .build/mandua_sketches .build/screenshots/sketches

gui-smoke:
	@$(MAKE) --no-print-directory -j6 $(GUI_SMOKE)

$(GUI_SMOKE): gui-smoke-%:
	$(GUI_RUN) sh apps/desktop/tests/gui_smoke.sh $(PROGRAMS)/mandua-gui .build/screenshots $*

gui-finder:
	$(GUI_RUN) sh apps/desktop/tests/gui_finder.sh $(PROGRAMS)/mandua-gui .build/screenshots/finder

gui-history:
	$(GUI_RUN) sh apps/desktop/tests/gui_history.sh $(PROGRAMS)/mandua-gui .build/screenshots/history

gui-search:
	$(GUI_RUN) sh apps/desktop/tests/gui_search.sh $(PROGRAMS)/mandua-gui .build/screenshots/search

gui-sync:
	$(GUI_RUN) sh apps/desktop/tests/gui_sync.sh $(PROGRAMS)/mandua-gui .build/screenshots/sync \
	  $(PROGRAMS)/mandua $(PROGRAMS)/mandua-server

gui-format:
	$(GUI_RUN) sh apps/desktop/tests/gui_format.sh $(PROGRAMS)/mandua-gui .build/screenshots/format

gui-code:
	$(GUI_RUN) sh apps/desktop/tests/gui_code.sh $(PROGRAMS)/mandua-gui .build/screenshots/code

gui-diagrams:
	$(GUI_RUN) sh apps/desktop/tests/gui_diagrams.sh $(PROGRAMS)/mandua-gui .build/screenshots/diagrams

gui-reading:
	$(GUI_RUN) sh apps/desktop/tests/gui_reading.sh $(PROGRAMS)/mandua-gui .build/screenshots/reading

gui-menus:
	$(GUI_RUN) sh apps/desktop/tests/gui_menus.sh $(PROGRAMS)/mandua-gui .build/screenshots/menus

gui-title:
	$(GUI_RUN) sh apps/desktop/tests/gui_title.sh $(PROGRAMS)/mandua-gui .build/screenshots/title

gui-names:
	$(GUI_RUN) sh apps/desktop/tests/gui_names.sh $(PROGRAMS)/mandua-gui .build/screenshots/names

gui-server: .build/stage
	$(GUI_RUN) sh apps/desktop/tests/gui_server.sh .build/stage/mandua-gui .build/screenshots/server $(PROGRAMS)

gui-phone:
	$(GUI_RUN) sh apps/desktop/tests/gui_phone.sh $(PROGRAMS)/mandua-gui .build/screenshots/phone

gui-buttons:
	$(GUI_RUN) sh apps/desktop/tests/gui_buttons.sh $(PROGRAMS)/mandua-gui .build/screenshots/buttons

gui-pictures:
	$(GUI_RUN) sh apps/desktop/tests/gui_pictures.sh $(PROGRAMS)/mandua-gui .build/screenshots/pictures

gui-scroll:
	$(GUI_RUN) sh apps/desktop/tests/gui_scroll.sh $(PROGRAMS)/mandua-gui .build/screenshots/scroll

gui-export:
	$(GUI_RUN) sh apps/desktop/tests/gui_export.sh $(PROGRAMS)/mandua-gui .build/screenshots/export

gui-tables:
	$(GUI_RUN) sh apps/desktop/tests/gui_tables.sh $(PROGRAMS)/mandua-gui .build/screenshots/tables

gui-tasks:
	$(GUI_RUN) sh apps/desktop/tests/gui_tasks.sh $(PROGRAMS)/mandua-gui .build/screenshots/tasks

gui-task-open:
	$(GUI_RUN) sh apps/desktop/tests/gui_task_open.sh $(PROGRAMS)/mandua-gui .build/screenshots/task-open

gui-places:
	$(GUI_RUN) sh apps/desktop/tests/gui_places.sh $(PROGRAMS)/mandua-gui .build/screenshots/places

gui-trash:
	$(GUI_RUN) sh apps/desktop/tests/gui_trash.sh $(PROGRAMS)/mandua-gui .build/screenshots/trash

gui-welcome:
	$(GUI_RUN) sh apps/desktop/tests/gui_welcome.sh $(PROGRAMS)/mandua-gui .build/screenshots/welcome

gui-spanish:
	$(GUI_RUN) sh apps/desktop/tests/gui_spanish.sh $(PROGRAMS)/mandua-gui .build/screenshots/spanish

# A message bus only starts for a user with a name.
gui-tray gui-login gui-reminders $(GUI_FOLDERS): DOCKER_OPTIONS += -v "$(CURDIR)/.build/passwd:/etc/passwd:ro"
gui-reminders: | .build/passwd
	$(GUI_RUN) dbus-run-session -- sh apps/desktop/tests/gui_reminders.sh $(PROGRAMS)/mandua-gui .build/screenshots/reminders

gui-tray: | .build/passwd
	$(GUI_RUN) dbus-run-session -- sh apps/desktop/tests/gui_tray.sh $(PROGRAMS)/mandua-gui .build/screenshots/tray \
	  $(PROGRAMS)/mandua $(PROGRAMS)/mandua-server

gui-login: | .build/passwd
	$(GUI_RUN) dbus-run-session -- sh apps/desktop/tests/gui_login.sh $(PROGRAMS)/mandua-gui .build/screenshots/login

$(GUI_FOLDERS): gui-folders-%: | .build/passwd
	$(GUI_RUN) sh apps/desktop/tests/gui_folders.sh $(PROGRAMS)/mandua-gui .build/screenshots/folders \
	  $(PROGRAMS)/mandua $(PROGRAMS)/mandua-server $*

.build/passwd:
	@mkdir -p .build
	@echo "user:x:$(UID_VALUE):$(GID_VALUE)::/tmp:/bin/sh" >$@

$(GUI_PANES): gui-panes-%:
	$(GUI_RUN) sh apps/desktop/tests/gui_panes.sh $(PROGRAMS)/mandua-gui .build/screenshots/panes $*

sync-test: build
	$(DOCKER_RUN) sh tests/sync_smoke.sh .build/mandua .build/mandua-server

android-native: android-image | .build/passwd
	@mkdir -p .build/android .cache/downloads .cache/vcpkg .cache/gradle .cache/android/avd
	$(ANDROID_RUN) sh apps/android/scripts/native.sh .build/android

# Signed with a key of this computer, in .cache/android: only an app with the same one can
# replace it on a phone without losing its notes.
android-apk: android-native
	$(GRADLE) apk
	@echo 'The app is in $(ANDROID_APK)'

# What the Play Store takes, which makes from it a file for each kind of phone.
android-bundle: android-native
	$(GRADLE) bundle
	@echo 'The bundle is in .build/android/apk/mandua.aab'

android: android-apk
	@test -n "$$DISPLAY" || { echo 'make android needs an X display (DISPLAY is unset).' >&2; exit 1; }
	@test -w /dev/kvm || { echo 'The emulator needs /dev/kvm, and this user cannot use it.' >&2; exit 1; }
	@auth="$${XAUTHORITY:-$$HOME/.Xauthority}"; \
	  if [ -f "$$auth" ]; then set -- -v "$$auth:/tmp/xauthority:ro" -e XAUTHORITY=/tmp/xauthority; fi; \
	  if [ -e /dev/dri/renderD128 ]; then \
	    set -- "$$@" --device /dev/dri --group-add $$(stat -c %g /dev/dri/renderD128); fi; \
	  docker run --rm --init $(ANDROID_OPTIONS) $(ANDROID_PHONE) "$$@" \
	    -v /tmp/.X11-unix:/tmp/.X11-unix -e DISPLAY --hostname "$$(uname -n)" --network host \
	    $(ANDROID_IMAGE) sh apps/android/scripts/open.sh .build/android/apk/mandua-emulator.apk

android-reset:
	@[ ! -e .cache/android/avd/mine.running ] || flock -n .cache/android/avd/mine.running true || \
	  { echo 'Close the emulated phone first.' >&2; exit 1; }
	rm -rf -- .cache/android/avd/mine.avd .cache/android/avd/mine.ini

RELEASE_IMAGE := mandua-release:$(shell sha256sum docker/release.Dockerfile | cut -c1-16)
VERSION := $(shell awk '/^project/ { print $$3 }' CMakeLists.txt)

# What people download. With KEY=temporary it needs no key of the Android app, for GitHub, which
# signs it later. With INSTALLER=<file> it does not make that of Windows.
INSTALLER ?=
release:
	@[ -z "$$(git status --porcelain)" ] || { echo 'Commit the changes first: the files say which commit they are.' >&2; exit 1; }
	@[ -f .cache/android/key.p12 ] || [ "$(KEY)" = temporary ] || { echo 'The key of the Android app is not here, .cache/android/key.p12: nobody could update it.' >&2; exit 1; }
	@$(MAKE) --no-print-directory .build/stage android-apk $(if $(INSTALLER),,windows-trial)
	@docker image inspect $(RELEASE_IMAGE) >/dev/null 2>&1 || \
	  docker build -t $(RELEASE_IMAGE) - <docker/release.Dockerfile
	docker run --rm $(DOCKER_OPTIONS) $(RELEASE_IMAGE) sh scripts/release.sh .build/stage \
	  $(ANDROID_APK) $(VERSION) "$$(git log -1 --format=%ct)" .build/release \
	  $(or $(INSTALLER),.build/windows-trial/mandua-windows-x86_64.exe)
	@git rev-parse HEAD >.build/release/commit
	@ls -lh .build/release

# The Android app is the one that android-check tries, so that has to be of this commit too.
release-test: release-files-test
	@$(MAKE) --no-print-directory android-check
	@cp .build/release/commit .build/release/tested

release-files-test: android-image
	@sh tests/release.sh $(VERSION) $(IMAGE) $(ANDROID_IMAGE)

# The pictures of the documentation, when the apps look different.
pictures: .build/stage android-apk
	@docker image inspect $(RELEASE_IMAGE) >/dev/null 2>&1 || \
	  docker build -t $(RELEASE_IMAGE) - <docker/release.Dockerfile
	@$(MAKE) --no-print-directory -j3 pictures-desktop pictures-terminal pictures-phone

pictures-desktop: PICTURES_RUN = --tmpfs /tmp:exec,mode=1777 $(DOCKER_OPTIONS) $(IMAGE) \
	  xvfb-run -a -s "-screen 0 2560x1600x24"
pictures-terminal: PICTURES_RUN = --tmpfs /tmp:exec,mode=1777 $(DOCKER_OPTIONS) $(RELEASE_IMAGE) \
	  xvfb-run -a -s "-screen 0 2560x1600x24"
pictures-phone: PICTURES_RUN = $(ANDROID_OPTIONS) $(ANDROID_PHONE) $(ANDROID_IMAGE)
pictures-desktop pictures-terminal pictures-phone: pictures-%:
	docker run --rm --init $(PICTURES_RUN) timeout 120 sh scripts/pictures.sh $* .build/stage docs/pictures/notes \
	  docs/pictures .build/android/apk/mandua-emulator.apk

release-publish:
	@sh scripts/publish.sh $(VERSION)

# One after the other, as both build with Gradle.
android-check: android-unit-test
	@$(MAKE) --no-print-directory android-phone-test

android-unit-test: android-native
	@$(KOTLIN_FILES) | xargs $(KTFMT) --dry-run --set-exit-if-changed || { echo "Run make format." >&2; exit 1; }
	$(GRADLE) test

# How many phones at a time.
PHONES ?= 3
android-phone-test: build android-native
	@test -w /dev/kvm || { echo 'The emulator needs /dev/kvm, and this user cannot use it.' >&2; exit 1; }
	$(GRADLE) phone
	@rm -rf .build/screenshots/android
	@$(MAKE) --no-print-directory -j$(PHONES) android-phone-alone android-phone-reminders android-phone-connected

# Each has its own phone.
android-phone-alone android-phone-reminders android-phone-editor android-phone-connected: android-phone-%:
	docker run --rm --init $(ANDROID_OPTIONS) $(ANDROID_PHONE) $(ANDROID_IMAGE) \
	  sh apps/android/scripts/on_phone.sh $* .build/android .build .build/screenshots/android

# The linter goes last: it heats the processor for minutes, which then slows down
# too much for the desktop tests, as those depend on time.
check: lint docs privacy-test format-test test gui-test sync-test install-test tidy

clean:
	rm -rf -- .build

print-image:
	@echo $(IMAGE)

print-images:
	@printf '%s\n' $(IMAGE) $(ANDROID_IMAGE) $(WINDOWS_IMAGE)
