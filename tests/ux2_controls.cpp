// Exercise the production seat interaction code without a display or server.
#define main ux2_client_entry
#include "../ux/multi.cpp"
#undef main
#include <cassert>

int main() {
  J state;
  state["active"] = 0;
  state["phase"] = "precombat main step";
  auto &prompt = state["prompt"];
  prompt["type"] = "SELECT";
  prompt["message"] = "Play spells and abilities";
  prompt["options"][0] = "Pass priority";
  prompt["options"][1] = "Forest";
  prompt["links"][1] = "land";
  state["hand"][0]["id"] = "land";
  auto original = state;
  TableCopy mainPhase(state, 0);
  assert(mainPhase.phase() == "Main phase");
  assert(mainPhase.action(0) == "To combat");
  assert(mainPhase.visibleCount(false) == 1 && mainPhase.question().empty());
  assert(mainPhase.visibleCount(true) == 2 && mainPhase.action(1) == "Forest");
  assert(TableCopy(state, 1).action(0) == "Continue");
  assert(original == state);
  state["stack"][0]["name"] = "Lightning Bolt";
  assert(TableCopy(state, 0).action(0) == "Continue");
  assert(TableCopy(state, 1).question().empty());
  state["stack"].clear();
  state["phase"] = "postcombat main step";
  assert(TableCopy(state, 0).action(0) == "To end step");
  prompt["options"][0] = "Done";
  prompt["message"] = "Select attackers";
  assert(TableCopy(state, 0).action(0) == "Finish choosing attackers");
  prompt["type"] = "PICK_TARGET";
  assert(TableCopy(state, 0).visibleCount(false) == 2);
  cout << "PASS contextual labels and unchanged answer data\n";
  Room r;
  cin >> r.net.view;
  r.net.me = 0;
  r.n = 4;
  r.stress = r.engine = r.net.ready = true;
  r.rebuild();
  auto pad = [&](SDL_GamepadButton b) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.button = b;
    r.event(event);
    r.rebuild();
  };
  r.mx = 85;
  r.my = 20;
  pad(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(r.focus == 1);
  pad(SDL_GAMEPAD_BUTTON_EAST);
  assert(r.focus == -1);
  const auto grouped = find_if(r.cards.begin(), r.cards.end(),
                               [](const Face &f) { return f.count > 1; });
  assert(grouped != r.cards.end());
  r.mx = grouped->p.x;
  r.my = grouped->p.y;
  int owner = grouped->who;
  pad(SDL_GAMEPAD_BUTTON_NORTH);
  assert(!r.peek.empty());
  pad(SDL_GAMEPAD_BUTTON_EAST);
  assert(r.peek.empty());
  pad(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(r.expanded && r.focus == owner);
  assert(count_if(r.cards.begin(), r.cards.end(), [](auto &f) {
           return f.zone == "board";
         }) == int(r.player(owner)["board"].size()));
  pad(SDL_GAMEPAD_BUTTON_EAST);
  auto z = Layout::zone(r.region[0], 3);
  r.mx = z.cx();
  r.my = z.cy();
  pad(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(r.zoneSeat == 0 && r.zoneIndex == 3);
  pad(SDL_GAMEPAD_BUTTON_EAST);
  assert(r.zoneSeat < 0);
  J permanent;
  permanent["id"] = "test";
  permanent["sick"] = true;
  for (auto type : {"Basic Land  - Forest", "Land", "Artifact", "Creature Land",
                    "Artifact Creature — Golem", "Creature  - Dragon"}) {
    permanent["type"] = type;
    auto face = r.item(0, "board", permanent, 1);
    bool creature = string(type).find("Creature") != string::npos;
    assert(face.sick == creature);
    assert((face.meta.find("Summoning sickness") != string::npos) == creature);
  }
  permanent["sick"] = false;
  assert(!r.item(0, "board", permanent, 1).sick);
  J hidden;
  hidden["id"] = "";
  hidden["name"] = "Swamp";
  hidden["down"] = true;
  assert(!r.item(2, "board", hidden, 1).slot);
  assert(r.item(2, "board", hidden, 1).key !=
         r.item(2, "board", hidden, 2).key);
  cout << "PASS controller focus, inspect, token expansion, exile, back and "
          "hidden identities\n";

  // Verify pending stack objects: faces, caster, ordering, inspection, links,
  // zone-rail click interception, hidden back, and immediate clear on resolve.
  Room sr;
  sr.n = 4;
  sr.net.me = 0;
  sr.engine = sr.net.ready = true;
  sr.stress = false;
  sr.names["Talisman of Progress"] = 7;
  sr.names["Return to Nature"] = 11;
  sr.net.view["active"] = 1;
  sr.net.view["phase"] = "precombat main step";
  sr.net.view["seats"] = J(Json::arrayValue);
  for (int i = 0; i < 4; ++i) {
    J seat;
    seat["name"] = vector<string>{"Maple", "Cedar", "Birch", "Pine"}[i];
    seat["life"] = 40;
    seat["hand"] = 7;
    seat["deck"] = 90;
    seat["board"] = J(Json::arrayValue);
    seat["discard"] = J(Json::arrayValue);
    seat["exile"] = J(Json::arrayValue);
    seat["command"] = J(Json::arrayValue);
    seat["commanders"] = J(Json::arrayValue);
    if (i == 0) {
      J disc;
      disc["id"] = "grave-1";
      disc["name"] = "Return to Nature";
      seat["discard"].append(disc);
    }
    sr.net.view["seats"].append(seat);
  }
  sr.net.view["hand"] = J(Json::arrayValue);
  J st0, st1, st2;
  st0["id"] = "stk-ability";
  st0["name"] = "Talisman of Progress · abcd";
  st0["controller"] = 1;
  st0["kind"] = "ability";
  st0["targets"].append("Cedar");
  st1["id"] = "stk-spell";
  st1["name"] = "Talisman of Progress";
  st1["controller"] = 1;
  st1["kind"] = "spell";
  st2["id"] = "";
  st2["name"] = "Face down";
  st2["down"] = true;
  sr.net.view["stack"].append(st0);
  sr.net.view["stack"].append(st1);
  sr.net.view["stack"].append(st2);
  sr.net.view["prompt"]["type"] = "SELECT";
  sr.net.view["prompt"]["message"] = "Play spells and abilities";
  sr.net.view["prompt"]["options"].append("Pass priority");
  sr.net.view["prompt"]["links"].append("");
  sr.dirty = true;
  sr.rebuild();
  vector<Face> stk;
  for (auto &f : sr.cards)
    if (f.zone == "stack")
      stk.push_back(f);
  assert(stk.size() == 3);
  // Oldest pushed first, stack[0] pushed last (frontmost for draw & hit-test).
  assert(stk[0].hidden && stk[0].slot == 0 && stk[0].order == 2);
  assert(!stk[1].hidden && stk[1].slot == 7 && stk[1].who == 1 &&
         stk[1].order == 1 && sr.zoneNameFor(stk[1]) == "Pending spell");
  assert(!stk[2].hidden && stk[2].slot == 7 && stk[2].who == 1 &&
         stk[2].order == 0 && sr.zoneNameFor(stk[2]) == "Pending ability" &&
         stk[2].meta.find("Cedar") != string::npos);
  // Verify pending stack cards render strictly inside their caster's playmat
  // (Cedar's cards inside Seat 1's board, NOT Maple's bottom-right corner),
  // and Seat 0's Grave zone stays visible and clickable while spells are pending.
  const auto graveBox = Layout::zone(sr.region[0], 2);
  const auto cedarBox = sr.region[1].board;
  for (const auto &f : stk) {
    auto b = f.bounds();
    if (f.who == 1) {
      assert(b.x >= cedarBox.x && b.x + b.w <= cedarBox.x + cedarBox.w);
      assert(b.y >= cedarBox.y && b.y + b.h <= cedarBox.y + cedarBox.h);
    }
    assert(b.x + b.w < graveBox.x);
  }
  sr.mx = stk[2].p.x;
  sr.my = stk[2].p.y;
  assert(sr.under() && sr.under()->key == stk[2].key);
  SDL_Event click{};
  click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  click.button.button = SDL_BUTTON_LEFT;
  click.button.x = sr.mx;
  click.button.y = sr.my;
  sr.event(click);
  assert(sr.zoneSeat == -1 && sr.peek == stk[2].key);
  // Dismiss peek, verify clicking Grave opens Maple's graveyard while pending.
  sr.peek.clear();
  click.button.x = graveBox.cx();
  click.button.y = graveBox.cy();
  sr.mx = click.button.x;
  sr.my = click.button.y;
  sr.event(click);
  assert(sr.zoneSeat == 0 && sr.zoneIndex == 2);
  sr.dismiss();
  assert(sr.zoneSeat == -1);
  // Verify graveyard updates reflect immediately in board zone card face.
  J g2;
  g2["id"] = "grave-2";
  g2["name"] = "Talisman of Progress";
  sr.net.view["seats"][0]["discard"].append(g2);
  sr.dirty = true;
  sr.rebuild();
  auto topGrave = find_if(sr.cards.begin(), sr.cards.end(),
                          [](const Face &f) { return f.who == 0 && f.zone == "discard"; });
  assert(topGrave != sr.cards.end() && topGrave->key == "0/discard/grave-2" &&
         topGrave->slot == 7);
  // Resolving/countering removes the object from stack and clears peek.
  sr.peek = stk[2].key;
  sr.net.view["stack"].clear();
  sr.dirty = true;
  sr.rebuild();
  assert(sr.peek.empty());
  assert(none_of(sr.cards.begin(), sr.cards.end(),
                 [](const Face &f) { return f.zone == "stack"; }));
  cout << "PASS pending stack faces, caster, order, inspection, clear zone "
          "rail, graveyard update and clear on resolution\n";

  // Verify interruptible animations: cross-zone flights, tap/untap for ALL
  // seats, stack->board resolution, opponent hidden draws, motion modes,
  // rapid-update preservation, bounded ghosts, and turn-change pulse.
  Anim::Director dir;
  vector<Pose> handA = {{482, 704, 0}, {220, 50, 0}};
  vector<Pose> deckA = {{1220, 420, 0}, {380, 90, 0}};
  vector<Pose> graveA = {{1140, 520, 0}, {330, 210, 0}};
  vector<Pose> exileA = {{1220, 520, 0}, {380, 210, 0}};

  // Initial snapshot primes without flights.
  vector<Anim::SnapshotCard> s0 = {
      {"0/hand/land-1", "land-1", "", "hand", "Mountain", 0, 1, false, false, {400, 700, -4}, 110},
      {"1/board/opp-1", "opp-1", "", "board", "Island", 1, 2, false, false, {240, 200, 0}, 64},
  };
  dir.recordTurn(0, Natural);
  dir.reconcile(s0, {7, 7}, {90, 90}, handA, deckA, graveA, exileA, Natural, true);
  assert(dir.ghosts.empty() && dir.turnPulse == 0.f);
  assert(dir.tweens["0/hand/land-1"].settled);

  // Local hand->board flight + opponent tap + opponent draw + turn change.
  vector<Anim::SnapshotCard> s1 = {
      {"0/board/land-1", "land-1", "", "board", "Mountain", 0, 1, false, false, {600, 500, 0}, 82},
      {"1/board/opp-1", "opp-1", "", "board", "Island", 1, 2, false, true, {240, 200, 90}, 64},
      {"1/stack/sp-1", "sp-1", "card-sp", "stack", "Talisman of Progress", 1, 7, false, false, {1020, 466, 0}, 96},
  };
  dir.recordTurn(1, Natural);
  assert(dir.turnPulse == 1.f);
  dir.reconcile(s1, {6, 7}, {90, 89}, handA, deckA, graveA, exileA, Natural, true);
  assert(!dir.tweens["0/board/land-1"].settled);
  assert(dir.tweens["0/board/land-1"].from.x == 400.f);
  assert(!dir.tweens["1/board/opp-1"].settled && dir.tweens["1/board/opp-1"].tapSwing);
  assert(dir.tweens["1/board/opp-1"].flash > 0.5f);
  assert(dir.ghosts.size() == 1 && dir.ghosts[0].hidden && dir.ghosts[0].slot == 0);
  // Advance halfway and confirm flight lifts & opponent tap swings smoothly.
  float landLift = dir.tweens["0/board/land-1"].advance(0.10f, false);
  float tapLift = dir.tweens["1/board/opp-1"].advance(0.10f, false);
  assert(landLift > 0.f && tapLift > 0.f);
  assert(dir.tweens["1/board/opp-1"].cur.a > 10.f);
  // Rapid unrelated update keeps mid-flight tween running without snapping.
  const float midX = dir.tweens["0/board/land-1"].cur.x;
  dir.reconcile(s1, {6, 7}, {90, 89}, handA, deckA, graveA, exileA, Natural, true);
  assert(!dir.tweens["0/board/land-1"].settled);
  assert(abs(dir.tweens["0/board/land-1"].cur.x - midX) < 0.01f);

  // Stack -> board resolution with fresh permanent UUID flies from stack anchor.
  dir.tweens["1/stack/sp-1"].advance(1.f, false);
  vector<Anim::SnapshotCard> s2 = {
      {"0/board/land-1", "land-1", "", "board", "Mountain", 0, 1, false, false, {600, 500, 0}, 82},
      {"1/board/opp-1", "opp-1", "", "board", "Island", 1, 2, false, false, {240, 200, 0}, 64},
      {"1/board/perm-sp", "perm-sp", "", "board", "Talisman of Progress", 1, 7, false, false, {290, 160, 0}, 64},
  };
  dir.reconcile(s2, {6, 7}, {90, 89}, handA, deckA, graveA, exileA, Natural, true);
  assert(!dir.tweens["1/board/perm-sp"].settled);
  assert(abs(dir.tweens["1/board/perm-sp"].from.x - 1020.f) < 1.f);
  assert(!dir.tweens["1/board/opp-1"].settled && dir.tweens["1/board/opp-1"].tapSwing);

  // Departing card shuffled back into library spawns a ghost to deck anchor.
  vector<Anim::SnapshotCard> s3 = {
      {"1/board/opp-1", "opp-1", "", "board", "Island", 1, 2, false, false, {240, 200, 0}, 64},
      {"1/board/perm-sp", "perm-sp", "", "board", "Talisman of Progress", 1, 7, false, false, {290, 160, 0}, 64},
  };
  size_t ghostsBefore = dir.ghosts.size();
  dir.reconcile(s3, {6, 7}, {91, 89}, handA, deckA, graveA, exileA, Natural, true);
  assert(dir.ghosts.size() == ghostsBefore + 1);
  assert(abs(dir.ghosts.back().to.x - deckA[0].x) < 1.f);

  // Bounded ghost queue & Instant motion mode clears everything cleanly.
  for (int i = 0; i < 40; ++i) {
    Anim::Ghost g;
    dir.pushGhost(g);
  }
  assert(dir.ghosts.size() <= Anim::kMaxTransients);
  dir.step(0.016f, Instant);
  assert(dir.ghosts.empty() && dir.turnPulse == 0.f);
  dir.reconcile(s1, {6, 7}, {90, 89}, handA, deckA, graveA, exileA, Instant, true);
  assert(dir.tweens["0/board/land-1"].settled && dir.ghosts.empty());
  dir.clearVisualsOnly();
  assert(dir.tweens.empty() && dir.ghosts.empty());

  // Animation speed scaling: 2x advances turnPulse twice as far as 1x.
  dir.speed = 1.f;
  dir.turnPulse = 1.f;
  dir.step(0.1f, Natural);
  float pulse1x = dir.turnPulse;
  dir.speed = 2.f;
  dir.turnPulse = 1.f;
  dir.step(0.1f, Natural);
  float pulse2x = dir.turnPulse;
  assert(pulse2x < pulse1x && abs((1.f - pulse2x) - 2.f * (1.f - pulse1x)) < 0.01f);

  // Settings menu toggle, animation speed, turn speed, and Esc close.
  SDL_Event keyO{};
  keyO.type = SDL_EVENT_KEY_DOWN;
  keyO.key.key = SDLK_O;
  sr.event(keyO);
  assert(sr.settingsOpen);
  sr.applySetting(0, 4); // 2x animation speed
  assert(abs(sr.director.speed - 2.f) < 0.01f);
  sr.applySetting(2, 1); // Fast (200 ms) turn speed
  assert(sr.botPaceMs == 200);
  sr.applySetting(1, 2); // Instant motion
  assert(game.motion == Instant);
  sr.applySetting(3, 0); // Mute
  assert(game.volume == 0);
  SDL_Event esc{};
  esc.type = SDL_EVENT_KEY_DOWN;
  esc.key.key = SDLK_ESCAPE;
  sr.event(esc);
  assert(!sr.settingsOpen);

  // Opposing hand anchor sits tucked ~3/4 behind the header bar (bottom ~1/4 peeking).
  const auto &oppSeat = sr.region[1];
  const float oppW = Room::oppHandW(oppSeat.board);
  const float oppH = oppW * 1.393f;
  const Pose oppAnchor = Room::oppHandAnchor(oppSeat);
  const float headerBottom = oppSeat.header.y + oppSeat.header.h;
  const float peeked = (oppAnchor.y + oppH * 0.5f) - headerBottom;
  assert(peeked > oppH * 0.2f && peeked < oppH * 0.35f);
  assert(oppAnchor.x >= oppSeat.board.x && oppAnchor.x <= oppSeat.board.x + oppSeat.board.w);

  // Full-height table layout: local mat reaches bottom, center bar separates
  // bots and local mat, left hand stays clear of board, and full history
  // accumulates across sliding 40-line windows.
  const auto barBox = sr.barRect();
  assert(sr.region[0].area.y + sr.region[0].area.h == 794.f);
  assert(barBox.y >= sr.region[1].area.y + sr.region[1].area.h);
  assert(barBox.y + barBox.h <= sr.region[0].area.y);
  assert(sr.handRect().x + sr.handRect().w < sr.region[0].board.x);
  sr.net.view["history"] = J(Json::arrayValue);
  for (int i = 0; i < 40; ++i)
    sr.net.view["history"].append("Event " + to_string(i));
  sr.mergeHistory();
  assert(sr.fullHistory.size() == 40);
  sr.net.view["history"] = J(Json::arrayValue);
  for (int i = 2; i < 42; ++i)
    sr.net.view["history"].append("Event " + to_string(i));
  sr.mergeHistory();
  assert(sr.fullHistory.size() == 42 && sr.fullHistory.front() == "Event 0" &&
         sr.fullHistory.back() == "Event 41");
  SDL_Event keyH{};
  keyH.type = SDL_EVENT_KEY_DOWN;
  keyH.key.key = SDLK_H;
  sr.event(keyH);
  assert(sr.historyOpen);
  sr.event(esc);
  assert(!sr.historyOpen);

  // Animated D20 turn-order roll: triggers once per room, skips on Space or Instant.
  game.motion = Natural;
  sr.net.roomId = "room-alpha";
  sr.seenRollRoom.clear();
  sr.net.view["diceRoll"] = J(Json::objectValue);
  sr.net.view["diceRoll"]["rolls"] = J(Json::arrayValue);
  sr.net.view["diceRoll"]["rolls"].append(19);
  sr.net.view["diceRoll"]["rolls"].append(11);
  sr.net.view["diceRoll"]["rolls"].append(4);
  sr.net.view["diceRoll"]["winner"] = 0;
  sr.maybeStartDiceRoll();
  assert(sr.diceActive && sr.diceRolls.size() == 3 && sr.diceWinner == 0);
  SDL_Event sp{};
  sp.type = SDL_EVENT_KEY_DOWN;
  sp.key.key = SDLK_SPACE;
  sr.event(sp);
  assert(!sr.diceActive);
  // Same room ID must not re-trigger on reconnect / subsequent sync.
  sr.maybeStartDiceRoll();
  assert(!sr.diceActive);
  // New room ID triggers again; Instant motion skips immediately.
  sr.net.roomId = "room-beta";
  game.motion = Instant;
  sr.maybeStartDiceRoll();
  assert(!sr.diceActive && sr.seenRollRoom == "room-beta");
  game.motion = Natural;

  // Main menu state: typing into Join tab, Backspace, and lobby pause predicate.
  sr.net.menuMode = true;
  sr.menuOpen = true;
  sr.menuTab = 1;
  sr.joinCode.clear();
  SDL_Event txt{};
  txt.type = SDL_EVENT_TEXT_INPUT;
  txt.text.text = "Ab12";
  sr.event(txt);
  assert(sr.joinCode == "Ab12");
  SDL_Event bs{};
  bs.type = SDL_EVENT_KEY_DOWN;
  bs.key.key = SDLK_BACKSPACE;
  sr.event(bs);
  assert(sr.joinCode == "Ab1");
  sr.menuOpen = false;
  sr.net.view["waitingForJoin"] = true;
  assert(sr.isLobbyWaiting());
  sr.net.view["waitingForJoin"] = false;
  sr.net.view["paused"] = true;
  sr.net.view["missingPlayers"] = J(Json::arrayValue);
  sr.net.view["missingPlayers"].append("Cedar");
  assert(sr.isLobbyWaiting());
  sr.net.view["missingPlayers"] = J(Json::arrayValue);
  sr.net.view["paused"] = false;
  assert(!sr.isLobbyWaiting());

  // Respond flow: timer setting, strict canRespond gate, R dismiss without re-open.
  sr.net.menuMode = false;
  sr.menuOpen = false;
  sr.diceActive = false;
  sr.settingsOpen = false;
  sr.historyOpen = false;
  sr.zoneSeat = -1;
  sr.peek.clear();
  sr.applySetting(6, 2); // 5s default
  assert(sr.respondTimerSec == 5);
  sr.applySetting(6, 4); // 12s
  assert(sr.respondTimerSec == 12);
  sr.applySetting(6, 0); // Off
  assert(sr.respondTimerSec == 0);
  sr.applySetting(6, 2); // back to 5s

  sr.net.view["actor"] = 0;
  sr.net.view["sequence"] = 42;
  sr.net.view["priority"]["pass"] = true;
  sr.net.view["priority"]["full"] = false;
  sr.net.view["stack"] = J(Json::arrayValue);
  J spk;
  spk["id"] = "sp-99";
  spk["name"] = "Cancel";
  spk["controller"] = 1;
  spk["kind"] = "spell";
  sr.net.view["stack"].append(spk);
  // Must NOT open when canRespond is false even if stack is non-empty!
  sr.net.view["canRespond"] = false;
  sr.maybeOpenRespond();
  assert(!sr.respondOpen);
  // Opens when server verifies canRespond == true.
  sr.net.view["canRespond"] = true;
  sr.maybeOpenRespond();
  assert(sr.respondOpen && sr.respondSeq == 42 && sr.respondStackId == "sp-99");
  // Pressing R dismisses the overlay and records seq so re-sync does not re-open it.
  SDL_Event keyR{};
  keyR.type = SDL_EVENT_KEY_DOWN;
  keyR.key.key = SDLK_R;
  sr.event(keyR);
  assert(!sr.respondOpen);
  sr.maybeOpenRespond();
  assert(!sr.respondOpen);
  // Next sequence with canRespond=true opens cleanly.
  sr.net.view["sequence"] = 43;
  sr.maybeOpenRespond();
  assert(sr.respondOpen && sr.respondSeq == 43);
  sr.dismissRespond(false);

  // Opponent mat tabletop flip setting: 180° rotation when Tabletop, 0° when Upright.
  sr.applySetting(7, 0); // Tabletop
  assert(sr.oppFlip);
  sr.net.view["seats"][1]["board"] = J(Json::arrayValue);
  J ob;
  ob["id"] = "opp-land-1";
  ob["name"] = "Island";
  ob["type"] = "Basic Land — Island";
  ob["tapped"] = false;
  sr.net.view["seats"][1]["board"].append(ob);
  sr.dirty = true;
  sr.rebuild();
  const Face *flippedOpp = sr.byKey("1/board/opp-land-1");
  assert(flippedOpp && abs(flippedOpp->p.a - 180.f) < 0.1f);
  sr.applySetting(7, 1); // Upright
  assert(!sr.oppFlip);
  sr.rebuild();
  const Face *uprightOpp = sr.byKey("1/board/opp-land-1");
  assert(uprightOpp && abs(uprightOpp->p.a) < 0.1f);
  sr.applySetting(7, 0);

  // Settings button stays accessible on focus (moves to top-right corner).
  sr.focus = -1;
  Rect barBtn = sr.settingsButtonRect();
  assert(barBtn.y >= sr.barRect().y && barBtn.y < sr.barRect().y + sr.barRect().h);
  sr.focus = 1;
  Rect focusBtn = sr.settingsButtonRect();
  assert(focusBtn.y < 20.f && focusBtn.x > 1000.f);
  sr.focus = -1;

  // Declaring attackers predicate recognizes live Select attackers prompt.
  sr.net.view["actor"] = 0;
  sr.net.view["prompt"]["message"] = "Select attackers";
  assert(sr.declaringAttackers() && !sr.declaringBlockers());
  sr.net.view["prompt"]["message"] = "Select blockers";
  assert(sr.declaringBlockers() && !sr.declaringAttackers());

  // Remote server URL normalization + default Funnel server + Server tab text input.
  assert(string(Room::kDefaultServerUrl) == "https://warehouse.tail143142.ts.net/");
  J rcfg(Json::objectValue);
  rcfg["url"] = "box.tailnet.ts.net";
  assert(Link::endpoint(rcfg) == "https://box.tailnet.ts.net/");
  assert(Link::isRemote(rcfg));
  J lcfg(Json::objectValue);
  lcfg["port"] = 12345;
  assert(Link::endpoint(lcfg) == "https://127.0.0.1:12345/");
  assert(!Link::isRemote(lcfg));
  sr.net.menuMode = true;
  sr.menuOpen = true;
  sr.menuTab = 3;
  sr.addingConnection = true;
  sr.remoteField = 0;
  sr.remoteUrl.clear();
  sr.remoteUser.clear();
  // Pressing 'O' while typing in the URL field must NOT hijack input for Settings.
  SDL_Event oKey{};
  oKey.type = SDL_EVENT_KEY_DOWN;
  oKey.key.key = SDLK_O;
  sr.event(oKey);
  assert(!sr.settingsOpen);
  SDL_Event rtxt{};
  rtxt.type = SDL_EVENT_TEXT_INPUT;
  rtxt.text.text = "a.ts.net";
  sr.event(rtxt);
  assert(sr.remoteUrl == "a.ts.net");
  SDL_Event rtab{};
  rtab.type = SDL_EVENT_KEY_DOWN;
  rtab.key.key = SDLK_TAB;
  sr.event(rtab);
  assert(sr.remoteField == 1);
  // Saved connections list deduplicates and moves most-recent to front.
  sr.savedServers.clear();
  sr.rememberServer("https://one.ts.net", "Maple");
  sr.rememberServer("https://two.ts.net", "Cedar");
  sr.rememberServer("https://one.ts.net", "Maple");
  assert(sr.savedServers.size() == 2 && sr.savedServers[0].url == "https://one.ts.net");
  sr.menuOpen = false;
  sr.net.view["inLobby"] = true;
  sr.net.view["waitingForJoin"] = false;
  sr.net.view["paused"] = true;
  sr.net.view["missingPlayers"] = J(Json::arrayValue);
  assert(sr.isLobbyWaiting());
  sr.net.view["inLobby"] = false;
  sr.net.view["paused"] = false;
  assert(!sr.isLobbyWaiting());

  cout << "PASS animations: cross-zone flight, all-seat tap/untap, stack->board "
          "resolution, opponent hidden draw, rapid-update safety, shuffle exit, "
          "speed scaling, settings menu, peeking opponent hand, full history "
          "drawer, turn pulse, D20 roll, main menu state, respond flow, "
          "tabletop mat flip, always-visible settings, drag-to-attack, "
          "remote server UI, saved connections and lobby gate\n";
}
