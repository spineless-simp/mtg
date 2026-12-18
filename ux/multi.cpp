#include "layout.hpp"
#include "render.hpp"
#include "seat.hpp"
#include <set>
using Layout::Rect;
constexpr unsigned paper = 0xffebca, amber = 0xf7cd82;
unsigned colors[] = {0x9ee0cf, 0xffb895, 0xaacfff, 0xdbbbff};
void title(string str, float x, float y, float h, float limit,
           unsigned col = paper, bool serif = true) {
  if (str.empty())
    return;
  textAt(str, x, y, min(h, limit / lettering(str, serif).ratio), col, serif);
}
void disk(float x, float y, float r, unsigned col, float a = 1) {
  quad(13, {x, y}, 2 * r, 2 * r, 0, 0, col, a);
}
void line(float x, float y, float w, float h, unsigned col, float a = .65) {
  quad(11, {x, y}, w, h, 0, 0, col, a);
}
void badge(float x, float y, string label, unsigned accent = amber,
           float r = 15) {
  disk(x + 1, y + 2, r + 1, 0x080807, .65);
  disk(x, y, r, accent);
  disk(x, y, r - 1.5f, 0x171717);
  title(label, x, y, r * 1.26f, r * 1.65f, accent);
}
string clean(string str) {
  auto dot = str.find("  · ");
  if (dot != string::npos)
    str.erase(dot);
  return str;
}
string counters(const J &map) {
  string out;
  for (auto &key : map.getMemberNames())
    if (map[key].asInt())
      out += (out.empty() ? "" : "  ") + key + " " + map[key].asString();
  return out;
}
// Translate only at draw time. The original prompt, links and answer indices
// remain authoritative for mouse, keyboard and controller submissions.
struct TableCopy {
  const J &prompt;
  string step, message, type;
  bool mine, pending, passing;
  TableCopy(const J &state, int me)
      : prompt(state["prompt"]), step(state["phase"].asString()),
        message(prompt["message"].asString()), type(prompt["type"].asString()),
        mine(state["active"] == me), pending(!state["stack"].empty()),
        passing(type == "SELECT" && prompt["options"][0] == "Pass priority") {}

  string phase() const {
    static const map<string,string> names = {
      {"Starting game","Getting started"}, {"untap step","Untap"},
      {"upkeep","Upkeep"}, {"draw step","Draw"},
      {"precombat main step","Main phase"}, {"begin combat step","Combat"},
      {"declare attackers step","Attackers"}, {"declare blockers step","Blockers"},
      {"first combat damage","First strike damage"}, {"combat damage step","Combat damage"},
      {"end of combat step","End of combat"}, {"postcombat main step","Second main phase"},
      {"end turn step","End step"}, {"end step","End step"}, {"cleanup step","Cleanup"}};
    auto it = names.find(step);
    return it == names.end() ? step : it->second;
  }
  string next() const {
    if (pending) return "Continue";
    if (!mine) return "Continue";
    if (step == "precombat main step") return "To combat";
    if (step == "postcombat main step") return "To end step";
    if (step == "upkeep") return "To draw";
    if (step == "draw step") return "To main phase";
    if (step == "begin combat step") return "To attackers";
    if (step == "end of combat step") return "To second main phase";
    return "Next";
  }
  string question() const {
    if (passing) return "";
    if (type == "ASK" && message.find("ulligan") != string::npos &&
        prompt["options"].size() == 2 && prompt["options"][1] == "Keep")
      return "Keep this hand?";
    if (type == "SELECT" && message == "Select attackers") return "Who will attack?";
    if (type == "SELECT" && message == "Select blockers") return "Who will block?";
    return message;
  }
  // Normal play uses just the advance button. Explicit browsing preserves
  // choices without a visible source, including graveyard abilities.
  int visibleCount(bool browsing) const {
    return passing && !browsing ? 1 : int(prompt["options"].size());
  }
  string action(int i) const {
    auto label = clean(prompt["options"][i].asString());
    if (passing && i == 0) return next();
    if (type == "SELECT" && label == "Done") {
      if (message == "Select attackers") return "Finish choosing attackers";
      if (message == "Select blockers") return "Finish choosing blockers";
    }
    if (type == "ASK" && message.find("ulligan") != string::npos) {
      if (label == "Keep") return "Keep hand";
    }
    return label;
  }
};

