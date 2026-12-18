#include <iostream>
#include <set>
#include <string>
static std::string sound;
static void cue(const char *kind) { sound = kind; }
#include "control.hpp"

int main() {
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  assert(SDL_Init(SDL_INIT_GAMEPAD));
  Controls c;
  auto mouse = [&](Uint32 type, float x, float y,
                   int button = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type = type;
    e.button.x = x;
    e.button.y = y;
    e.button.button = button;
    e.button.clicks = 1;
    c.event(e);
  };
  auto down = [&](float x, float y) {
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
  };
  auto up = [&](float x, float y) { mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y); };
  auto point = [&](float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x;
    e.motion.y = y;
    c.event(e);
  };
  c.deal();
  assert(sound == "deal" && c.table.s.hand.size() == 7 &&
         c.table.s.board.empty());
  c.update(1);
  auto id = c.table.s.hand.at(3);
  point(640, 668);
  c.update(.015f);
  assert(c.hover == id && c.lift[id] > 0 && c.lift[id] < 1);
  down(640, 668);
  assert(c.drag == id && sound == "pickup");
  point(313, 275);
  c.update(.004f);
  assert(c.live[id].x == 313 && c.live[id].y == 275);
  up(313, 275);
  assert(c.table.s.board.at(0).id == id && sound == "place");
  c.update(.006f);
  down(313, 275);
  up(313, 275);
  assert(c.table.s.board[0].p.a == 90 && sound == "tap");
  c.update(.025f);
  assert(c.live[id].a > 0 && c.live[id].a < 90);
  c.action('t');
  assert(c.table.s.board[0].p.a == 0 && sound == "untap");
  c.action('u');
  c.update(1);
  assert(c.live[id].a == 90);
  point(385, 275);
  assert(c.hit() == id);
  point(313, 343);
  assert(!c.hit());
  mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 313, 275, SDL_BUTTON_RIGHT);
  assert(c.inspect == id);
  c.action('d');
  assert(c.inspect == id && c.table.s.hand.size() == 7);
  c.update(1);
  down(640, 668);
  assert(!c.inspect && c.drag);
  up(315, 276);
  assert(c.table.s.board.size() == 2 && c.table.s.board.back().p.x == 313);
  c.action('p');
  assert(sound == "shuffle" && c.pileTime > 0 && c.table.history.empty());
  c.action('s');
  down(1120, 308);
  up(1120, 308);
  assert(c.table.s.hand.size() == 7 && c.shuffleTime > 0);
  c.update(1);
  down(640, 668);
  id = c.drag;
  up(100, 700);
  assert(c.table.s.hand.front() == id);
  c.update(.03f);
  point(c.live[id].x, c.live[id].y);
  int visible = c.hit();
  assert(visible);
  down(c.mx, c.my);
  assert(c.drag == visible);
  point(330, 270);
  c.update(.012f);
  c.action('b');
  up(330, 270);
  assert(c.table.s.hand.front() == id && !c.drag);
  while (!c.table.s.deck.empty())
    c.action('d');
  c.action('d');
  c.update(1);
  set<int> seen;
  for (int x = 0; x < 1280; ++x) {
    point(x, 710);
    seen.insert(c.hit());
  }
  for (auto card : c.table.s.hand)
    assert(seen.count(card));
  cout << "PASS hover, pointer lock, rapid tap reversal, rotated hit, live "
          "inspection, pile, shuffle, reorder, cancel, crowded fan\n";
  c.deal();
  c.update(.04f);
  auto pose = c.live[c.table.s.hand[0]];
  c.action('m');
  c.update(0);
  auto same = c.live[c.table.s.hand[0]];
  assert(pose.x == same.x && pose.y == same.y);
  c.motion = Instant;
  c.update(0);
  assert(c.live[c.table.s.hand[3]].x == 640);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.y = -1;
  c.event(wheel);
  c.update(0);
  assert(c.gap() == 93);
  c.action('g');
  down(640, 668);
  up(540, 330);
  c.update(0);
  assert(c.table.s.board[0].p.y == 299);
  down(540, 299);
  SDL_Event blur{};
  blur.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  c.event(blur);
  up(900, 330);
  assert(!c.drag && c.table.s.board[0].p.x == 540);
  c.action('v');
  c.action('v');
  assert(!c.volume && sound == "mute");
  c.action('v');
  c.action('g');
  c.motion = Natural;
  cout << "PASS motion rebasing, instant deal, fan wheel, row snapping, focus "
          "cancellation and volume\n";
  c.deal();
  c.update(1);
  SDL_VirtualJoystickDesc desc{};
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  auto padID = SDL_AttachVirtualJoystick(&desc);
  assert(padID);
  auto pump = [&]() {
    SDL_UpdateJoysticks();
    SDL_Event e;
    while (SDL_PollEvent(&e))
      c.event(e);
  };
  pump();
  assert(c.pad);
  auto joy = SDL_GetGamepadJoystick(c.pad);
  auto button = [&](int b) {
    for (bool pressed : {true, false}) {
      assert(SDL_SetJoystickVirtualButton(joy, b, pressed));
      pump();
    }
  };
  point(640, 668);
  button(SDL_GAMEPAD_BUTTON_NORTH);
  assert(c.inspect);
  button(SDL_GAMEPAD_BUTTON_EAST);
  assert(!c.inspect);
  button(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(c.drag && c.controller);
  point(123, 222);
  assert(c.mx == 640);
  assert(SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTY, -32768));
  pump();
  for (int i = 0; i < 9; ++i)
    c.update(.05f);
  assert(SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTY, 0));
  pump();
  assert(c.drag && c.my > 255 && c.my < 270);
  button(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(!c.drag && c.table.s.board.size() == 1);
  button(SDL_GAMEPAD_BUTTON_WEST);
  assert(c.table.s.board[0].p.a == 90);
  button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  assert(c.table.s.board[0].p.a == 0);
  button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
  assert(c.table.s.hand.size() == 7);
  c.update(1);
  button(SDL_GAMEPAD_BUTTON_SOUTH);
  assert(c.drag);
  assert(SDL_DetachVirtualJoystick(padID));
  pump();
  assert(!c.drag && !c.pad && !c.walking);
  SDL_Quit();
  cout << "PASS virtual gamepad inspection, movement, mixed input, drop, turn, "
          "undo, draw, detach\n";
}
