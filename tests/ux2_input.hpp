// Included in the disposable test build only. All actions enter through the
// production SDL queue. Read-only checks observe the authenticated projection.
static void smoke(Room &room, bool changed) {
  static int step = 0, frame = 0, previous = -1, timeoutFrames = 0;
  static bool kept = false, played = false;
  static string reordered;
  static const Uint64 start = SDL_GetTicks();
  auto check = [](bool ok, const char *reason) {
    if (!ok)
      throw runtime_error(reason);
  };
  if (SDL_GetTicks() - start > 60000)
    throw runtime_error("Input timeout at step " + to_string(step));
  auto push = [&](SDL_Event e) {
    check(SDL_PushEvent(&e), "SDL queue failed");
  };
  auto key = [&](SDL_Keycode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = code;
    push(e);
  };
  auto mouse = [&](bool down, float x, float y, int b = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.x = x;
    e.button.y = y;
    e.button.button = b;
    push(e);
  };
  auto click = [&](float x, float y, int button = SDL_BUTTON_LEFT) {
    mouse(true, x, y, button);
    mouse(false, x, y, button);
  };
  auto drag = [&](float x, float y, float tx, float ty) {
    mouse(true, x, y);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = tx;
    e.motion.y = ty;
    push(e);
    mouse(false, tx, ty);
  };
  if (!room.net.ready) {
    if (step == 20 && room.net.offline && ++timeoutFrames > 4) {
      check(room.cards.empty() && room.peek.empty(), "stale offline card");
      key(SDLK_L);
      step = 21;
    }
    return;
  }
  if (changed || ++frame % 3)
    return;
  if (room.diceActive) {
    key(SDLK_SPACE);
    return;
  }
  const J &v = room.v();
  const J &board = room.player(0)["board"];
  check(room.n == 4 && room.net.me == 0, "wrong room configuration");
  // The engine can ask who starts before dealing any cards.
  if (step == 0 && room.engine && v["hand"].empty()) {
    if (!v["prompt"]["options"].empty() && previous != v["sequence"].asInt()) {
      previous = v["sequence"].asInt();
      if (!room.buttons.empty())
        click(room.buttons[0].cx(), room.buttons[0].cy());
    }
    return;
  }
  const Rect handBox = room.handRect();
  const Rect boardBox = room.region[0].board;
  const Rect graveBox = Layout::zone(room.region[0], 2);
  const float dropX = boardBox.x + boardBox.w * .4f;
  const float dropY = boardBox.cy();
  const float handX = handBox.cx();
  const float handY = handBox.cy();
  if (step == 0) {
    click(97, 22);
    step++;
  } else if (step == 1) {
    check(room.focus == 1, "seat focus");
    key(SDLK_ESCAPE);
    step++;
  } else if (step == 2) {
    check(room.focus == -1, "restore table");
    click(handX, handY, SDL_BUTTON_RIGHT);
    step++;
  } else if (step == 3) {
    check(!room.peek.empty(), "inspect hand");
    key(SDLK_ESCAPE);
    step++;
  } else if (step == 4) {
    check(room.peek.empty(), "dismiss inspection");
    mouse(true, handX, handY);
    click(handX, handY, SDL_BUTTON_RIGHT);
    mouse(false, dropX, dropY);
    step++;
  } else if (step == 5) {
    check(room.pressed.empty() && !room.grab && room.peek.empty() &&
              board.empty(),
          "right click cancel");
    if (room.engine) {
      reordered = room.order.back();
      drag(handX, handBox.y + handBox.h - 90.f, handX, handBox.y + 20.f);
    } else {
      // A press and release may arrive without an intervening motion event.
      mouse(true, handX, handY);
      mouse(false, dropX, dropY);
    }
    step++;
  } else if (!room.engine) {
    if (step == 6 && board.size() == 1) {
      check(v["hand"].size() == 6, "manual drop");
      click(dropX, dropY);
      step++;
    } else if (step == 7 && board[0]["a"] == 90) {
      key(SDLK_C);
      step++;
    } else if (step == 8 && board[0]["count"] == 1) {
      key(SDLK_G);
      step++;
    } else if (step == 9 && board.empty()) {
      click(graveBox.cx(), graveBox.cy());
      step++;
    } else if (step == 10) {
      check(room.zoneSeat == 0 && room.zoneIndex == 2, "open graveyard");
      key(SDLK_ESCAPE);
      step++;
    } else if (step == 11) {
      check(room.zoneSeat == -1, "return from graveyard");
      key(SDLK_D);
      step++;
    } else if (step == 12 && v["hand"].size() == 7) {
      key(SDLK_SPACE);
      step++;
    } else if (step == 13 && v["turn"] == 1) {
      cout << "PASS manual focus, inspect, cancel, drop, tap, counter, "
              "graveyard, draw and pass"
           << endl;
      game.running = false;
    }
  } else if (step == 6) {
    check(room.order.front() == reordered, "hand reorder");
    step++;
  } else if (step == 21) {
    check(v["sequence"].asInt() == previous, "lost decision on reconnect");
    cout << "PASS Commander focus, inspect, cancel, reorder, Keep, land, pass "
            "and reconnect"
         << endl;
    game.running = false;
  } else if (step == 7 || step == 8) {
    // Use the visible card centre once the previous hand fan has settled.
    for (const auto &f : room.cards) {
      if (f.zone == "hand" &&
          abs(room.director.currentPose(f.key, f.p).x - f.p.x) > 3)
        return;
    }
    const J &p = v["prompt"];
    if (p["options"].empty() || v["sequence"].asInt() == previous)
      return;
    previous = v["sequence"].asInt();
    if (step == 8) {
      check(kept && played, "no land play");
      key(SDLK_L);
      step = 20;
    } else if (p["type"] == "ASK" &&
               p["message"].asString().find("ulligan") != string::npos) {
      for (int i = 0; i < int(p["options"].size()); ++i)
        if (p["options"][i] == "Keep") {
          for (size_t b = 0; b < room.buttons.size(); ++b)
            if (room.optionIds[b] == i) {
              click(room.buttons[b].cx(), room.buttons[b].cy());
              kept = true;
              return;
            }
        }
      throw runtime_error("Missing Keep option");
    } else if (v["priority"]["pass"].asBool()) {
      if (!played) {
        // Iterate reverse so we drag an unoccluded (topmost) Swamp in the vertical hand rail.
        for (auto it = room.cards.rbegin(); it != room.cards.rend(); ++it) {
          const auto &f = *it;
          if (f.zone == "hand" && f.name == "Swamp" && room.linked(f) >= 0) {
            room.mx = f.p.x;
            room.my = f.p.y;
            if (auto hit = room.under(); hit && hit->key == f.key) {
              drag(f.p.x, f.p.y, dropX, dropY);
              played = true;
              return;
            }
          }
        }
      }
      key(SDLK_SPACE);
      if (played && !board.empty())
        step = 8;
    } else {
      if (!room.buttons.empty())
        click(room.buttons[0].cx(), room.buttons[0].cy());
    }
  }
}
