// Included in Match. Every change of intent is private and applies only to
// the acknowledged context. Only the authority consumes a stored pass.
const J &priority() { return state()["priority"]; }
bool canPass() {
  return ready && !unplugged && !state()["paused"].asBool() &&
         prompt()["type"] == "SELECT" &&
         prompt()["options"][0] == "Pass priority" &&
         priority()["pass"].asBool();
}
bool canPlan() {
  return ready && !unplugged && !state()["paused"].asBool() &&
         state()["engine"] == "Ready" &&
         !priority()["context"].asString().empty();
}
bool canConfirm() {
  return prompt()["type"] == "SELECT" && prompt()["options"][0] == "Done" &&
         (selecting("select attackers") || selecting("select blockers"));
}
bool canQueuePass() {
  return canPlan() && !priority()["full"].asBool() &&
         priority()["open"].asBool() && state()["actor"].asInt() != me &&
         !state()["stack"].empty() && prompt().isNull();
}
enum Binding {
  Pass,
  Confirm,
  Hold,
  Keep,
  Full,
  These,
  Cancel,
  EndTurn,
  Combat,
  BindingCount
};
struct BindingConfig {
  const char *action;
  SDL_Keycode key;
};
constexpr BindingConfig defaults[BindingCount] = {
    {"Pass once", SDLK_SPACE}, {"Confirm combat", SDLK_RETURN},
    {"Hold up", SDLK_H},       {"Keep priority", SDLK_K},
    {"Full control", SDLK_F},  {"Pass these", SDLK_P},
    {"Cancel plan", SDLK_X},   {"End turn", SDLK_E},
    {"Combat", SDLK_G}};
