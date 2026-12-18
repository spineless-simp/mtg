#pragma once
#include "../gesture.hpp"
#include <SDL3/SDL.h>

// A practice-table adapter. Only Table commits moves. Presentation poses and
// pointer gestures are disposable, including in the middle of a transition.
struct Controls {
  Table table;
  Pose live[41]{}, goal[41]{};
  Gesture moves[41]{};
  float mx = 640, my = 400;
  int drag = 0, hover = 0, inspect = 0, volume = 1;
  Motion motion = Natural;
  bool snap = false, controller = false, running = true;
  float reach[41]{}, lift[41]{}, shuffleTime = 0;

  SDL_Gamepad *pad = nullptr;
  float spread = 101, startX = 0, startY = 0, lastX = 0, lastY = 0;
  float wrist = 0, pileTime = 0;
  Pose offset{}, mixed{};
  int selected = 0;
  bool walking = false, moved = false;

  float gap() const {
    return min(spread, 1000.f / max(1, int(table.s.hand.size()) - 1));
  }
  Pose slot(int index) const {
    float dx = (index - (int(table.s.hand.size()) - 1) * .5f) * gap();
    float q = dx / 500.f;
    return {640 + dx, 668 + 17 * q * q, 12 * q};
  }
  static bool inside(Pose p, float x, float y, bool hand = false) {
    float a = p.a * .017453293f;
    float u = x - p.x, v = y - p.y;
    if (!hand) {
      // Inverse of scene.vert for an unlifted tabletop card. Subtract
      // positions on the plane before applying the card's inverse rotation.
      constexpr float D = 2070.f, C = .943f, S = .33279f;
      float w = D / (D * C + (y - 400) * S);
      float anchor = D / (D * C + (p.y - 400) * S);
      u = C * ((x - 640) * w - (p.x - 640) * anchor);
      v = (y - 400) * w - (p.y - 400) * anchor;
    }
    return abs(u * cosf(a) + v * sinf(a)) <= (hand ? 78 : 56) &&
           abs(v * cosf(a) - u * sinf(a)) <= (hand ? 109 : 78.5f);
  }
  int hit() const {
    // Intentional stable footprint. The preview never steals a neighbour's
    // hover and even the tightest fan retains an exposed strip per card.
    for (auto it = table.s.hand.rbegin(); it != table.s.hand.rend(); ++it)
      if (*it != drag && inside(live[*it], mx, my, true))
        return *it;
    for (auto it = table.s.board.rbegin(); it != table.s.board.rend(); ++it)
      if (it->id != drag && inside(live[it->id], mx, my))
        return it->id;
    return 0;
  }
  void deal() {
    table.deal();
    for (int i = 0; i <= 40; ++i) {
      moves[i] = {};
      goal[i] = live[i] = {};
      reach[i] = lift[i] = 0;
    }
    drag = inspect = hover = selected = 0;
    walking = moved = false;
    pileTime = 0;
    shuffleTime = .36f;
    cue("deal");
  }
  void cancel() {
    if (!drag && !inspect)
      selected = 0;
    inspect = drag = 0;
    walking = moved = false;
  }
  Pose placement() const {
    Pose p{mx + offset.x, my + offset.y, offset.a};
    if (snap)
      p.y = 139 + 160 * roundf((p.y - 139) / 160);
    p.x = clamp(p.x, 85.f, 1195.f);
    p.y = clamp(p.y, 139.f, 480.f);
    if (abs(p.x - 1120) < 142 && abs(p.y - 308) < 158)
      p.x = 975;
    for (auto it = table.s.board.rbegin(); it != table.s.board.rend(); ++it)
      if (it->id != drag && hypotf(it->p.x - p.x, it->p.y - p.y) < 36) {
        p = it->p;
        break;
      }
    return p;
  }
  void drop() {
    if (my > 555) {
      int index = 0;
      for (int id : table.s.hand)
        if (id != drag && mx > goal[id].x)
          ++index;
      table.place(drag, {}, index);
    } else {
      table.place(drag, placement());
    }
    live[drag] = {mx + offset.x, my + offset.y,
                  offset.a + strength(motion) * wrist};
    moves[drag] = {};
    drag = 0;
    walking = false;
    cue("place");
  }
  void turn(int id) {
    if (!id || table.held(id))
      return;
    table.turn(id);
    selected = id;
    for (auto c : table.s.board)
      if (c.id == id)
        cue(c.p.a ? "tap" : "untap");
  }
  void action(char key) {
    if (key == 'b') {
      cancel();
      return;
    }
    int target = hit();
    int id = drag ? drag : target ? target : selected;
    if (key == 'i') {
      if (!drag) {
        inspect = (inspect && (!target || target == inspect)) ? 0 : id;
        if (inspect)
          selected = inspect;
      }
      return;
    }
    if (key == 'a') {
      inspect = 0;
      if (drag) {
        drop();
        return;
      }
      if (!target && inside({}, mx, my)) {
        action('d');
        return;
      }
      drag = selected = target;
      if (drag) {
        startX = lastX = mx;
        startY = lastY = my;
        moved = false;
        wrist = 0;
        auto p = live[drag];
        float angle = 0;
        for (auto piece : table.s.board)
          if (piece.id == drag)
            angle = piece.p.a;
        offset = {p.x - mx, p.y - my, angle};
        hover = 0;
        cue("pickup");
      }
      return;
    }
    if (key == 't' && drag) {
      offset.a = 90 - offset.a;
      moved = true;
      cue(offset.a ? "tap" : "untap");
      return;
    }
    if (drag)
      return;
    switch (key) {
    case 'd':
      if (int i = table.draw()) {
        live[i] = {};
        moves[i] = {};
        selected = i;
        cue("draw");
      }
      break;
    case 't':
      turn(id);
      break;
    case 's':
      table.mix();
      shuffleTime = .36f;
      cue("shuffle");
      break;
    case 'p':
      if (id && table.mixPile(id)) {
        for (auto c : table.s.board)
          if (c.id == id)
            mixed = c.p;
        pileTime = .36f;
        selected = inspect = 0;
        cue("shuffle");
      }
      break;
    case 'r':
      deal();
      break;
    case 'u':
      table.undo();
      selected = inspect = 0;
      break;
    case 'f':
      spread = spread == 101 ? 134 : spread == 134 ? 55 : 101;
      break;
    case 'g':
      snap = !snap;
      break;
    case 'm':
      motion = Motion((motion + 1) % ModeCount);
      for (auto &move : moves)
        move = {};
      break;
    case 'v':
      volume = (volume + 1) % 3;
      cue("mute");
      break;
    }
  }
  void gamebutton(int button) {
    if (walking && button != SDL_GAMEPAD_BUTTON_EAST)
      return;
    controller = true;
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH:
      action('a');
      break;
    case SDL_GAMEPAD_BUTTON_EAST:
      action('b');
      break;
    case SDL_GAMEPAD_BUTTON_WEST:
      action('t');
      break;
    case SDL_GAMEPAD_BUTTON_NORTH:
      action('i');
      break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
      action('u');
      break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
      action('d');
      break;
    case SDL_GAMEPAD_BUTTON_START:
      action('f');
      break;
    case SDL_GAMEPAD_BUTTON_BACK:
      action('s');
      break;
    }
  }
  void event(SDL_Event e) {
    switch (e.type) {
    case SDL_EVENT_QUIT:
      running = false;
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      if (!pad)
        pad = SDL_OpenGamepad(e.gdevice.which);
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
        SDL_CloseGamepad(pad);
        pad = nullptr;
        if (controller)
          cancel();
        controller = false;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      gamebutton(e.gbutton.button);
      break;
    case SDL_EVENT_KEY_DOWN:
      if (!e.key.repeat && e.key.key <= 127)
        action(e.key.key == SDLK_ESCAPE  ? 'b'
               : e.key.key == SDLK_SPACE ? 'd'
                                         : char(e.key.key));
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (controller && drag)
        break;
      controller = false;
      mx = e.motion.x;
      my = e.motion.y;
      if (walking && hypotf(mx - startX, my - startY) > 4)
        moved = true;
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      if (controller && drag) {
        cancel();
        break;
      }
      controller = false;
      mx = e.button.x;
      my = e.button.y;
      if (e.button.button == SDL_BUTTON_RIGHT)
        action(drag ? 'b' : 'i');
      if (e.button.button == SDL_BUTTON_MIDDLE)
        action('t');
      if (e.button.button == SDL_BUTTON_LEFT) {
        action('a');
        walking = drag != 0;
      }
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (walking && e.button.button == SDL_BUTTON_LEFT) {
        mx = e.button.x;
        my = e.button.y;
        walking = false;
        if (drag && (moved || hypotf(mx - startX, my - startY) > 4))
          drop();
        else if (drag) {
          int id = drag;
          drag = 0;
          if (e.button.clicks <= 1)
            turn(id);
        }
      }
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      spread = clamp(spread + e.wheel.y * 8, 32.f, 140.f);
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      cancel();
      break;
    }
  }
  void cursor(float dt, float margin = 0) {
    if (!pad || walking)
      return;
    auto axis = [&](SDL_GamepadAxis a) {
      float v = SDL_GetGamepadAxis(pad, a) / 32768.f;
      return abs(v) < .18f ? 0 : v * abs(v) * 900;
    };
    float x = axis(SDL_GAMEPAD_AXIS_LEFTX) +
              180 * (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) -
                     SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    float y = axis(SDL_GAMEPAD_AXIS_LEFTY) +
              180 * (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) -
                     SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP));
    if (x || y) {
      controller = true;
      mx = clamp(mx + x * dt, -margin, 1279.f + margin);
      my = clamp(my + y * dt, 0.f, 799.f);
    }
  }
  void update(float dt) {
    cursor(min(.05f, dt));
    int j = 0;
    bool inHand[41]{};
    for (int i : table.s.hand) {
      inHand[i] = true;
      goal[i] = slot(j++);
    }
    int depth = 0;
    for (auto piece : table.s.board) {
      int i = piece.id;
      goal[i] = piece.p;
      if (pileTime > 0 && motion < Smooth && piece.p.x == mixed.x &&
          piece.p.y == mixed.y) {
        goal[i].x += sinf(pileTime * 36 + (++depth)) * pileTime * 48;
        if (drag != i) {
          live[i] = goal[i];
          moves[i] = {};
        }
      }
    }
    for (int i = 1; i <= 40; ++i) {
      if (i == drag) {
        float vel =
            (-(mx - lastX) * .005f + (my - lastY) * .002f) / max(.001f, dt);
        wrist = lerp(wrist, clamp(vel, -6.f, 6.f), 1 - expf(-dt * 28));
        lastX = mx;
        lastY = my;
        live[i] = {mx + offset.x, my + offset.y,
                   offset.a + strength(motion) * wrist};
        moves[i] = {};
      } else {
        live[i] = moves[i].sample(live[i], goal[i], dt, motion, i);
      }
    }
    hover = drag ? 0 : hit();
    float k =
        motion == Instant ? 1 : 1 - expf(-dt * (motion == Reduced ? 48 : 24));
    for (int i = 1; i <= 40; ++i) {
      reach[i] = lerp(reach[i], i == drag ? .56f : inHand[i] ? 1.f : 0.f, k);
      lift[i] = lerp(lift[i], i == hover ? 1.f : 0.f, k);
    }
    pileTime = max(0.f, pileTime - dt);
    shuffleTime = max(0.f, shuffleTime - dt);
  }
};
