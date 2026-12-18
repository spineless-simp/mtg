#include <chrono>
#include "gesture.hpp"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
using Color = unsigned;
SDL_Window *w;
SDL_Renderer *r;
SDL_AudioStream *audio;
SDL_Gamepad *pad;
SDL_Texture *felt, *face[41];
map<int, TTF_Font *> fonts;
map<pair<int, string>, SDL_Texture *> glyphs;
void ink(Color c, int a = 255) {
  SDL_SetRenderDrawColor(r, c >> 16, c >> 8, c, a);
}
float pixelScale = 1;
void rect(float x, float y, float b, float h, Color c, int a = 255) {
  ink(c, a);
  // Adjacent strips must share a physical pixel boundary at fractional DPI.
  auto snap = [](float v) { return roundf(v * pixelScale) / pixelScale; };
  float left = snap(x), top = snap(y);
  float width = snap(x + b) - left, height = snap(y + h) - top;
  if (width <= 0 || height <= 0)
    return;
  // Keep software renderers from truncating 0.99999-pixel edges to zero.
  SDL_FRect d{left + .001f, top + .001f, width + .001f, height + .001f};
  SDL_RenderFillRect(r, &d);
}
void box(float x, float y, float b, float h, int rad, Color c, int a = 255) {
  rect(x, y + rad, b, h - 2 * rad, c, a);
  for (int i = 0; i < rad; i++) {
    float d = rad - sqrtf(rad * rad - powf(rad - i - .5f, 2));
    rect(x + d, y + i, b - 2 * d, 1, c, a);
    rect(x + d, y + h - 1 - i, b - 2 * d, 1, c, a);
  }
}
void refreshTextScale() {
  SDL_FRect area{};
  if (!SDL_GetRenderLogicalPresentationRect(r, &area) || area.h <= 0)
    return;
  float scale = area.h / 800.f;
  if (scale == pixelScale && glyphs.size() < 1400)
    return;
  for (auto &[key, t] : glyphs)
    SDL_DestroyTexture(t);
  glyphs.clear();
  pixelScale = scale;
}
void label(string s, float x, float y, int size, Color color,
           bool center = true) {
  if (s.empty())
    return;
  // Rasterize at physical output resolution, including fractional desktop DPI.
  int pixels = max(1, int(roundf(size * pixelScale)));
  auto &t = glyphs[{pixels, s}];
  if (!t) {
    auto &f = fonts[pixels];
    if (!f)
      f = TTF_OpenFont("/usr/share/fonts/TTF/DejaVuSans.ttf", pixels);
    if (!f) {
      cerr << SDL_GetError();
      exit(2);
    }
    auto surf = TTF_RenderText_Blended(f, s.c_str(), 0, {255, 255, 255, 255});
    t = SDL_CreateTextureFromSurface(r, surf);
    SDL_DestroySurface(surf);
  }
  SDL_SetTextureColorMod(t, color >> 16, color >> 8, color);
  SDL_FRect d{roundf(x * pixelScale - (center ? t->w * .5f : 0)) / pixelScale,
              roundf(y * pixelScale - t->h * .5f) / pixelScale,
              t->w / pixelScale, t->h / pixelScale};
  SDL_RenderTexture(r, t, nullptr, &d);
}
constexpr Color cream = 0xffefd1, gold = 0xecc485, dark = 0x152320;
void diamond(float x, float y, int b, Color c) {
  ink(c);
  for (int i = -b; i <= b; i++) {
    int d = b - abs(i);
    SDL_RenderLine(r, x - d, y + i, x + d, y + i);
  }
}
void assets() {
  vector<Uint32> pixels(1280 * 800);
  mt19937 noise(17);
  for (int y = 0; y < 800; y++)
    for (int x = 0; x < 1280; x++) {
      float u = (x - 545) / 820.f, v = (y - 260) / 560.f,
            l = max(0.f, 1 - u * u - v * v);
      int n = int(noise() % 9) - 4;
      int R = 14 + 38 * l + n, G = 34 + 54 * l + n, B = 32 + 39 * l + n;
      pixels[y * 1280 + x] = 0xff000000 | (R << 16) | (G << 8) | B;
    }
  felt = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
                           SDL_TEXTUREACCESS_STATIC, 1280, 800);
  SDL_UpdateTexture(felt, nullptr, pixels.data(), 5120);
  for (int i = 0; i <= 40; i++) {
    auto t = face[i] = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_TARGET, 420, 588);
    SDL_SetRenderTarget(r, t);
    ink(0, 0);
    SDL_RenderClear(r);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    Color colors[] = {0x935035, 0x296665, 0x495580, 0x744458};
    Color c = colors[i % 4];
    box(0, 0, 420, 588, 26, 0x101c20);
    box(9, 9, 402, 570, 21, i ? 0xf5e5c6 : 0x25333b);
    box(23, 23, 374, 542, 12, i ? c : gold);
    box(27, 27, 366, 534, 10, i ? 0xf6eacf : 0x25333b);
    if (i) {
      string id = (i < 10 ? "0" : "") + to_string(i);
      label(id, 69, 68, 48, c);
      label("P R A C T I C E", 253, 67, 23, c);
      box(42, 110, 336, 368, 8, c);
      diamond(210, 294, 152, cream);
      diamond(210, 294, 146, c);
      label(id, 210, 289, 136, cream);
      label("N o .   " + id + "   /   40", 167, 519, 25, c);
      label(id, 351, 518, 46, c);
    } else {
      for (int j = 166; j > 0; j -= 16)
        diamond(210, 294, j, (166 - j) % 32 ? 0x25333b : gold);
      diamond(210, 294, 71, 0x25333b);
      diamond(210, 294, 31, gold);
    }
  }
  SDL_SetRenderTarget(r, nullptr);
}
Table table;
Pose live[41], goal[41], offset;
float startX, startY, pileTime = 0;
Pose mixed;
float mx = 640, my = 400, spread = 85, shuffleTime = 0;
int drag = 0, selected = 0, inspect = 0, volume = 1;
Motion motion = Natural;
Gesture moves[41];
float wrist = 0, lastX = 0, lastY = 0, slideX = 0, slideY = 0;
bool snap = false, controller = false, walking = false, running = true;
void sound() {
  if (!audio || !volume)
    return;
  float sample[2400];
  static mt19937 random(21);
  int j = 0;
  float z = 0;
  for (auto &f : sample) {
    z = .73f * z + .27f * (int(random() % 2001) - 1000) / 1000;
    f = z * volume * .12f * sinf(3.14159f * j++ / 2400);
  }
  SDL_PutAudioStreamData(audio, sample, sizeof sample);
}
float gap() {
  return min(spread, 980.f / max(1, int(table.s.hand.size()) - 1));
}
float slot(int j) {
  return 640 + (j - (int(table.s.hand.size()) - 1) * .5f) * gap();
}
// Keep the release pose while the server acknowledges the move.
bool awaitingDrop[41]{};
void layout(float dt) {
  int j = 0;
  for (int i : table.s.hand) {
    float x = slot(j++), q = (x - 640) / 500;
    goal[i] = {x, 667 + 22 * q * q, 12 * q};
  }
  int depth = 0;
  bool mixing[41]{};
  for (auto c : table.s.board) {
    goal[c.id] = c.p;
    if (motion < Reduced && pileTime > 0 && c.p.x == mixed.x &&
        c.p.y == mixed.y) {
      mixing[c.id] = true;
      goal[c.id].x += sinf(pileTime * 36 + (++depth)) * pileTime * 48;
    }
  }
  for (int i = 1; i <= 40; i++) {
    auto &p = live[i];
    auto g = goal[i];
    if (i == drag) {
      float seconds = max(.001f, dt);
      auto filter = 1 - expf(-seconds * 28);
      slideX =
          lerp(slideX, clamp((mx - lastX) / seconds, -1600.f, 1600.f), filter);
      slideY =
          lerp(slideY, clamp((my - lastY) / seconds, -1600.f, 1600.f), filter);
      lastX = mx;
      lastY = my;
      wrist = lerp(wrist, clamp(-slideX * .005f + slideY * .002f, -6.f, 6.f),
                   filter);
      p = {mx + offset.x, my + offset.y,
           offset.a +
               (motion < Reduced ? clamp(offset.x * .07f, -3.f, 3.f) : 0) +
               strength(motion) * wrist};
      moves[i] = {};
    } else if (awaitingDrop[i]) {
      continue;
    } else if (mixing[i] && motion < Smooth) {
      p = g;
      moves[i] = {};
    } else
      p = moves[i].sample(p, g, dt, motion, i);
  }
  pileTime = max(0.f, pileTime - dt);
  shuffleTime = max(0.f, shuffleTime - dt);
}
bool inside(Pose p, float x, float y) {
  float a = p.a * .017453293f, u = x - p.x, v = y - p.y;
  float scale = p.y < 556 ? .955f + .045f * p.y / 556 : 1;
  return abs(u * cosf(a) + v * sinf(a)) <= 54 * scale &&
         abs(v * cosf(a) - u * sinf(a)) <= 75.6f * scale;
}
int hit() {
  for (auto k = table.s.hand.rbegin(); k != table.s.hand.rend(); ++k)
    if (*k != drag && inside(live[*k], mx, my))
      return *k;
  for (auto k = table.s.board.rbegin(); k != table.s.board.rend(); ++k)
    if (k->id != drag && inside(live[k->id], mx, my))
      return k->id;
  return 0;
}
#include "room.hpp"

