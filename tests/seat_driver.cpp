// Test-only bridge. It accepts synthetic commands over private pipes and never
// prints any credentials, card names, internal IDs or private projection data.
#include "../ux/seat.hpp"
#include <iostream>

int main() {
  Seat seat;
  Table local;
  if (!seat.start(std::cin))
    return 2;
  std::string line;
  Json::StreamWriterBuilder compact;
  compact["indentation"] = "";
  while (std::getline(std::cin, line)) {
    std::istringstream input(line);
    std::string cmd;
    int id = 0, arg = 0;
    input >> cmd >> id >> arg;
    bool accepted = true;
    seat.sync(local);
    const J &v = seat.view;
    const bool engine = v.isMember("engine");
    if (cmd == "toggle") {
      seat.toggle();
      seat.sync(local);
    } else if (cmd == "hand")
      accepted = seat.hand(id, arg);
    else if (cmd == "place")
      accepted = seat.place(id, {440, 349, 0}, arg);
    else if (cmd == "move")
      accepted = seat.place(id, {551, 372, 90});
    else if (cmd == "turn")
      accepted = seat.turn(id);
    else if (cmd == "flip") {
      J p;
      p["id"] = id;
      accepted = seat.send(cmd, p);
    } else if (cmd == "answer") {
      J p;
      p["index"] = id;
      p["sequence"] = v["sequence"];
      p["planVersion"] = v["priority"]["version"];
      accepted = seat.send(cmd, p);
    } else if (cmd == "plan") {
      J p;
      p["mode"] = "full";
      p["point"] = "";
      p["sequence"] = v["sequence"];
      p["context"] = v["priority"]["context"];
      p["planVersion"] = v["priority"]["version"];
      accepted = seat.send(cmd, p);
    } else if (cmd == "twice")
      accepted = seat.send("draw") && seat.send("draw");
    else if (cmd != "read")
      accepted = seat.send(cmd);

    J out;
    out["ready"] = seat.ready;
    out["offline"] = seat.offline;
    out["accepted"] = accepted;
    out["engine"] = engine;
    out["me"] = seat.me;
    out["clean"] = v.isNull() && local.s.hand.empty() &&
                   local.s.board.empty() && local.s.deck.empty() &&
                   local.history.empty();
    if (seat.ready) {
      assert(!v.isMember("invite") && !v.isMember("room") &&
             !v.isMember("token") && !v.isMember("journal") &&
             !v.isMember("views") && !v.isMember("seed"));
      out["rev"] = v["rev"];
      out["seats"] = v["seats"].size();
      out["turn"] = v["turn"];
      out["isActor"] = v["actor"] == seat.me;
      out["prompt"] = v.isMember("prompt");
      out["paused"] = v["paused"];
      for (auto &p : v["seats"])
        assert(p["hand"].isInt() && p["deck"].isInt());
      if (engine) {
        assert(local.s.hand.empty() && local.s.deck.empty() &&
               local.s.board.empty());
        out["status"] = v["engine"];
        out["seq"] = v["sequence"];
        out["version"] = v["priority"]["version"];
      } else {
        assert(std::all_of(local.s.deck.begin(), local.s.deck.end(),
                           [](int n) { return n == 0; }));
        out["held"] = local.held(id);
        out["first"] = !local.s.hand.empty() && local.s.hand.front() == id;
        out["hand"] = unsigned(local.s.hand.size());
        out["choice"] = v["choice"].asInt() > 0;
        out["localBoard"] = unsigned(local.s.board.size());
        out["count"] = seat.player(0)["board"].size();
        out["visible"] = seat.visible(0, id);
        assert(!seat.visible(0, 0));
        if (out["count"].asUInt()) {
          auto &c = seat.player(0)["board"][0];
          if (seat.me != 0 && c["down"].asBool())
            assert(c["id"].asInt() == 0);
          out["down"] = c["down"];
          out["x"] = c["x"];
          out["angle"] = c["a"];
          if (seat.me == 0) {
            auto p = local.s.board.at(0);
            assert(c["id"] == p.id && c["x"].asFloat() == p.p.x &&
                   c["y"].asFloat() == p.p.y && c["a"].asFloat() == p.p.a);
          }
        }
      }
    }
    std::cout << Json::writeString(compact, out) << std::endl;
  }
}
