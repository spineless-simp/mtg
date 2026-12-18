// Per-window presentation. All boards use the same public table coordinates.
struct BoardMap {
  float x, y, w, h;
  float scale() const { return min((w - 32) / 1240, (h - 86) / 360); }
  float left() const { return x + w / 2 - 620 * scale(); }
  float top() const { return y + 53 + (h - 67) / 2 - 379 * scale(); }
};
BoardMap panel(int i) {
  int n = view["seats"].size(), active = view["turn"].asInt();
  if (n == 2)
    return {16, 78.f + 354 * i, 1248, 344};
  if (n == 4)
    return {16.f + 630 * (i % 2), 78.f + 354 * (i / 2), 618, 344};
  if (n == 1 || i == active)
    return {16, 78, n == 1 ? 1248.f : 772.f, 698};
  return {800, 78.f + 354 * ((i + 3 - active) % 3 - 1), 464, 344};
}
void pingChime() {
  if (!chimes || !audio || SDL_GetAudioStreamQueued(audio) > 48000)
    return;
  float samples[14400];
  for (int i = 0; i < 14400; i++) {
    float t = i / 48000.f;
    samples[i] = .044f * min(1.f, t * 150) * expf(-16 * t) *
                 (sinf(t * 4142.f) + .35f * sinf(t * 6213.f));
  }
  SDL_PutAudioStreamData(audio, samples, sizeof samples);
}
void drawPings(int target, float left = 0, float top = 0, float scale = 1) {
  for (int i = 0; i < int(view["seats"].size()); i++) {
    const auto &p = player(i)["ping"];
    if (!p.isArray() || p[0].asInt() != target || !pingStart[i])
      continue;
    float age = (SDL_GetTicks() - pingStart[i]) / 1000.f;
    if (age >= 3.2f)
      continue;
    float x = left + p[1].asFloat() * scale, y = top + p[2].asFloat() * scale;
    if (scale == 1) {
      x = clamp(x, 55.f, 1220.f);
      y = clamp(y, 234.f, 520.f);
    }
    Color c = seatColors[i];
    if (motion < Reduced)
      for (int j = 0; j < 3; j++) {
        float t = (age - j * .34f) / 1.05f;
        if (t < 0 || t > 1)
          continue;
        ink(c, int(245 * (1 - t)));
        for (int k = 0; k < 3; k++) {
          float radius = 9 + k + 52 * sqrtf(scale) * t;
          SDL_FPoint ring[65];
          for (int v = 0; v <= 64; v++)
            ring[v] = {x + radius * cosf(v * .09817477f),
                       y + radius * sinf(v * .09817477f)};
          SDL_RenderLines(r, ring, 65);
        }
      }
    if (scale < .25f) {
      diamond(x, y, 8, dark);
      diamond(x, y, 6, c);
      continue;
    }
    diamond(x, y, 12, dark);
    diamond(x, y, 9, c);
    diamond(x, y, 4, dark);
    string name = player(i)["name"].asString().substr(0, 12);
    if (scale < 1) {
      auto b = panel(target);
      x = clamp(x, b.x + 65, b.x + b.w - 65);
    }
    box(x - 63, y - 47, 126, 27, 8, dark);
    label(name, x, y - 34, 15, c);
  }
}
void pingHere(bool clear) {
  if (mx >= 1280 && !clear)
    return;
  int target = seat();
  float x = mx, y = my;
  if (wide && !clear) {
    target = -1;
    for (int i = 0; i < int(view["seats"].size()); i++) {
      auto b = panel(i);
      if (over(b.x, b.y + 50, b.w, b.h - 50)) {
        x = (mx - b.left()) / b.scale();
        y = (my - b.top()) / b.scale();
        target = i;
        break;
      }
    }
    if (target < 0)
      return;
  } else if (!clear && (my < 195 || my > 550))
    return;
  J data;
  data["target"] = clear ? -1 : target;
  data["x"] = int(clamp(x, 48.f, 1196.f));
  data["y"] = int(clamp(y, 210.f, 534.f));
  sendCmd("ping", data);
}
void drawWide() {
  for (int i = 0; i < int(view["seats"].size()); i++) {
    auto b = panel(i);
    float s = b.scale();
    const auto &p = player(i);
    bool active = i == view["turn"].asInt();
    box(b.x, b.y, b.w, b.h, 14, active ? gold : 0x49655b);
    box(b.x + 2, b.y + 2, b.w - 4, b.h - 4, 12, active ? 0x25483e : 0x1a3431);
    rect(b.x + 12, b.y + 51, b.w - 24, 1, 0x527166);
    label(p["name"].asString().substr(0, 14) + (i == me ? " (you)" : ""),
          b.x + 18, b.y + 26, 18, active ? gold : cream, false);
    label("Life " + p["life"].asString() + "   Hand " + p["hand"].asString() +
              "   Deck " + p["deck"].asString(),
          b.x + b.w - 125, b.y + 26, 15, cream);
    if (p["deck"].asInt())
      card(0, {b.left() + 1120 * s, b.top() + 308 * s, 0}, s, false);
    if (p["board"].empty())
      label("No cards in play", b.x + b.w / 2, b.y + b.h / 2, 17, 0x9fb9ab);
    for (auto &c : p["board"]) {
      Pose a = {b.left() + c["x"].asFloat() * s, b.top() + c["y"].asFloat() * s,
                c["a"].asFloat()};
      card(c["down"].asBool() ? 0 : c["id"].asInt(), a, s, false);
      if (c["count"].asInt()) {
        box(a.x + 7, a.y - 22, 32, 23, 6, dark);
        label(c["count"].asString(), a.x + 23, a.y - 11, 14, gold);
      }
    }
    label("Tokens " + p["tokens"].asString() + "     Discard " +
              to_string(p["discard"].size()) + "     Shown " +
              to_string(p["reveal"].size()) + "     d6 " + p["die"].asString(),
          b.x + b.w / 2, b.y + b.h - 22, 15, cream);
    drawPings(i, b.left(), b.top(), s);
    controls.push_back({b.x, b.y, b.w, b.h, "", char('1' + i)});
  }
}
void sidebar(bool enabled) {
  rect(1280, 0, 320, 800, 0x101f20);
  rect(1280, 0, 1, 800, 0x51635a);
  if (!ready)
    return;
  int active = view["turn"].asInt();
  label("CURRENT TURN", 1300, 26, 14, gold, false);
  label(player(active)["name"].asString().substr(0, 13), 1300, 57, 21, cream,
        false);
  if (enabled && active == me)
    control(1470, 20, 115, 46, "Pass turn", 'p', true);
  if (enabled) {
    control(1296, 95, 139, 39, "My seat", 'B', !wide && watch < 0);
    control(1443, 95, 141, 39, "Whole table", 'y', wide);
    control(1296, 144, 185, 38, autoWide ? "Auto view   On" : "Auto view   Off",
            'u', autoWide);
    control(1488, 144, 96, 38, chimes ? "Chime on" : "Muted", 'C', chimes);
  }
  label("TABLE LOG", 1300, 222, 16, gold, false);
  const auto &log = view["log"];
  bool house = view.isMember("casual");
  int rows = house ? 7 : 9;
  int n = log.size();
  logOffset = clamp(logOffset, 0, max(0, n - rows));
  if (n > rows) {
    control(1470, 203, 52, 33, "Up", '{');
    control(1529, 203, 55, 33, "Down", '}');
  }
  for (int j = 0; j < rows && n > j + logOffset; j++) {
    const auto &line = log[n - 1 - j - logOffset];
    float y = 260 + j * 56;
    rect(1299, y - 14, 282, 1, 0x293f3c);
    label(line[0].asString().substr(0, 20), 1300, y + 3, 14, 0xb7cbbd, false);
    label(line[1].asString(), 1300, y + 25, 17, cream, false);
  }
  if (!house) {
    label("Middle click or Q to ping", 1440, 778, 16, gold);
    return;
  }
  const auto &c = view["casual"];
  string actor = c["actor"].asString(), name = player(me)["name"].asString();
  rect(1296, 650, 288, 1, 0x51635a);
  label("House rules   /   " + c["life"].asString() + " life   /   " +
        c["hand"].asString() + " cards", 1440, 673, 16, gold);
  if (c["pending"].asBool()) {
    label(actor + " requests undo · " + c["action"].asString(),1440,704,15,cream);
    bool voted = actor == name;
    for (const auto &v : c["approved"])
      voted |= v.asString() == name;
    if (enabled && !voted) {
      control(1296,729,139,42,"Approve",'+',true);
      control(1443,729,141,42,"Decline",'-');
    } else
      label("Waiting for all seats",1440,752,16,cream);
  } else if (enabled && actor == name) {
    label("Everyone must agree",1440,704,15,cream);
    control(1296,729,288,42,"Request undo · " + c["action"].asString(),'~');
  } else {
    label("Only public changes can be undone.",1440,718,15,cream);
    label("Revealed cards stay known.",1440,748,15,cream);
  }
}
