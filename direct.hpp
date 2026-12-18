// Included inside Match. A drag expresses one choice, occasionally split by
// the provider into two consecutive prompts (creature, then defender).
const J &priority();
bool canPlan();
bool plan(string mode, string point = "");
enum class Intent { None, Play, Attack, Block, Pay, Tap, Select, Reorder };
struct Pickup {
  Target source{};
  int revision = -1;
  float x = 0, y = 0;
  Intent intent = Intent::None;
  bool fromHand = false;
  bool active() const { return intent != Intent::None; }
  bool moving() const { return active() && hypotf(mx - x, my - y) > 6; }
} held;
struct FollowUp {
  int sequence = -1, defender = -1;
  string attacker, land, attack;
  int turn = -1;
} pending;
bool canAttackFromMain(const J &c) {
  return ownStep("precombat main step") && canPlan() &&
         !priority()["full"].asBool() &&
         c["type"].asString().find("Creature") != string::npos &&
         !c["tapped"].asBool() && !c["sick"].asBool() &&
         !c["pt"].asString().empty() &&
         player(me)["mana"]["B"].asInt() == 0;
}
bool choicesOpen = false;
bool lifting(const string &id) {
  return (held.intent == Intent::Play || held.intent == Intent::Reorder) &&
         held.moving() && held.source.object["id"] == id;
}
bool directTable() {
  return state()["format"] == "tabletop" || state()["format"] == "priority";
}
bool onBoard(int seat, const string &id) {
  for (auto &c : player(seat)["board"])
    if (c["id"] == id)
      return true;
  return false;
}
bool selecting(string what) {
  return prompt()["type"] == "SELECT" &&
         lowerAscii(prompt()["message"].asString()).find(what) != string::npos;
}
bool declared(const string &id) {
  for (const auto &g : state()["combat"])
    for (auto key : {"attackers", "blockers"})
      for (const auto &c : g[key])
        if (c["id"] == id)
          return true;
  return false;
}
int opponentAt() {
  for (int i = 1; i <= 2; i++) {
    int seat = (me + i) % 3;
    if (over(i == 1 ? 12 : 600, 76, 578, 204) && !player(seat)["lost"].asBool())
      return seat;
  }
  return -1;
}
bool legalBlock(const string &id) {
  for (const auto &a : prompt()["blocks"][held.source.object["id"].asString()])
    if (a == id)
      return true;
  return false;
}
string attackAt() {
  for (const auto &t : targets)
    if (!t.object.isNull() && t.contains())
      for (const auto &g : state()["combat"])
        if (g["defender"].asInt() == me)
          for (const auto &a : g["attackers"])
            if (a["id"] == t.object["id"] && legalBlock(a["id"].asString()))
              return a["id"].asString();
  return "";
}
int spendIndex() {
  const auto &opts = prompt()["options"];
  for (int j = 0; j < int(opts.size()); j++)
    if (opts[j] == "Spend black")
      return j;
  return -1;
}
int untapIndex() {
  const auto &opts = prompt()["options"];
  for (int j = int(opts.size()) - 1; j >= 0; j--)
    if (opts[j].asString().starts_with("Untap "))
      return j;
  return -1;
}
void cancelPickup() {
  held = {};
  pending = {};
}
// Only the player's explicit land gesture may pass their draw step.
// The rules engine must independently offer that same card in Main 1.
void beginLand(const J &card) {
  if (!drawLand(card) || sent == revision())
    return;
  respond(0);
  if (sent == revision()) {
    pending = {};
    pending.sequence = state()["sequence"].asInt() + 1;
    pending.turn = state()["turn"].asInt();
    pending.land = card["id"].asString();
  }
}
void continueGesture() {
  if (!ready || state()["paused"].asBool() || unplugged) {
    cancelPickup();
    return;
  }
  if (held.active() && held.intent != Intent::Reorder &&
      held.revision != revision())
    held = {};
  if (pending.sequence < 0)
    return;
  int seq = state()["sequence"].asInt();
  if (seq < pending.sequence)
    return;
  auto follow = pending;
  pending = {};
  if (!follow.land.empty()) {
    const J &df = state()["priority"]["drawFrom"];
    bool authorizedDraw = seq == follow.sequence ||
                          (df.isObject() && df["seat"].isInt() &&
                           df["seat"].asInt() == me && df["sequence"].isInt() &&
                           df["sequence"].asInt() == follow.sequence - 1);
    if (authorizedDraw && state()["actor"].asInt() == me &&
        state()["turn"].asInt() == follow.turn &&
        ownStep("precombat main step")) {
      for (const auto &card : state()["hand"])
        if (card["id"] == follow.land && option(card) > 0) {
          respond(option(card));
          return;
        }
    }
    hint("Land still in hand. Play it when Main 1 is clear.");
    return;
  }
  if (!follow.attack.empty()) {
    if (state()["turn"].asInt() != follow.turn || !state()["stack"].empty() ||
        (state()["actor"].asInt() == me &&
         (ownStep("postcombat main step") || ownStep("end turn step") ||
          ownStep("end step")))) {
      hint("Attack canceled. Review the table.");
      return;
    }
    if (state()["actor"].asInt() != me || !selecting("select attackers")) {
      if (state()["actor"].asInt() == me && !prompt().isNull()) {
        hint("Combat interrupted. Review the table.");
        return;
      }
      pending = follow;
      return;
    }
    for (const auto &c : player(me)["board"])
      if (c["id"] == follow.attack && option(c) > 0 &&
          !declared(follow.attack)) {
        int nextSeq = state()["sequence"].asInt() + 1;
        respond(option(c));
        if (sent == revision()) {
          pending = {};
          pending.sequence = nextSeq;
          pending.defender = follow.defender;
        }
        return;
      }
    hint("That creature cannot attack now.");
    return;
  }
  if (seq != follow.sequence || state()["actor"].asInt() != me)
    return;
  if (prompt()["type"] != "PICK_TARGET")
    return;
  const auto &q = prompt();
  for (int i = 0; i < int(q["links"].size()); i++) {
    if ((follow.defender >= 0 && q["targetSeats"][i].isInt() &&
         q["targetSeats"][i].asInt() == follow.defender) ||
        (!follow.attacker.empty() && q["links"][i] == follow.attacker)) {
      respond(i);
      return;
    }
  }
  problem = "That target is unavailable. Choose one of the legal targets.";
}
int handDropIndex() {
  int n = int(handOrder.size());
  if (n <= 1)
    return 0;
  int off = clamp(handOffset, 0, max(0, n - 1));
  float x = 25.f, w = 104.f, right = 25.f + 1145.f;
  if (directTable())
    x += max(0.f, (1145.f - (n - off) * (w + 10.f) + 10.f) * .5f);
  int idx = off;
  for (int j = off; j < n; j++) {
    if (x + w > right)
      break;
    if (mx > x + w * .5f)
      idx = j + 1;
    x += w + 10.f;
  }
  return idx;
}
float handInsertX(int dst) {
  int n = int(handOrder.size());
  int off = clamp(handOffset, 0, max(0, n - 1));
  float x = 25.f, w = 104.f;
  if (directTable())
    x += max(0.f, (1145.f - (n - off) * (w + 10.f) + 10.f) * .5f);
  return x + max(0, dst - off) * (w + 10.f) - 5.f;
}
void reorderHand(const string &uuid) {
  orderedHand();
  int src = -1;
  for (int i = 0; i < int(handOrder.size()); i++)
    if (handOrder[i] == uuid) {
      src = i;
      break;
    }
  if (src < 0)
    return;
  int dst = handDropIndex();
  handOrder.erase(handOrder.begin() + src);
  if (dst > src)
    dst--;
  dst = clamp(dst, 0, int(handOrder.size()));
  handOrder.insert(handOrder.begin() + dst, uuid);
}
void click(bool);
void pointerDown() {
  if (!ready || renderedRevision != revision() || state()["paused"].asBool()) {
    click(false);
    return;
  }
  for (auto t = targets.rbegin(); t != targets.rend(); ++t)
    if (t->contains()) {
      if (t->object.isNull()) {
        click(false);
        return;
      }
      auto id = t->object["id"].asString();
      auto uuid = cardUuid(t->object);
      bool fromHand = false;
      for (auto &c : state()["hand"])
        if (c["id"] == id || (!uuid.empty() && cardUuid(c) == uuid)) {
          fromHand = true;
          break;
        }
      Intent kind = Intent::Select;
      if (drawLand(t->object))
        kind = Intent::Play;
      else if (onBoard(me, id)) {
        if (t->code >= 0 && selecting("select attackers"))
          kind = Intent::Attack;
        else if (t->code >= 0 && selecting("select blockers"))
          kind = Intent::Block;
        else if (t->code >= 0 && prompt()["type"] == "PLAY_MANA" &&
                 t->object["name"] == "Swamp")
          kind = Intent::Pay;
        else if (t->code >= 0 && t->object["name"] == "Swamp")
          kind = Intent::Tap;
        else if (canAttackFromMain(t->object))
          kind = Intent::Attack;
      } else if (t->code >= 0 && prompt()["type"] == "SELECT") {
        for (auto zone : {&state()["hand"], &player(me)["command"]})
          for (auto &c : *zone)
            if (c["id"] == id)
              kind = Intent::Play;
      } else if (fromHand)
        kind = Intent::Reorder;
      held = {*t, revision(), mx, my, kind, fromHand};
      return;
    }
}
void pointerUp() {
  if (!held.active())
    return;
  auto pick = held;
  bool moved = held.moving();
  string attackTarget = pick.intent == Intent::Block ? attackAt() : "";
  held = {};
  if (moved && pick.fromHand && over(12, 582, 1166, 210)) {
    if (ready && !state()["paused"].asBool())
      reorderHand(cardUuid(pick.source.object));
    return;
  }
  if (!ready || pick.revision != revision() || renderedRevision != revision() ||
      sent == revision() || state()["paused"].asBool())
    return;
  int code = pick.source.code;
  auto id = pick.source.object["id"].asString();
  if (drawLand(pick.source.object)) {
    if (!moved || over(12, 292, 1166, 282))
      beginLand(pick.source.object);
    return;
  }
  if (pick.intent == Intent::Attack && canAttackFromMain(pick.source.object)) {
    if (!moved) {
      preview = pick.source.object;
      return;
    }
    int def = opponentAt();
    if (def < 0)
      return;
    int seq = state()["sequence"].asInt();
    int turn = state()["turn"].asInt();
    if (plan("go", "attackers")) {
      pending = {};
      pending.sequence = seq + 1;
      pending.defender = def;
      pending.attack = id;
      pending.turn = turn;
    }
    return;
  }
  if (code < 0) {
    if (moved && ownStep("upkeep") &&
        pick.source.object["type"].asString().find("Land") != string::npos) {
      problem = "You are in upkeep. Press " + keyLabel(0) + " to draw first.";
      return;
    }
    if (!moved)
      preview = pick.source.object;
    else if (pick.fromHand)
      hint("Drag onto your hand to reorder.");
    else
      hint("That card cannot be played here.");
    return;
  }
  FollowUp next;
  next.sequence = state()["sequence"].asInt() + 1;
  if (moved) {
    if (pick.intent == Intent::Play) {
      if (!over(12, 292, 1166, 282))
        return;
      placements[id].pose = {mx, my, 0};
      placements[id].last = SDL_GetTicksNS();
      placements[id].move = {};
    } else if (pick.intent == Intent::Attack && !declared(id)) {
      next.defender = opponentAt();
      if (next.defender < 0)
        return;
    } else if (pick.intent == Intent::Block && !declared(id)) {
      next.attacker = attackTarget;
      if (next.attacker.empty())
        return;
    } else
      return;
  }
  respond(code);
  if (sent == revision() && (next.defender >= 0 || !next.attacker.empty()))
    pending = next;
}
void drawPickup() {
  if (!held.moving())
    return;
  auto &s = held.source;
  int seat = opponentAt();
  bool attack = held.intent == Intent::Attack,
       block = held.intent == Intent::Block;
  bool reordering = held.fromHand && over(12, 582, 1166, 210);
  bool valid = attack  ? seat >= 0
               : block ? !attackAt().empty()
               : reordering
                   ? true
                   : held.intent == Intent::Play && over(12, 292, 1166, 282);
  Color col = valid ? 0x8ff2c1 : gold;
  if (attack || block) {
    aimLine(s.x + s.w / 2, s.y + s.h / 2, mx, my, col);
    if (attack && valid) {
      float x = seat == (me + 1) % 3 ? 12 : 600;
      rect(x, 76, 578, 204, col, 35);
      rect(x, 276, 578, 4, col);
    }
  } else if (held.intent == Intent::Play || held.intent == Intent::Reorder) {
    if (reordering) {
      rect(handInsertX(handDropIndex()), 631, 4, 150, col);
    } else if (held.intent == Intent::Play) {
      rect(12, 375, 1166, 199, col, 28);
      rect(12, 375, 1166, 3, col);
    }
    auto &t = s.object;
    auto id = t["id"].asString();
    Placement save = placements[id];
    auto n = targets.size();
    piece(t, orderedHand(), mx - 55, my, 110, 154, true);
    targets.resize(n);
    placements[id] = save;
  }
  string msg = reordering ? "Release to reorder"
               : valid  ? (attack  ? "Attack " + player(seat)["name"].asString()
                           : block ? "Block this attacker"
                                   : "Release to play")
               : attack ? "Aim at an opponent"
               : block  ? "Aim at an attacker"
               : held.intent == Intent::Play    ? "Drag onto your battlefield"
               : held.intent == Intent::Reorder ? "Drag onto hand to reorder"
                                                : "Release to cancel";
  float x = clamp(mx, 144.f, 1048.f), y = clamp(my - 103, 23.f, 750.f);
  box(x - 134, y - 17, 268, 34, 8, dark);
  label(msg, x, y, 16, col);
}
