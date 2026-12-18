CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -pthread
build/UX2/hearth: ux/multi.cpp ux/anim.hpp ux/render.hpp ux/control.hpp ux/images.hpp ux/seat.hpp ux/layout.hpp model.hpp gesture.hpp card_audio.hpp network.hpp
	mkdir -p build/UX2
	$(CXX) $(CXXFLAGS) $< -o $@ $$(pkg-config --libs --cflags sdl3 sdl3-ttf glew libturbojpeg libcurl jsoncpp)
.PHONY: check
check: build/UX2/hearth
	$(CXX) $(CXXFLAGS) ux/layout_test.cpp -o build/UX2/layout_test
	build/UX2/layout_test
	python3 -B ux/test_atlas.py

.PHONY: integration
integration: check
	$(CXX) $(CXXFLAGS) tests/ux2_controls.cpp -o build/UX2/controls $$(pkg-config --libs --cflags sdl3 sdl3-ttf glew libturbojpeg libcurl jsoncpp)
	python3 -B ux/stress.py | build/UX2/controls
	python3 -B tests/test_seat.py
	PYTHONPATH=league python3 -B tests/test_seat_counts.py
	PYTHONPATH=league python3 -B tests/test_ux2_finish.py
	python3 -B tests/ux2_input.py
