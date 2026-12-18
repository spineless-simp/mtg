// Network play shares practice card movement and hit testing. Only the
// authenticated snapshot may change the local table in this mode.
#include "network.hpp"
Link server;
bool online = false, ready = false, unplugged = false, hiddenDrop = false;
J view;
int me = -1, watch = -1, zone = -1, zonePage = 0;
bool wide = false, autoWide = true, chimes = true, followPending = false;
int logOffset = 0;
string optionsFile;
bool audioFocus = false;
void loadOptions(const J &config) {
  optionsFile = config["options"].asString();
  bool follow, notify;
  if (!optionsFile.empty() && (ifstream(optionsFile) >> follow >> notify)) {
    autoWide = follow;
    chimes = notify;
  }
}
void saveOptions() {
  if (optionsFile.empty())
    return;
  string first, line, rest;
  if (ifstream in(optionsFile); getline(in, first))
    while (getline(in, line))
      rest += line + "\n";
  ofstream out(optionsFile);
  out << autoWide << " " << chimes << "\n" << rest;
}
Uint64 pingStart[4]{};
constexpr Color seatColors[] = {0xffce74, 0x7ce5d2, 0xfaaea5, 0xc7b7ff};
void pingChime();
void pingHere(bool clear);
void followTurn() {
  if (!followPending || drag || inspect || zone >= 0 ||
      view["choice"].asInt() || view["paused"].asBool())
    return;
  followPending = false;
  if (autoWide) {
    wide = view["turn"].asInt() != me;
    watch = -1;
  }
}
string notice;
Uint64 until = 0;
void card(int, Pose, float, bool);
void action(char);
void cancel();
void drop();
void hint(string text) {
  notice = text;
  until = SDL_GetTicks() + 2250;
}
int seat() { return watch < 0 ? me : watch; }
const J &player(int n) { return view["seats"][n]; }
bool down(int id) {
  for (auto &c : player(me)["board"])
    if (c["id"].asInt() == id)
      return c["down"].asBool();
  return false;
}
namespace Match {
void update();
void loadBindings();
extern int sent;
void cancelPickup();
}
void syncRoom() {
  bool wasReady = ready;
  J next;
  {
    lock_guard lock(server.guard);
    fill(begin(awaitingDrop), end(awaitingDrop), false);
    if (server.moving)
      awaitingDrop[server.moving] = true;
    for (const auto &request : server.queue)
      if (request["cmd"] == "place" || request["cmd"] == "hand")
        awaitingDrop[request["id"].asInt()] = true;
    ready = server.connected;
    unplugged = server.offline;
    if (!server.warning.empty()) {
      hint(server.warning);
      Match::sent = -1;
      Match::cancelPickup();
      server.warning.clear();
    }
    const J &current = view, &incoming = server.snapshot;
    if (ready && (me < 0 || current["rev"] != incoming["rev"] ||
                  (incoming.isMember("engine") &&
                   current["priority"]["version"] != incoming["priority"]["version"])))
      next = incoming;
  }
  if (!ready) {
    if (view.isMember("engine")) Match::update();
    walking = false;
    drag = inspect = 0;
    return;
  }
  if (!wasReady)
    Match::loadBindings();
  if (next.isMember("engine") || (next.isNull() && view.isMember("engine"))) {
    if (!next.isNull()) {
      view = move(next);
      me = view["me"].asInt();
    }
    Match::update();
    return;
  }
  if (next.isNull()) {
    followTurn();
    return;
  }
  if (me < 0 || next["turn"] != view["turn"])
    followPending = true;
  bool ring = false;
  for (int i = 0; i < int(next["seats"].size()); i++) {
    auto &ping = next["seats"][i]["ping"];
    if (!ping.isArray() || !wasReady)
      pingStart[i] = 0;
    else if (me >= 0 && i < int(view["seats"].size()) &&
             ping != player(i)["ping"]) {
      pingStart[i] = SDL_GetTicks();
      ring = true;
    }
  }
  if (ring && audioFocus)
    pingChime();
  view = move(next);
  me = view["me"].asInt();
  auto &own = player(me);
  State s;
  s.deck.resize(own["deck"].asInt());
  for (auto &v : view["hand"])
    s.hand.push_back(v.asInt());
  for (auto &v : own["board"])
    s.board.push_back({v["id"].asInt(),
                       {v["x"].asFloat(), v["y"].asFloat(), v["a"].asFloat()}});
  auto present = [&](int id) {
    return find(s.hand.begin(), s.hand.end(), id) != s.hand.end() ||
           any_of(s.board.begin(), s.board.end(),
                  [&](auto c) { return c.id == id; });
  };
  if (!present(selected))
    selected = 0;
  if (!present(drag) || view["paused"].asBool() || view["choice"].asInt()) {
    drag = 0;
    walking = false;
  }
  if (view["choice"].asInt()) {
    wide = false;
    watch = zone = -1;
    inspect = 0;
  }
  if (watch >= 0 && inspect) {
    const auto &shown = player(watch);
    bool publicCard = false;
    for (const auto &c : shown["board"])
      publicCard |= c["id"].asInt() == inspect;
    for (auto key : {"discard", "reveal"})
      for (const auto &c : shown[key])
        publicCard |= c.asInt() == inspect;
    if (!publicCard)
      inspect = 0;
  }
  table.s = move(s);
  followTurn();
}
void sendCmd(string name, J params = {}) {
  if (!ready)
    return;
  params["cmd"] = name;
  if (!server.send(params, view["rev"].asInt()))
    hint("Waiting for server");
}
void netPlace(Pose p, int index = -1) {
  J data;
  awaitingDrop[drag] = true;
  data["id"] = drag;
  if (index >= 0) {
    data["index"] = index;
    sendCmd("hand", data);
  } else {
    data["x"] = int(roundf(clamp(p.x, 84.f, 936.f)));
    data["y"] = int(roundf(clamp(p.y, 281.f, 477.f)));
    data["a"] = int(p.a);
    data["down"] = table.held(drag) ? hiddenDrop : down(drag);
    sendCmd("place", data);
  }
}
const J &zoneList() { return player(seat())[zone == 0 ? "discard" : "reveal"]; }
int boardHit() {
  auto &b = player(seat())["board"];
  for (int i = int(b.size()) - 1; i >= 0; --i) {
    auto &v = b[i];
    if (inside({v["x"].asFloat(), v["y"].asFloat(), v["a"].asFloat()}, mx, my))
      return v["id"].asInt();
  }
  return 0;
}
void roomKey(char key) {
  if (key == 'l') {
    server.toggle();
    cancel();
    inspect = drag = 0;
    ready = false;
    return;
  }
  if (!ready)
    return;
  if (key == 'b') {
    if (inspect || drag)
      cancel();
    else if (zone >= 0)
      zone = -1;
    else if (wide)
      wide = false;
    else if (watch >= 0)
      watch = -1;
    else
      selected = 0;
    return;
  }
  if (inspect) {
    if (key == 'a' || key == 'i')
      inspect = 0;
    return;
  }
  if (key == 'z') {
    sendCmd(view["paused"].asBool() ? "resume" : "suspend");
    return;
  }
  if (view["paused"].asBool())
    return;
  if (view["choice"].asInt()) {
    if (key == 'k' || key == 'o')
      sendCmd(key == 'k' ? "keep" : "bottom");
    return;
  }
  if (zone >= 0)
    return;
  if (!drag) {
    if (key == 'y') {
      wide = !wide;
      watch = -1;
      return;
    }
    if (key == 'u') {
      autoWide = !autoWide;
      saveOptions();
      followPending = autoWide;
      followTurn();
      return;
    }
    if (key == 'C') {
      chimes = !chimes;
      saveOptions();
      return;
    }
    if (key == 'p') {
      sendCmd("pass");
      return;
    }
  }
  if (key >= '1' && key <= '4' && !drag) {
    wide = false;
    int idx = key - '1';
    if (idx < int(view["seats"].size()))
      watch = idx == me ? -1 : idx;
    return;
  }
  if ((key == 'q' || key == 'w') && !drag) {
    pingHere(key == 'w');
    return;
  }
  if (wide)
    return;
  if (watch >= 0) {
    if (key == 'i' || key == 'a')
      inspect = boardHit();
    return;
  }
  if (drag && key != 'a' && key != 't')
    return;
  if (key == 'a' && !drag && !hit() && inside({}, mx, my))
    key = 'd';
  int id = my >= 757 ? selected : (hit() ? hit() : selected);
  if (key == 'd' || key == 's' || key == 'e' || key == 'r') {
    sendCmd(key == 'd'   ? "draw"
            : key == 's' ? "shuffle"
            : key == 'e' ? "peek"
                         : "roll");
    if (key == 's')
      shuffleTime = .36;
    sound();
    return;
  }
  if (key == '+' || key == '=' || key == '-' || key == 'n' || key == 'j') {
    J data;
    data["delta"] = (key == '-' || key == 'j') ? -1 : 1;
    sendCmd(key == 'n' || key == 'j' ? "token" : "life", data);
    return;
  }
  if (key == 'h') {
    hiddenDrop = !hiddenDrop;
    return;
  }
  if (key == 't' && drag) {
    offset.a = 90 - offset.a;
    return;
  }
  if (key == 't' || key == 'x' || key == 'c' || key == 'v' || key == ']' ||
      key == '[') {
    if (!id) {
      hint("Select a card first");
      return;
    }
    J data;
    data["id"] = id;
    if (key == '[' || key == ']')
      data["delta"] = key == ']' ? 1 : -1;
    if (table.held(id) && key != 'c' && key != 'v') {
      hint("Place the card first");
      return;
    }
    sendCmd(key == 't'   ? "turn"
            : key == 'x' ? "flip"
            : key == 'c' ? "discard"
            : key == 'v' ? "reveal"
                         : "counter",
            data);
    return;
  }
}
struct Control {
  float x, y, b, h;
  string title;
  char key;
};
vector<Control> controls;
bool over(float x, float y, float b, float h) {
  return mx >= x && my >= y && mx < x + b && my < y + h;
}
void control(float x, float y, float b, float h, string title, char key,
             bool accent = false) {
  controls.push_back({x, y, b, h, title, key});
  box(x, y, b, h, 6,
      over(x, y, b, h) ? 0x53675e
      : accent         ? 0x795938
                       : 0x293f3c);
  label(title, x + b / 2, y + h / 2, 15, cream);
}
#include "overview.hpp"
void roomPress() {
  if (inspect || drag) {
    action('a');
    return;
  }
  for (auto it = controls.rbegin(); it != controls.rend(); ++it)
    if (over(it->x, it->y, it->b, it->h)) {
      char k = it->key;
      if (view.isMember("casual") && (k == '~' || k == '+' || k == '-')) {
        sendCmd(k == '~' ? "request_undo" : k == '+' ? "approve_undo" : "reject_undo");
        return;
      }
      if (k == '{' || k == '}') {
        logOffset += k == '{' ? 1 : -1;
        return;
      }
      if (k == 'D' || k == 'V') {
        zone = k == 'D' ? 0 : 1;
        zonePage = 0;
      } else if (k == '<')
        zonePage = max(0, zonePage - 1);
      else if (k == '>')
        zonePage++;
      else if (k == 'B') {
        wide = false;
        watch = zone = -1;
      } else
        action(k);
      return;
    }
  if (zone >= 0) {
    if (over(100, 200, 1080, 450)) {
      int idx = zonePage * 24 + int(my - 200) / 150 * 8 + int(mx - 100) / 135;
      if (idx < int(zoneList().size())) {
        int id = zoneList()[idx].asInt();
        if (watch >= 0)
          inspect = id;
        else {
          J data;
          data["id"] = id;
          data["index"] = 40;
          sendCmd("hand", data);
          zone = -1;
        }
      }
    }
    return;
  }
  if (mx < 1280 && !wide && my > 195 && my < 760)
    action('a');
}
void renderRoom() {
  controls.clear();
  SDL_RenderTexture(r, felt, nullptr, nullptr);
  rect(0, 0, 1280, 64, dark);
  label("H E A R T H", 22, 22, 19, cream, false);
  label(view.isMember("casual") ? "CASUAL   /   MANUAL" : "FREE TABLE", 22, 44, 12, gold, false);
  bool paused = ready && view["paused"].asBool();
  bool choosing = ready && view["choice"].asInt();
  if (ready)
    control(1038, 12, 110, 40, paused ? "Resume" : "Suspend", 'z', paused);
  control(1155, 12, 112, 40, unplugged ? "Reconnect" : "Disconnect", 'l');
  sidebar(ready && !paused && !choosing && zone < 0 && !inspect);
  if (!ready) {
    label(unplugged ? "Seat disconnected" : "Connecting to private table…", 640,
          355, 30, cream);
    label(unplugged ? "L   Reconnect to the same seat"
                    : "Retrying automatically",
          640, 408, 19, gold);
  } else {
    auto &shown = player(seat());
    bool home = watch < 0;
    bool enabled = !paused && !choosing && zone < 0 && !inspect;
    if (wide && enabled) {
      label("Whole table     /     Click a board to focus", 596, 32, 19, cream);
      drawWide();
    } else {
      if (enabled && home) {
        string names[] = {"Draw",    "Shuffle",
                          "Peek",    hiddenDrop ? "Face down" : "Face up",
                          "Roll d6", modeNames[motion],
                          "Fan",     "Rows"};
        string keys = "dsehrmfg";
        for (int i = 0; i < 8; i++)
          control(177 + i * 107, 12, 101, 40, names[i], keys[i],
                  (i == 3 && hiddenDrop) || (i == 7 && snap));
      } else if (!home && enabled)
        control(175, 12, 190, 40, "Back to my seat", 'B', true);
      int n = view["seats"].size();
      float width = 1256.f / n;
      for (int i = 0; i < n; i++) {
        auto &s = player(i);
        float x = 12 + i * width;
        box(x, 72, width - 6, 119, 9, i == seat() ? 0x48594a : 0x172e2b);
        if (i == view["turn"].asInt())
          rect(x + 8, 72, width - 22, 3, gold);
        if (enabled)
          controls.push_back({x, 72, width - 6, 119, "", char('1' + i)});
        label(to_string(i + 1) + "   " + s["name"].asString().substr(0, 14) +
                  (i == me ? "  (you)" : ""),
              x + 13, 92, 16, i == seat() ? gold : cream, false);
        label("Life " + s["life"].asString() + "    d6 " + s["die"].asString() +
                  "    Tokens " + s["tokens"].asString(),
              x + 13, 118, 14, cream, false);
        label("Hand " + s["hand"].asString() + "    Deck " +
                  s["deck"].asString(),
              x + 13, 142, 14, cream, false);
        label("Discard " + to_string(s["discard"].size()) + "    Shown " +
                  to_string(s["reveal"].size()),
              x + 13, 166, 13, gold, false);
        float scale = min(.19f, (width - 191) / 1250);
        for (auto &c : s["board"]) {
          card(c["down"].asBool() ? 0 : c["id"].asInt(),
               {x + 178 + c["x"].asFloat() * scale,
                89 + (c["y"].asFloat() - 160) * scale, c["a"].asFloat()},
               scale, false);
        }
        if (i != seat())
          drawPings(i, x + 178, 89 - 160 * scale, scale);
      }
      rect(0, 551, 1280, 249, 0x0b191c, 160);
      if (shown["board"].empty() && !drag) {
        label(home ? "Drag a card here" : "No cards on this board", 493, 343,
              25, cream);
        label(home ? "Choose Face down before placing a hidden card"
                   : "Select your name to return",
              493, 378, 16, gold);
      }
      if (home && snap)
        for (int y : {310, 468})
          for (int x = 50; x < 975; x += 14)
            rect(x, y, 7, 1, gold, 75);
      int hover = home ? hit() : boardHit();
      for (auto &c : shown["board"]) {
        int id = c["id"].asInt();
        if (home && id == drag)
          continue;
        Pose p =
            home ? live[id]
                 : Pose{c["x"].asFloat(), c["y"].asFloat(), c["a"].asFloat()};
        card(c["down"].asBool() ? 0 : id, p, 1,
             id && (id == hover || (home && selected == id)));
        if (c["count"].asInt()) {
          box(p.x + 13, p.y - 62, 43, 29, 8, dark);
          label(c["count"].asString(), p.x + 34, p.y - 48, 17, gold);
        }
      }
      if (shown["deck"].asInt()) {
        int layers = home && motion < Reduced && shuffleTime > 0 ? 5 : 1;
        for (int j = 0; j < layers; j++) {
          float d =
              layers == 1 ? 0 : sinf(shuffleTime * 36 + j) * shuffleTime * 55;
          card(0, {1120 + d, 308, d * .22f}, 1, false);
        }
      }
      label("DECK    " + shown["deck"].asString(), 1120, 402, 15, gold);
      if (enabled) {
        control(1015, 427, 102, 37,
                "Discard " + to_string(shown["discard"].size()), 'D');
        control(1123, 427, 110, 37,
                "Shown " + to_string(shown["reveal"].size()), 'V');
        if (home) {
          control(1015, 475, 50, 35, "−", '-');
          control(1183, 475, 50, 35, "+", '+');
          label("Life  " + shown["life"].asString(), 1124, 493, 18, cream);
        }
      }
      drawPings(seat());
      if (home) {
        label("HAND  /  " + to_string(table.s.hand.size()), 22, 578, 14, gold,
              false);
        for (int i : table.s.hand)
          if (i != drag)
            card(i, live[i], 1, i == selected || i == hover);
        if (drag)
          card(down(drag) ? 0 : drag, live[drag], 1.06, true);
        if (enabled) {
          string names[] = {"Turn",    "Flip",    "Discard",
                            "Reveal",  "Count −", "Count +",
                            "Token −", "Token +", "Clear ping"};
          string keys = "txcv[]jnw";
          for (int i = 0; i < 9; i++)
            control(12 + i * 140, 757, 134, 36, names[i], keys[i]);
        }
      } else {
        label("Viewing " + shown["name"].asString(), 640, 633, 26, cream);
        label("Click a public card to inspect    /    Q to ping    /    Esc to "
              "return",
              640, 681, 17, gold);
      }
      if (!drag && home)
        label("Middle click   Ping       •       Select a seat above to focus  "
              "     • "
              "      Manual rules, no rewards",
              640, 574, 15, cream);
    }
    if (zone >= 0 && !paused && !choosing) {
      rect(0, 64, 1280, 736, 0x0b191c, 249);
      label(zone ? "Revealed cards" : "Discard pile", 640, 119, 26, cream);
      label(home ? "Select a card to return it to your hand"
                 : "Select a card to inspect",
            640, 163, 16, gold);
      auto &list = zoneList();
      zonePage = min(zonePage, max(0, (int(list.size()) - 1) / 24));
      for (int j = 0; j < 24 && zonePage * 24 + j < int(list.size()); j++)
        card(list[zonePage * 24 + j].asInt(),
             {167.f + j % 8 * 135, 275.f + j / 8 * 150, 0}, .86, false);
      if (zonePage)
        control(370, 695, 140, 42, "Previous", '<');
      if (int(list.size()) > (zonePage + 1) * 24)
        control(770, 695, 140, 42, "Next", '>');
      control(570, 695, 140, 42, "Close", 'b');
    }
    if (choosing && !paused) {
      rect(0, 64, 1280, 736, 0x081614, 235);
      label("Private peek", 640, 144, 26, cream);
      card(view["choice"].asInt(), {640, 373, 0}, 2.35, false);
      control(437, 603, 195, 48, "Keep on top", 'k', true);
      control(647, 603, 195, 48, "Put on bottom", 'o');
    }
    if (paused) {
      rect(0, 64, 1280, 736, 0x081614, 224);
      label("Table suspended", 640, 362, 32, cream);
      label("Your cards and pending choices are saved. Select Resume to "
            "continue.",
            640, 415, 18, gold);
    }
    if (inspect && !paused) {
      rect(0, 0, 1280, 800, 0x071010, 215);
      card(inspect, {640, 385, 0}, 4.25, false);
      label("Click or press Esc to close", 640, 760, 17, cream);
    }
  }
  if (SDL_GetTicks() < until) {
    box(405, 503, 470, 42, 8, dark);
    label(notice.substr(0, 48), 640, 524, 16, gold);
  }
  if (controller) {
    diamond(mx, my, 9, dark);
    diamond(mx, my, 6, gold);
  }
}
