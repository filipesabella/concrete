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
