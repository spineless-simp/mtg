build/P3.10/hearth: hearth.cpp model.hpp gesture.hpp network.hpp room.hpp overview.hpp match.hpp direct.hpp table_controls.hpp battlelines.hpp priority_controls.hpp play_view.hpp
	mkdir -p build/P3.10
	g++ -std=c++20 -Wall -Wextra -O2 hearth.cpp -o $@ $$(pkg-config --libs --cflags sdl3 sdl3-ttf libcurl jsoncpp) -pthread
test: build/P3.10/hearth
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./playtest --test

.PHONY: provider-build p3
provider-build:
	provider/build
p3: build/P3.10/hearth provider-build
	python3 provider/verify_package.py