#include "match.hpp"
void deal() {
  pileTime = 0;
  table.deal();
  for (auto &m : moves)
    m = {};
  for (auto &p : live)
    p = {};
  selected = drag = inspect = 0;
  shuffleTime = .35;
  sound();
}
void cancel() {
  walking = false;
  if (inspect)
    inspect = 0;
  else if (drag)
    drag = 0;
  else
    selected = 0;
}
void drop() {
  Pose p = {mx + offset.x, my + offset.y, offset.a};
  if (my >= 562) {
    int j = 0;
    for (int i : table.s.hand)
      if (i != drag && mx > goal[i].x)
        j++;
    if (online)
      netPlace({}, j);
    else
      table.place(drag, {}, j);
  } else {
    if (snap)
      p.y = roundf((p.y - 152) / 158) * 158 + 152;
    p.x = clamp(p.x, 84.f, 1196.f);
    p.y = clamp(p.y, 145.f, 480.f);
    if (abs(p.x - 1120) < 140 && abs(p.y - 308) < 156)
      p.x = 975;
    for (auto it = table.s.board.rbegin(); it != table.s.board.rend(); ++it)
      if (it->id != drag && hypotf(it->p.x - p.x, it->p.y - p.y) < 30) {
        p = it->p;
        break;
      }
    if (online)
      netPlace(p);
    else
      table.place(drag, p);
  }
  // Release momentum is visual only. The saved position remains exact.
  auto &pose = live[drag];
  float flick = strength(motion) * .005f;
  pose.x = mx + offset.x;
  pose.y = my + offset.y;
  moves[drag] = {};
  moves[drag].flickX = flick * slideX;
  moves[drag].flickY = flick * slideY;
  drag = 0;
  sound();
}
void action(char key) {
  if (Match::active()) {
    Match::key(key);
    return;
  }
  if (online) {
    if (key != 'a' && key != 'i' && key != 'm' && key != 'f' && key != 'g') {
      roomKey(key);
      return;
    }
    if (!ready || wide || watch >= 0 || zone >= 0 || view["paused"].asBool() ||
        view["choice"].asInt()) {
      roomKey(key);
      return;
    }
    if (key == 'a' && !drag && !inspect && !hit() && inside({}, mx, my)) {
      roomKey('d');
      return;
    }
  }
  if (key == 'b') {
    cancel();
    return;
  }
  if (inspect) {
    if (key == 'i' || key == 'a')
      inspect = 0;
    return;
  }
  int id = drag ? drag : hit() ? hit() : selected;
  if (key == 'i') {
    if (!drag)
      inspect = id;
    return;
  }
  if (key == 'a' && drag) {
    drop();
    return;
  }
  if (key == 'a' && !hit() && inside({}, mx, my))
    key = 'd';
  if (key == 'a') {
    selected = drag = hit();
    if (drag) {
      lastX = mx;
      lastY = my;
      wrist = slideX = slideY = 0;
      auto p = live[drag];
      offset = {p.x - mx, p.y - my, table.held(drag) ? 0 : goal[drag].a};
    }
    return;
  }
  if (key == 't' && drag) {
    offset.a = 90 - offset.a;
    return;
  }
  if (drag)
    return;
  switch (key) {
  case 'd': {
    int i = table.draw();
    if (i) {
      live[i] = {};
      moves[i] = {};
      selected = i;
      sound();
    }
    break;
  }
  case 't':
    if (id && !table.held(id)) {
      table.turn(id);
      selected = id;
      sound();
    }
    break;
  case 'p':
    if (id && table.mixPile(id)) {
      for (auto c : table.s.board)
        if (c.id == id)
          mixed = c.p;
      pileTime = .36f;
      selected = 0;
      sound();
    }
    break;
  case 's':
    table.mix();
    shuffleTime = .36;
    sound();
    break;
  case 'r':
    deal();
    break;
  case 'u':
    table.undo();
    selected = 0;
    break;
  case 'f':
    spread = spread == 85 ? 112 : spread == 112 ? 48 : 85;
    break;
  case 'g':
    snap = !snap;
    break;
  case 'm':
    motion = Motion((motion + 1) % ModeCount);
    for (auto &move : moves)
      move = {};
    break;
  case 'v':
    volume = (volume + 1) % 3;
    break;
  }
}
void card(int i, Pose p, float scale = 1, bool glow = false) {
  // Mild perspective along the long axis of the table.
  if (scale < 2 && p.y < 556)
    scale *= .955f + .045f * p.y / 556;
  float b = 108 * scale, h = 151.2f * scale;
  auto layer = [&](float dx, float dy, float grow, Color tint, int alpha) {
    SDL_FRect d{p.x - b / 2 + dx - grow, p.y - h / 2 + dy - grow, b + grow * 2,
                h + grow * 2};
    SDL_SetTextureColorMod(face[i], tint >> 16, tint >> 8, tint);
    SDL_SetTextureAlphaMod(face[i], alpha);
    SDL_RenderTextureRotated(r, face[i], nullptr, &d, p.a, nullptr,
                             SDL_FLIP_NONE);
  };
  for (int j = 4; j; j--)
    layer(2, scale > 1 ? 11 : 6, j * 1.6f, 0, 36);
  layer(0, 3, 0, 0xbda886, 255);
  if (glow) {
    ink(gold);
    for (int j = 1; j <= 2; j++) {
      SDL_FPoint v[5];
      float a = p.a * .0174533f;
      for (int k = 0; k <= 4; k++) {
        float x = (k % 4 == 1 || k % 4 == 2 ? 1 : -1) * (b / 2 + j),
              y = (k % 4 >= 2 ? 1 : -1) * (h / 2 + j);
        v[k] = {p.x + x * cosf(a) - y * sinf(a),
                p.y + x * sinf(a) + y * cosf(a)};
      }
      SDL_RenderLines(r, v, 5);
    }
  }
  layer(0, 0, 0, 0xffffff, 255);
  if (i && motion < Reduced) {
    float t = clamp((mx - p.x) / 420, -1.f, 1.f);
    SDL_SetTextureBlendMode(face[i], SDL_BLENDMODE_ADD);
    layer(0, 0, 0, t > 0 ? 0xffbc74 : 0x87caff,
          int(17 * abs(t) + abs(sinf(p.a * .01745f)) * 8));
    SDL_SetTextureBlendMode(face[i], SDL_BLENDMODE_BLEND);
  }
}
string keys = "dspufgmvr";
string buttons[] = {"Draw", "Shuffle", "Mix pile", "Undo",  "Fan",
                    "Free", "Motion",  "Sound 1",  "Redeal"};
