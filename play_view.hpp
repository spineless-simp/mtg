// Presentation only. State, prompts and input always use the latest server
// view.
namespace Plays {
deque<J> queue;
int seen = 0, drawTurn = 0, untapTurn = 0;
Uint64 since = 0, drawAt = 0, untapAt = 0;
bool paused = false;
vector<string> drawn, untapped;
string drawLabel, drawnTurnLabel;
bool marked(const vector<string> &ids, const string &id) {
  return find(ids.begin(), ids.end(), id) != ids.end();
}
void syncTurn() {
  int turn = state()["turn"].asInt();
  if (turn != drawTurn) {
    drawTurn = turn;
    drawn.clear();
    drawLabel.clear();
    drawnTurnLabel.clear();
  }
  if (turn != untapTurn) {
    untapTurn = turn;
    untapped.clear();
  }
}
void next() {
  if (!queue.empty())
    queue.pop_front();
  since = SDL_GetTicks();
  if (queue.empty())
    paused = false;
}
void receive() {
  syncTurn();
  const J &events = state()["plays"];
  int turn = state()["turn"].asInt();
  Uint64 now = SDL_GetTicks();
  for (const auto &ev : events) {
    int num = ev["number"].asInt();
    if (num <= seen)
      continue;
    seen = num;
    int evTurn = ev["turn"].asInt();
    string id = ev["card"]["id"].asString();
    if (ev["kind"] == "draw") {
      if (evTurn != turn)
        continue;
      drawAt = now;
      if (!marked(drawn, id))
        drawn.push_back(id);
      drawLabel = drawn.size() == 1
                      ? "Drew " + ev["card"]["name"].asString()
                      : "Drew " + to_string(drawn.size()) + " cards";
      drawnTurnLabel = drawLabel;

      handOffset = max(0, int(state()["hand"].size()) - 10);
      if (motion < Reduced) {
        auto &pos = placements[id];
        pos.pose = {1090, 530, 9};
        pos.move = {};
        pos.last = SDL_GetTicksNS();
      }
    } else if (ev["kind"] == "untap") {
      if (evTurn != turn)
        continue;
      if (now - untapAt > 650)
        untapped.clear();
      untapAt = now;
      if (!marked(untapped, id))
        untapped.push_back(id);
    } else {
      if (queue.empty())
        since = now;
      queue.push_back(ev);
      if (queue.size() > 48)
        next();
    }
  }
}
void tick() {
  syncTurn();
  Uint64 now = SDL_GetTicks();
  if (state()["active"].asInt() != me && now - drawAt > 6500)
    drawn.clear();
  if (!drawn.empty()) {
    erase_if(drawn, [](const string &id) {
      for (const auto &card : state()["hand"])
        if (card["id"] == id)
          return false;
      return true;
    });
  }
  if (now - untapAt > 4500)
    untapped.clear();
  if (queue.empty())
    return;
  if (paused || !preview.isNull() || explain || cmdDetail || inspectStack ||
      !problem.empty() || state()["paused"].asBool()) {
    since = now;
    return;
  }
  if (now - since >= 1950)
    next();
}
bool focus(const string &id) {
  return !queue.empty() && !id.empty() && queue.front()["card"]["id"] == id;
}
string caption() {
  const J &e = queue.front();
  int i = e["seat"].asInt();
  string who = i == me ? "You" : player(i)["name"].asString();
  string kind = e["kind"].asString(), name = e["card"]["name"].asString();
  string detail = e["detail"].asString();
  if (kind == "life")
    return who + "   " + detail;
  if (kind == "attack")
    return who + " attacked " + detail + " with " + name;
  if (kind == "block")
    return who + " blocked " + detail + " with " + name;
  if (kind == "ability")
    return who + " used " + name;
  return who + (kind == "cast" ? " cast " : " played ") + name;
}
void panel() {
  const J &e = queue.front(), &c = e["card"];
  string kind = e["kind"].asString(), detail = e["detail"].asString();
  int seat = e["seat"].asInt();
  string who = seat == me ? "You" : player(seat)["name"].asString();
  string action = kind == "land"      ? "played"
                  : kind == "cast"    ? "cast"
                  : kind == "attack"  ? "attacked " + detail + " with"
                  : kind == "block"   ? "blocked with"
                  : kind == "ability" ? "used"
                  : kind == "life"    ? ""
                                      : "put into play";
  bool recap = e["turn"].asInt() < state()["turn"].asInt() ||
               state()["active"].asInt() == me;
  label(recap ? "PAST PLAYS" : "TURN " + e["turn"].asString() + "  /  PLAYS",
        1210, 535, 14, gold, false);
  btn(1340, 517, 87, paused ? "Resume" : "Pause", -74, paused);
  btn(1434, 517, 68, "Next", -75);
  btn(1509, 517, 74, "Skip", -76);
  rect(1210, 562, 372, 3, 0x375449);
  float progress = clamp(float(SDL_GetTicks() - since) / 1950, 0.f, 1.f);
  rect(1210, 562, paused ? 372 : 372 * (1 - progress), 3, gold);
  if (recap)
    label("Earlier turn " + e["turn"].asString() + " (already resolved)", 1210,
          574, 12, 0x98b3a9, false);
  label(crop(who + " " + action, 35), 1210, recap ? 593 : 590, 17, gold, false);
  if (kind == "life") {
    label(detail, 1210, 646, 23, cream, false);
    return;
  }
  // Draw a noninteractive face here. This never adds a playable target.
  float x = 1210, y = 612;
  if (motion < Reduced && !paused)
    y += 14 * max(0.f, 1 - progress * 8);
  bool land = kind == "land";
  box(x, y, 113, 158, 8, gold);
  box(x + 2, y + 2, 109, 154, 7, land ? 0x174e49 : 0x58374e);
  lines(c["name"].asString(), x + 9, y + 18, 11, 3, 14, cream);
  label(cardCostText(c["cost"].asString()), x + 56, y + 82, 16, gold);
  label(land ? "+1 black" : c["pt"].asString(), x + 56, y + 126, 18, cream);
  string info = cleanHistory(c["text"].asString());
  if (land)
    info = "Tap for one black mana.";
  if (kind == "block")
    info = "Blocked " + detail + ". " + info;
  if (kind == "cast" && !detail.empty())
    info = "Target: " + detail + ". " + info;
  lines(c["type"].asString(), 1337, 624, 25, 2, 14, gold);
  lines(info, 1337, 668, 25, 4, 15, cream);
  label(queue.size() > 1 ? to_string(queue.size() - 1) + " more plays"
                         : "Last play",
        1337, 765, 14, 0xa3b3a5, false);
}
} // namespace Plays
