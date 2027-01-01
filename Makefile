CXX := xcrun clang++
CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -fobjc-arc -ffast-math
FRAMEWORKS := -framework Metal -framework Foundation -framework Accelerate
BUILD := build
.PHONY: all
all: $(BUILD)/midnight $(BUILD)/film.metallib

$(BUILD):
	mkdir -p $@

$(BUILD)/midnight: src/Main.mm $(wildcard src/*.h src/*.hpp) | $(BUILD)
	$(CXX) $(CXXFLAGS) $< $(FRAMEWORKS) -o $@

$(BUILD)/film.metallib: shaders/Film.metal $(wildcard shaders/*.h src/*.h) | $(BUILD)
	xcrun -sdk macosx metal -std=metal3.1 -O3 -c $< -o $(BUILD)/film.air
	xcrun -sdk macosx metallib $(BUILD)/film.air -o $@