SDL_Keycode bindings[BindingCount]{};
bool showBindings = false;
int captureBinding = -1, holdBumper = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
void setDefaults() {
  for (int i = 0; i < BindingCount; ++i)
    bindings[i] = defaults[i].key;
  holdBumper = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
}
void saveBindings() {
  if (optionsFile.empty())
    return;
  ofstream out(optionsFile);
  out << autoWide << " " << chimes << "\npriority1 " << holdBumper;
  for (auto k : bindings)
    out << " " << k;
  out << "\n";
}
void loadBindings() {
  if (optionsFile.empty()) {
    if (!bindings[0])
      setDefaults();
    return;
  }
  setDefaults();
  bool follow, notify;
  string tag;
  ifstream in(optionsFile);
  int bumper;
  if (!(in >> follow >> notify >> tag >> bumper) || tag != "priority1")
    return;
  if (bumper == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
    holdBumper = bumper;
  for (auto &k : bindings)
    if (!(in >> k) || !k) {
      setDefaults();
      break;
    }
}
string keyLabel(int i) {
  if (bindings[i] == SDLK_RETURN)
    return "Enter";
  return crop(SDL_GetKeyName(bindings[i]), 9);
}
void drawBindings() {
  // Occupies the action panel only. Board and activity log remain available.
  rect(1190, 0, 410, 455, 0x101f20);
  label("PRIVATE CONTROLS", 1210, 29, 16, gold, false);
  btn(1486, 10, 98, "Close", -66);
  for (int i = 0; i < BindingCount; i++) {
    float y = 55 + i * 39;
    label(defaults[i].action, 1212, y + 18, 15, cream, false);
    btn(1400, y, 183, captureBinding == i ? "Press a key" : keyLabel(i),
        -200 - i, captureBinding == i);
  }
  btn(1208, 410, 218,
      holdBumper == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? "Hold up on LB"
                                                     : "Hold up on RB",
      -67);
  btn(1434, 410, 149, "Reset bindings", -68);
}
bool editBinding(SDL_Keycode k) {
  if (!showBindings)
    return false;
  if (k == SDLK_ESCAPE) {
    if (captureBinding < 0)
      showBindings = false;
    captureBinding = -1;
    return true;
  }
  if (captureBinding < 0)
    return true;
  if (!((k >= SDLK_A && k <= SDLK_Z) || k == SDLK_SPACE || k == SDLK_RETURN ||
        (k >= SDLK_F1 && k <= SDLK_F12)) ||
      k == SDLK_L || k == SDLK_V || k == SDLK_Z || k == SDLK_C || k == SDLK_B ||
      k == SDLK_A || k == SDLK_I || k == SDLK_U) {
    hint("Choose an unused letter, Space, Enter or F1-F12.");
    return true;
  }
  for (int i = 0; i < BindingCount; i++)
    if (bindings[i] == k)
      swap(bindings[i], bindings[captureBinding]);
  bindings[captureBinding] = k;
  captureBinding = -1;
  saveBindings();
  return true;
}
bool plan(string mode, string point) {
  // A hold can only stop future passes. Forward it even if an earlier
  // action has advanced the table between rendering and input.
  bool interrupt = mode == "hold" || mode == "cancel" || mode == "stop";
  if (!ready || unplugged || state()["paused"].asBool() ||
      state()["sequence"].isNull() || priority()["context"].asString().empty())
    return false;
  if (interrupt ? !(canPlan() || state()["engine"] == "Resolving")
                : (!canPlan() || renderedRevision != revision()))
    return false;
  J data;
  data["cmd"] = "plan";
  data["sequence"] = state()["sequence"];
  data["context"] = priority()["context"];
  data["planVersion"] = priority()["version"];
  data["mode"] = mode;
  data["point"] = point;
  if (!server.send(data, revision())) {
    hint("Reconnect to change your plan.");
    return false;
  }
  return true;
}
void shortcut(int i) {
  if (i == Hold || i == Cancel) {
    cancelPickup();
    plan(i == Hold ? "hold" : "cancel");
    return;
  }
  if (held.active() || pending.sequence >= 0 || !ready ||
      renderedRevision != revision())
    return;
  if (i == Pass) {
    if (canPass())
      respond(0);
  } else if (i == Confirm) {
    if (canConfirm())
      respond(0);
  } else if (i == Keep)
    plan("keep");
  else if (i == Full)
    plan("full");
  else if (i == These && canPass() && !state()["stack"].empty())
    plan("these");
  else if (i == EndTurn || i == Combat)
    plan("go", i == Combat ? "combat" : "turn");
}
bool boundKey(SDL_Keycode k) {
  if (editBinding(k))
    return true;
  for (int i = 0; i < BindingCount; i++)
    if (k == bindings[i]) {
      shortcut(i);
      return true;
    }
  if (k == SDLK_D || k == SDLK_R) {
    int i = k == SDLK_D ? Pass : Confirm;
    if (bindings[i] == defaults[i].key)
      shortcut(i);
    return true;
  }
  return false;
}
struct Point {
  const char *id, *label;
  int width;
};
constexpr Point points[] = {{"upkeep", "Upkeep", 63},
                            {"draw", "Draw", 48},
                            {"main1", "Main 1", 57},
                            {"combat", "Combat", 65},
                            {"attackers", "After attacks", 96},
                            {"blockers", "After blocks", 94},
                            {"damage", "Damage", 66},
                            {"main2", "Main 2", 57},
                            {"end", "End step", 70},
                            {"turn", "End turn", 77}};
bool hasStop(const char *id) {
  for (const auto &s : priority()["stops"])
    if (s == id)
      return true;
  return false;
}
string pointLabel(const string &id) {
  for (auto &p : points)
    if (id == p.id)
      return p.label;
  return id;
}
bool privateCommand(int k) {
  if (k <= -200 && k > -200 - BindingCount) {
    captureBinding = -200 - k;
    return true;
  }
  if (k <= -100 && k >= -109) {
    plan("go", points[-100 - k].id);
    return true;
  }
  if (k <= -120 && k >= -128) {
    plan("stop", points[-120 - k].id);
    return true;
  }
  switch (k) {
  case -60:
    shortcut(Hold);
    break;
  case -61:
    shortcut(Keep);
    break;
  case -62:
    shortcut(Full);
    break;
  case -63:
    shortcut(These);
    break;
  case -64:
    if (canQueuePass())
      plan("early");
    break;
  case -65:
    plan("repeat");
    break;
  case -66:
    showBindings = !showBindings;
    captureBinding = -1;
    break;
  case -67:
    holdBumper = holdBumper == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER
                     ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER
                     : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    saveBindings();
    break;
  case -68:
    setDefaults();
    saveBindings();
    captureBinding = -1;
    break;
  case -69:
    plan("cancel");
    break;
  default:
    return false;
  }
  return true;
}
void stepButton(float x, float y, float width, string name, int code, bool here,
                bool marked) {
  bool hot = over(x, y, width, 26);
  box(x, y, width, 26, 5,
      marked ? gold
      : hot  ? 0x47695c
      : here ? 0x345848
             : 0x203b35);
  if (here && !marked)
    rect(x + 4, y + 24, width - 8, 2, gold);
  label(name, x + width / 2, y + 13, 13, marked ? dark : here ? gold : cream);
  targets.push_back({x, y, width, 26, code, {}});
}
void phaseTracker() {
  int active = state()["active"].asInt();
  string name =
      (active >= 0 && active < int(state()["seats"].size()))
          ? (active == me ? "You" : player(active)["name"].asString())
          : "?";
  string who = active < 0
                   ? "Opening hands"
                   : "Turn " + state()["turn"].asString() + " \xC2\xB7 " + name;
  label(crop(who, 18), 17, 18, 14, gold, false);
  label(crop(phaseSubstepText(state()["phase"].asString()), 18), 17, 45, 13,
        cream, false);
  label("GO TO", 170, 18, 12, 0xbad5c6, false);
  label("STOP", 170, 47, 12, 0xbad5c6, false);
  float x = 224;
  for (int i : {2, 3, 7, 8, 9}) {
    auto &p = points[i];
    stepButton(x, 4, 132, p.label, -100 - i, priority()["point"] == p.id,
               priority()["go"] == p.id);
    x += 136;
  }
  x = 224;
  for (int i = 0; i < 9; i++) {
    auto &p = points[i];
    bool marked = hasStop(p.id);
    string text = p.label;
    if (marked &&
        priority()["stopTurns"][p.id].asInt() > state()["turn"].asInt())
      text = "+" + text;
    stepButton(x, 34, p.width, text, -120 - i, priority()["point"] == p.id,
               marked);
    x += p.width + 5;
  }
  btn(916, 13, 110, state()["paused"].asBool() ? "Resume" : "Suspend", -2);
}
string planSummary() {
  const J &p = priority();
  if (p["hold"].asBool())
    return "Holding for priority";
  if (p["early"].asBool())
    return "Passing on this object";
  if (p["these"].asBool())
    return "Passing these objects";
  if (!p["go"].asString().empty())
    return "Going to " + pointLabel(p["go"].asString());
  if (!p["repeat"].asString().empty())
    return "Passing matching triggers";
  return "";
}
string planNotice() {
  string ack = priority()["ack"].asString();
  if (ack == "hold:stay")
    return "Holding here at " + pointLabel(priority()["point"].asString());
  if (ack == "hold")
    return "Priority held here";
  if (ack.starts_with("hold:"))
    return "Priority held at " + pointLabel(ack.substr(5));
  if (ack == "go:break" || ack == "these:break" || ack == "early:break")
    return "Plan interrupted. Review the table.";
  if (ack == "cancel")
    return "Plan canceled";
  if (ack == "keep")
    return "Priority kept after casting";
  if (ack == "keep:on")
    return "Keep priority after your next cast";
  if (ack == "full:on")
    return "Full control. You pass each time.";
  if (ack == "full:off")
    return "Assisted priority";
  if (ack.starts_with("stop:")) {
    string name = ack.substr(5, ack.find(':', 5) - 5);
    if (ack.ends_with(":off"))
      return "Stop removed at " + pointLabel(name);
    if (ack.ends_with(":on"))
      return "Stop at " + pointLabel(name) + " on turn " +
             priority()["stopTurns"][name].asString();
    return "Stopped at " + pointLabel(name);
  }
  return "";
}
void privateBar() {
  const J &p = priority();
  if (showBindings) {
    for (auto it = targets.begin(); it != targets.end();)
      if (it->x >= 1190 && it->y < 453)
        it = targets.erase(it);
      else
        ++it;
    drawBindings();
  }
  btn(1208, 458, 93, p["hold"].asBool() ? "Holding" : "Hold up", -60,
      p["hold"].asBool());
  btn(1307, 458, 126, "Keep priority", -61, p["keep"].asBool());
  btn(1439, 458, 88, "Full ctrl", -62, p["full"].asBool());
  btn(1533, 458, 50, "Keys", -66, showBindings);
  string summary = planSummary();
  if (!summary.empty()) {
    label(crop(summary, 29), 663, 603, 14, gold, false);
    btn(927, 585, 110, "Cancel", -69);
  } else {
    string ack = planNotice();
    if (!ack.empty())
      label(crop(ack, 45), 641, 603, 14, gold, false);
  }
}
string stackTargets(const J &card) {
  string result;
  for (const auto &t : card["targets"]) {
    if (!result.empty())
      result += ", ";
    result += t.asString();
  }
  return result.empty() ? "No targets" : "Targets " + result;
}
string ownerName(const J &item) {
  if (!item["controller"].isInt())
    return "";
  int seat = item["controller"].asInt();
  return seat >= 0 && seat < int(state()["seats"].size())
             ? player(seat)["name"].asString()
             : "";
}
void stackBand() {
  const J &stk = state()["stack"];
  const J &top = stk[0];
  rect(0, 292, 1190, 73, 0x152f2b);
  rect(0, 292, 4, 73, gold);
  string source = top["name"].asString();
  string next = cleanHistory(top["text"].asString());
  label("NEXT   " + crop(source, 26) + "   /   " + crop(ownerName(top), 16), 22,
        311, 17, gold, false);
  label(crop(stackTargets(top), 36), 495, 311, 15, cream, false);
  label(crop(next.empty() ? "Inspect the stack for details" : next, 86), 22,
        343, 15, cream, false);
  if (canPass() && !choicesOpen) {
    btn(821, 310, 181, "Pass  [" + keyLabel(Pass) + "]", 0, true);
    if (!priority()["full"].asBool())
      btn(1009, 310, 160, "Pass these", -63);
  } else if (canQueuePass()) {
    if (priority()["early"].asBool())
      btn(856, 310, 304, "Undo early pass", -69);
    else
      btn(856, 310, 304, "Pass when asked", -64);
  }
}
int stackPage = 0;
bool inspectStack = false;
void stackPanel() {
  auto &stack = state()["stack"];
  stackPage = clamp(stackPage, 0, max(0, int(stack.size()) - 1));
  const auto &item = stack[stackPage];
  label("STACK   " + to_string(stackPage + 1) + " / " + to_string(stack.size()),
        1210, 535, 15, gold, false);
  btn(1390, 517, 48, "<", -71);
  btn(1444, 517, 48, ">", -72);
  btn(1498, 517, 85, "Close", -70);
  label(crop(item["name"].asString(), 32), 1210, 578, 18, cream, false);
  label(crop(ownerName(item) + "   /   " + stackTargets(item), 42), 1210, 607,
        15, gold, false);
  lines(cleanHistory(item["text"].asString()), 1210, 640, 42, 7, 15, cream);
}
bool hasTopRepeat() {
  const J &stk = state()["stack"];
  if (stk.empty())
    return false;
  const J &rep = stk[0]["repeat"];
  return rep.isBool() ? rep.asBool() : !rep.asString().empty();
}
void drawStackRailButtons(float y) {
  const J &stk = state()["stack"];
  if (stk.empty())
    return;
  bool repeatAvail =
      canPass() && !priority()["full"].asBool() && hasTopRepeat();
  bool repeating = !priority()["repeat"].asString().empty();
  btn(1208, y, repeatAvail || repeating ? 183 : 375,
      inspectStack ? "Hide stack"
                   : "Inspect stack (" + to_string(stk.size()) + ")",
      -70, inspectStack);
  if (repeating)
    btn(1399, y, 184, "Cancel repeat", -69, true);
  else if (repeatAvail)
    btn(1399, y, 184, "Pass repeats", -65);
}