int button() {
  return my >= 12 && my <= 52 && mx >= 225 && mx < 1260 ? int(mx - 225) / 115
                                                        : -1;
}
void render() {
  refreshTextScale();
  if (Match::active()) {
    Match::renderMatch();
    return;
  }
  if (online) {
    renderRoom();
    return;
  }
  SDL_RenderTexture(r, felt, nullptr, nullptr);
  rect(0, 0, 1280, 64, 0x111b1c);
  rect(0, 63, 1280, 1, 0x826342);
  diamond(30, 32, 10, gold);
  diamond(30, 32, 6, dark);
  label("H E A R T H", 54, 25, 19, cream, false);
  label("PRACTICE    /    P3.10", 54, 45, 11, gold, false);
  buttons[5] = snap ? "Rows" : "Free";
  buttons[6] = modeNames[motion];
  buttons[7] = "Sound " + to_string(volume);
  for (int j = 0; j < 9; j++) {
    int x = 225 + j * 115;
    box(x, 12, 111, 40, 8, j == button() ? 0x455551 : 0x253433);
    label(string(1, toupper(keys[j])), x + 17, 32, 14, gold);
    label(buttons[j], x + 65, 32, 16, cream);
  }
  for (int j = 0; j < 2; j++) {
    ink(gold, 58);
    SDL_RenderLine(r, 69 + j * 5, 86 + j * 5, 28 + j * 5, 537 - j * 5);
    SDL_RenderLine(r, 1211 - j * 5, 86 + j * 5, 1252 - j * 5, 537 - j * 5);
    SDL_RenderLine(r, 69 + j * 5, 86 + j * 5, 1211 - j * 5, 86 + j * 5);
    SDL_RenderLine(r, 28 + j * 5, 537 - j * 5, 1252 - j * 5, 537 - j * 5);
  }
  if (snap)
    for (int y : {152, 310, 468})
      for (int x = 50; x < 975; x += 14)
        rect(x, y, 7, 1, gold, 75);
  if (table.s.board.empty() && !drag) {
    diamond(592, 276, 24, 0x668571);
    diamond(592, 276, 21, 0x345646);
    diamond(592, 276, 7, 0xb1a87d);
    label("Place a card here", 592, 333, 23, 0xbacbb5);
    label("Drop cards together to make a pile", 592, 365, 16, 0x9eb4a4);
  }
  int n = table.s.deck.size();
  box(1062, 229, 116, 168, 9, 0x132c28, 155);
  for (int j = min(7, n); j > 0; j--) {
    float d = motion < Reduced && shuffleTime > 0
                  ? sinf(shuffleTime * 36 + j) * shuffleTime * 55
                  : 0;
    card(0, {1120 + d, 308 + (j - 1) * 1.7f, d * .22f});
  }
  label("DECK    " + to_string(n), 1120, 420, 15, gold);
  rect(0, 556, 1280, 244, 0x0b191c, 115);
  label("HAND   /   " + to_string(table.s.hand.size()), 26, 582, 14, gold,
        false);
  int hover = hit();
  map<pair<int, int>, int> piles;
  for (auto c : table.s.board)
    if (c.id != drag) {
      int count = ++piles[{int(c.p.x), int(c.p.y)}];
      auto p = live[c.id];

      card(c.id, p, 1, c.id == selected || c.id == hover);
      if (count > 1) {
        box(p.x - 21, p.y + 23, 42, 32, 12, dark);
        label(to_string(count), p.x, p.y + 39, 19, gold);
      }
    }
  for (int i : table.s.hand)
    if (i != drag)
      card(i, live[i], 1, i == selected || i == hover);
  if (drag)
    card(drag, live[drag], 1.06, true);
  if (inspect) {
    rect(0, 0, 1280, 800, 0x071010, 196);
    card(inspect, {640, 385, 0}, 4.25);
  }
  rect(0, 762, 1280, 38, 0x101b1b);
  label(inspect      ? "Click   /   Esc   /   B     Close inspection"
        : controller ? "Stick   Move      A   Pick / drop      B   Cancel      "
                       "X   Turn      Y   Inspect      RB   Draw      LB   "
                       "Undo      D-pad   Fine move"
                     : "Drag   Move or reorder       Right click   Inspect     "
                       "  Double click / T   Turn       Esc   Cancel       "
                       "Wheel   Fan       Drop below the rail to return",
        640, 781, 16, cream);
  if (controller) {
    diamond(mx, my, 9, dark);
    diamond(mx, my, 6, gold);
  }
}
void press() {
  if (Match::active()) {
    Match::click(false);
    return;
  }
  if (online) {
    roomPress();
    return;
  }
  if (!inspect && button() >= 0 && !drag)
    action(keys[button()]);
  else
    action('a');
}
void gamebutton(int b) {
  if (walking && b != SDL_GAMEPAD_BUTTON_EAST)
    return;
  controller = true;
  switch (b) {
  case SDL_GAMEPAD_BUTTON_SOUTH:
    press();
    break;
  case SDL_GAMEPAD_BUTTON_EAST:
    action('b');
    break;
  case SDL_GAMEPAD_BUTTON_WEST:
    action('t');
    break;
  case SDL_GAMEPAD_BUTTON_NORTH:
    action('i');
    break;
  case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
    if (Match::active()) {
      if (Match::holdBumper == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
        Match::shortcut(Match::Hold);
    } else
      action('u');
    break;
  case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
    if (Match::active()) {
      if (Match::holdBumper == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
        Match::shortcut(Match::Hold);
    } else
      action('d');
    break;
  case SDL_GAMEPAD_BUTTON_START:
    action('f');
    break;
  }
}
void event(SDL_Event e) {
  switch (e.type) {
  case SDL_EVENT_QUIT:
    running = false;
    break;
  case SDL_EVENT_GAMEPAD_ADDED:
    if (!pad)
      pad = SDL_OpenGamepad(e.gdevice.which);
    break;
  case SDL_EVENT_GAMEPAD_REMOVED:
    if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
      SDL_CloseGamepad(pad);
      pad = nullptr;
      controller = false;
      cancel();
    }
    break;
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    gamebutton(e.gbutton.button);
    break;
  case SDL_EVENT_KEY_DOWN:
    if (e.key.repeat || (Match::active() && SDL_TextInputActive(w)))
      break;
    if (Match::active() && Match::boundKey(e.key.key))
      break;
    if (e.key.key <= 127)
      action(e.key.key == SDLK_ESCAPE  ? 'b'
             : e.key.key == SDLK_SPACE ? 'd'
                                       : char(e.key.key));
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (controller && drag)
      break;
    controller = false;
    mx = e.motion.x;
    my = e.motion.y;
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    if (controller && drag) {
      cancel();
      break;
    }
    controller = false;
    mx = e.button.x;
    my = e.button.y;
    if (Match::active()) {
      if (e.button.button == SDL_BUTTON_LEFT)
        Match::pointerDown();
      else if (e.button.button == SDL_BUTTON_RIGHT) {
        if (Match::held.active())
          Match::cancelPickup();
        else
          Match::click(true);
      }
      break;
    }
    if (e.button.button == SDL_BUTTON_RIGHT)
      action(drag ? 'b' : 'i');
    if (e.button.button == SDL_BUTTON_MIDDLE)
      action(online ? 'q' : 't');
    if ((!online || (!wide && watch < 0 && zone < 0 && my < 755 && my > 195)) &&
        e.button.button == SDL_BUTTON_LEFT && e.button.clicks == 2 && hit() &&
        !inspect && !table.held(hit())) {
      action('t');
      break;
    }
    if (e.button.button == SDL_BUTTON_LEFT) {
      startX = mx;
      startY = my;
      press();
      walking = drag;
    }
    break;
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (Match::active() && e.button.button == SDL_BUTTON_LEFT) {
      mx = e.button.x;
      my = e.button.y;
      Match::pointerUp();
      break;
    }
    if (e.button.button == SDL_BUTTON_LEFT && walking) {
      mx = e.button.x;
      my = e.button.y;
      walking = false;
      if (drag && !inspect && hypotf(mx - startX, my - startY) > 4)
        drop();
      else
        drag = 0;
    }
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    if (Match::active()) {
      Match::historyOffset += int(e.wheel.y);
      break;
    }
    if (online && mx >= 1280) {
      logOffset += int(e.wheel.y);
      break;
    }
    spread = clamp(spread + e.wheel.y * 8, 32.f, 118.f);
    break;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    Match::cancelPickup();
    drag = 0;
    walking = false;
    break;
  }
}
void cursor(float dt) {
  if (!pad || walking)
    return;
  auto axis = [](SDL_GamepadAxis a) {
    float v = SDL_GetGamepadAxis(pad, a) / 32768.f;
    return abs(v) < .18f ? 0 : v * abs(v) * 900;
  };
  float x = axis(SDL_GAMEPAD_AXIS_LEFTX) +
            180 * (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) -
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
  float y = axis(SDL_GAMEPAD_AXIS_LEFTY) +
            180 * (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) -
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP));
  if (x || y) {
    controller = true;
    mx = clamp(mx + x * dt, 0.f, online ? 1599.f : 1279.f);
    my = clamp(my + y * dt, 0.f, 799.f);
  }
}
void inputTest() {
  auto mouse = [](Uint32 type, int x, int y, int btn = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type = type;
    e.button.x = x;
    e.button.y = y;
    e.button.button = btn;
    event(e);
  };
  layout(1);
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 640, 667);
  int first = drag;
  assert(first);
  mouse(SDL_EVENT_MOUSE_BUTTON_UP, 320, 230);
  assert(table.s.board.size() == 1);
  layout(1);
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230, SDL_BUTTON_RIGHT);
  assert(inspect == first);
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230);
  mouse(SDL_EVENT_MOUSE_BUTTON_UP, 320, 230);
  assert(!inspect);
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 600, 667);
  assert(drag);
  mouse(SDL_EVENT_MOUSE_BUTTON_UP, 324, 232);
  layout(1);
  assert(table.s.board.size() == 2 && table.s.board.back().p.x == 320);
  action('p');
  assert(pileTime > 0 && table.history.empty());
  pileTime = 0;
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230, SDL_BUTTON_MIDDLE);
  assert(table.s.board.back().p.a == 90);
  action('u');
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230);
  mouse(SDL_EVENT_MOUSE_BUTTON_UP, 320, 230);
  assert(table.history.empty());
  SDL_Event key{};
  key.type = SDL_EVENT_KEY_DOWN;
  key.key.key = SDLK_F23;
  event(key);
  assert(table.s.board.size() == 2);
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230);
  action('b');
  mouse(SDL_EVENT_MOUSE_BUTTON_UP, 640, 670);
  assert(table.s.board.size() == 2);
  SDL_VirtualJoystickDesc desc{};
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  auto id = SDL_AttachVirtualJoystick(&desc);
  assert(id);
  auto pump = []() {
    SDL_UpdateJoysticks();
    SDL_Event e;
    while (SDL_PollEvent(&e))
      event(e);
  };
  pump();
  assert(pad);
  auto joy = SDL_GetGamepadJoystick(pad);
  auto push = [&](int b) {
    for (bool down : {true, false}) {
      assert(SDL_SetJoystickVirtualButton(joy, b, down));
      pump();
    }
  };
  mx = 320;
  my = 230;
  push(SDL_GAMEPAD_BUTTON_NORTH);
  assert(inspect);
  push(SDL_GAMEPAD_BUTTON_EAST);
  push(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(drag);
  SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, 32767);
  pump();
  cursor(.15);
  assert(mx > 440);
  push(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(!drag && table.s.board.back().p.x > 440);
  layout(1);
  push(SDL_GAMEPAD_BUTTON_WEST);
  assert(table.s.board.back().p.a == 90);
  push(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  assert(table.s.board.back().p.a == 0);
  push(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
  assert(table.s.deck.size() == 32);
  layout(1);
  mx = 320;
  my = 230;
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 320, 230);
  assert(drag);
  push(SDL_GAMEPAD_BUTTON_SOUTH);
  cursor(.1);
  assert(drag && mx == 320);
  push(SDL_GAMEPAD_BUTTON_EAST);
  assert(!drag && !walking);
  push(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(drag);
  SDL_DetachVirtualJoystick(id);
  pump();
  assert(!drag && !pad);
  snap = true;
  mx = 320;
  my = 230;
  press();
  assert(drag);
  mx = 600;
  my = 370;
  action('a');
  assert(table.s.board.back().p.y == 310);
  action('u');
  assert(table.s.board.back().p.x > 440);
  action('s');
  action('u');
  assert(table.history.empty());
  snap = false;
  deal();
  layout(1);
  controller = false;
  cout << "PASS mouse pile and cancel, virtual gamepad inspect, cancel, pick, "
          "move, drop, turn, undo, draw\n";
}
// Exercise real SDL input and hit tests with an isolated transport queue.
void priorityInputTest() {
  online = ready = server.connected = true;
  me = 0;
  Match::setDefaults();
  view["engine"] = "Ready";
  view["format"] = "priority";
  view["humans"] = 3;
  view["rev"] = 5;
  view["sequence"] = 8;
  view["phase"] = "precombat main step";
  view["turn"] = 1;
  view["actor"] = view["active"] = 0;
  for (int i = 0; i < 3; ++i) {
    view["seats"][i]["name"] = "Player " + to_string(i);
    view["seats"][i]["life"] = 20;
  }
  auto &p = view["priority"];
  p["context"] = "visible";
  p["version"] = 3;
  p["pass"] = p["open"] = true;
  p["point"] = "main1";
  auto &q = view["prompt"];
  q["type"] = "SELECT";
  q["options"][0] = "Pass priority";
  auto keyDown = [](SDL_Keycode key, bool repeat = false) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = key;
    e.key.repeat = repeat;
    event(e);
  };
  auto take = [] {
    assert(server.queue.size() == 1);
    J data = server.queue.front();
    server.queue.clear();
    assert(data["sequence"] == 8 && data["planVersion"] == 3);
    return data;
  };
  Match::renderMatch();
  keyDown(SDLK_SPACE, true);
  keyDown(SDLK_RETURN);
  assert(server.queue.empty());
  keyDown(SDLK_SPACE);
  keyDown(SDLK_SPACE);
  assert(take()["index"] == 0);
  view["rev"] = 6;
  keyDown(SDLK_SPACE); // Not rendered yet.
  Match::renderMatch();
  keyDown(SDLK_SPACE, true);
  assert(server.queue.empty());
  mx = 625;
  my = 47;
  Match::pointerDown();
  assert(take()["point"] == "blockers");
  mx = 835;
  my = 17;
  Match::pointerDown();
  assert(take()["point"] == "turn");
  gamebutton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  assert(take()["mode"] == "hold");
  keyDown(SDLK_K);
  assert(take()["mode"] == "keep");
  view["stack"][0]["name"] = "Test spell";
  view["stack"][0]["controller"] = 1;
  Match::renderMatch();
  keyDown(SDLK_P);
  assert(take()["mode"] == "these");
  mx = 940;
  my = 325;
  gamebutton(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(take()["index"] == 0);
  view["rev"] = 7;
  p["pass"] = false;
  for (auto type : {"PLAY_MANA", "PICK_TARGET", "ASK"}) {
    q["type"] = type;
    Match::renderMatch();
    keyDown(SDLK_SPACE);
    keyDown(SDLK_RETURN);
    assert(server.queue.empty());
  }
  q["type"] = "SELECT";
  q["message"] = "Select attackers";
  q["options"][0] = "Done";
  Match::renderMatch();
  keyDown(SDLK_SPACE);
  assert(server.queue.empty());
  keyDown(SDLK_RETURN);
  assert(take()["index"] == 0);
  view["actor"] = 1;
  q = J();
  for (int i = 0; i < 2; ++i) {
    view["hand"][i]["id"] = to_string(i);
    view["hand"][i]["name"] = "Test card";
  }
  Match::renderMatch();
  mx = 980;
  my = 325;
  Match::pointerDown();
  assert(take()["mode"] == "early");
  mx = 540;
  my = 690;
  Match::pointerDown();
  mx = 820;
  Match::pointerUp();
  assert(Match::orderedHand()[0]["id"] == "1" && server.queue.empty());
  // Verify draw markers stay within the current turn and survive thinking time.
  view["active"] = 0;
  view["turn"] = 4;
  J oldDraw, curDraw;
  oldDraw["number"] = 1;
  oldDraw["turn"] = 1;
  oldDraw["kind"] = "draw";
  oldDraw["seat"] = 0;
  oldDraw["card"]["id"] = "0";
  oldDraw["card"]["name"] = "Old Swamp";
  curDraw["number"] = 2;
  curDraw["turn"] = 4;
  curDraw["kind"] = "draw";
  curDraw["seat"] = 0;
  curDraw["card"]["id"] = "1";
  curDraw["card"]["name"] = "New Swamp";
  view["plays"].append(oldDraw);
  view["plays"].append(curDraw);
  Match::Plays::receive();
  Match::Plays::tick();
  assert(Match::Plays::drawn.size() == 1 && Match::Plays::drawn[0] == "1");
  assert(Match::Plays::drawnTurnLabel == "Drew New Swamp");
  // Simulate >6.5s elapsed during own turn: card stays highlighted.
  Match::Plays::drawAt = SDL_GetTicks() - 7000;
  Match::Plays::tick();
  assert(Match::Plays::drawn.size() == 1 && Match::Plays::drawnTurnLabel == "Drew New Swamp");
  // Playing the drawn card clears its hand badge while keeping turn memory.
  view["hand"].resize(1);
  Match::Plays::tick();
  assert(Match::Plays::drawn.empty() && Match::Plays::drawnTurnLabel == "Drew New Swamp");
  // Advancing to a new turn clears previous turn's draw label completely.
  view["turn"] = 5;
  Match::Plays::tick();
  assert(Match::Plays::drawn.empty() && Match::Plays::drawnTurnLabel.empty());
  Match::Plays::seen = Match::Plays::drawTurn = Match::Plays::untapTurn = 0;
  Match::Plays::drawn.clear();
  Match::Plays::untapped.clear();
  Match::Plays::drawLabel.clear();
  Match::Plays::drawnTurnLabel.clear();
  Match::Plays::queue.clear();
  Match::clearFaces();
  Match::handOrder.clear();
  Match::sent = Match::renderedRevision = me = -1;
  view = J();
  controller = online = ready = server.connected = false;
  cout << "PASS SDL priority input, repeat and stale suppression, phase strip, "
          "bumper, controller A, early pass, combat confirm, private reorder\n";
}
void motionTest() {
  layout(.075f);
  auto before = live[table.s.hand.front()];
  action('m');
  layout(0);
  auto after = live[table.s.hand.front()];
  assert(motion == Strong && before.x == after.x && before.y == after.y &&
         before.a == after.a);
  cout << "PASS mid-deal intensity switch without position jump\n";
  for (auto mode : {Natural, Strong, Smooth, Reduced, Instant}) {
    motion = mode;
    deal();
    layout(1);
    mx = 640;
    my = 667;
    press();
    int id = drag;
    assert(id);
    mx = 440;
    my = 310;
    layout(.016f);
    assert(live[id].x == mx && live[id].y == my);
    if (mode < Smooth)
      assert(live[id].a > 0);
    drop();
    layout(.032f);
    assert(table.s.board.back().p.x == 440);
    if (mode < Smooth)
      assert(live[id].x < 440);
    if (mode == Instant)
      assert(live[id].x == 440);
    layout(1);
    assert(live[id].x == 440 && live[id].y == 310);
    action('t');
    layout(.03f);
    action('t');
    layout(1);
    assert(abs(live[id].a) < .001f);
  }
  for (auto mode : {Natural, Strong}) {
    Pose target{420, 620, 0};
    Gesture a, b;
    Pose p = a.sample({}, target, .1f, mode, 9), q{};
    for (int i = 0; i < 24; i++)
      q = b.sample(q, target, 1.f / 240, mode, 9);
    assert(hypotf(p.x - q.x, p.y - q.y) < .001f);
    Pose redirect{140, 240, 90};
    q = b.sample(q, redirect, 0, mode, 9);
    assert(hypotf(p.x - q.x, p.y - q.y) < .001f);
    q = b.sample(q, redirect, 1, mode, 9);
    assert(q.x == 140 && q.y == 240 && q.a == 90);
  }
  motion = Natural;
  deal();
  cout << "PASS five motion modes, pointer lock, release, settle, frame "
          "subdivision and redirection\n";
}
void test() {
  layout(1);
  assert(table.s.hand.size() == 7);
  mx = 640;
  my = 667;
  int i = hit();
  assert(i);
  gamebutton(0);
  assert(drag == i);
  mx = 400;
  my = 300;
  layout(.01);
  gamebutton(0);
  assert(table.s.board.size() == 1);
  gamebutton(2);
  assert(table.s.board[0].p.a == 90);
  layout(.01);
  assert(hit() == i);
  gamebutton(2);
  assert(!table.s.board[0].p.a);
  action('i');
  assert(inspect == i);
  cancel();
  assert(selected == i);
  action('a');
  mx = 420;
  cancel();
  assert(table.s.board[0].p.x == 400);
  action('u');
  action('u');
  action('u');
  assert(table.held(i));
  layout(1);
  mx = 640;
  my = 667;
  action('a');
  mx = 100;
  drop();
  assert(table.s.hand.front() == i);
  action('d');
  int j = selected;
  layout(.018);
  mx = live[j].x;
  my = live[j].y;
  assert(hit() == j);
  action('a');
  assert(drag == j);
  mx = 300;
  my = 300;
  drop();
  assert(!table.held(j));
  table.place(i, {300, 300, 0});
  assert(table.s.board.size() == 2);
  action('s');
  action('d');
  assert(table.s.deck.size() == 31);
  assert(table.history.empty());
  while (table.draw()) {
  }
  assert(table.s.hand.size() == 38);
  deal();
  layout(1);
  cout << "PASS deal, drag, retarget, turn, inspect, cancel, undo, reorder, "
          "draw during shuffle, exhaustion, redeal\n";
}
int main(int argc, char **argv) {
  string mode = argc > 1 ? argv[1] : "";
  bool testing = mode == "--test", bench = mode == "--baseline";
  online = mode == "--seat";
  J config;
  if (online) {
    string line, err;
    if (!getline(cin, line))
      return 2;
    istringstream source(line);
    if (!Json::parseFromStream(Json::CharReaderBuilder(), source, &config,
                               &err))
      return 2;
    loadOptions(config);
    server.start(config);
  }
  if (testing)
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  SDL_SetAppMetadata("Hearth • Practice", "P3.10", "local.hearth.practice");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !TTF_Init() ||
      !SDL_CreateWindowAndRenderer("Hearth   /   Practice   P3.10", 1280, 800,
                                   SDL_WINDOW_RESIZABLE |
                                       SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                       (testing ? SDL_WINDOW_HIDDEN : 0),
                                   &w, &r)) {
    cerr << SDL_GetError();
    return 1;
  }
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  SDL_SetRenderVSync(r, 1);
  if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 48000};
    audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                      nullptr, nullptr);
    if (audio)
      SDL_ResumeAudioStreamDevice(audio);
  }
  assets();
  SDL_SetRenderLogicalPresentation(r, online ? 1600 : 1280, 800,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  if (online) {
    SDL_SetWindowTitle(w, ("Hearth   /   " + config["name"].asString() +
                           "   /   Private table   P3.10")
                              .c_str());
    SDL_Rect available{};
    int width = 1600;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(w), &available))
      width = min(width, min(available.w - 48, (available.h - 80) * 2));
    width = max(width, 800);
    SDL_SetWindowSize(w, width, width / 2);
    SDL_SetWindowPosition(w, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  } else
    deal();
  if (testing) {
    motionTest();
    test();
    inputTest();
    priorityInputTest();
  }
  ofstream frames;
  if (bench) {
    frames.open("evidence/P3.10.csv");
    frames << "frame,ms\n";
  }
  cout << SDL_GetCurrentVideoDriver() << " " << SDL_GetRendererName(r) << endl;
  Uint64 last = SDL_GetTicksNS();
  for (int f = 0; running; f++) {
    Uint64 now = SDL_GetTicksNS();
    float dt = (now - last) / 1e9f;
    last = now;
    if (online) {
      audioFocus = SDL_GetKeyboardFocus() == w;
      syncRoom();
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      SDL_ConvertEventToRenderCoordinates(r, &e);
      event(e);
    }
    if (bench) {
      if (f)
        frames << f << "," << dt * 1000 << "\n";
      if (f == 30) {
        layout(1);
        mx = 640;
        my = 667;
        press();
      }
      if (f > 30 && f <= 95) {
        mx = 640 - (f - 30) * 3;
        my = 667 - (f - 30) * 5;
      }
      if (f == 96 && drag)
        action('a');
      if (f == 98 || f == 101)
        action('t');
      if (f == 120 || f == 175)
        action('i');
      if (f == 180)
        action('d');
      if (f == 181)
        action('s');
      if (f == 300)
        break;
    }
    cursor(min(.05f, dt));
    layout(dt);
    ink(0);
    SDL_RenderClear(r);
    render();
    if (testing || (bench && f == 150 && SDL_getenv("HEARTH_SCREENSHOT"))) {
      auto s = SDL_RenderReadPixels(r, nullptr);
      assert(s);
      SDL_SavePNG(s, testing ? "evidence/table.png" : "evidence/inspect.png");
      SDL_DestroySurface(s);
    }
    SDL_RenderPresent(r);
    if (testing)
      break;
    auto elapsed = SDL_GetTicksNS() - now;
    if (!bench && elapsed < 4000000)
      SDL_DelayNS(4000000 - elapsed);
  }
  if (audio)
    SDL_DestroyAudioStream(audio);
  for (auto &[k, v] : fonts)
    TTF_CloseFont(v);
  TTF_Quit();
  SDL_DestroyRenderer(r);
  SDL_DestroyWindow(w);
  SDL_Quit();
  return 0;
}
