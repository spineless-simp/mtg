#pragma once
// Rule-bound controls dispatch an index into the current private prompt.
// A response is never inferred from a card name or a hidden seat.
namespace Match {
bool active() { return online && view.isMember("engine"); }
struct Target {
  float x, y, w, h;
  int code;
  J object;
  float angle = 0;
  bool contains() const {
    if (angle == 0)
      return over(x, y, w, h);
    float radians = angle * .01745329252f, dx = mx - x - w / 2,
          dy = my - y - h / 2;
    return abs(dx * cosf(radians) + dy * sinf(radians)) <= w / 2 &&
           abs(dy * cosf(radians) - dx * sinf(radians)) <= h / 2;
  }
};
struct CmdEntry {
  int seat;
  bool hasCmd;
  J cmd;
};
vector<Target> targets;
J preview;
int sent = -1, page = 0, historyOffset = 0, handOffset = 0, cmdPage = 0,
    boardOffset[3]{};
bool explain = false, cmdDetail = false;

string problem;
int lastSequence = -1, renderedRevision = -1;
string keyLabel(int);
vector<string> handOrder;
const J &state() { return view; }
const J &prompt() { return state()["prompt"]; }
int revision() { return state()["rev"].asInt(); }
string cardUuid(const J &c) {
  string u = c["uuid"].asString();
  return u.empty() ? c["id"].asString() : u;
}
J orderedHand() {
  const J &raw = state()["hand"];
  J out(Json::arrayValue);
  if (!raw.isArray()) {
    handOrder.clear();
    return out;
  }
  vector<string> nextOrder;
  vector<bool> used(raw.size(), false);
  for (const string &u : handOrder) {
    for (int i = 0; i < int(raw.size()); i++) {
      if (!used[i] && cardUuid(raw[i]) == u) {
        used[i] = true;
        nextOrder.push_back(u);
        out.append(raw[i]);
        break;
      }
    }
  }
  for (int i = 0; i < int(raw.size()); i++) {
    if (!used[i]) {
      nextOrder.push_back(cardUuid(raw[i]));
      out.append(raw[i]);
    }
  }
  handOrder = move(nextOrder);
  return out;
}
string crop(string s, int width) {
  if (int(s.size()) <= width)
    return s;
  int end = width - 3;
  while (end > 0 && (s[end] & 0xc0) == 0x80)
    end--;
  return s.substr(0, end) + "...";
}
void lines(string text, float x, float y, int maxChars, int n, int size,
           Color c) {
  istringstream in(text);
  string word, line;
  while (in >> word) {
    if (line.size() + word.size() + 1 > size_t(maxChars) && !line.empty()) {
      label(line, x, y, size, c, false);
      line.clear();
      y += size + 5;
      if (!--n)
        return;
    }
    if (!line.empty())
      line += " ";
    line += crop(word, maxChars);
  }
  if (!line.empty())
    label(line, x, y, size, c, false);
}
void btn(float x, float y, float width, string text, int code,
         bool on = false) {
  bool hot = over(x, y, width, 36);
  box(x, y, width, 36, 6, hot ? 0x576e61 : on ? 0x855832 : 0x2c4642);
  label(crop(text, int(width / 9)), x + width / 2, y + 18,
        width > 300 ? 16 : 15, cream);
  targets.push_back({x, y, width, 36, code, {}});
}
int option(const J &obj) {
  const auto &ids = prompt()["links"];
  if (!obj["id"].asString().empty())
    for (int j = 0; j < int(ids.size()); j++)
      if (ids[j] == obj["id"])
        return j;
  return -20;
}
string shortName(const J &c) {
  string name = c["name"].asString();
  return name.starts_with("Seizan") ? "Seizan" : name;
}
string displayName(const J &c, const J &zone) {
  int n = 0, which = 0;
  for (const auto &other : zone)
    if (other["name"] == c["name"]) {
      n++;
      if (other["id"] == c["id"])
        which = n;
    }
  return shortName(c) + (n > 1 && which ? " " + to_string(which) : "");
}
string combatName(const J &c) {
  for (const auto &p : state()["seats"])
    for (const auto &item : p["board"])
      if (item["id"] == c["id"])
        return displayName(item, p["board"]);
  return shortName(c);
}
struct ManaCost {
  int generic = 0;
  int black = 0;
  int total() const { return generic + black; }
};
ManaCost parseCost(const string &cost) {
  ManaCost m;
  size_t pos = 0;
  while (pos < cost.size()) {
    auto open = cost.find('{', pos);
    if (open == string::npos)
      break;
    auto close = cost.find('}', open + 1);
    if (close == string::npos)
      break;
    string sym = cost.substr(open + 1, close - open - 1);
    if (sym == "B" || sym == "b") {
      m.black++;
    } else if (!sym.empty()) {
      bool digits = true;
      for (char ch : sym)
        if (ch < '0' || ch > '9')
          digits = false;
      if (digits) {
        int val = 0;
        for (char ch : sym)
          val = min(999, val * 10 + (ch - '0'));
        m.generic += val;
      } else {
        m.generic += 1;
      }
    }
    pos = close + 1;
  }
  return m;
}
string cardCostText(const string &cost) {
  if (cost.empty())
    return "";
  ManaCost m = parseCost(cost);
  if (m.generic > 0 && m.black > 0)
    return to_string(m.generic) + " + " + string(m.black, 'B');
  if (m.black > 0)
    return string(m.black, 'B');
  if (m.generic > 0)
    return to_string(m.generic);
  return cost;
}
string cleanHistory(const string &s) {
  string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '[' && i + 2 < s.size()) {
      size_t j = i + 1;
      while (j < s.size() && j - i <= 9 &&
             ((s[j] >= '0' && s[j] <= '9') || (s[j] >= 'a' && s[j] <= 'z') ||
              (s[j] >= 'A' && s[j] <= 'Z'))) {
        j++;
      }
      if (j > i + 1 && j < s.size() && s[j] == ']') {
        if (!out.empty() && out.back() == ' ')
          out.pop_back();
        i = j + 1;
        continue;
      }
    }
    out.push_back(s[i++]);
  }
  return out;
}
string shortManaDesc(const ManaCost &m) {
  if (m.generic > 0 && m.black > 0)
    return to_string(m.generic) + " any + " + to_string(m.black) + " B";
  if (m.black > 0)
    return to_string(m.black) + " B";
  return to_string(m.generic) + " any";
}
string readableCost(string cost) {
  ManaCost m = parseCost(cost);
  int tot = m.total();
  if (tot == 0)
    return cost.empty() ? "0 mana" : cost;
  if (m.generic > 0 && m.black > 0)
    return to_string(tot) + " mana, " + to_string(m.black) + " black";
  if (m.black > 0)
    return to_string(m.black) + " black mana";
  return to_string(m.generic) + " more mana";
}
struct ManaPromptInfo {
  bool valid = false;
  string costRaw;
  ManaCost cost;
  string spellName = "spell";
  int poolB = 0;
  bool hasSpendBlack = false;
  int spendIndex = -1;
  bool hasTapOption = false;
};
ManaPromptInfo inspectManaPrompt(const J &p) {
  ManaPromptInfo info;
  if (p.isNull() || p["type"] != "PLAY_MANA")
    return info;
  string msg = p["message"].asString();
  if (msg.starts_with("Pay {")) {
    auto end = msg.find(' ');
    auto split = end != string::npos ? msg.find(' ', end + 1) : string::npos;
    if (end != string::npos) {
      info.costRaw = split != string::npos
                         ? msg.substr(end + 1, split - end - 1)
                         : msg.substr(end + 1);
      info.cost = parseCost(info.costRaw);
      if (split != string::npos)
        info.spellName = cleanHistory(msg.substr(split + 1));
      info.valid = true;
    }
  }
  info.poolB = player(me)["mana"]["B"].asInt();
  const auto &opts = p["options"];
  const auto &links = p["links"];
  for (int i = 0; i < int(opts.size()); i++) {
    string opt = opts[i].asString();
    if (opt == "Spend black") {
      info.hasSpendBlack = true;
      info.spendIndex = i;
    } else {
      string lnk = i < int(links.size()) ? links[i].asString() : "";
      if (!lnk.empty() || opt.starts_with("Tap "))
        info.hasTapOption = true;
    }
  }
  return info;
}
bool hasPassOption(const J &p) {
  if (p.isNull())
    return false;
  for (const auto &o : p["options"])
    if (o.asString() == "Pass priority")
      return true;
  return false;
}
string stackNames() {
  string out;
  for (const auto &item : state()["stack"]) {
    if (!out.empty())
      out += ", ";
    out += cleanHistory(item["name"].asString());
  }
  return out;
}
string latestPublicStatus(bool &isBattlefield) {
  isBattlefield = false;
  const auto &events = state()["history"];
  if (events.empty())
    return "";
  auto containsCI = [](const string &hay, const string &needle) {
    string low = hay;
    for (char &c : low)
      if (c >= 'A' && c <= 'Z')
        c += 32;
    return low.find(needle) != string::npos;
  };
  string latest = cleanHistory(events[int(events.size()) - 1].asString());
  if ((containsCI(latest, "passes") || containsCI(latest, "priority")) &&
      events.size() >= 2) {
    string prev = cleanHistory(events[int(events.size()) - 2].asString());
    if (containsCI(prev, "battlefield"))
      latest = prev;
  }
  if (latest.empty())
    return "";
  if (containsCI(latest, "battlefield")) {
    isBattlefield = true;
    return "Entered battlefield: " + latest;
  }
  if (containsCI(latest, "resolve"))
    return "Resolved: " + latest;
  return "Latest: " + latest;
}
string lowerAscii(string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  return s;
}
int phaseIndex(const string &rawPhase) {
  string p = lowerAscii(rawPhase);
  if (p.find("precombat") != string::npos || p.find("main 1") != string::npos ||
      (p.find("first") != string::npos && p.find("main") != string::npos))
    return 1;
  if (p.find("postcombat") != string::npos ||
      p.find("main 2") != string::npos ||
      (p.find("second") != string::npos && p.find("main") != string::npos))
    return 3;
  if (p.find("main") != string::npos)
    return 1;
  if (p.find("combat") != string::npos || p.find("attacker") != string::npos ||
      p.find("blocker") != string::npos || p.find("damage") != string::npos)
    return 2;
  if (p.find("untap") != string::npos || p.find("upkeep") != string::npos ||
      p.find("draw") != string::npos || p.find("begin") != string::npos)
    return 0;
  if (p.find("end") != string::npos || p.find("cleanup") != string::npos)
    return 4;
  return -1;
}
string phaseSubstepText(const string &rawPhase) {
  string p = lowerAscii(rawPhase);
  if (p.find("precombat") != string::npos || p.find("main 1") != string::npos ||
      (p.find("first") != string::npos && p.find("main") != string::npos))
    return "Precombat main";
  if (p.find("postcombat") != string::npos ||
      p.find("main 2") != string::npos ||
      (p.find("second") != string::npos && p.find("main") != string::npos))
    return "Postcombat main";
  if (p.find("begin") != string::npos && p.find("combat") != string::npos)
    return "Start of combat";
  if (p.find("attacker") != string::npos)
    return "Declare attackers";
  if (p.find("blocker") != string::npos)
    return "Declare blockers";
  if (p.find("first") != string::npos && p.find("damage") != string::npos)
    return "First strike damage";
  if (p.find("damage") != string::npos)
    return "Combat damage";
  if (p.find("combat") != string::npos && p.find("end") != string::npos)
    return "End of combat";
  if (p.find("combat") != string::npos)
    return "Combat";
  if (p.find("untap") != string::npos)
    return "Untap";
  if (p.find("upkeep") != string::npos)
    return "Upkeep";
  if (p.find("draw") != string::npos)
    return "Draw";
  if (p.find("cleanup") != string::npos)
    return "Cleanup";
  if (p.find("end") != string::npos)
    return "End step";
  return rawPhase;
}
bool ownStep(const string &step) {
  return state()["active"].asInt() == me && state()["stack"].empty() &&
         prompt()["type"] == "SELECT" &&
         prompt()["options"][0] == "Pass priority" &&
         lowerAscii(state()["phase"].asString()) == step;
}
bool drawLand(const J &c) {
  if (!ownStep("draw step") ||
      c["type"].asString().find("Land") == string::npos)
    return false;
  for (const auto &card : state()["hand"])
    if (card["id"] == c["id"])
      return true;
  return false;
}
string passChoiceLabel() {
  if (ownStep("upkeep"))
    return "Draw a card";
  if (ownStep("draw step"))
    return "Go to Main 1";
  const auto &stk = state()["stack"];
  if (!stk.empty()) {
    string target = shortName(stk[0]);
    return target.empty() ? "Let top item resolve"
                          : "Let " + target + " resolve";
  }
  string phase = lowerAscii(state()["phase"].asString());
  int pi = phaseIndex(phase);
  if (pi == 2) {
    if (phase.find("begin") != string::npos)
      return "Before attackers";
    if (phase.find("attacker") != string::npos)
      return "Before blocks";
    if (phase.find("blocker") != string::npos ||
        (phase.find("first") != string::npos &&
         phase.find("damage") != string::npos))
      return "Before damage";
    return "Finish combat";
  }
  if (state()["active"].asInt() == me) {
    if (pi == 1)
      return "Move to combat";
    if (pi == 3)
      return "Finish my turn";
    return "Continue";
  }
  return "Pass priority";
}
string decisionText() {
  string msg = prompt()["message"].asString();
  // XMage adds a short object reference to its payment question.
  if (prompt()["type"] == "PLAY_MANA") {
    ManaPromptInfo mp = inspectManaPrompt(prompt());
    string spell = mp.valid ? crop(mp.spellName, 26) : "spell";
    int rem = mp.valid ? mp.cost.total() : 0;
    string remPart =
        mp.valid ? to_string(rem) + " left (" + shortManaDesc(mp.cost) + ")"
                 : msg;
    if (mp.hasSpendBlack && mp.poolB >= rem && rem > 0)
      return spell + ": " + remPart + ". Pool: " + to_string(mp.poolB) +
             " B. Click Spend black (" + to_string(rem) +
             "x) — no need to tap.";
    if (mp.hasSpendBlack && mp.poolB > 0)
      return spell + ": " + remPart + ". Pool: " + to_string(mp.poolB) +
             " B. Click Spend black, or tap a Swamp.";
    if (mp.hasTapOption)
      return spell + ": " + remPart + ". Pool: 0 B. Click a Swamp to pay 1 B.";
    return spell + ": " + remPart + ". Pool: " + to_string(mp.poolB) +
           " B. Cancel to return spell.";
  }
  if (prompt()["type"] == "SELECT" && !state()["stack"].empty() &&
      hasPassOption(prompt())) {
    string top = cleanHistory(state()["stack"][0]["name"].asString());
    return "Waiting to resolve " + crop(top, 26) +
           ". Respond below or press " + keyLabel(0) + " to continue.";
  }
  if (msg == "Play spells and abilities")
    return "Your main phase: play a land, cast a spell, or press " +
           keyLabel(0) + " to pass.";
  if (msg == "Play instants and activated abilities") {
    string step = phaseSubstepText(state()["phase"].asString());
    return (step.empty() ? "" : step + ": ") +
           "play an instant or ability, or choose " + passChoiceLabel() + ".";
  }
  return msg;
}
string choiceText(int idx) {
  const J &p = prompt();
  if (idx < 0 || idx >= (int)p["options"].size())
    return "";
  string s = p["options"][idx].asString();
  auto hex4 = [&](size_t i) {
    for (size_t k = 0; k < 4; ++k) {
      char c = s[i + k];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
            (c >= 'A' && c <= 'F')))
        return false;
    }
    return true;
  };
  if (s.size() >= 9 && s.compare(s.size() - 9, 5, "  \xC2\xB7 ") == 0 &&
      hex4(s.size() - 4))
    s.resize(s.size() - 9);
  string id = idx < (int)p["links"].size() ? p["links"][idx].asString() : "";
  if (id.empty()) {
    if (p["type"] == "PLAY_MANA") {
      if (s == "Spend black")
        return "Spend black (pay 1 mana)";
      if (s == "Cancel")
        return "Cancel payment (return spell)";
    }
    return (s == "Pass priority" && p["type"] == "SELECT") ? passChoiceLabel()
                                                           : s;
  }
  const J *card = nullptr, *zone = nullptr;
  int zkind = -1;
  auto scan = [&](const J &z, int k) {
    if (card || !z.isArray())
      return;
    for (const auto &c : z)
      if (c["id"].asString() == id || c["uuid"].asString() == id) {
        card = &c;
        zone = &z;
        zkind = k;
        return;
      }
  };
  scan(state()["hand"], 0);
  scan(player(me)["command"], 1);
  scan(player(me)["board"], 2);
  for (const auto &st : state()["seats"])
    scan(st["board"], 3);
  if (!card)
    return s;
  string n = displayName(*card, *zone), cost = (*card)["cost"].asString();
  string t = p["type"].asString(), m = p["message"].asString();
  for (char &c : m)
    if (c >= 'A' && c <= 'Z')
      c += 32;
  if (t == "PLAY_MANA")
    return zkind == 2 ? "Tap " + n : n;
  if (t == "PICK_TARGET" && zkind == 0)
    return "Choose " + n;
  if (t == "PICK_TARGET")
    return (zkind == 3 && m.find("block") != string::npos) ? "Block " + n
                                                           : "Target " + n;
  if (t != "SELECT")
    return s;
  if (zkind < 2) {
    if (m.find("discard") != string::npos || m.find("bottom") != string::npos ||
        m.find("exile") != string::npos)
      return n;
    return cost.empty() ? "Play " + n
                        : "Cast " + n + " (" + readableCost(cost) + ")";
  }
  if (zkind == 2) {
    if (m.find("attack") != string::npos) {
      for (const auto &g : state()["combat"])
        for (const auto &a : g["attackers"])
          if (a["id"] == id)
            return "Withdraw " + n;
      return "Attack with " + n;
    }
    if (m.find("block") != string::npos) {
      for (const auto &g : state()["combat"])
        for (const auto &b : g["blockers"])
          if (b["id"] == id)
            return "Withdraw " + n;
      return "Block with " + n;
    }
    if ((*card)["tapped"].asBool() && s.starts_with("Untap "))
      return "Untap " + n;
    return (cost.empty() || m.find("mana") != string::npos) ? "Tap " + n
                                                            : "Activate " + n;
  }
  return m.find("block") != string::npos ? "Block " + n : n;
}

