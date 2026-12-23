# -fno-exceptions and -fno-rtti match how Unreal compiles game modules.
CXX := g++
CXXFLAGS := -std=c++20 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions \
	-fno-rtti -MMD -MP -Igenerator

LIB := $(patsubst %.cpp,build/%.o,$(wildcard generator/*.cpp))
SEED ?= 1
COUNT ?= 12

UNREAL ?= /opt/unreal-engine
PROJECT := $(CURDIR)/unreal/Concrete.uproject
ROOM ?= 1
# Passed on to Unreal's build tool, and to the game.
BUILD_FLAGS ?= -NoUBA
WALK_FLAGS ?= -fullscreen

.PHONY: all test preview unreal assets walk clean
all: build/preview-dream build/run-tests

build/preview-dream: $(LIB) $(patsubst %.cpp,build/%.o,$(wildcard preview/*.cpp))
	$(CXX) $^ -o $@

build/run-tests: $(LIB) $(patsubst %.cpp,build/%.o,$(wildcard tests/*.cpp))
	$(CXX) $^ -pthread -o $@

build/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: build/run-tests
	./build/run-tests

preview: build/preview-dream
	./build/preview-dream $(SEED) $(COUNT) build/dream-$(SEED).html

unreal:
	$(UNREAL)/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh ConcreteEditor Linux \
		Development -project=$(PROJECT) $(BUILD_FLAGS)

# Only needed after a change in unreal/Art; the results are kept in unreal/Content.
assets: unreal
	ONLY=$(ONLY) $(UNREAL)/unreal-editor $(PROJECT) -run=pythonscript -script=$(CURDIR)/unreal/Art/build_assets.py \
		-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities,GeometryScripting \
		-AllowCommandletRendering -RenderOffScreen -unattended -nosplash -stdout

walk: unreal
	$(UNREAL)/unreal-editor $(PROJECT) -game -Dream=$(SEED) -Room=$(ROOM) $(WALK_FLAGS)

clean:
	rm -rf build

-include $(shell find build -name '*.d' 2>/dev/null)

# Zig supplies the C++ standard library for wasm32-wasi.
ZIG ?= $(or $(wildcard web/.tools/ziglang/zig),zig)
WEB_EXPORTS := begin takeExit crossStair stairDepth scene waypoints plans
.PHONY: web web-test
build/dream.wasm: $(wildcard generator/*.hpp generator/*.cpp preview/draw.*pp) web/bridge.cpp Makefile
	@mkdir -p build
	ZIG_GLOBAL_CACHE_DIR=$(CURDIR)/build/zig-cache $(ZIG) c++ -target wasm32-wasi \
		-mexec-model=reactor -std=c++20 -O3 -s -fno-exceptions -fno-rtti \
		-Igenerator -Ipreview $(filter %.cpp,$^) \
		$(foreach symbol,$(WEB_EXPORTS),-Wl,--export=$(symbol)) -o $@

web: build/dream.wasm
	cd web && npm run build

web-test: web build/preview-dream
	cd web && npm test
