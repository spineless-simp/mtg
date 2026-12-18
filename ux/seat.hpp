#pragma once
#include "../model.hpp"
#include "../network.hpp"
#include <cmath>
#include <istream>

// One Link per client process, using the same pinned server as the P2 client.
// Seat owns the last authenticated seat projection. It never deals,
// shuffles or commits any positions locally. Call sync before polling input.
struct Seat {
  J view;
  int me = -1;
  bool ready = false, offline = false, menuMode = false;
  std::string warning, userName, roomInvite, roomId;
  J menuConfig, localConfig;
  bool isRemoteServer() const { return Link::isRemote(menuConfig); }
  bool hasLocalServer() const {
    return localConfig.isObject() &&
           ((localConfig["port"].isInt() && localConfig["port"].asInt() > 0) ||
            (localConfig["url"].isString() &&
             !localConfig["url"].asString().empty()));
  }
  bool hasAuth() const {
    return menuConfig["token"].isString() &&
           !menuConfig["token"].asString().empty();
  }
  bool startRemoteMenu() {
    if (link.worker.joinable()) return false;
    menuMode = true;
    menuConfig = J(Json::objectValue);
    menuConfig["menu"] = true;
    link.start(menuConfig);
    return true;
  }
  void useEndpoint(const std::string &url, const std::string &cert,
                   const std::string &token, const std::string &name) {
    J cfg(Json::objectValue);
    cfg["url"] = url;
    if (!cert.empty()) cfg["cert"] = cert;
    if (!token.empty()) cfg["token"] = token;
    if (!name.empty()) cfg["name"] = name;
    cfg["menu"] = true;
    menuConfig = cfg;
    userName = name;
    roomId.clear();
    roomInvite.clear();
    view = J{};
    ready = false;
    warning.clear();
    link.setEndpoint(cfg);
  }
  void useLocalServer() {
    if (!hasLocalServer()) return;
    menuConfig = localConfig;
    userName = localConfig["name"].asString();
    roomId.clear();
    roomInvite.clear();
    view = J{};
    ready = false;
    warning.clear();
    link.setEndpoint(localConfig);
  }

  bool start(std::istream &in) {
    std::string line, error;
    if (link.worker.joinable() || !std::getline(in, line))
      return false;
    J config;
    std::istringstream input(line);
    if (!Json::parseFromStream(Json::CharReaderBuilder(), input, &config,
                               &error) ||
        !config.isObject())
      return false;
    menuMode = config["menu"].asBool();
    bool hasUrl = config["url"].isString() && !config["url"].asString().empty();
    if (!hasUrl && (!config["port"].isInt() || config["port"].asInt() < 1 ||
                    config["port"].asInt() > 65535))
      return false;
    if (!config["token"].isString() || config["token"].asString().empty())
      return false;
    if (!hasUrl && (!config["cert"].isString() || config["cert"].asString().empty()))
      return false;
    if (!menuMode && (!config["room"].isString() || config["room"].asString().empty()))
      return false;
    userName = config["name"].asString();
    menuConfig = config;
    localConfig = config;
    link.start(std::move(config));
    return true;
  }
  J rpc(J msg) const { return Link::rpc(menuConfig, std::move(msg)); }
  void enterRoom(const std::string &room) {
    menuConfig["room"] = room;
    roomId = room;
    roomInvite.clear();
    view = J{};
    ready = false;
    warning.clear();
    link.setRoom(room);
  }
  void leaveRoom(Table &local) {
    if (menuConfig.isMember("room") && !menuConfig["room"].asString().empty()) {
      J msg;
      msg["op"] = "leave";
      msg["room"] = menuConfig["room"];
      rpc(std::move(msg));
    }
    menuConfig.removeMember("room");
    roomId.clear();
    roomInvite.clear();
    link.setRoom("");
    clear(local);
  }

  // Returns true for a new projection, disconnect, reconnect or rejection,
  // including when the rejected move leaves the shared revision unchanged.
  bool sync(Table &local) {
    J incoming;
    bool connected, changed = false;
    {
      std::lock_guard lock(link.guard);
      connected = link.connected;
      changed = offline != link.offline || wasConnected != connected;
      wasConnected = connected;
      offline = link.offline;
      if (!link.warning.empty()) {
        warning.swap(link.warning);
        link.warning.clear();
        changed = true;
      }
      const J &snapshot = link.snapshot;
      const J &current = view;
      if (connected && (changed || snapshot["rev"] != current["rev"] ||
                        (snapshot.isMember("engine") &&
                         (snapshot["engine"] != current["engine"] ||
                          snapshot["sequence"] != current["sequence"] ||
                          snapshot["priority"]["version"] !=
                              current["priority"]["version"]))))
        incoming = snapshot;
    }
    if (!connected)
      return changed ? clear(local) : false;
    if (incoming.isNull())
      return false;

    // XMage has a separate identity model. Keep its seat projection intact,
    // including the startup view before the first provider decision arrives.
    const bool engine = incoming.isMember("engine");
    if (!engine && !valid(incoming)) {
      warning = "Unsupported table projection";
      return clear(local);
    }
    if (!ready)
      warning.clear();
    if (incoming["invite"].isString())
      roomInvite = incoming["invite"].asString();
    if (incoming["room"].isString())
      roomId = incoming["room"].asString();
    incoming.removeMember("invite");
    incoming.removeMember("room");
    me = incoming["me"].asInt();
    view = std::move(incoming);
    ready = !view["seats"].empty();
    if (engine) {
      local.s = {};
      local.history.clear();
      return true;
    }
    State next;
    next.deck.resize(player(me)["deck"].asInt(), 0);
    for (const J &id : view["hand"])
      next.hand.push_back(id.asInt());
    for (const J &card : player(me)["board"])
      next.board.push_back(
          {card["id"].asInt(),
           {card["x"].asFloat(), card["y"].asFloat(), card["a"].asFloat()}});
    local.history.clear();
    local.s = std::move(next);
    return true;
  }

