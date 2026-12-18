// g++ -std=c++20 tests/card_audio.cpp $(pkg-config --cflags --libs sdl3) -o /tmp/card_audio && /tmp/card_audio
#include "../card_audio.hpp"
#include <cassert>
#include <cstdio>

int main() {
  using namespace CardAudio;
  SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
  assert(init());
  assert(init());
  assert(SDL_PauseAudioDevice(detail::device));
  play(Cue::Draw, 0);
  for (auto v : detail::voices)
    assert(SDL_GetAudioStreamQueued(v) == 0);
  for (int i = 0; i < 300; ++i)
    for (auto cue : {Cue::Pickup, Cue::Place, Cue::Tap, Cue::Untap, Cue::Draw,
                     Cue::Deal, Cue::Shuffle})
      play(cue, 2);
  for (auto v : detail::voices) {
    int bytes = SDL_GetAudioStreamQueued(v);
    assert(bytes > 0 && bytes <= 660 * 96);
  }
  mute();
  for (auto v : detail::voices)
    assert(SDL_GetAudioStreamQueued(v) == 0);
  assert(SDL_ResumeAudioDevice(detail::device));
  play(Cue::Pickup, 1);
  SDL_Delay(350);
  for (auto v : detail::voices)
    assert(SDL_GetAudioStreamQueued(v) == 0);
  shutdown();
  play(Cue::Tap, 2);
  assert(init());
  shutdown();
  SDL_Quit();
  puts("PASS card samples, mute, 2100 rapid cues, bounded voices, playback and restart");
}
