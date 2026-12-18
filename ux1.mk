CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -pthread
build/UX1/hearth: ux/practice.cpp ux/render.hpp ux/control.hpp ux/images.hpp model.hpp gesture.hpp card_audio.hpp
	mkdir -p build/UX1
	$(CXX) $(CXXFLAGS) $< -o $@ $$(pkg-config --libs --cflags sdl3 sdl3-ttf glew libturbojpeg)
.PHONY: check
check: build/UX1/hearth
	python3 -B ux/check_assets.py
	$(CXX) $(CXXFLAGS) ux/control_test.cpp -o build/UX1/control_test $$(pkg-config --libs --cflags sdl3)
	build/UX1/control_test
	$(CXX) $(CXXFLAGS) tests/card_audio.cpp -o build/UX1/audio_test $$(pkg-config --libs --cflags sdl3)
	build/UX1/audio_test