struct Face {
  int who = -1, slot = 0, num = 0, parent = 0, count = 1;
  string zone, key, name, meta;
  Pose p;
  float w = 0;
  bool hidden = false, sick = false;
  string power, counter;
  Rect bounds() const {
    bool tap = abs(p.a) > 45;
    float x = w * (tap ? 1.393f : 1), y = w * (tap ? 1 : 1.393f);
    return {p.x - x / 2, p.y - y / 2, x, y};
  }
};
struct Room {
  Seat net;
  J names;
  bool stress = false, engine = false, expanded = false, dirty = true,
       grab = false;
  int n = 0, focus = -1, page = 0, zoneSeat = -1, zoneIndex = -1,
      submitted = -1;
  float mx = 640, my = 395, downX = 0, downY = 0, spread = 88;
  string peek, pressed, hot;
  vector<Layout::Seat> region;
  vector<Face> cards;
  map<string, float> rise;
  vector<string> order;
  map<string, Pose> anim;
  bool browsing = false;
  vector<Rect> buttons;
  vector<int> optionIds;
  const J &v() const { return net.view; }
  const J &player(int i) const { return net.player(i); }
  int absSeat(int i) const { return (i + net.me) % n; }
  int relative(int i) const { return (i + n - net.me) % n; }
  string zoneName(int j) const {
    return j == 0   ? (engine ? "command" : "reveal")
           : j == 1 ? "deck"
           : j == 2 ? "discard"
                    : "exile";
  }
  int turn() const { return v()[engine ? "active" : "turn"].asInt(); }
  string identity(const J &obj) const {
    if (obj.isIntegral())
      return obj.asString();
    return obj["id"].asString();
  }
  Face item(int seat, string zone, const J &obj, int idx) const {
    Face f;
    f.who = seat;
    f.zone = zone;
    string id = identity(obj);
    bool down = obj.isObject() && obj["down"].asBool();
    f.hidden = id.empty() || id == "0" || down;
    f.key = to_string(seat) + "/" + zone + "/" +
            (f.hidden ? "back-" + to_string(idx) : id);
    if (!engine) {
      f.num = stoi(id);
      if (!f.hidden)
        f.slot = f.num;
    }
    if (!f.hidden && engine) {
      f.name = obj["name"].asString();
      f.slot = names.get(f.name, 0).asInt();
      f.power = obj["pt"].asString();
      f.sick = zone == "board" && obj["sick"].asBool() &&
               Layout::isCreature(obj["type"].asString());
      auto keys = obj["counters"].getMemberNames();
      if (!keys.empty())
        f.counter = obj["counters"][keys.front()].asString();
      f.meta = f.power;
      if (obj["damage"].asInt())
        f.meta += "  Damage " + obj["damage"].asString();
      if (f.sick)
        f.meta += "  Summoning sickness";
      if (obj["token"].asBool())
        f.meta += "  Token";
      f.meta += "  " + counters(obj["counters"]);
    } else if (!engine && obj.isObject() && obj["count"].asInt())
      f.meta = "Counters " + obj["count"].asString();
    return f;
  }
  void clearSelection() {
    pressed.clear();
    grab = false;
    peek.clear();
    hot.clear();
  }
  void focusOn(int who) {
    focus = who;
    expanded = false;
    zoneSeat = zoneIndex = -1;
    clearSelection();
    anim.clear();
    dirty = true;
  }
  void sync() {
    if (stress || !net.sync(game.table))
      return;
    bool was = engine;
    engine = v().isMember("engine");
    int total = v()["seats"].size();
    if (!net.ready || total != n || was != engine) {
      focusOn(-1);
      order.clear();
      rise.clear();
    }
    n = total;
    if (!net.ready || n < 2 || n > 4) {
      submitted = -1;
      cards.clear();
      return;
    }
    // Revalidate inspecting an unchanged object, never keep a stale drag.
    pressed.clear();
    grab = false;
    hot.clear();
    page = 0;
    browsing = false;
    dirty = true;
    if (net.warning.size())
      submitted = -1;
  }
  void rebuild() {
    if (!dirty || n < 2 || n > 4)
      return;
    dirty = false;
    cards.clear();
    region = Layout::seats(n, focus < 0 ? -1 : relative(focus), width);
    for (int rel = 0; rel < n; rel++) {
      auto &area = region[rel];
      if (!area.area.w)
        continue;
      int who = absSeat(rel);
      auto &owner = player(who);
      auto &board = owner["board"];
      vector<Layout::Item> items;
      map<string, int> ids;
      for (int i = 0; i < int(board.size()); ++i)
        if (!identity(board[i]).empty())
          ids[identity(board[i])] = i + 1;
      for (int i = 0; i < int(board.size()); ++i) {
        auto &o = board[i];
        string group;
        // Only the offline stress projection asserts token equivalence. Never
        // infer sameness from art or name when the engine lacks a mechanical
        // state key.
        if (stress && o["token"].asBool() && !o["down"].asBool()) {
          J exemplar = o;
          exemplar.removeMember("id");
          group = exemplar.toStyledString();
        }
        items.push_back({i + 1,
                         engine ? o["tapped"].asBool() : o["a"].asInt() == 90,
                         ids[o["parent"].asString()], group, {},
                         engine && !o["down"].asBool()
                             ? Layout::lane(o["type"].asString()) : 1});
      }
      auto box = area.board;
      for (auto &spot : Layout::battlefield(box, items, expanded)) {
        auto &obj = board[spot.id - 1];
        Face f = item(who, "board", obj, spot.id);
        f.p = {spot.x, spot.y, spot.tapped ? 90.f : 0.f};
        f.w = spot.w;
        f.count = spot.count;
        f.parent = spot.parent;
        if (!engine && !expanded) {
          f.w = min(box.h * .31f, focus < 0 ? 76.f : 138.f);
          float pad = f.w * .71f;
          f.p.x = box.x + pad +
                  clamp((obj["x"].asFloat() - 84) / 1112, 0.f, 1.f) * (box.w - 2 * pad);
          f.p.y = box.y + pad +
                  clamp((obj["y"].asFloat() - 145) / 335, 0.f, 1.f) * (box.h - 2 * pad);
        }
        if (f.parent)
          f.meta += "  Attached to " + board[f.parent - 1]["name"].asString();
        cards.push_back(f);
      }
      for (int j : {0, 2, 3}) {
        auto &z = owner[zoneName(j)];
        if (z.empty())
          continue;
        Rect b = Layout::zone(area, j);
        Face f = item(who, zoneName(j), z[int(z.size()) - 1], z.size());
        f.w = min(b.w * .76f, (b.h - 34) * .66f);
        f.p = {b.cx(), b.cy() - 8};
        cards.push_back(f);
      }
    }
    if (zoneSeat >= 0) {
      auto &z = player(zoneSeat)[zoneName(zoneIndex)];
      vector<Layout::Item> list;
      for (int i = 0; i < int(z.size()); i++)
        list.push_back({i + 1});
      cards.clear();
      for (auto &s : Layout::pack({38, 85, 1204, 470}, list)) {
        Face f = item(zoneSeat, zoneName(zoneIndex), z[s.id - 1], s.id);
        f.w = s.w;
        f.p = {s.x, s.y};
        cards.push_back(f);
      }
    }
    vector<Face> hand;
    for (auto &obj : v()["hand"])
      hand.push_back(item(net.me, "hand", obj, hand.size()));
    if (engine) {
      erase_if(order, [&](auto &key) {
        return none_of(hand.begin(), hand.end(),
                       [&](auto &f) { return f.key == key; });
      });
      for (auto &f : hand)
        if (find(order.begin(), order.end(), f.key) == order.end())
          order.push_back(f.key);
      sort(hand.begin(), hand.end(), [&](auto &a, auto &b) {
        return find(order.begin(), order.end(), a.key) <
               find(order.begin(), order.end(), b.key);
      });
    }
    float gap = min(spread, 780.f / max(1, int(hand.size()) - 1));
    for (int i = 0; i < int(hand.size()); i++) {
      float dx = (i - (int(hand.size()) - 1) * .5f) * gap;
      Face f = hand[i];
      f.w = 110;
      f.p = {482 + dx, 696 + dx * dx * .000067f, dx * .024f};
      cards.push_back(f);
    }
    set<string> active;
    for (auto &f : cards)
      active.insert(f.key);
    if (!active.contains(peek))
      peek.clear();
    erase_if(rise, [&](auto &kv) { return !active.contains(kv.first); });
    erase_if(anim, [&](auto &kv) { return !active.contains(kv.first); });
  }
  const Face *byKey(const string &key) const {
    if (key.empty())
      return nullptr;
    for (auto &f : cards)
      if (f.key == key)
        return &f;
    return nullptr;
  }
  const Face *under() const {
    for (auto i = cards.rbegin(); i != cards.rend(); ++i) {
      auto a = anim.find(i->key);
      auto pose = a == anim.end() ? i->p : a->second;
      // Project against the animated, unlifted footprint, including tap
      // rotation.
      float r = pose.a * .017453293f, u = mx - pose.x, v = my - pose.y;
      if (i->zone != "hand")
        v /= .943f;
      if (abs(u * cosf(r) + v * sinf(r)) < i->w * .5f &&
          abs(v * cosf(r) - u * sinf(r)) < i->w * .697f)
        return &*i;
    }
    return nullptr;
  }
  void header(int who, const Layout::Seat &s) {
    auto b = s.header;
    auto &owner = player(who);
    auto color = colors[who];
    bool active = turn() == who;
    bool priority = engine && v()["prioritySeat"].asInt() == who &&
                    v()["priority"]["open"].asBool();
    bool hover = b.has(mx, my);
    float x = b.x, y = b.cy();
    quad(12, {b.cx(), y}, b.w * 1.6f, 68, 0, 0, 0x060707, hover ? .9 : .72);
    line(b.cx(), b.y + b.h - 1, b.w - 6, 1, color, active ? .96 : .46);
    if (active || hover)
      quad(12, {x + 65, y}, 216, 57, 0, 0, color, .22);
    quad(5, {x + 22, y}, 46, 46, 2, 0, 0xffffff, 1, -.339f);
    const bool beforeDeal = engine && v()["phase"] == "Starting game" &&
                            owner["life"] == 0 && owner["hand"] == 0;
    badge(x + 22, y, beforeDeal ? "—" : owner["life"].asString(), color, 18);
    title(owner["name"].asString() + (who == net.me ? "  ·  You" : ""), x + 97,
          y, 19, 104, hover ? 0xffffff : color);
    title("Hand " + owner["hand"].asString(), x + 185, y, 15, 62, paper, false);
    string pool = engine ? counters(owner["mana"])
                         : "Tokens " + owner["tokens"].asString();
    if (pool.empty())
      pool = "Mana 0";
    title(pool, x + 259, y, 15, 73, 0xe3d6bd, false);
    string mark = owner["lost"].asBool() ? "Out"
                  : active && priority   ? "Playing"
                  : active               ? "Turn"
                  : priority             ? "Can respond"
                                         : "";
    title(mark, x + b.w - 53, y, 16, 102, amber);
    if (b.w > 550) {
      string status = counters(owner["counters"]);
      if (engine)
        for (auto &c : owner["commanders"]) {
          status += "   Commander tax +" + c["tax"].asString();
          for (auto &d : c["damage"])
            status += "    " + d["amount"].asString() + " damage to " +
                      d["name"].asString();
        }
      title(status, x + 304 + (b.w - 425) * .5f, y, 16, b.w - 425, 0xf4d7a3);
    }
  }
  void zones(int who, const Layout::Seat &s) {
    auto &owner = player(who);
    for (int j = 0; j < 4; j++) {
      Rect b = Layout::zone(s, j);
      auto &z = owner[zoneName(j)];
      int count = j == 1 ? z.asInt() : int(z.size());
      float w = min(b.w * .76f, (b.h - 34) * .66f);
      float y = b.cy() - 8;
      string label = j == 0   ? (engine ? "Cmd" : "Show")
                     : j == 1 ? "Lib"
                     : j == 2 ? "Grave"
                              : "Exile";
      if (!engine && j == 3)
        continue;
      if (b.w >= 80)
        label = j == 0   ? (engine ? "Command" : "Shown")
                : j == 1 ? "Library"
                : j == 2 ? "Grave"
                         : "Exile";
      if (j == 1 && count) {
        for (int a = 3; a >= 0; a--)
          card(0, {b.cx(), y + a * 1.3f}, w, a + 1, 0, 0, a == 3);
      } else if (!count) {
        for (float side : {-1.f, 1.f}) {
          line(b.cx() + side * w * .46f, y, 1, w * 1.21f, colors[who], .22);
          line(b.cx(), y + side * w * .61f, w * .91f, 1, colors[who], .22);
        }
      }
      const float baseline = min(b.y + b.h - 10, y + w * .70f + 14);
      title(label + " " + to_string(count), b.cx(), baseline, 14, b.w - 3,
            b.has(mx, my) ? 0xffffff : paper, false);
      if (j == 0 && engine && s.header.w <= 550 &&
          !owner["commanders"].empty()) {
        auto &cmd = owner["commanders"][0];
        string detail = "Tax +" + cmd["tax"].asString();
        for (auto &d : cmd["damage"])
          detail +=
              "   " + d["amount"].asString() + " to " + d["name"].asString();
        title(detail, b.x + b.w, b.y + b.h - 3, 13, 2 * b.w - 5, colors[who],
              false);
      }
    }
  }
  void renderFace(const Face &f, float dt) {
    float &k = rise[f.key];
    k = lerp(k, hot == f.key && !grab ? 1.f : 0.f,
             game.motion == Instant ? 1.f : 1 - expf(-dt * 27));
    if (grab && pressed == f.key)
      return;
    bool hand = f.zone == "hand";
    Pose p = f.p;
    float w = f.w;
    auto [it, created] = anim.try_emplace(f.key, p);
    auto &live = it->second;
    float t = game.motion >= Reduced ? 1 : 1 - expf(-dt * 23);
    live = {lerp(live.x, p.x, t), lerp(live.y, p.y, t), lerp(live.a, p.a, t)};
    p = live;
    if (hand) {
      p.y -= 79 * k;
      w += 93 * k;
      p.a *= 1 - k;
    } else {
      p.y -= 2 * k;
      w += 2 * k;
    }
    w /= 1 + (p.y - 400) * .00018f;
    if (f.slot || f.hidden)
      card(f.slot, p, w, 3 + k * 19, hand ? -.337f : 0, 0, true,
           f.zone == "board" && f.sick && !f.hidden);
    else {
      quad(4, p, w, w * 1.39, 1, 0, 0x2e302c);
      title(f.name, p.x, p.y, 14, w - 5);
    }
    if (f.count > 1)
      badge(p.x - w * .29, p.y - w * (f.counter.empty() ? .43f : .04f),
            "×" + to_string(f.count), colors[f.who], min(16.f, w * .36f));
    if (f.zone == "board" && !f.hidden) {
      if (f.parent)
        disk(p.x - w * .32f, p.y - w * .48f, 3, amber);
      if (!engine && !f.meta.empty())
        badge(p.x + w * .36f, p.y - w * .47f, f.meta.substr(9), amber, 11);
      if (!f.counter.empty())
        badge(p.x - w * .28f, p.y - w * .43f, f.counter, amber,
              min(13.f, w * .32f));
      if (!f.power.empty()) {
        const float bw = clamp(w * .63f, min(24.f, w * .83f), 39.f),
                    x = p.x + min(w * .29f, (w - bw) * .5f),
                    y = p.y + w * (f.p.a > 45 ? .40f : .56f);
        float bh = min(15.f, w * .48f);
        line(x, y, bw + 2, bh, 0xe4c995, .93);
        line(x, y, bw, max(1.f, bh - 2), 0x11110f, 1);
        title(f.power, x, y, bh - 1, bw - 1, paper, false);
      }
    }
  }
  void panel() {
    buttons.clear();
    optionIds.clear();
    float x = 1119;
    quad(12, {x, 692}, 602, 390, 0, 0, 0x090909, .94);
    if (!net.warning.empty())
      title(net.warning, x, 588, 16, 290, 0xffb697);
    TableCopy copy(v(), net.me);
    string phase = engine ? copy.phase() : "Free table";
    if (phase.empty())
      phase = "Commander";
    if (turn() >= 0)
      phase = (turn() == net.me ? "Your turn" : player(turn())["name"].asString() + "’s turn") +
              "  ·  " + phase;
    title(phase, x, 612, 19, 290, amber);
    auto &p = v()["prompt"];
    auto &opts = p["options"];
    if (stress || focus >= 0 || zoneSeat >= 0) {
      title(zoneSeat >= 0 ? "Esc   Return"
            : focus >= 0  ? "Esc   All players"
                          : "Crowded table",
            x, 656, 20, 265);
      title(focus >= 0 ? (expanded ? "E   Group similar" : "E   Expand groups")
                       : "Click a seat to focus",
            x, 690, 17, 265, paper, false);
      title("Right-click to inspect", x, 724, 16, 260, 0xc5b599, false);
      if (stress)
        title("Grayscale   ·   Summoning sickness", x, 759, 14, 265, paper,
              false);
      return;
    }
    if (!engine) {
      title("Draw    D       Pass    Space", x, 661, 18, 260);
      title("F   Flip      G   Graveyard", x, 698, 16, 260);
      title("Life   + / −       C   Counter", x, 735, 16, 260);
      return;
    }
    if (net.warning.empty() && !v()["stack"].empty())
      title("Pending   ·   " + v()["stack"][0]["name"].asString(), x, 590, 16, 280);
    if (opts.empty()) {
      string msg =
          v()["engine"] == "Finished" ? v()["result"].asString()
          : v()["paused"].asBool()    ? "Game paused"
          : v()["actor"].asInt() >= 0
              ? player(v()["actor"].asInt())["name"].asString() + " is deciding"
              : v()["engine"].asString();
      title(msg, x, 683, 19, 284);
      return;
    }
    title(copy.question(), x, 638, 16, 285, paper, false);
    int visible = copy.visibleCount(browsing);
    if (copy.passing && !browsing) {
      Rect button{x - 120, 672, 240, 48};
      buttons.push_back(button);
      optionIds.push_back(0);
      bool over = button.has(mx, my);
      quad(12, {x, button.cy()}, 370, 80, 0, 0, 0xb98744, over ? .68 : .34);
      line(x, button.y, 228, 1, amber, over ? .95 : .55);
      line(x, button.y + button.h, 228, 1, amber, over ? .95 : .55);
      title(copy.next(), x, button.cy(), 23, 218, over ? 0xffffff : paper);
      return;
    }
    int pages = (visible + 3) / 4;
    page = clamp(page, 0, pages - 1);
    for (int j = 0; j < 4; j++) {
      int index = page * 4 + j;
      if (index >= visible)
        break;
      float y = 665 + 30 * j;
      Rect r{x - 140, y - 14, 280, 28};
      buttons.push_back(r);
      optionIds.push_back(index);
      bool over = r.has(mx, my);
      if (over)
        quad(12, {x, y}, 390, 52, 0, 0, 0xb98744, .46);
      line(x, y + 14, 252, 1, 0xb68d56, .46);
      badge(x - 119, y, to_string(j + 1), over ? paper : amber, 11);
      title(copy.action(index), x + 5, y, 18, 223,
            over ? 0xffffff : paper);
      if (over && index < int(p["links"].size()) &&
          !p["links"][index].asString().empty()) {
        auto suffix = "/" + p["links"][index].asString();
        for (const Face &f : cards)
          if (!f.hidden && f.key.ends_with(suffix)) {
            hot = f.key;
            break;
          }
      }
    }
    if (pages > 1)
      title("Wheel   " + to_string(page + 1) + " / " + to_string(pages), x, 785,
            14, 260, amber, false);
  }
  void draw(float dt) {
    static const GLint spanUniform = glGetUniformLocation(program, "seatSpan");
    float span = Layout::seatSpan(width);
    glUniform1f(spanUniform, span);
    environment(43 + (span - 1248) * .5f);
    if (!net.ready || n < 2 || n > 4) {
      string status = net.offline ? "Disconnected   ·   L to reconnect"
                      : v().isMember("engine") ? v()["engine"].asString()
                                               : "Connecting";
      title(status, 640, 323, 26, 760);
      return;
    }
    rebuild();
    auto hovered = under();
    hot = hovered ? hovered->key : "";
    if (zoneSeat < 0)
      for (int i = 0; i < n; i++) {
        auto &s = region[i];
        if (!s.area.w)
          continue;
        int who = absSeat(i);
        header(who, s);
        zones(who, s);
        if (i > 1 && focus < 0)
          line(s.area.x - 6, s.board.cy(), 1, s.board.h - 15, 0xd9bd84, .6);
        if (i == 0 && focus < 0)
          line(640, s.area.y - 4, s.area.w, 1, 0xd9bd84, .48);
        if (i > 0 && player(who)["board"].empty()) {
          int total = player(who)["hand"].asInt();
          for (int j = 0; j < min(10, total); j++) {
            float delta = j - (min(10, total) - 1) * .5f;
            card(0,
                 {s.board.cx() + delta * 16,
                  s.board.y + 44 + delta * delta * .95f, -delta * 5},
                 45, 2);
          }
        }
      }
    else {
      string label = zoneName(zoneIndex);
      if (label == "discard")
        label = "Graveyard";
      title(player(zoneSeat)["name"].asString() + "   ·   " + label +
                "   ·   " +
                to_string(player(zoneSeat)[zoneName(zoneIndex)].size()),
            640, 33, 23, 790);
    }
    panel();
    for (auto &f : cards)
      if (f.key != hot || f.zone != "hand")
        renderFace(f, dt);
    if (auto raised = byKey(hot); raised && raised->zone == "hand")
      renderFace(*raised, dt);
    if (auto f = byKey(hot);
        f && f->zone == "board" && !f->hidden && !grab && peek.empty()) {
      auto r = f->bounds();
      quad(12, {r.cx(), r.y - 6}, 12, 12, 0, 0, colors[f->who], .85);
    }
    if (auto f = byKey(pressed); grab && f)
      card(f->slot, {mx, my, f->p.a}, 128, 31, -.15);
    if (auto f = byKey(peek); f && !f->hidden) {
      float x = f->p.x < 640 ? 914 : 337;
      quad(12, {x, 400}, 790, 1120, 0, 0, 0, .95);
      if (f->slot)
        card(f->slot, {x, 384}, 460, 0, -.3393);
      else
        title(f->name, x, 382, 23, 450);
      title(player(f->who)["name"].asString() + "  ·  " + zoneNameFor(*f) +
                "  " + f->meta,
            x, 735, 18, 552);
      title("Esc   Close", x, 767, 14, 140, amber, false);
    }
    if (game.controller) {
      disk(mx, my, 9, 0x19140d);
      disk(mx, my, 6, amber);
    }
  }
  string zoneNameFor(const Face &f) const {
    return f.zone == "board"     ? "Battlefield"
           : f.zone == "hand"    ? "Hand"
           : f.zone == "discard" ? "Graveyard"
                                 : f.zone;
  }
  void answer(int index) {
    if (!engine || stress || !net.ready ||
        submitted == v()["sequence"].asInt() ||
        v()["actor"].asInt() != net.me || index < 0 ||
        index >= int(v()["prompt"]["options"].size()))
      return;
    J args;
    args["sequence"] = v()["sequence"];
    args["index"] = index;
    args["planVersion"] = v()["priority"]["version"];
    if (net.send("answer", args)) {
      submitted = v()["sequence"].asInt();
      cue("place");
    }
  }
  int linked(const Face &f) {
    if (f.hidden || !engine)
      return -1;
    auto &links = v()["prompt"]["links"];
    string id = f.key.substr(f.key.rfind('/') + 1);
    int match = -1;
    for (int i = 0; i < int(links.size()); i++)
      if (links[i] == id) {
        if (match >= 0)
          return -1;
        match = i;
      }
    return match;
  }
  void manual(string op, int id = 0, int delta = 0) {
    if (engine || !net.ready)
      return;
    J d;
    if (id)
      d["id"] = id;
    if (delta)
      d["delta"] = delta;
    if (net.send(op, d))
      cue(op == "draw" ? "draw" : op == "turn" ? "tap" : "place");
  }
  void dismiss() {
    if (grab || !pressed.empty() || !peek.empty())
      clearSelection();
    else if (zoneSeat >= 0) {
      zoneSeat = zoneIndex = -1;
      dirty = true;
    } else
      focusOn(-1);
  }
  void inspect() {
    auto f = under();
    if (!f || f->hidden || peek == f->key) {
      peek.clear();
      return;
    }
    peek = f->key;
  }
  void down() {
    if (!net.ready || n < 2 || n > 4)
      return;
    if (auto preview = byKey(peek)) {
      const float cx = preview->p.x < 640 ? 914 : 337;
      peek.clear();
      if (abs(mx - cx) < 235 && my > 55 && my < 790)
        return;
    }
    if (mx >= 977 && my >= 640) {
      if (focus >= 0 || zoneSeat >= 0) {
        if (my < 674)
          dismiss();
        else if (focus >= 0) {
          expanded = !expanded;
          dirty = true;
        }
        return;
      }
      for (int i = 0; i < int(buttons.size()); i++)
        if (buttons[i].has(mx, my)) {
          answer(optionIds[i]);
          return;
        }
      if (!engine && my < 680)
        manual(mx < 1119 ? "draw" : "pass");
      return;
    }
    if (zoneSeat < 0)
      for (int i = 0; i < n; i++) {
        auto &s = region[i];
        int who = absSeat(i);
        if (s.header.has(mx, my)) {
          focusOn(focus == who ? -1 : who);
          return;
        }
        if (s.zones.has(mx, my)) {
          for (int j = 0; j < 4; j++)
            if (Layout::zone(s, j).has(mx, my)) {
              if (j == 1) {
                if (!engine && i == 0)
                  manual("draw");
                return;
              }
              if (!player(who)[zoneName(j)].empty()) {
                if (j == 0 && i == 0 && engine) {
                  if (auto f = under(); f && linked(*f) >= 0) {
                    answer(linked(*f));
                    return;
                  }
                }
                zoneSeat = who;
                zoneIndex = j;
                dirty = true;
              }
              return;
            }
        }
      }
    if (auto f = under()) {
      if (f->count > 1) {
        focusOn(f->who);
        expanded = true;
        return;
      }
      if (zoneSeat >= 0) {
        inspect();
        return;
      }
      if ((f->who != net.me || stress) && linked(*f) < 0) {
        inspect();
        return;
      }
      pressed = f->key;
      downX = mx;
      downY = my;
      return;
    }
    if (zoneSeat >= 0) {
      dismiss();
      return;
    }
    for (int i = 0; i < n; i++)
      if (region[i].board.has(mx, my)) {
        int who = absSeat(i);
        focusOn(who == focus ? -1 : who);
        return;
      }
  }
  void up() {
    auto f = byKey(pressed);
    pressed.clear();
    bool dragging = grab;
    grab = false;
    if (!f || !net.ready)
      return;
    if (dragging && my >= 580 && f->who == net.me) {
      int idx = 0;
      for (auto &h : cards)
        if (h.zone == "hand" && h.key != f->key && h.p.x < mx)
          idx++;
      if (engine && f->zone == "hand") {
        erase(order, f->key);
        order.insert(order.begin() + min(idx, int(order.size())), f->key);
        dirty = true;
      } else if (!engine)
        net.hand(f->num, idx);
      return;
    }
    if (engine) {
      if (dragging && !region[0].board.has(mx, my))
        return;
      int i = linked(*f);
      if (i >= 0)
        answer(i);
      else if (!dragging && !f->hidden)
        peek = f->key;
    } else if (dragging) {
      Rect b = region[0].board;
      if (!b.has(mx, my))
        return;
      float pad = min(b.h * .31f, focus < 0 ? 76.f : 138.f) * .71f;
      Pose p{84 + (mx - b.x - pad) / (b.w - 2 * pad) * 1112,
             145 + (my - b.y - pad) / (b.h - 2 * pad) * 335,
             f->zone == "hand" ? 0 : f->p.a};
      if (net.place(f->num, p, SDL_GetModState() & SDL_KMOD_SHIFT))
        cue("place");
    } else if (f->zone == "board")
      manual("turn", f->num);
    else
      peek = f->key;
  }
  void toggleChoices() {
    if (!engine || focus >= 0 || zoneSeat >= 0 || !peek.empty() ||
        !TableCopy(v(), net.me).passing) return;
    browsing = !browsing;
    buttons.clear();
    optionIds.clear();
    page = 0;
  }
  void event(SDL_Event e) {
    if (e.type == SDL_EVENT_QUIT) {
      game.running = false;
      return;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      clearSelection();
      return;
    }
    if (e.type == SDL_EVENT_GAMEPAD_ADDED ||
        e.type == SDL_EVENT_GAMEPAD_REMOVED) {
      game.event(e);
      clearSelection();
      return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_L && !e.key.repeat &&
        !stress) {
      clearSelection();
      net.toggle();
      return;
    }
    if (!net.ready || n < 2 || n > 4)
      return;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
      if (game.controller && !pressed.empty())
        return;
      mx = e.motion.x;
      my = e.motion.y;
      game.controller = false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
        e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      if (game.controller && !pressed.empty()) {
        clearSelection();
        return;
      }
      mx = e.button.x;
      my = e.button.y;
      game.controller = false;
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (e.button.button == SDL_BUTTON_RIGHT) {
          if (grab || !pressed.empty())
            clearSelection();
          else
            inspect();
        }
        if (e.button.button == SDL_BUTTON_LEFT)
          down();
      } else if (e.button.button == SDL_BUTTON_LEFT) {
        if (!pressed.empty() && hypotf(mx - downX, my - downY) > 4)
          grab = true;
        up();
      }
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      if (mx > 960 && my > 580)
        page = max(0, page - int(e.wheel.y));
      else {
        spread = clamp(spread + e.wheel.y * 7, 26.f, 128.f);
        dirty = true;
      }
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
      if (!game.controller && !pressed.empty()) {
        clearSelection();
        return;
      }
      game.controller = true;
      switch (e.gbutton.button) {
      case SDL_GAMEPAD_BUTTON_SOUTH:
        if (pressed.empty())
          down();
        else
          up();
        break;
      case SDL_GAMEPAD_BUTTON_EAST:
        dismiss();
        break;
      case SDL_GAMEPAD_BUTTON_NORTH:
        inspect();
        break;
      case SDL_GAMEPAD_BUTTON_WEST:
        if (auto f = under();
            f && f->who == net.me && !engine && f->zone == "board")
          manual("turn", f->num);
        break;
      case SDL_GAMEPAD_BUTTON_BACK:
        toggleChoices();
        break;
      case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        if (engine)
          page++;
        else
          manual("draw");
        break;
      case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        page = max(page - 1, 0);
        break;
      }
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
      auto k = e.key.key;
      if (k == SDLK_TAB)
        toggleChoices();
      if (k == SDLK_ESCAPE) {
        if (browsing && peek.empty() && focus < 0 && zoneSeat < 0)
          toggleChoices();
        else
          dismiss();
      }
      if (k == SDLK_I)
        inspect();
      if (k == SDLK_E) {
        expanded = !expanded;
        dirty = true;
      }
      if (k == SDLK_M || k == SDLK_V)
        game.action(char(k));
      if (k == SDLK_SPACE && peek.empty() && focus < 0 && zoneSeat < 0) {
        if (!engine)
          manual("pass");
        else if (v()["priority"]["pass"].asBool())
          answer(0);
      }
      if (k >= SDLK_1 && k <= SDLK_4 && focus < 0 && zoneSeat < 0)
        if (int(k - SDLK_1) < int(optionIds.size()))
          answer(optionIds[k - SDLK_1]);
      if (k == SDLK_PAGEDOWN)
        page++;
      if (k == SDLK_PAGEUP)
        page = max(0, page - 1);
      if (!engine) {
        if (k == SDLK_R) {
          if (auto f = under(); f && f->who == net.me &&
                                (f->zone == "board" || f->zone == "hand"))
            manual("reveal", f->num);
        }
        if (k == SDLK_D)
          manual("draw");
        if (k == SDLK_S)
          manual("shuffle");
        if (k == SDLK_EQUALS || k == SDLK_MINUS)
          manual("life", 0, k == SDLK_EQUALS ? 1 : -1);
        if (auto f = under(); f && f->who == net.me) {
          if (k == SDLK_G && (f->zone == "board" || f->zone == "hand"))
            manual("discard", f->num);
          if (f->zone == "board") {
            if (k == SDLK_T)
              manual("turn", f->num);
            if (k == SDLK_F)
              manual("flip", f->num);
            if (k == SDLK_C)
              manual("counter", f->num,
                     (SDL_GetModState() & SDL_KMOD_SHIFT) ? -1 : 1);
          }
          if (k == SDLK_H)
            net.hand(f->num, int(v()["hand"].size()));
        }
      }
    }
    if (!pressed.empty() && !grab && hypotf(mx - downX, my - downY) > 4) {
      grab = true;
      cue("pickup");
    }
  }
};
int main(int argc, char **argv) try {
  Room room;
  room.stress = argc >= 2 && string(argv[1]) == "--stress";
  bool proof = room.stress && argc > 2 && string(argv[2]) == "--capture";
  bool bench = room.stress && argc > 2 && string(argv[2]) == "--bench";
  if (room.stress) {
    cin >> room.net.view;
    if (!room.v()["stress"].asBool() || room.v()["seats"].size() != 4)
      return 2;
    room.n = 4;
    room.engine = room.net.ready = true;
    room.net.me = 0;
  } else if (!room.net.start(cin))
    return 2;
  if (auto dir = getenv("HEARTH_FACES")) {
    ifstream mapping(string(dir) +
                     (room.stress ? "/stress.json" : "/names.json"));
    if (mapping)
      mapping >> room.names;
  }
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !TTF_Init())
    throw runtime_error(SDL_GetError());
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  auto window = SDL_CreateWindow("Hearth   ·   Multiplayer", 1280, 800,
                                 SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window)
    throw runtime_error(SDL_GetError());
  auto context = SDL_GL_CreateContext(window);
  if (!context)
    throw runtime_error(SDL_GetError());
  SDL_GL_SetSwapInterval(bench || proof ? 0 : 1);
  // Load all training prints in fixed order. Never key requests on a seat view.
  faces.start(!room.stress && !room.names.empty() ? int(room.names.size())
                                                  : 40);
  setup();
  CardAudio::init();
  int frame = 0;
  Uint64 last = SDL_GetTicksNS();
  bool titled = false;
  BenchmarkTarget output(bench), desktop(proof);
  if (proof) glBindFramebuffer(GL_FRAMEBUFFER, 0);
  ofstream samples;
  if (bench) {
    samples.open("evidence/UX2/stress.csv");
    samples
        << "frame,width,height,interval_ms,cpu_submit_ms,gpu_frame,gpu_ms\n";
  }
  while (game.running) {
    auto start = SDL_GetTicksNS();
    float dt = (start - last) * 1e-9;
    last = start;
    int w, h, ww, wh;
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w < 1 || h < 1 || ww < 1 || wh < 1) {
      SDL_PumpEvents();
      SDL_Delay(40);
      continue;
    }
    output.begin(w, h);
    if (proof && frame >= 210) desktop.begin(w, h);
    float scale = min(w / 1280.f, h / 800.f);
    if (width != w / scale || height != h / scale) {
      room.dirty = true;
      room.anim.clear();
    }
    width = w / scale;
    height = h / scale;
    glViewport(0, 0, w, h);
    room.sync();
    bool changed = room.dirty;
    room.rebuild();
    if (room.net.ready && !titled) {
      string name = room.player(room.net.me)["name"].asString();
      SDL_SetWindowTitle(window, ("Hearth   ·   " + name + "   /   " +
                                  (room.stress   ? "Crowded table"
                                   : room.engine ? "Commander"
                                                 : "Free play"))
                                     .c_str());
      titled = true;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 &&
          !e.key.repeat)
        SDL_SetWindowFullscreen(
            window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
      auto convert = [&](float &x, float &y) {
        x = (x / ww - .5f) * width + 640;
        y = (y / wh - .5f) * height + 400;
      };
      if (e.type == SDL_EVENT_MOUSE_MOTION)
        convert(e.motion.x, e.motion.y);
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
          e.type == SDL_EVENT_MOUSE_BUTTON_UP)
        convert(e.button.x, e.button.y);
      if (room.net.ready && (changed || room.dirty) &&
          (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           e.type == SDL_EVENT_KEY_DOWN ||
           e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN))
        continue;
      room.event(e);
    }
    if (game.pad) {
      game.mx = room.mx;
      game.my = room.my;
      game.cursor(min(dt, .05f), (Layout::seatSpan(width) - 1248) * .5f);
      if (game.controller) {
        room.mx = game.mx;
        room.my = game.my;
        if (!room.pressed.empty() &&
            hypotf(room.mx - room.downX, room.my - room.downY) > 4)
          room.grab = true;
      }
    }
    faces.pump();
    if (labels.size() > 420) {
      for (auto &[key, text] : labels)
        glDeleteTextures(1, &text.id);
      labels.clear();
    }
    if (faces.done() && room.net.ready)
      frame++;
    if (game.motion < Reduced)
      timeNow += dt;
    if (proof || bench) {
      if (frame == 100)
        room.focusOn(1);
      if (frame == 160) {
        room.expanded = true;
        room.dirty = true;
      }
      if (frame == 230)
        room.focusOn(-1);
      if (bench) {
        room.mx = 640 + 550 * sin(frame * .031);
        room.my = 170 + 96 * cos(frame * .023);
      }
    }
    output.startTimer(frame);
    room.draw(dt);
    output.present(frame);
    const auto submitted = SDL_GetTicksNS();
    if (proof) {
      if (frame == 75)
        capture(w, h, "crowded", "UX2");
      if (frame == 145)
        capture(w, h, "focus", "UX2");
      if (frame == 210) {
        capture(w, h, "expanded", "UX2");
      }
      if (frame == 260) {
        capture(w, h, "desktop", "UX2");
        break;
      }
    }
    if (bench && frame > 30) {
      samples << frame << "," << w << "," << h << "," << dt * 1000 << ","
              << (submitted - start) / 1e6 << "," << frame - 15 << ","
              << output.delayed(frame) / 1e6 << "\n";
      if (frame == 1230)
        break;
    }
    if (!room.stress && frame == 60 && getenv("HEARTH_CAPTURE")) {
      capture(w, h, "live-" + to_string(room.n) + "-" + to_string(room.net.me),
              "UX2");
      break;
    }
    SDL_GL_SwapWindow(window);
  }
  faces.stop();
  CardAudio::shutdown();
  if (game.pad)
    SDL_CloseGamepad(game.pad);
  for (auto f : fonts)
    TTF_CloseFont(f);
  TTF_Quit();
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
} catch (const exception &e) {
  cerr << e.what() << endl;
  return 1;
}