string instruction() {
  const J &p = prompt();
  string t = p["type"].asString(), m = lowerAscii(p["message"].asString());
  if (t == "PLAY_MANA") {
    ManaPromptInfo mp = inspectManaPrompt(p);
    int rem = mp.valid ? mp.cost.total() : 0;
    if (mp.hasSpendBlack && mp.poolB >= rem && rem > 0)
      return "Pool has enough (" + to_string(mp.poolB) +
             " black). Choose Spend black (" + to_string(rem) + "x) to pay.";
    if (mp.hasSpendBlack && mp.poolB > 0)
      return "Pay 1 from your pool or click a Swamp to pay 1 black mana.";
    if (mp.hasTapOption)
      return "Click a gold Swamp to pay 1 black mana.";
    return "No mana sources left. Choose Cancel to return the spell to hand.";
  }
  if (t == "ASK" && m.find("mulligan") != string::npos)
    return "Keep your opening hand, or mulligan for a new hand.";
  if (t == "SELECT") {
    if (m.find("attack") != string::npos)
      return "Select gold creatures to declare them as attackers.";
    if (m.find("block") != string::npos)
      return "Select gold creatures to declare them as blockers.";
    if (!state()["stack"].empty())
      return "Respond now, or let it resolve (others can still respond).";
    if (m.find("play spells") != string::npos) {
      string action = passChoiceLabel();
      if (action == "Move to combat" || action == "Finish my turn")
        return "Play a land, cast a spell, or " + action +
               " (others can still respond).";
      return "Play a land, cast a spell, or continue (others can still "
             "respond).";
    }
    if (m.find("play instants") != string::npos)
      return "Play an instant or ability, or choose " + passChoiceLabel() + ".";
  }
  if (t == "PICK_TARGET")
    return "Choose a target in the panel or click a highlighted card.";
  return "";
}
struct Placement {
  Pose pose;
  Gesture move;
  Uint64 last = 0;
};
map<string, Placement> placements;
map<string, SDL_Texture *> cardFaces;
float cachedScale = 0;
void clearFaces() {
  for (auto &[key, t] : cardFaces)
    SDL_DestroyTexture(t);
  cardFaces.clear();
  cachedScale = pixelScale;
}
extern bool inspectStack;
#include "play_view.hpp"
bool lifting(const string &id);
bool directTable();
bool compactActions();
void piece(const J &c, const J &zone, float x, float y, float width,
           float height, bool hand = false) {
  bool tapped = c["tapped"].asBool();
  int code = option(c);
  string title = displayName(c, zone), pt = c["pt"].asString(),
         id = c["id"].asString();
  if (width != 110 && lifting(id)) {
    box(x, y - height / 2, width, height, 8, 0x0c1918, 155);
    return;
  }
  bool land = c["type"].asString().find("Land") != string::npos;
  string cost = cardCostText(c["cost"].asString());
  bool shortcut = hand && drawLand(c);
  bool actionable = code >= 0 || shortcut;
  string foot = shortcut ? "Play in Main 1" : land ? "Land" : "Creature";
  if (c["type"].asString().find("Instant") != string::npos)
    foot = "Instant";
  if (c["sick"].asBool() && !land)
    foot = "New";
  if (code >= 0) {
    string action = choiceText(code);
    foot = action.substr(0, action.find(' '));
    if (land && prompt()["type"] == "PLAY_MANA")
      foot = "Tap & pay";
  }
  if (!land && code < 0 && foot == "Creature") {
    auto text = lowerAscii(c["text"].asString());
    if (text.find("flying") != string::npos)
      foot = "Flying";
    else if (text.find("lifelink") != string::npos)
      foot = "Lifelink";
    else if (text.find("deathtouch") != string::npos)
      foot = "Deathtouch";
  }
  if (tapped && !(code >= 0 && choiceText(code).starts_with("Untap ")))
    foot = "Tapped";
  if (c["down"].asBool())
    foot = "";
  Pose dest{x + (tapped ? height : width) / 2, y, tapped ? 90.f : 0.f};
  auto &pos = placements[id];
  Uint64 now = SDL_GetTicksNS();
  if (hand && width != 110 && over(x, y - height / 2, width, height) &&
      preview.isNull())
    dest.y -= 10;
  if (!pos.last || now - pos.last > 500000000 || width == 110 || id.empty()) {
    pos.pose = dest;
    pos.move = {};
  } else {
    pos.pose = pos.move.sample(pos.pose, dest, (now - pos.last) * 1e-9f, motion,
                               int(hash<string>{}(id) % 41));
  }
  pos.last = now;
  auto [cx, cy, a] = pos.pose;
  bool fresh = hand && Plays::marked(Plays::drawn, id);
  bool woke = !hand && !tapped && Plays::marked(Plays::untapped, id);
  bool showing = !hand && state()["active"].asInt() != me &&
                 !Plays::queue.empty() &&
                 Plays::queue.front()["turn"].asInt() == state()["turn"].asInt() &&
                 Plays::focus(id);
  if (fresh || woke || showing) {
    float dw = tapped ? height : width, dh = tapped ? width : height;
    box(cx-dw/2-4,cy-dh/2-4,dw+8,dh+8,9,showing ? gold : 0x70edcc);
  }
  targets.push_back(
      {cx - width / 2, cy - height / 2, width, height, code, c, a});
  bool hot = targets.back().contains() ||
             (!compactActions() && code >= 0 && code / 6 == page &&
              over(1208, 151 + 43 * (code % 6), 375, 36));
  string key = title + "|" + cost + "|" + pt + "|" + foot + "|" +
               to_string(int(width)) +
               (hot          ? "h"
                : actionable ? "a"
                             : "i");
  auto &face = cardFaces[key];
  if (!face) {
    face = SDL_CreateTexture(
        r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
        roundf(width * pixelScale), roundf(height * pixelScale));
    SDL_SetTextureBlendMode(face, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(r, face);
    SDL_SetRenderScale(r, pixelScale, pixelScale);
    ink(0, 0);
    SDL_RenderClear(r);
    string rules = lowerAscii(c["text"].asString());
    Color suit = land                                       ? 0x174e49
                 : rules.find("flying") != string::npos     ? 0x344574
                 : rules.find("deathtouch") != string::npos ? 0x534376
                 : rules.find("lifelink") != string::npos   ? 0x793e45
                                                            : 0x58374e;
    Color rim = hot ? 0xffffff : actionable ? 0xffc358 : 0xa3b3a5;
    box(0, 0, width, height, 7, rim);
    float edge = actionable || hot ? 3 : 1;
    box(edge, edge, width - 2 * edge, height - 2 * edge, 6, suit);
    rect(edge + 3, edge, width - 2 * edge - 6, 1, 0xffffff, 45);
    rect(edge + 6, roundf(height * .34f), width - 2 * edge - 12, 1,
         land ? 0x2c6b64 : 0x774f6b);
    float mid = width / 2;
    int sz = width < 80 ? 13 : width < 100 ? 15 : 16;
    size_t split = title.find(' ');
    if (title.starts_with("Child of"))
      split = 8;
    if (!land && split != string::npos) {
      string first = title.substr(0, split), second = title.substr(split + 1);
      auto fit = [&](string part) {
        return min(sz, int((width - 9) / (max(1, int(part.size())) * .63f)));
      };
      label(first, mid, 14, fit(first), cream);
      label(second, mid, 14 + sz, fit(second), cream);
    } else
      label(title, mid, 20,
            min(sz, int((width - 8) / (max(1, int(title.size())) * .63f))),
            cream);
    if (!cost.empty())
      label(cost, mid, height * .43f, sz, gold);
    label(land ? "+1 black" : pt, mid, height * .62f, land ? sz : sz + 5,
          cream);
    box(4, height - 27, width - 8, 23, 4, actionable ? 0xffc358 : 0x142524);
    label(foot, mid, height - 15,
          min(sz - 1, int((width - 9) / (max(1, int(foot.size())) * .64f))),
          actionable ? dark : cream);
    SDL_SetRenderTarget(r, nullptr);
  }
  SDL_FRect d{roundf(cx * pixelScale - face->w * .5f) / pixelScale,
              roundf(cy * pixelScale - face->h * .5f) / pixelScale,
              face->w / pixelScale, face->h / pixelScale};
  SDL_SetTextureScaleMode(face, a == 90.f || a == 0.f ? SDL_SCALEMODE_NEAREST
                                                      : SDL_SCALEMODE_LINEAR);
  SDL_RenderTextureRotated(r, face, nullptr, &d, a, nullptr, SDL_FLIP_NONE);
  if (fresh || woke) {
    float tagY = cy - height / 2 - 5;
    box(cx-37,tagY-9,74,18,5,0x70edcc);
    label(fresh ? "DRAWN" : "UNTAPPED",cx,tagY,11,dark);
  }
}
void row(const J &values, int &offset, float x, float y, float width, float h,
         int perPage, int code) {
  bool hand = code == -7;
  float w = hand ? 104 : perPage == 5 ? 80 : 94, height = roundf(w * 1.4f);
  int n = values.size();
  offset = clamp(offset, 0, max(0, n - 1));
  float right = x + width;
  if (hand && directTable())
    x += max(0.f, (width - (n - offset) * (w + 10) + 10) * .5f);
  int j = offset;
  for (; j < n; j++) {
    auto &card = values[j];
    float advance = card["tapped"].asBool() ? height : w;
    if (x + advance > right)
      break;
    piece(card, values, x, y + h / 2, w, height, hand);
    x += advance + 10;
  }
  if (offset > 0 || j < n) {
    if (offset > 0)
      btn(right - 94, y - 45, 40, "<", code);
    if (j < n)
      btn(right - 48, y - 45, 40, ">", code - 1);
  }
}
void board(int i, float x, float y, float width, float height, bool local) {
  const J &p = player(i);
  bool turn = state()["active"].asInt() == i;
  box(x, y, width, height, 12, turn ? 0x36584b : 0x1c3734);
  if (!local && !Plays::queue.empty() &&
      state()["active"].asInt() != me &&
      Plays::queue.front()["seat"] == i &&
      Plays::queue.front()["turn"].asInt() == state()["turn"].asInt()) {
    rect(x + 10, y + height - 4, width - 20, 3, gold);
    label("PLAY", x + width - 48, y + 43, 12, gold);
  }
  if (local && !Plays::untapped.empty())
    label(to_string(Plays::untapped.size()) + " untapped", x + 755, y + 20, 14,
          0x70edcc, false);
  if (turn)
    rect(x + 10, y, width - 20, 3, gold);
  rect(x + 12, y + 36, width - 24, 1, turn ? 0x4a7162 : 0x2c4b46);
  string title =
      p["name"].asString() + (i == me                          ? "  (you)"
                              : i >= state()["humans"].asInt() ? "  (bot)"
                                                               : "");
  label(crop(title, local ? 18 : 13), x + 14, y + 20, local ? 17 : 16, gold,
        false);
  string data = "Life " + p["life"].asString() + "   Hand " +
                p["hand"].asString() + "   Deck " + p["deck"].asString() +
                "   Yard " + to_string(p["discard"].size());
  if (p["lost"].asBool())
    data = "Eliminated";
  label(data, x + (local ? 210 : 146), y + 20, local ? 14 : 13, cream, false);
  if (local) {
    int poolB = p["mana"]["B"].asInt();
    box(x + 515, y + 8, 210, 24, 6, poolB > 0 ? 0x4b3b1e : 0x132723);
    label("Black mana pool: " + to_string(poolB), x + 620, y + 20, 14, gold);
  }
  if (!directTable())
    label("COMMAND ZONE", x + 63, y + 43, 11, 0x98b3a9);
  label((local ? "YOUR BATTLEFIELD (" : "BATTLEFIELD (") +
            to_string(p["board"].size()) + ")",
        x + (directTable() ? 14 : 126), y + 43, 11, local ? gold : 0x98b3a9,
        false);
  float h = height - 63;
  J arranged(Json::arrayValue);
  for (bool land : {false, true})
    for (const auto &card : p["board"])
      if ((card["type"].asString().find("Land") != string::npos) == land)
        arranged.append(card);
  if (directTable()) {
    row(arranged, boardOffset[i], x + 13, y + 51, width - 24, h, local ? 10 : 5,
        -30 - 2 * i);
    return;
  }
  if (!p["command"].empty())
    piece(p["command"][0], p["command"], x + 13, y + 51 + h / 2, 92, 129);
  else if (!p["commanders"].empty()) {
    label("Commanders", x + 58, y + 68, 12, 0x98b3a9);
    const auto &cmds = p["commanders"];
    for (int k = 0; k < 2 && k < int(cmds.size()); k++) {
      int totalDmg = 0;
      for (const auto &d : cmds[k]["damage"])
        totalDmg += d["amount"].asInt();
      string summary = "C" + to_string(cmds[k]["ordinal"].asInt() + 1) + " +" +
                       cmds[k]["tax"].asString() + " " + to_string(totalDmg) +
                       "d";
      label(crop(summary, 11), x + 58, y + 95 + k * 24, 12, gold);
    }
  } else
    label("Empty", x + 57, y + height / 2 + 12, 13, 0x98b3a9);
  rect(x + 113, y + 40, 1, height - 48, 0x5d7568);
  row(arranged, boardOffset[i], x + 126, y + 51, width - 129, h, local ? 10 : 5,
      -30 - 2 * i);
}
void respond(int idx) {
  if (!ready || state()["paused"].asBool() || prompt().isNull() ||
      sent == revision() || idx < 0 || idx >= int(prompt()["options"].size()))
    return;
  J data;
  data["index"] = idx;
  data["sequence"] = state()["sequence"];
  data["cmd"] = "answer";
  data["planVersion"] = state()["priority"]["version"];
  if (server.send(data, revision())) {
    sent = revision();
    problem.clear();
    sound();
  }
}
#include "battlelines.hpp"
#include "direct.hpp"
#include "priority_controls.hpp"
#include "table_controls.hpp"
// Pulse on changes that happened between two priority windows. This never
// postpones input, including when a bot acts between two network polls.
struct LifeChange {
  int previous = 0, amount = 0;
  Uint64 at = 0;
};
LifeChange life[3];
void pulseLife() {
  for (int i = 0; i < 3; i++) {
    auto &l = life[i];
    if (!l.at)
      continue;
    float t = (SDL_GetTicks() - l.at) / 1450.f;
    if (t >= 1)
      continue;
    int slot = (i - me + 3) % 3;
    float x = slot == 0 ? 835 : slot == 1 ? 435 : 1023;
    float y = (slot == 0 ? 396 : 97) - 6 * t;
    box(x - 37, y - 14, 74, 28, 9, 0x122824);
    label((l.amount > 0 ? "+" : "") + to_string(l.amount) + " life", x, y, 15,
          l.amount > 0 ? 0xa6f0be : 0xffab95);
  }
}
void update() {
  continueGesture();
  if (!ready) {
    preview = J();
    sent = -1;
    return;
  }
  if (state()["sequence"].asInt() != lastSequence) {
    if (state()["seats"].size() == 3)
      for (int i = 0; i < 3; i++) {
        auto &l = life[i];
        int value = player(i)["life"].asInt();
        if (lastSequence > 0 && value != l.previous &&
            !(state()["quick"].asBool() && l.previous >= 20 &&
              state()["turn"].asInt() <= 1)) {
          l.amount = value - l.previous;
          l.at = SDL_GetTicks();
        }
        l.previous = value;
      }
    Plays::receive();
    lastSequence = state()["sequence"].asInt();
    page = 0;

    problem.clear();
    historyOffset = 0;
    if (state()["stack"].empty()) {
      inspectStack = false;
      stackPage = 0;
    }
    const J &pri = priority();
    if (audioFocus && chimes && state()["actor"].asInt() == me &&
        !prompt().isNull() &&
        (pri["pass"].asBool() ||
         (pri["context"].isNull() && prompt()["type"] == "SELECT") ||
         prompt()["type"] == "ASK" || selecting("select attackers") ||
         selecting("select blockers")))
      pingChime();
  }
}
void command(int k) {
  if (privateCommand(k))
    return;
  if (k >= 0) {
    respond(k);
    return;
  }
  if (k <= -30 && k >= -35) {
    int slot = (-k - 30) / 2;
    boardOffset[slot] += (-k % 2 ? 1 : -1);
    return;
  }
  switch (k) {
  case -74:
    Plays::paused = !Plays::paused;
    Plays::since = SDL_GetTicks();
    break;
  case -75:
    Plays::next();
    break;
  case -76:
    Plays::queue.clear();
    Plays::paused = false;
    break;
  case -14:
    choicesOpen = !choicesOpen;
    return;
  case -1:
    cancelPickup();
    server.toggle();
    ready = false;
    break;
  case -2:
    if (ready)
      sendCmd(state()["paused"].asBool() ? "resume" : "suspend");
    break;
  case -3:
    page = max(0, page - 1);
    break;
  case -4:
    page++;
    break;
  case -5:
    explain = !explain;
    if (explain) {
      cmdDetail = false;
      inspectStack = false;
    }
    break;
  case -7:
    handOffset--;
    break;
  case -8:
    handOffset++;
    break;
  case -9:
    historyOffset++;
    break;
  case -10:
    historyOffset = max(0, historyOffset - 1);
    break;
  case -11:
    cmdDetail = !cmdDetail;
    if (cmdDetail) {
      explain = false;
      inspectStack = false;
      problem.clear();
    }
    break;
  case -70:
    inspectStack = !inspectStack;
    if (inspectStack) {
      explain = false;
      cmdDetail = false;
      problem.clear();
    }
    break;
  case -71:
    stackPage = max(0, stackPage - 1);
    break;
  case -72:
    stackPage = min(max(0, int(state()["stack"].size()) - 1), stackPage + 1);
    break;
  case -73:
    preview = J();
    break;
  case -12:
    cmdPage = max(0, cmdPage - 1);
    break;
  case -13:
    cmdPage++;
    break;
  case -20:
    problem = "Unavailable at this step. Check priority, mana, tapped status "
              "and summoning sickness.";
    break;
  }
}
void click(bool inspectOnly) {
  if (ready && renderedRevision != revision())
    return;
  if (!inspectOnly)
    preview = J();
  for (auto t = targets.rbegin(); t != targets.rend(); ++t)
    if (t->contains()) {
      if (inspectOnly) {
        if (!t->object.isNull())
          preview = t->object;
      } else if (drawLand(t->object))
        beginLand(t->object);
      else
        command(t->code);
      return;
    }
}
void key(char k) {
  if (held.active() || pending.sequence >= 0) {
    if (k == 'b')
      cancelPickup();
    return;
  }
  if ((!ready || renderedRevision != revision()) && k != 'b' && k != 'l')
    return;
  if (!preview.isNull() && k == 'b') {
    preview = J();
    return;
  }
  if (k == 'b') {
    if (ready && renderedRevision == revision() && !state()["paused"].asBool() && !prompt().isNull()) {
      const auto &opts = prompt()["options"];
      const auto &links = prompt()["links"];
      for (int i = 0; i < int(opts.size()); i++) {
        string opt = opts[i].asString();
        string lnk = i < int(links.size()) ? links[i].asString() : "";
        if (lnk.empty() && (opt == "Cancel" || opt == "Cancel payment")) {
          respond(i);
          return;
        }
      }
    }
    if (inspectStack)
      inspectStack = false;
    return;
  }
  if (k == 'v')
    command(-14);
  else if (k == 'l')
    command(-1);
  else if (k == 'z')
    command(-2);
  else if (k == '?')
    command(-5);
  else if (k == 'c')
    command(-11);
  else if (k == 'u' && untapIndex() >= 0)
    respond(untapIndex());
  else if (k == 'i')
    click(true);
  else if (k == 'a')
    click(false);
  else if (!compactActions() && k >= '1' && k <= '6')
    respond(6 * page + k - '1');
}
void rail() {
  rect(1190, 0, 410, 800, 0x101f20);
  int actor = state()["actor"].asInt();
  bool acting = actor == me && !prompt().isNull();
  bool payingMana = acting && prompt()["type"] == "PLAY_MANA";
  bool resolvingStack = acting && prompt()["type"] == "SELECT" &&
                        !state()["stack"].empty() && hasPassOption(prompt());
  string status = state()["engine"].asString();
  string title = payingMana       ? "PAY FOR SPELL"
                 : resolvingStack ? "YOUR PRIORITY"
                 : acting         ? "YOUR DECISION"
                 : actor >= 0
                     ? "WAITING FOR " + player(actor)["name"].asString()
                     : status;
  label(crop(title, payingMana ? 20 : 23), 1210, 31, payingMana ? 21 : 17, gold,
        false);
  btn(1480, 12, 104, explain ? "Hide help" : "Explain", -5, explain);
  if (acting && compactActions())
    actionPanel();
  else if (acting) {
    if (choicesOpen)
      btn(1372, 12, 98, "Back", -14);
    lines(decisionText(), 1210, 74, 38, 3, 17, cream);
    auto &choices = prompt()["options"];
    page = clamp(page, 0, max(0, (int(choices.size()) - 1) / 6));
    for (int i = 0; i < 6 && i + page * 6 < int(choices.size()); i++) {
      int idx = page * 6 + i;
      bool isSpend = choices[idx] == "Spend black";
      bool isStackPass =
          !state()["stack"].empty() && choices[idx] == "Pass priority";
      bool emphasize = isSpend || isStackPass;
      if (emphasize)
        box(1206, 149 + 43 * i, 379, 40, 8, gold);
      btn(1208, 151 + 43 * i, 375, to_string(i + 1) + "    " + choiceText(idx),
          idx, emphasize);
    }
    if (state()["format"] == "tabletop" && prompt()["type"] == "ASK" &&
        lowerAscii(prompt()["message"].asString()).find("mulligan") != string::npos && choices.size() == 2) {
      label("PLAYTEST   /   WHAT TO CHECK", 1210, 265, 15, gold, false);
      label("1   Keep seven. Look for the eighth card.", 1210, 300, 15, cream, false);
      label("2   End turn. Watch each opponent play.", 1210, 337, 15, cream, false);
      label("3   Tap a land or attack. On your next", 1210, 374, 15, cream, false);
      label("     turn, check for the untap highlight.", 1210, 398, 15, cream, false);
    }
    if (choices.size() > 6) {
      btn(1208, 410, 87, "Prev", -3);
      btn(1495, 410, 87, "Next", -4);
      label(to_string(page + 1) + " / " + to_string((choices.size() + 5) / 6),
            1395, 428, 15, gold);
    }
  } else if (status == "Finished")
    lines(state()["result"].asString(), 1210, 96, 30, 4, 20, cream);
  else {
    lines(state()["paused"].asBool()
              ? "Suspended. Resume when everyone is ready."
          : status == "Ready"
              ? "Another player has a choice. You can still inspect the table."
          : (status == "Resolving" && actor >= state()["humans"].asInt())
              ? player(actor)["name"].asString() +
                    " is acting. Inspect the board or press Hold up [" +
                    keyLabel(Hold) + "]."
          : (status == "Resolving" && !state()["stack"].empty() &&
             state()["stack"][0]["controller"].asInt() >=
                 state()["humans"].asInt())
              ? player(state()["stack"][0]["controller"].asInt())["name"]
                        .asString() +
                    " cast a spell. Press Hold up [" + keyLabel(Hold) +
                    "] to respond."
              : status,
          1210, 99, 37, 4, 17, cream);
    drawStackRailButtons(255);
  }
  rect(1208, 506, 374, 1, 0x415952);
  if (!preview.isNull()) {
    label("CARD PREVIEW", 1210, 535, 15, gold, false);
    btn(1498, 517, 85, "Close", -73);
    label(crop(preview["name"].asString(), 32), 1210, 576, 18, cream, false);
    string costOrLand = preview["cost"].asString().empty()
                            ? "Land"
                            : preview["cost"].asString();
    string sub = preview["type"].asString() + "  \xC2\xB7  " + costOrLand;
    if (!preview["pt"].asString().empty())
      sub += "  \xC2\xB7  " + preview["pt"].asString();
    label(crop(sub, 44), 1210, 604, 14, gold, false);
    lines(cleanHistory(preview["text"].asString()), 1210, 636, 42, 7, 15, cream);
  } else if (explain || !problem.empty()) {
    label("DECISION HELP", 1210, 535, 15, gold, false);
    if (state()["format"] == "commander")
      btn(1473, 517, 110, "Commanders", -11, false);
    string help =
        keyLabel(Pass) +
        " passes this step. Tap lands before casting to use mana from your pool.";
    if (prompt()["type"] == "PLAY_MANA") {
      help = "Your pool did not cover the whole cost. Click a Swamp for each "
             "remaining mana or cancel.";
    } else if (prompt()["type"] == "SELECT" && !state()["stack"].empty()) {
      help = "A spell is on the stack waiting to resolve. Press " +
             keyLabel(Pass) +
             " to pass once. If everyone passes, the top item resolves.";
    } else if (prompt()["type"] == "SELECT" &&
               phaseIndex(state()["phase"].asString()) == 2 &&
               lowerAscii(prompt()["message"].asString())
                       .find("play instants") != string::npos) {
      help = "Empty-stack combat step: attacks and blocks do not use the "
             "stack. Play an instant or ability, or choose " +
             passChoiceLabel() +
             " to continue. Click Combat above to toggle a stop.";
    }
    if (prompt()["type"] == "ASK")
      help = "Keep accepts this hand. Mulligan draws a replacement. The first "
             "multiplayer mulligan is free. For other yes/no prompts, read the "
             "question before choosing.";
    if (prompt()["type"] == "PICK_TARGET")
      help = "Choose one of the listed targets. When attacking, choose which "
             "opponent to attack. During blocks, choose the attacker to block.";
    lines(problem.empty() ? help : problem, 1210, 575, 40, 9, 16, cream);
  } else if (cmdDetail) {
    label("COMMANDERS", 1210, 535, 15, gold, false);
    btn(1362, 517, 110, "History", -11, true);
    const auto &seats = state()["seats"];
    vector<CmdEntry> entries;
    bool anyCmd = false;
    for (int s = 0; s < int(seats.size()); s++)
      if (!seats[s]["commanders"].empty())
        anyCmd = true;
    if (anyCmd) {
      for (int s = 0; s < int(seats.size()); s++) {
        const auto &cmds = seats[s]["commanders"];
        if (cmds.empty())
          entries.push_back({s, false, J()});
        else
          for (const auto &c : cmds)
            entries.push_back({s, true, c});
      }
      int totalPages = max(1, (int(entries.size()) + 1) / 2);
      cmdPage = clamp(cmdPage, 0, totalPages - 1);
      if (totalPages > 1) {
        btn(1480, 517, 48, "<", -12);
        btn(1533, 517, 50, ">", -13);
      }
      label("Page " + to_string(cmdPage + 1) + " / " + to_string(totalPages) +
                "   (" + to_string(entries.size()) + " entries)",
            1210, 566, 13, 0x98b3a9, false);
      for (int slot = 0; slot < 2 && cmdPage * 2 + slot < int(entries.size());
           slot++) {
        if (slot > 0)
          rect(1210, 684, 372, 1, 0x415952);
        float cy = 590.f + slot * 106.f;
        const auto &e = entries[cmdPage * 2 + slot];
        const auto &sp = player(e.seat);
        string sName = sp["name"].asString();
        if (e.seat == me)
          sName += " (you)";
        else if (e.seat >= state()["humans"].asInt())
          sName += " (bot)";
        if (sp["lost"].asBool())
          sName += " [out]";
        if (!e.hasCmd) {
          label(crop("S" + to_string(e.seat + 1) + " " + sName +
                         "  •  No commander",
                     41),
                1210, cy, 15, gold, false);
        } else {
          int ord = e.cmd["ordinal"].asInt();
          int plays = e.cmd["plays"].asInt();
          int tax = e.cmd["tax"].asInt();
          string hdr = "S" + to_string(e.seat + 1) + " " + sName + "  •  Cmd " +
                       to_string(ord + 1);
          label(crop(hdr, 41), 1210, cy, 15, gold, false);
          string taxStr = "Tax +" + to_string(tax) + "   (" + to_string(plays) +
                          (plays == 1 ? " cast)" : " casts)");
          label(taxStr, 1210, cy + 23, 14, cream, false);
          string dmgStr = "Dmg: ";
          const auto &dmgList = e.cmd["damage"];
          if (dmgList.empty()) {
            dmgStr += "none";
          } else {
            for (int d = 0; d < int(dmgList.size()); d++) {
              if (d > 0)
                dmgStr += ", ";
              int recSeat = dmgList[d]["seat"].asInt();
              string recName = dmgList[d]["name"].asString();
              if (recName.empty() && recSeat >= 0 &&
                  recSeat < int(seats.size()))
                recName = seats[recSeat]["name"].asString();
              dmgStr += recName + ": " + dmgList[d]["amount"].asString();
            }
          }
          lines(dmgStr, 1210, cy + 45, 42, 3, 14, cream);
        }
      }
    } else {
      cmdPage = 0;
      lines("Constructed / no commanders in this match.", 1210, 575, 40, 4, 15,
            cream);
    }
  } else if (inspectStack && !state()["stack"].empty()) {
    stackPanel();
  } else {
    if (!Plays::queue.empty()) { Plays::panel(); return; }
    label("MATCH HISTORY", 1210, 535, 15, gold, false);
    if (state()["format"] == "commander")
      btn(1362, 517, 110, "Commanders", -11, false);
    btn(1480, 517, 48, "Up", -9);
    btn(1533, 517, 50, "Dn", -10);
    const auto &events = state()["history"];
    historyOffset = clamp(historyOffset, 0, max(0, int(events.size()) - 5));
    for (int j = 0; j < 5 && j + historyOffset < int(events.size()); j++)
      lines(cleanHistory(
                events[int(events.size()) - 1 - j - historyOffset].asString()),
            1210, 574 + j * 45, 42, 2, 14, cream);
  }
}
void renderMatch() {
  renderedRevision = ready ? revision() : -1;
  targets.clear();
  if (cachedScale != pixelScale || cardFaces.size() > 256)
    clearFaces();
  SDL_RenderTexture(r, felt, nullptr, nullptr);
  rect(0, 0, 1190, 64, dark);
  btn(1036, 13, 132, unplugged ? "Reconnect" : "Disconnect", -1);
  if (!ready || state()["seats"].size() != 3) {
    label(!ready ? (unplugged ? "Disconnected" : "Connecting…")
                 : state()["engine"].asString(),
          650, 370, 23, gold);
  } else {
    Plays::tick();
    phaseTracker();
    board((me + 1) % 3, 12, 76, 578, 204, false);
    board((me + 2) % 3, 600, 76, 578, 204, false);
    bool actingHere = state()["actor"].asInt() == me && !prompt().isNull();
    bool payingMana = actingHere && prompt()["type"] == "PLAY_MANA";
    bool canStackPass = actingHere && prompt()["type"] == "SELECT" &&
                        !state()["stack"].empty() && hasPassOption(prompt());
    string combat;
    for (auto &g : state()["combat"]) {
      int d = g["defender"].asInt();
      for (const auto &a : g["attackers"])
        combat += combatName(a) + " ";
      combat += "→ " + (d >= 0 ? player(d)["name"].asString() : "target");
      for (const auto &b : g["blockers"])
        combat += "  blocked by " + combatName(b);
      combat += "     ";
    }
    string tip = instruction();
    if (compactActions() && !payingMana && !canStackPass) {
      if (selecting("select attackers"))
        tip =
            "Drag a creature to either opponent, then confirm your attackers.";
      else if (selecting("select blockers"))
        tip = "Drag a blocker onto the attacker you want it to intercept.";
      else
        tip = "Choose a card on the table. " + keyLabel(Pass) +
              " advances when you are ready.";
    }
    if (tip.empty())
      tip = prompt().isNull()
                ? "You can review the table while you wait."
                : "Click a gold card or choose an action in the panel.";
    if (payingMana) {
      ManaPromptInfo mp = inspectManaPrompt(prompt());
      int rem = mp.valid ? mp.cost.total() : 0;
      rect(0, 292, 1190, 73, 0x1a2c27, 242);
      rect(0, 292, 1190, 3, gold);
      rect(0, 363, 1190, 2, 0x855832);
      rect(0, 292, 6, 73, gold);
      label("PAY FOR: " + crop(mp.spellName, 24), 22, 313, 16, gold, false);
      string remStr = mp.valid ? "Remaining: " + to_string(rem) + " (" +
                                     shortManaDesc(mp.cost) + ")"
                               : "Paying cost";
      label(remStr, 348, 313, 15, cream, false);
      label("Pool: " + to_string(mp.poolB) + " black", 596, 313, 15,
            mp.poolB > 0 ? gold : cream, false);
      label("Click a Swamp for each mana still needed.", 22, 344, 15, cream,
            false);
      box(768, 301, 404, 55, 8, gold);
      box(770, 303, 400, 51, 7, 0x2a453c);
      label("NEXT ACTION", 970, 316, 11, gold);
      string pStr =
          to_string(rem) + (rem == 1 ? " payment left" : " payments left");
      string nextAct;
      if (mp.hasSpendBlack && mp.poolB > 0)
        nextAct = mp.valid ? "Spend black  \xC2\xB7  " + pStr : "Spend black";
      else if (mp.hasTapOption)
        nextAct = mp.valid ? "Tap a Swamp (+1 B)  \xC2\xB7  " + pStr
                           : "Tap a Swamp (+1 B)";
      else
        nextAct = "Cancel payment (no mana left)";
      if (compactActions())
        nextAct = (mp.hasSpendBlack ? "Pay from pool" : "Tap a Swamp") +
                  string("  ·  ") + pStr;
      label(crop(nextAct, 38), 970, 338, 16, cream);
    } else if (!state()["stack"].empty()) {
      stackBand();
    } else {
      rect(0, 292, 1190, 73, 0x132723, 210);
      int actSeat = state()["active"].asInt();
      bool myTurn = actSeat == me;
      if (myTurn)
        rect(0, 292, 4, 73, gold);
      string turnStatus =
          actSeat < 0
              ? "Opening hands"
              : (myTurn ? "YOUR TURN"
                        : player(actSeat)["name"].asString() + "'s turn") +
                    string("  \xC2\xB7  ") +
                    phaseSubstepText(state()["phase"].asString());
      label(crop(turnStatus, 34), 24, 312, 15, myTurn ? gold : 0x98b3a9,
            false);
      bool bfEntry = false;
      string pub = latestPublicStatus(bfEntry);
      if (!pub.empty()) {
        rect(308, 303, 1, 18, 0x415952);
        label(crop(pub, 52), 322, 312, 15, bfEntry ? gold : cream, false);
      }
      label(combat.empty() ? crop(tip, 82) : crop(combat, 88), 24, 344, 16,
            cream, false);
      if (combat.empty())
        label("Right-click to inspect", 1070, 344, 14, gold);
    }
    board(me, 12, 375, 1166, 199, true);
    box(12, 582, 1166, 210, 12, 0x102221);
    rect(22, 582, 1146, 2, 0x415952);
    label("YOUR HAND   (" + to_string(state()["hand"].size()) + ")", 26, 603,
          15, gold, false);
    if (!Plays::drawn.empty())
      label(crop(Plays::drawLabel + " this turn", 46), 190, 603, 15, 0x70edcc,
            false);
    else if (!Plays::drawnTurnLabel.empty())
      label(crop(Plays::drawnTurnLabel + " earlier this turn", 46), 190, 603,
            14, 0x98b3a9, false);
    else if (ownStep("upkeep"))
      label("Upkeep  \xC2\xB7  Draw happens after upkeep", 190, 603, 14, 0x98b3a9,
            false);
    else
      label(actingHere && prompt()["type"] == "SELECT"
                ? "Private hand  \xC2\xB7  Gold edges can be played or cast now"
                : "Private hand  \xC2\xB7  Only you can see these cards",
            190, 603, 13, 0x98b3a9, false);
    J hand = orderedHand();
    row(hand, handOffset, 25, 631, 1145, 150, 10, -7);
    rail();
    privateBar();
    if (directTable() && !payingMana && !held.active() && state()["stack"].empty() &&
        state()["combat"].empty() && preview.isNull()) {
      for (auto it = targets.rbegin(); it != targets.rend(); ++it) {
        if (!it->contains() || it->object.isNull())
          continue;
        auto &obj = it->object;
        rect(0, 292, 1190, 73, 0x112421);
        rect(0, 292, 4, 73, gold);
        label(obj["name"].asString(), 24, 312, 18, gold, false);
        string detail = cleanHistory(obj["text"].asString());
        if (obj["name"] == "Swamp")
          detail = "Tap for one black mana. Unspent mana empties as each step "
                   "or phase ends.";
        if (detail.empty())
          detail = obj["type"].asString();
        label(crop(detail, 101), 24, 343, 16, cream, false);
        if (!canPass()) label("Right-click to read", 1057, 312, 14, 0xa5cbbb);
        break;
      }
    }
    if (!Plays::queue.empty() && !held.active() && preview.isNull() &&
        state()["stack"].empty() && combat.empty() && !payingMana &&
        state()["active"].asInt() != me &&
        Plays::queue.front()["turn"].asInt() == state()["turn"].asInt() &&
        !actingHere) {
      const J &event = Plays::queue.front();
      rect(0, 292, 817, 73, 0x132723);
      rect(0, 292, 4, 73, gold);
      label("TURN " + event["turn"].asString() + "   /   " +
            (Plays::paused ? "PLAYBACK PAUSED" : "TABLE PLAY"), 24, 311, 13, gold, false);
      label(crop(Plays::caption(), 62), 24, 342, 20, cream, false);
    }
    if (actingHere && !held.active()) {
      if (prompt()["type"] == "ASK" &&
          lowerAscii(prompt()["message"].asString()).find("mulligan") !=
              string::npos &&
          prompt()["options"].size() == 2) {
        rect(0, 292, 1190, 73, 0x132723);
        label("Keep this hand?", 294, 329, 23, cream);
        btn(526, 310, 220, prompt()["options"][0].asString(), 0);
        btn(768, 310, 220, prompt()["options"][1].asString(), 1, true);
      } else if (!choicesOpen && (ownStep("upkeep") || ownStep("draw step"))) {
        bool draw = ownStep("draw step");
        rect(0, 292, 1190, 73, 0x132723);
        label(draw ? "Draw step  ·  Card drawn" : "Upkeep  ·  Before your draw",
              24, 312, 18, gold, false);
        label(draw ? "Play a land to enter Main 1, or press " + keyLabel(Pass) +
                         " to enter without playing one."
                   : "Press " + keyLabel(Pass) +
                         " to draw. You can play a land after you draw.",
              24, 344, 16, cream, false);
        btn(837, 310, 334, choiceText(0) + "   [" + keyLabel(Pass) + "]", 0,
            true);
      } else if (compactActions() && !payingMana && state()["stack"].empty() &&
                 canPass()) {
        rect(820, 292, 367, 73, 0x132723);
        btn(837, 310, 334, choiceText(0) + "   [" + keyLabel(Pass) + "]", 0,
            true);
      }
    }
    pulseLife();
    battleLines();
    drawPickup();
  }
  if (SDL_GetTicks() < until) {
    box(357, 298, 481, 49, 8, dark);
    label(crop(notice, 48), 596, 321, 16, gold);
  }
  if (controller) {
    diamond(mx, my, 9, dark);
    diamond(mx, my, 6, gold);
  }
}
} // namespace Match