  const J &player(int n) const {
    static const J empty;
    return ready && n >= 0 && n < int(view["seats"].size()) ? view["seats"][n]
                                                            : empty;
  }
  // IDs are scoped by seat. Zero never authorizes inspection or a face lookup.
  bool visible(int n, int id) const {
    if (!ready || view.isMember("engine") || !cardID(id))
      return false;
    const J &owner = player(n);
    for (const J &card : owner["board"])
      if (card["id"].asInt() == id && (n == me || !card["down"].asBool()))
        return true;
    for (const char *zone : {"discard", "reveal"})
      for (const J &card : owner[zone])
        if (card.asInt() == id)
          return true;
    if (n == me) {
      if (view["choice"].asInt() == id)
        return true;
      for (const J &card : view["hand"])
        if (card.asInt() == id)
          return true;
    }
    return false;
  }

  bool send(std::string cmd, J fields = {}) {
    if (!ready || offline || (!fields.isNull() && !fields.isObject()))
      return false;
    fields["cmd"] = cmd;
    if (!link.send(std::move(fields), view["rev"].asInt())) {
      warning = "Waiting for server";
      return false;
    }
    return true;
  }
  bool place(int id, Pose p, bool down = false) {
    if (view.isMember("engine") || !cardID(id) || !std::isfinite(p.x) ||
        !std::isfinite(p.y) || (p.a != 0 && p.a != 90))
      return false;
    for (const J &old : player(me)["board"])
      if (old["id"].asInt() == id)
        down = old["down"].asBool(); // movement alone never reveals a card
    J data;
    data["id"] = id;
    data["x"] = int(std::round(std::clamp(p.x, 84.f, 1196.f)));
    data["y"] = int(std::round(std::clamp(p.y, 145.f, 480.f)));
    data["a"] = int(p.a);
    data["down"] = down;
    return send("place", data);
  }
  bool hand(int id, int index) {
    if (!cardID(id) || index < 0 || index > 40)
      return false;
    J data;
    data["id"] = id;
    data["index"] = index;
    return send("hand", data);
  }
  bool turn(int id) {
    if (!cardID(id))
      return false;
    J data;
    data["id"] = id;
    return send("turn", data);
  }
  void toggle() { link.toggle(); }

private:
  Link link;
  bool wasConnected = false;
  static bool cardID(int id) { return id > 0 && id <= 40; }
  bool clear(Table &local) {
    view = J{};
    me = -1;
    ready = false;
    local.s = {};
    local.history.clear();
    return true;
  }
  static bool valid(const J &v) {
    if (!v["seats"].isArray() || v["seats"].size() > 4 || !v["me"].isUInt() ||
        v["me"].asUInt() >= v["seats"].size() || !v["rev"].isInt() ||
        !v["hand"].isArray())
      return false;
    auto validCard = [](const J &id) {
      return id.isInt() && cardID(id.asInt());
    };
    const auto mine = v["me"].asUInt();
    for (Json::ArrayIndex i = 0; i < v["seats"].size(); ++i) {
      const auto &p = v["seats"][i];
      if (!p["deck"].isUInt() || !p["hand"].isUInt() ||
          p["deck"].asUInt() > 40 || p["hand"].asUInt() > 40 ||
          !p["board"].isArray() || !p["discard"].isArray() ||
          !p["reveal"].isArray() ||
          p["deck"].asUInt() + p["hand"].asUInt() + p["board"].size() +
                  p["discard"].size() + p["reveal"].size() !=
              40)
        return false;
      for (const auto &card : p["board"]) {
        if (!card["down"].isBool() || !card["id"].isInt())
          return false;
        if (i != mine && card["down"].asBool()) {
          if (card["id"].asInt() != 0)
            return false;
        } else if (!validCard(card["id"]))
          return false;
      }
      for (const char *zone : {"discard", "reveal"})
        for (const auto &id : p[zone])
          if (!validCard(id))
            return false;
    }
    return v["hand"].size() == v["seats"][mine]["hand"].asUInt() &&
           std::all_of(v["hand"].begin(), v["hand"].end(), validCard);
  }
};
