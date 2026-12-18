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
}
