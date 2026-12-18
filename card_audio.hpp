#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <string>

// Main-thread controls. SDL mixes three overlapping gestures and a dedicated
// deal/shuffle voice. Playback never schedules work on the game timeline.
namespace CardAudio {
enum class Cue { Pickup, Place, Draw, Tap, Untap, Shuffle, Deal };

namespace detail {
struct Sample {
  const char *name;
  Uint8 *data = nullptr;
  Uint32 bytes = 0;
};
inline Sample samples[] = {
    {"slide-1"}, {"slide-2"}, {"place-1"}, {"place-2"},
    {"slide-7"}, {"slide-8"}, {"shove-3"}, {"shove-4"},
    {"slide-5"}, {"slide-6"}, {"shuffle"}, {"fan-1"}};
struct Bank {
  unsigned first, count;
  float gain;
  unsigned next = 0;
};
inline Bank banks[] = {{0, 2, .092f}, {2, 2, .145f}, {4, 2, .109f},
                       {6, 2, .118f}, {8, 2, .114f}, {10, 1, .085f},
                       {11, 1, .078f}};
inline SDL_AudioDeviceID device{};
inline std::array<SDL_AudioStream *, 4> voices{};
inline unsigned nextVoice = 0;
} // namespace detail

inline void shutdown() {
  using namespace detail;
  for (auto &v : voices) {
    if (v)
      SDL_DestroyAudioStream(v);
    v = nullptr;
  }
  if (device)
    SDL_CloseAudioDevice(device);
  device = 0;
  for (auto &s : samples) {
    SDL_free(s.data);
    s.data = nullptr;
    s.bytes = 0;
  }
}

inline bool init() {
  using namespace detail;
  if (device)
    return true;
  if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO))
    return false;
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, 48000};
  for (auto &s : samples) {
    auto path = std::string("assets/audio/card-") + s.name + ".wav";
    SDL_AudioSpec fmt{};
    if (!SDL_LoadWAV(path.c_str(), &fmt, &s.data, &s.bytes) || !s.bytes ||
        fmt.format != spec.format || fmt.freq != spec.freq ||
        fmt.channels != spec.channels) {
      SDL_Log("Card audio unavailable at %s", path.c_str());
      shutdown();
      return false;
    }
  }
  device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
  if (!device) {
    shutdown();
    return false;
  }
  for (auto &v : voices) {
    v = SDL_CreateAudioStream(&spec, &spec);
    if (!v || !SDL_BindAudioStream(device, v)) {
      shutdown();
      return false;
    }
  }
  return true;
}

inline void mute() {
  for (auto v : detail::voices)
    if (v)
      SDL_ClearAudioStream(v);
}

inline void play(Cue cue, int volume) {
  using namespace detail;
  if (!device || volume <= 0)
    return;
  auto &bank = banks[static_cast<unsigned>(cue)];
  const auto &sample = samples[bank.first + (bank.next++ % bank.count)];
  auto v = voices[cue == Cue::Deal || cue == Cue::Shuffle ? 3 : nextVoice++ % 3];
  // Steal the oldest voice instead of building a queue during rapid actions.
  SDL_ClearAudioStream(v);
  SDL_SetAudioStreamGain(v, bank.gain * (volume == 1 ? 1.f : 1.75f));
  SDL_SetAudioStreamFrequencyRatio(v, 1.f + .009f * (int(bank.next % 5) - 2));
  SDL_PutAudioStreamData(v, sample.data, int(sample.bytes));
  SDL_FlushAudioStream(v);
}
} // namespace CardAudio
