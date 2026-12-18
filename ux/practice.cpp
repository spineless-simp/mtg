#include "render.hpp"
const string shortcuts = "usgmvr";
int button(float x, float y) {
  return y >= 4 && y <= 48 && x >= 624 && x < 1260 ? int((x - 624) / 106) : -1;
}
void drawScene() {
  auto &g = game;
  auto &s = g.table.s;
  environment();
  int n = s.deck.size();
  if (n)
    quad(1, {1126, 325}, 147, 193, 0, 0, 16, .76);
  for (int j = min(n, 9) - 1; j >= 0; j--) {
    float shift = g.motion < Reduced
                      ? sinf(g.shuffleTime * 35 + j) * g.shuffleTime * 65
                      : 0;
    card(0,
         {1120 + shift + .45f * sinf(j * 13.f), 308 + j * 1.9f, shift * .22f},
         112, 12 - j, 0, 0, j == min(n, 9) - 1);
  }
  textAt("Library   " + to_string(n), 1120, 427, 19, 0xf6db9d);
  if (g.snap && g.drag)
    for (int y : {139, 299, 459})
      quad(11, {526, float(y)}, 930, 1, 0, 0, 0xeac381, .42);
  map<pair<float, float>, int> piles;
  for (auto c : s.board)
    if (c.id != g.drag) {
      float k = g.lift[c.id];
      Pose p = g.live[c.id];
      p.y -= k * 5;
      card(c.id, p, 112 + 44 * g.reach[c.id] + 7 * k,
           2 + 10 * k + 24 * g.reach[c.id], -.12f * g.reach[c.id]);
      int count = ++piles[{c.p.x, c.p.y}];
      if (count > 1) {
        quad(13, {p.x + 42, p.y + 57}, 32, 32, 0, 0, 0xad8952);
        quad(13, {p.x + 42, p.y + 57}, 29, 29, 0, 0, 0x171a1c);
        textAt(to_string(count), p.x + 42, p.y + 57, 18);
      }
    }
  auto hand = [&](int i) {
    float k = g.lift[i];
    auto p = g.live[i];
    p.y -= 77 * k;
    p.a *= 1 - k;
    card(i, p, (112 + 44 * g.reach[i] + 82 * k) / (1 + (p.y - 400) * .00018f),
         6 + 24 * k, -.32f, .028f * p.a / 12);
  };
  for (int i : s.hand)
    if (i != g.drag && i != g.hover)
      hand(i);
  if (g.hover && g.table.held(g.hover))
    hand(g.hover);
  if (g.drag) {
    Pose p = g.live[g.drag];
    if (g.my <= 555) {
      Pose ghost = g.placement();
      quad(1, ghost, 119, 163, 1, 0, 4, .38);
    }
    card(g.drag, p, 112 + 44 * g.reach[g.drag] + 24 * g.lift[g.drag], 35, -.12,
         g.motion < Reduced ? g.wrist * .016f : 0);
  }
  for (int j = 0; j < 48; j++)
    quad(11, {640, j + 0.5f}, width, 1, 0, 0, 0x0c0908, .82f - .008f * j);
  quad(11, {640, 48}, width, 1, 0, 0, 0xb1854d, .66);
  textAt("H E A R T H", 105, 24, 23, 0xf5d495);
  textAt("Practice", 234, 24, 19, 0xe0ceb2);
  quad(11, {183, 24}, 1, 17, 0, 0, 0xc69f62, .65);
  string items[] = {"Undo",
                    "Shuffle",
                    g.snap ? "Rows" : "Free play",
                    modeNames[g.motion],
                    g.volume == 0   ? "Muted"
                    : g.volume == 1 ? "Soft audio"
                                    : "Full audio",
                    "Redeal"};
  int hot = button(g.mx, g.my);
  for (int j = 0; j < 6; j++) {
    float x = 677 + j * 106;
    if (j == hot)
      quad(12, {x, 32}, 142, 53, 0, 0, 0xe49d46, .37);
    textAt(items[j], x, 24, 18, j == hot ? 0xffe1a4 : 0xe2d5bf);
    if (j)
      quad(11, {x - 53, 24}, 1, 10, 0, 0, 0xdfb877, .47);
  }
  if (hot >= 0 && !g.drag && !g.inspect) {
    const char *help[] = {"Undo move   U",       "Shuffle library   S",
                          "Toggle row snap   G", "Cycle motion   M",
                          "Cycle volume   V",    "New hand   R"};
    float x = clamp(677.f + hot * 106, 110.f, 1170.f);
    quad(12, {x, 74}, 305, 64, 0, 0, 0, .92);
    textAt(help[hot], x, 74, 16, 0xffe1b4, false);
  }
  if (g.inspect) {
    float x = g.live[g.inspect].x < 640 ? 962 : 318;
    quad(12, {x, 409}, 830, 1120, 0, 0, 0, .87);
    card(g.inspect, {x, 407}, 460, 0, -.3393);
    textAt("Esc   /   Close", x, 763, 17);
  }
  if (g.controller) {
    quad(13, {g.mx, g.my}, 15, 15, 0, 0, 0x21170e);
    quad(13, {g.mx, g.my}, 10, 10, 0, 0, 0xffda86);
    textAt("A  Pick up     X  Tap     Y  Inspect     RB  Draw", 426, 25, 13,
           0xffedcc, false);
  }
}
int main(int argc, char **argv) try {
  string arg = argc > 1 ? argv[1] : "";
  bool bench = arg == "--bench", proof = arg == "--capture";
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !TTF_Init())
    throw runtime_error(SDL_GetError());
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  auto window = SDL_CreateWindow(
      "Hearth   ·   Magic: The Gathering   /   Practice", bench ? 1920 : 1280,
      bench ? 1080 : 800,
      SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window)
    throw runtime_error(SDL_GetError());
  auto context = SDL_GL_CreateContext(window);
  if (!context)
    throw runtime_error(SDL_GetError());
  SDL_GL_SetSwapInterval(bench || proof || arg == "--uncapped" ? 0 : 1);
  faces.start();
  setup();
  if (!CardAudio::init())
    cerr << "Audio unavailable: " << SDL_GetError() << endl;
  game.deal();
  ofstream csv;
  if (bench) {
    csv.open("evidence/UX1/frames.csv");
    csv << "frame,interval_ms,cpu_submit_ms,gpu_frame,gpu_ms\n";
  }
  BenchmarkTarget output(bench);
  Uint64 last = SDL_GetTicksNS();
  int frame = 0;
  int w = 0, h = 0;
  while (game.running) {
    auto now = SDL_GetTicksNS();
    auto interval = now - last;
    float dt = interval / 1e9f;
    last = now;
    int ww, wh;
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (ww < 1 || wh < 1 || w < 1 || h < 1) {
      SDL_PumpEvents();
      SDL_Delay(30);
      continue;
    }
    output.begin(w, h);
    float scale = min(w / 1280.f, h / 800.f);
    width = w / scale;
    height = h / scale;
    glViewport(0, 0, w, h);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      auto xy = [&](float &x, float &y) {
        x = (x / ww - .5f) * width + 640;
        y = (y / wh - .5f) * height + 400;
      };
      if (e.type == SDL_EVENT_MOUSE_MOTION)
        xy(e.motion.x, e.motion.y);
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
          e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        xy(e.button.x, e.button.y);
        if (game.inspect && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
            abs(e.button.x - (game.live[game.inspect].x < 640 ? 962 : 318)) <
                235 &&
            e.button.y > 80 && e.button.y < 785) {
          game.inspect = 0;
          continue;
        }
        int j = button(e.button.x, e.button.y);
        if (j >= 0 && !game.drag && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
            e.button.button == SDL_BUTTON_LEFT) {
          game.action(shortcuts[j]);
          continue;
        }
      }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 &&
          !e.key.repeat)
        SDL_SetWindowFullscreen(
            window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
      if ((!bench && !proof) || e.type == SDL_EVENT_QUIT)
        game.event(e);
    }
    faces.pump();
    if (bench || proof) {
      dt = 1.f / 120;
      if (frame == 0 && faces.done()) {
        cout << "Render target " << w << "x" << h << endl;
        for (int i = 1; i <= 40; i++)
          if (!faces.get(i))
            cerr << "Missing face slot " << i << endl;
      }
      if (faces.done())
        frame++;
      if (frame == 80)
        game.my = 702;
      if (frame >= 130 && frame < 400) {
        int t = (frame - 130) % 45, j = (frame - 130) / 45;
        if (t == 0) {
          game.mx = game.slot(0).x;
          game.my = 668;
          game.action('a');
        }
        if (t < 32) {
          game.mx = lerp(game.startX, 157.f + 153 * j, t / 31.f);
          game.my = lerp(668.f, 330.f, t / 31.f);
        }
        if (t == 32 && game.drag)
          game.action('a');
        if (t == 37 && j % 2)
          game.action('t');
      }
      if (frame == 450)
        game.action('i');
      if (frame == 501)
        game.action('b');
      if (frame > 510) {
        game.mx = 595 + 420 * sinf(frame * .044f);
        game.my = 330;
        if (frame % 20 == 0)
          game.action('t');
      }
    }
    if (game.motion < Reduced)
      timeNow += dt;
    game.update(dt);
    output.startTimer(frame);
    drawScene();
    output.present(frame);
    auto submitted = SDL_GetTicksNS();
    if (proof) {
      if (frame == 70)
        capture(w, h, "opening");
      if (frame == 120)
        capture(w, h, "fan");
      if (frame == 423)
        capture(w, h, "table");
      if (frame == 480) {
        capture(w, h, "inspect");
        break;
      }
    }
    if (bench && frame > 16) {
      GLuint64 ns;
      ns = output.delayed(frame);
      csv << frame << "," << interval / 1e6 << "," << (submitted - now) / 1e6
          << "," << frame - 15 << "," << ns / 1e6 << "\n";
      if (frame >= 1216)
        break;
    }
    SDL_GL_SwapWindow(window);
  }
  faces.stop();
  CardAudio::shutdown();
  if (game.pad)
    SDL_CloseGamepad(game.pad);
  for (auto font : fonts)
    TTF_CloseFont(font);
  TTF_Quit();
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
} catch (const exception &e) {
  cerr << e.what() << endl;
  return 1;
}
