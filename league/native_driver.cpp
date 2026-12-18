#define HEARTH_TEST_TRANSPORT
// Separate test binary. Never expose the test control pipe in the client.
#define main practice_main
#include "../hearth.cpp"
#undef main
int main() {
  J config;
  string raw;
  getline(cin, raw);
  istringstream input(raw);
  input >> config;
  online = true;
  loadOptions(config);
  audioFocus = true;
  server.start(config);
  assert(SDL_Init(SDL_INIT_VIDEO) && TTF_Init());
  assert(SDL_CreateWindowAndRenderer("Native seat test", 1600, 800,
                                     SDL_WINDOW_HIDDEN, &w, &r));
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 48000};
  audio = SDL_CreateAudioStream(&spec, &spec);
  assert(audio);
  assets();
  while (getline(cin, raw)) {
    istringstream line(raw);
    string op;
    line >> op;
    if (op == "scale") {
      int width;
      line >> width;
      assert(SDL_SetWindowSize(w, width, width / 2));
      SDL_SyncWindow(w);
      SDL_PumpEvents();
      assert(SDL_SetRenderLogicalPresentation(
          r, 1600, 800, SDL_LOGICAL_PRESENTATION_LETTERBOX));
    }
    syncRoom();
    layout(1);
    render();
    if (op == "tapCheck") {
      bool found = false;
      for (const auto &t : Match::targets)
        if (!t.object.isNull() && t.object["tapped"].asBool()) {
          assert(t.h > t.w && abs(t.angle - 90) < .01);
          mx = t.x + t.w / 2 + t.h / 2 - 3;
          my = t.y + t.h / 2;
          assert(t.contains());
          mx = t.x + t.w / 2;
          my = t.y + t.h - 3;
          assert(!t.contains());
          found = true;
        }
      assert(found);
      assert(Match::decisionText().find('[') == string::npos);
      for (int i = 0; i < int(Match::prompt()["options"].size()); i++)
        assert(Match::choiceText(i).find("  · ") == string::npos);
    }
    if (op == "previewDisconnect") {
      int saved = Match::renderedRevision;
      Match::renderedRevision = -1;
      Match::key('1');
      assert(Match::sent != Match::revision());
      Match::renderedRevision = saved;
      mx = 65;
      my = 690;
      Match::click(true);
      assert(!Match::preview.isNull());
      Match::command(-1);
      syncRoom();
      assert(!ready && Match::preview.isNull());
    }
    if (op == "blur")
      audioFocus = false;
    if (op == "focus")
      audioFocus = true;
    if (op == "reload") {
      autoWide = chimes = true;
      loadOptions(config);
    }
    if (op == "key" || op == "repeat") {
      char k;
      line >> k;
      SDL_Event e{};
      e.type = SDL_EVENT_KEY_DOWN;
      e.key.key = k == '_' ? SDLK_SPACE : k;
      e.key.repeat = op == "repeat";
      event(e);
    }
    if (op == "click" || op == "drag" || op == "middle") {
      int x, y;
      line >> x >> y;
      SDL_Event e{};
      e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      e.button.button = op == "middle" ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
      e.button.x = x;
      e.button.y = y;
      event(e);
      if (op == "drag") {
        line >> x >> y;
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = x;
        e.motion.y = y;
        event(e);
        layout(.015f);
      }
      e = {};
      e.type = SDL_EVENT_MOUSE_BUTTON_UP;
      e.button.button = op == "middle" ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
      e.button.x = x;
      e.button.y = y;
      event(e);
    }
    if (op == "twice") {
      action('+');
      action('+');
    }
    if (op == "capture") {
      string path;
      line >> path;
      auto surface = SDL_RenderReadPixels(r, nullptr);
      assert(surface && SDL_SavePNG(surface, path.c_str()));
      SDL_DestroySurface(surface);
    }
    J state;
    state["scale"] = pixelScale;
    state["wide"] = wide;
    state["auto"] = autoWide;
    state["chimes"] = chimes;
    state["ping"] = pingStart[0] != 0;
    state["soundBytes"] = SDL_GetAudioStreamQueued(audio);
    state["ready"] = ready;
    state["watch"] = watch;
    state["zone"] = zone;
    state["inspect"] = inspect;
    state["selected"] = selected;
    if (ready) {
      if (Match::active()) {
        state["playCount"] = int(Match::Plays::queue.size());
        state["playPaused"] = Match::Plays::paused;
        for (const auto &id : Match::Plays::drawn) state["drawn"].append(id);
        for (const auto &id : Match::Plays::untapped) state["untapped"].append(id);
        for (const auto &t : Match::targets)
          if (!t.object.isNull()) {
            auto &point = state["positions"][t.object["id"].asString()];
            point.append(int(t.x + t.w / 2));
            point.append(int(t.y + t.h / 2));
          }
      }
      state["view"] = view;
      state["view"].removeMember("invite");
    }
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    cout << Json::writeString(writer, state) << endl;
    SDL_RenderPresent(r);
  }
  for (auto &[i, font] : fonts)
    TTF_CloseFont(font);
  SDL_DestroyAudioStream(audio);
  TTF_Quit();
  SDL_DestroyRenderer(r);
  SDL_DestroyWindow(w);
  SDL_Quit();
}
