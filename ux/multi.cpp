#include "anim.hpp"
#include "layout.hpp"
#include "render.hpp"
#include "seat.hpp"
#include <filesystem>
#include <set>
using Layout::Rect;
constexpr unsigned paper = 0xffebca, amber = 0xf7cd82;
unsigned colors[] = {0x9ee0cf, 0xffb895, 0xaacfff, 0xdbbbff};
void title(string str, float x, float y, float h, float limit,
           unsigned col = paper, bool serif = true) {
  if (str.empty())
    return;
  textAt(str, x, y, min(h, limit / lettering(str, serif).ratio), col, serif);
}
void disk(float x, float y, float r, unsigned col, float a = 1) {
  quad(13, {x, y}, 2 * r, 2 * r, 0, 0, col, a);
}
void line(float x, float y, float w, float h, unsigned col, float a = .65) {
  quad(11, {x, y}, w, h, 0, 0, col, a);
}
void badge(float x, float y, string label, unsigned accent = amber,
           float r = 15) {
  disk(x + 1, y + 2, r + 1, 0x080807, .65);
  disk(x, y, r, accent);
  disk(x, y, r - 1.5f, 0x171717);
  title(label, x, y, r * 1.26f, r * 1.65f, accent);
}
string clean(string str) {
  auto dot = str.find("  · ");
  if (dot != string::npos)
    str.erase(dot);
  return str;
}
string counters(const J &map) {
  string out;
  for (auto &key : map.getMemberNames())
    if (map[key].asInt())
      out += (out.empty() ? "" : "  ") + key + " " + map[key].asString();
  return out;
}
// Translate only at draw time. The original prompt, links and answer indices
// remain authoritative for mouse, keyboard and controller submissions.
struct TableCopy {
  const J &prompt;
  string step, message, type;
  bool mine, pending, passing;
  TableCopy(const J &state, int me)
      : prompt(state["prompt"]), step(state["phase"].asString()),
        message(prompt["message"].asString()), type(prompt["type"].asString()),
        mine(state["active"] == me), pending(!state["stack"].empty()),
        passing(type == "SELECT" && prompt["options"][0] == "Pass priority") {}

  string phase() const {
    static const map<string,string> names = {
      {"Starting game","Getting started"}, {"untap step","Untap"},
      {"upkeep","Upkeep"}, {"draw step","Draw"},
      {"precombat main step","Main phase"}, {"begin combat step","Combat"},
      {"declare attackers step","Attackers"}, {"declare blockers step","Blockers"},
      {"first combat damage","First strike damage"}, {"combat damage step","Combat damage"},
      {"end of combat step","End of combat"}, {"postcombat main step","Second main phase"},
      {"end turn step","End step"}, {"end step","End step"}, {"cleanup step","Cleanup"}};
    auto it = names.find(step);
    return it == names.end() ? step : it->second;
  }
  string next() const {
    if (pending) return "Continue";
    if (!mine) return "Continue";
    if (step == "precombat main step") return "To combat";
    if (step == "postcombat main step") return "To end step";
    if (step == "upkeep") return "To draw";
    if (step == "draw step") return "To main phase";
    if (step == "begin combat step") return "To attackers";
    if (step == "end of combat step") return "To second main phase";
    return "Next";
  }
  string question() const {
    if (passing) return "";
    if (type == "ASK" && message.find("ulligan") != string::npos &&
        prompt["options"].size() == 2 && prompt["options"][1] == "Keep")
      return "Keep this hand?";
    if (type == "SELECT" && message == "Select attackers") return "Who will attack?";
    if (type == "SELECT" && message == "Select blockers") return "Who will block?";
    return message;
  }
  // Normal play uses just the advance button. Explicit browsing preserves
  // choices without a visible source, including graveyard abilities.
  int visibleCount(bool browsing) const {
    return passing && !browsing ? 1 : int(prompt["options"].size());
  }
  string action(int i) const {
    auto label = clean(prompt["options"][i].asString());
    if (passing && i == 0) return next();
    if (type == "SELECT" && label == "Done") {
      if (message == "Select attackers") return "Finish choosing attackers";
      if (message == "Select blockers") return "Finish choosing blockers";
    }
    if (type == "ASK" && message.find("ulligan") != string::npos) {
      if (label == "Keep") return "Keep hand";
    }
    return label;
  }
};

struct Face {
  int who = -1, slot = 0, num = 0, parent = 0, count = 1, order = 0;
  string zone, key, id, source, name, meta, stackKind;
  Pose p;
  float w = 0;
  bool hidden = false, sick = false;
  string power, counter;
  Rect bounds() const {
    bool tap = abs(p.a) > 45;
    float x = w * (tap ? 1.393f : 1), y = w * (tap ? 1 : 1.393f);
    return {p.x - x / 2, p.y - y / 2, x, y};
  }
};
struct Room {
  Seat net;
  J names;
  bool stress = false, engine = false, expanded = false, dirty = true,
       grab = false;
  int n = 0, focus = -1, page = 0, zoneSeat = -1, zoneIndex = -1,
      submitted = -1;
  float mx = 640, my = 395, downX = 0, downY = 0, spread = 88;
  string peek, pressed, hot;
  vector<Layout::Seat> region;
  vector<Face> cards;
  map<string, float> rise;
  vector<string> order;
  Anim::Director director;
  bool suppressFlights = true;
  bool browsing = false;
  bool settingsOpen = false;
  bool historyOpen = false;
  float historySlide = 0.f; // 0 closed .. 1 open
  int historyScroll = 0;    // 0 = pinned to latest at bottom
  int lastSeq = -1;
  vector<string> fullHistory;
  struct PhasePill {
    Rect r;
    string point, label;
    bool isStopOnly = false;
  };
  vector<PhasePill> phasePills;
  Rect historyTriggerRect{}, historyCloseRect{};
  bool paceSynced = false;
  bool hasSavedPace = false;
  int botPaceMs = 750;
  struct SettingBtn {
    Rect r;
    int group, value;
  };
  vector<SettingBtn> settingButtons;
  // Main menu & lobby state
  bool menuOpen = false;
  int menuTab = -1;      // -1 home picker, 0 create, 1 join, 2 resume, 3 online server
  int menuSeats = 4;     // 2..4
  int menuModeIdx = 0;   // 0 starter, 1 training, 2 manual
  bool menuAllHumans = false;
  static constexpr const char *kDefaultServerUrl =
      "https://warehouse.tail143142.ts.net/";
  static string defaultServerUrl() {
    if (auto env = getenv("HEARTH_SERVER_URL"); env && *env)
      return string(env);
    return kDefaultServerUrl;
  }
  string joinCode, menuStatus, menuError;
  string remoteUrl = defaultServerUrl(), remoteUser, remotePass, remoteInvite;
  int remoteField = 1;   // 0 url, 1 user, 2 password, 3 server invite code
  bool addingConnection = false;
  struct SavedServer {
    string url, user;
  };
  vector<SavedServer> savedServers;
  struct ServerDeck {
    string id, name, format, source;
  };
  vector<ServerDeck> serverDecks;
  struct LobbyRoom {
    string room, invite, mode, status;
    int capacity = 0, turn = 0;
    bool paused = false, waitingForJoin = false;
    vector<string> names, missing;
  };
  vector<LobbyRoom> lobbyRooms;
  struct MenuBtn {
    Rect r;
    int action, value;
    string str;
  };
  vector<MenuBtn> menuButtons;
  // Animated D20 turn-order roll state
  bool diceActive = false, diceSoundPlayed = false;
  float diceTime = 0.f;
  string seenRollRoom;
  vector<int> diceRolls;
  int diceWinner = -1;
  // Center-screen Respond overlay state
  bool respondOpen = false;
  float respondElapsed = 0.f;
  int respondSeq = -1;
  int respondTimerSec = 5; // 0 = Off (manual Respond/Pass), else auto-pass seconds
  bool oppFlip = true;     // true = tabletop 180° orientation for opponents
  string respondStackId;
  set<int> dismissedRespondSeqs;
  Rect respondBtnRect{}, respondPassRect{};
  Rect pauseCopyRect{}, pauseMenuRect{}, pauseStartRect{};
  string lobbyError;
  Rect barRect() const { return Layout::centerBar(max(2, n), width); }
  Rect handRect() const {
    return Layout::localHand(max(2, n), focus < 0 ? -1 : relative(focus), width);
  }
  Rect panelRect() const {
    return Layout::localPanel(max(2, n), focus < 0 ? -1 : relative(focus), width);
  }
  Rect settingsButtonRect() const {
    if (focus >= 0 || zoneSeat >= 0) {
      float right = 640.f + width * .5f;
      return {right - 102.f, 10.f, 92.f, 26.f};
    }
    Rect bar = barRect();
    return {bar.x + bar.w - 92.f, bar.y + 7.f, 86.f, 24.f};
  }
  Rect historyButtonRect() const {
    Rect bar = barRect();
    return {bar.x + bar.w - 176.f, bar.y + 7.f, 78.f, 24.f};
  }
  Rect settingsModalRect() const { return {360, 146, 560, 508}; }
  Rect historyDrawerRect() const {
    const float w = 390.f;
    const float right = 640.f + width * .5f;
    return {right - w * historySlide, 0.f, w, height};
  }
  void mergeHistory() {
    if (!engine || !v().isMember("history")) return;
    const auto &h = v()["history"];
    if (!h.isArray() || h.empty()) return;
    vector<string> incoming;
    incoming.reserve(h.size());
    for (const auto &entry : h)
      incoming.push_back(entry.asString());
    if (fullHistory.empty()) {
      fullHistory = std::move(incoming);
      return;
    }
    size_t maxOverlap = min(fullHistory.size(), incoming.size());
    size_t overlap = 0;
    for (size_t k = maxOverlap; k > 0; --k) {
      bool match = true;
      for (size_t i = 0; i < k; ++i) {
        if (fullHistory[fullHistory.size() - k + i] != incoming[i]) {
          match = false;
          break;
        }
      }
      if (match) {
        overlap = k;
        break;
      }
    }
    for (size_t i = overlap; i < incoming.size(); ++i)
      fullHistory.push_back(std::move(incoming[i]));
    if (fullHistory.size() > 2000)
      fullHistory.erase(fullHistory.begin(),
                        fullHistory.begin() + (fullHistory.size() - 2000));
  }
  void sendPlan(const string &mode, const string &point) {
    if (!engine || stress || !net.ready || !v().isMember("priority")) return;
    const auto &pr = v()["priority"];
    J args;
    args["sequence"] = v()["sequence"];
    args["context"] = pr["context"];
    args["planVersion"] = pr["version"];
    args["mode"] = mode;
    args["point"] = point;
    if (net.send("plan", args))
      cue("place");
  }
  void toggleHistory() {
    historyOpen = !historyOpen;
    if (historyOpen) {
      settingsOpen = false;
      clearSelection();
      historyScroll = 0;
    }
  }
  string settingsPath() const {
    if (auto xdg = getenv("XDG_CONFIG_HOME"); xdg && *xdg)
      return string(xdg) + "/hearth/settings.json";
    if (auto app = getenv("APPDATA"); app && *app)
      return string(app) + "/hearth/settings.json";
    if (auto home = getenv("HOME"); home && *home)
      return string(home) + "/.config/hearth/settings.json";
    return "";
  }
  void loadSettings() {
    if (stress) return;
    string path = settingsPath();
    if (path.empty()) return;
    ifstream in(path);
    if (!in) return;
    J cfg;
    if (!(in >> cfg) || !cfg.isObject()) return;
    if (cfg["animSpeed"].isNumeric())
      director.speed = clamp(cfg["animSpeed"].asFloat(), 0.5f, 2.5f);
    if (cfg["motion"].isInt())
      game.motion = Motion(clamp(cfg["motion"].asInt(), 0, int(Instant)));
    if (cfg["botPaceMs"].isInt()) {
      botPaceMs = clamp(cfg["botPaceMs"].asInt(), 0, 5000);
      hasSavedPace = true;
    }
    if (cfg["volume"].isInt())
      game.volume = clamp(cfg["volume"].asInt(), 0, 2);
    if (cfg["respondTimerSec"].isInt())
      respondTimerSec = clamp(cfg["respondTimerSec"].asInt(), 0, 30);
    if (cfg["oppFlip"].isBool())
      oppFlip = cfg["oppFlip"].asBool();
    if (cfg["remoteUrl"].isString())
      remoteUrl = cfg["remoteUrl"].asString();
    if (cfg["remoteUser"].isString())
      remoteUser = cfg["remoteUser"].asString();
    savedServers.clear();
    if (cfg["savedServers"].isArray()) {
      for (const auto &entry : cfg["savedServers"]) {
        if (entry.isObject() && entry["url"].isString() &&
            !entry["url"].asString().empty())
          savedServers.push_back(
              {entry["url"].asString(), entry["user"].asString()});
      }
    }
    if (savedServers.empty() && !remoteUrl.empty())
      savedServers.push_back({remoteUrl, remoteUser});
  }
  void saveSettings() const {
    if (stress) return;
    string path = settingsPath();
    if (path.empty()) return;
    try {
      std::filesystem::create_directories(
          std::filesystem::path(path).parent_path());
      ofstream out(path);
      if (!out) return;
      J cfg;
      cfg["animSpeed"] = director.speed;
      cfg["motion"] = int(game.motion);
      cfg["botPaceMs"] = botPaceMs;
      cfg["volume"] = game.volume;
      cfg["respondTimerSec"] = respondTimerSec;
      cfg["oppFlip"] = oppFlip;
      if (!remoteUrl.empty()) cfg["remoteUrl"] = remoteUrl;
      if (!remoteUser.empty()) cfg["remoteUser"] = remoteUser;
      if (!savedServers.empty()) {
        J arr(Json::arrayValue);
        for (const auto &sv : savedServers) {
          J o(Json::objectValue);
          o["url"] = sv.url;
          o["user"] = sv.user;
          arr.append(o);
        }
        cfg["savedServers"] = arr;
      }
      out << cfg;
    } catch (...) {}
  }
  void rememberServer(const string &url, const string &user) {
    string norm = trimCode(url);
    string uname = trimCode(user);
    if (norm.empty()) return;
    erase_if(savedServers, [&](const SavedServer &sv) {
      return sv.url == norm && sv.user == uname;
    });
    savedServers.insert(savedServers.begin(), {norm, uname});
    if (savedServers.size() > 10)
      savedServers.resize(10);
  }
  void sendPace() {
    if (!engine || stress || !net.ready) return;
    J args;
    args["ms"] = botPaceMs;
    if (net.send("pace", args))
      paceSynced = true;
  }
  void applySetting(int group, int value) {
    static constexpr float kSpeeds[] = {0.5f, 0.75f, 1.f, 1.5f, 2.f};
    static constexpr int kPaces[] = {0, 200, 750, 1400, 2400};
    if (group == 0 && value >= 0 && value < 5) {
      director.speed = kSpeeds[value];
    } else if (group == 1 && value >= 0 && value < 3) {
      static constexpr Motion kModes[] = {Natural, Reduced, Instant};
      game.motion = kModes[value];
      if (game.motion == Instant) director.clearVisualsOnly();
    } else if (group == 2 && value >= 0 && value < 5) {
      botPaceMs = kPaces[value];
      sendPace();
    } else if (group == 3 && value >= 0 && value < 3) {
      game.volume = value;
    } else if (group == 4) {
      settingsOpen = false;
      return;
    } else if (group == 5) {
      settingsOpen = false;
      returnToMenu();
      return;
    } else if (group == 6 && value >= 0 && value < 5) {
      static constexpr int kRespondSecs[] = {0, 3, 5, 8, 12};
      respondTimerSec = kRespondSecs[value];
      respondElapsed = 0.f;
    } else if (group == 7) {
      oppFlip = (value == 0);
      director.clearVisualsOnly();
      suppressFlights = true;
      dirty = true;
    }
    saveSettings();
  }
  bool declaringAttackers() const {
    return engine && net.ready && v()["actor"].asInt() == net.me &&
           v()["prompt"]["message"].asString() == "Select attackers";
  }
  bool declaringBlockers() const {
    return engine && net.ready && v()["actor"].asInt() == net.me &&
           v()["prompt"]["message"].asString() == "Select blockers";
  }
  void maybeOpenRespond() {
    if (!engine || stress || !net.ready || menuOpen || isLobbyWaiting() ||
        diceActive || settingsOpen || historyOpen || !peek.empty() ||
        zoneSeat >= 0) {
      if (!engine || !net.ready || menuOpen || isLobbyWaiting() || diceActive)
        respondOpen = false;
      return;
    }
    const auto &stack = v()["stack"];
    const int seq = v()["sequence"].asInt();
    const bool eligible = v()["actor"].asInt() == net.me &&
                          v()["canRespond"].asBool() &&
                          !stack.empty() &&
                          v()["priority"]["pass"].asBool() &&
                          !v()["priority"]["full"].asBool() &&
                          !v()["paused"].asBool() &&
                          submitted != seq;
    if (!eligible) {
      respondOpen = false;
      return;
    }
    if (seq < respondSeq || dismissedRespondSeqs.size() > 32)
      dismissedRespondSeqs.clear();
    if (dismissedRespondSeqs.count(seq)) {
      respondOpen = false;
      return;
    }
    const string topId = stack[0]["id"].asString();
    if (!respondOpen || seq != respondSeq || topId != respondStackId) {
      respondOpen = true;
      respondSeq = seq;
      respondStackId = topId;
      respondElapsed = 0.f;
      clearSelection();
    }
  }
  void dismissRespond(bool passNow) {
    if (respondSeq >= 0)
      dismissedRespondSeqs.insert(respondSeq);
    respondOpen = false;
    if (passNow)
      answer(0);
  }
  void toggleSettings() {
    settingsOpen = !settingsOpen;
    if (settingsOpen) clearSelection();
  }
  bool isLobbyWaiting() const {
    return net.menuMode && !menuOpen &&
           (v()["inLobby"].asBool() || v()["waitingForJoin"].asBool() ||
            (v()["paused"].asBool() && !v()["missingPlayers"].empty()));
  }
  void startLobbyFromOverlay() {
    if (net.roomId.empty()) return;
    J req;
    req["op"] = "start_lobby";
    req["room"] = net.roomId;
    lobbyError.clear();
    J res = net.rpc(std::move(req));
    if (res.isMember("error"))
      lobbyError = res["error"].asString();
  }
  static string trimCode(string s) {
    while (!s.empty() && isspace(static_cast<unsigned char>(s.front())))
      s.erase(s.begin());
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back())))
      s.pop_back();
    return s;
  }
  string activeServerLabel() const {
    if (!net.hasAuth()) return "Not connected";
    if (!net.isRemoteServer()) return "Local table";
    string u = Link::endpoint(net.menuConfig);
    if (auto p = u.find("://"); p != string::npos) u = u.substr(p + 3);
    if (!u.empty() && u.back() == '/') u.pop_back();
    return u;
  }
  bool typingInMenu() const {
    return menuOpen && !settingsOpen &&
           (menuTab == 1 ||
            (menuTab == 3 && (addingConnection || savedServers.empty())));
  }
  static string readPasteText() {
    string out;
    if (char *clip = SDL_GetClipboardText()) {
      out = trimCode(clip);
      SDL_free(clip);
    }
#ifndef _WIN32
    if (out.empty()) {
      if (char *prim = SDL_GetPrimarySelectionText()) {
        out = trimCode(prim);
        SDL_free(prim);
      }
    }
#endif
    return out;
  }
  string *activeRemoteField() {
    if (remoteField == 0) return &remoteUrl;
    if (remoteField == 1) return &remoteUser;
    if (remoteField == 2) return &remotePass;
    return &remoteInvite;
  }
  void connectRemoteAuth(bool isRegister) {
    string u = trimCode(remoteUrl);
    string nm = trimCode(remoteUser);
    if (u.empty()) {
      menuError = "Enter your server URL (e.g. https://box.tailnet.ts.net)";
      return;
    }
    if (nm.empty() || remotePass.size() < 8) {
      menuError = "Enter a username and password (8+ characters)";
      return;
    }
    string inv = trimCode(remoteInvite);
    if (isRegister && inv.empty()) {
      menuError = "Enter the server registration code from the host";
      return;
    }
    J cfg(Json::objectValue);
    cfg["url"] = u;
    J req;
    req["op"] = isRegister ? "register" : "login";
    req["name"] = nm;
    req["password"] = remotePass;
    if (isRegister) req["invite"] = inv;
    menuError.clear();
    menuStatus = isRegister ? "Registering account..." : "Signing in...";
    J res = Link::rpc(cfg, std::move(req));
    if (res.isMember("error")) {
      menuStatus.clear();
      menuError = res["error"].asString();
      return;
    }
    string tok = res["token"].asString();
    if (tok.empty()) {
      menuStatus.clear();
      menuError = "Server did not return a session token";
      return;
    }
    remoteUrl = u;
    remoteUser = nm;
    remotePass.clear();
    addingConnection = false;
    rememberServer(u, nm);
    saveSettings();
    net.useEndpoint(u, "", tok, nm);
    menuStatus = "Connected to " + activeServerLabel();
    menuTab = 2;
    refreshLobby();
    refreshDecks();
    if (lobbyRooms.empty()) menuTab = 0;
  }
  void useLocalTable() {
    if (!net.hasLocalServer()) return;
    net.useLocalServer();
    menuError.clear();
    menuStatus = "Switched to local table";
    menuTab = 0;
    refreshLobby();
  }
  void refreshDecks() {
    serverDecks.clear();
    if (!net.menuMode || !net.hasAuth()) return;
    J req;
    req["op"] = "decks";
    J res = net.rpc(std::move(req));
    if (res.isMember("error") || !res["decks"].isArray()) return;
    for (const auto &d : res["decks"]) {
      if (d.isObject() && d["id"].isString())
        serverDecks.push_back({d["id"].asString(), d["name"].asString(),
                               d["format"].asString(), d["source"].asString()});
    }
  }
  void refreshLobby() {
    if (!net.menuMode || !net.hasAuth()) {
      lobbyRooms.clear();
      return;
    }
    J req;
    req["op"] = "lobby";
    J res = net.rpc(std::move(req));
    lobbyRooms.clear();
    if (res.isMember("error")) {
      menuError = res["error"].asString();
      return;
    }
    for (const auto &r : res["rooms"]) {
      LobbyRoom lr;
      lr.room = r["room"].asString();
      lr.invite = r["invite"].asString();
      lr.mode = r["mode"].asString();
      lr.status = r["status"].asString();
      lr.capacity = r["capacity"].asInt();
      lr.turn = r["turn"].asInt();
      lr.paused = r["paused"].asBool();
      lr.waitingForJoin = r["waitingForJoin"].asBool();
      for (const auto &nm : r["names"]) lr.names.push_back(nm.asString());
      for (const auto &ms : r["missing"]) lr.missing.push_back(ms.asString());
      lobbyRooms.push_back(std::move(lr));
    }
  }
  void createFromMenu() {
    static const char *kModes[] = {"starter", "training", "manual"};
    const string mode = kModes[clamp(menuModeIdx, 0, 2)];
    const int humans = (menuModeIdx == 2 || menuAllHumans) ? menuSeats : 1;
    J req;
    req["op"] = "create";
    req["capacity"] = menuSeats;
    req["requirePresence"] = true;
    req["expectedHumans"] = humans;
    req["menuMode"] = mode;
    if (humans > 1) req["useLobby"] = true;
    menuError.clear();
    lobbyError.clear();
    menuStatus = "Creating game...";
    J res = net.rpc(std::move(req));
    if (res.isMember("error")) {
      menuStatus.clear();
      menuError = res["error"].asString();
      return;
    }
    const string roomId = res["room"].asString();
    if (roomId.empty()) {
      menuStatus.clear();
      menuError = "Server did not return a room ID";
      return;
    }
    seenRollRoom.clear();
    diceActive = false;
    menuOpen = false;
    menuStatus.clear();
    net.enterRoom(roomId);
    if (res["invite"].isString())
      net.roomInvite = res["invite"].asString();
  }
  void joinFromMenu() {
    string code = trimCode(joinCode);
    if (code.empty()) {
      menuError = "Enter an invite code first";
      return;
    }
    J req;
    req["op"] = "join";
    req["invite"] = code;
    menuError.clear();
    menuStatus = "Joining game...";
    J res = net.rpc(std::move(req));
    if (res.isMember("error")) {
      menuStatus.clear();
      menuError = res["error"].asString();
      return;
    }
    const string roomId = res["room"].asString();
    if (roomId.empty()) {
      menuStatus.clear();
      menuError = "Room unavailable";
      return;
    }
    seenRollRoom.clear();
    diceActive = false;
    menuOpen = false;
    menuStatus.clear();
    net.enterRoom(roomId);
    net.roomInvite = code;
  }
  void enterSavedRoom(const string &roomId, const string &inviteCode) {
    menuError.clear();
    if (!inviteCode.empty()) {
      J req;
      req["op"] = "join";
      req["invite"] = inviteCode;
      J res = net.rpc(std::move(req));
      if (res.isMember("error")) {
        menuError = res["error"].asString();
        return;
      }
    }
    seenRollRoom.clear();
    diceActive = false;
    menuOpen = false;
    menuStatus.clear();
    net.enterRoom(roomId);
    if (!inviteCode.empty())
      net.roomInvite = inviteCode;
  }
  void returnToMenu() {
    if (!net.menuMode) return;
    clearSelection();
    net.leaveRoom(game.table);
    n = 0;
    focus = -1;
    zoneSeat = zoneIndex = -1;
    cards.clear();
    order.clear();
    rise.clear();
    fullHistory.clear();
    historyOpen = false;
    historyScroll = 0;
    lastSeq = -1;
    paceSynced = false;
    director.reset();
    diceActive = false;
    seenRollRoom.clear();
    menuError.clear();
    menuStatus.clear();
    menuOpen = true;
    refreshLobby();
  }
  void maybeStartDiceRoll() {
    if (!v().isMember("diceRoll") || !v()["diceRoll"]["rolls"].isArray())
      return;
    const auto &dr = v()["diceRoll"];
    const auto &arr = dr["rolls"];
    if (arr.empty()) return;
    const string rollKey = net.roomId.empty() ? "room" : net.roomId;
    if (seenRollRoom == rollKey) return;
    seenRollRoom = rollKey;
    diceRolls.clear();
    for (const auto &val : arr) diceRolls.push_back(val.asInt());
    diceWinner = dr["winner"].asInt();
    diceTime = 0.f;
    diceSoundPlayed = false;
    diceActive = (game.motion != Instant);
  }
  vector<Rect> buttons;
  vector<int> optionIds;
  const J &v() const { return net.view; }
  const J &player(int i) const { return net.player(i); }
  int absSeat(int i) const { return (i + net.me) % n; }
  int relative(int i) const { return (i + n - net.me) % n; }
  string zoneName(int j) const {
    return j == 0   ? (engine ? "command" : "reveal")
           : j == 1 ? "deck"
           : j == 2 ? "discard"
                    : "exile";
  }
  int turn() const { return v()[engine ? "active" : "turn"].asInt(); }
  string identity(const J &obj) const {
    if (obj.isIntegral())
      return obj.asString();
    return obj["id"].asString();
  }
  Face item(int seat, string zone, const J &obj, int idx) const {
    Face f;
    f.who = seat;
    f.zone = zone;
    string id = identity(obj);
    bool down = obj.isObject() && obj["down"].asBool();
    f.hidden = id.empty() || id == "0" || down;
    if (!f.hidden)
      f.id = id;
    f.key = to_string(seat) + "/" + zone + "/" +
            (f.hidden ? "back-" + to_string(idx) : id);
    if (!engine) {
      f.num = stoi(id);
      if (!f.hidden)
        f.slot = f.num;
    }
    if (!f.hidden && engine) {
      f.name = obj["name"].asString();
      string lookup = f.name;
      if (zone == "stack") {
        if (auto dot = lookup.find(" · "); dot != string::npos)
          lookup.erase(dot);
        if (obj.isMember("controller"))
          f.who = obj["controller"].asInt();
        f.source = obj["source"].asString();
        f.stackKind = obj["kind"].asString();
      }
      f.slot = names.get(lookup, 0).asInt();
      f.power = obj["pt"].asString();
      f.sick = zone == "board" && obj["sick"].asBool() &&
               Layout::isCreature(obj["type"].asString());
      auto keys = obj["counters"].getMemberNames();
      if (!keys.empty())
        f.counter = obj["counters"][keys.front()].asString();
      if (zone == "stack") {
        f.meta = f.stackKind == "ability" ? "Ability" : "Spell";
        string tgt;
        for (auto &t : obj["targets"])
          tgt += (tgt.empty() ? "" : ", ") + t.asString();
        if (!tgt.empty())
          f.meta += "  ·  " + tgt;
      } else {
        f.meta = f.power;
        if (obj["damage"].asInt())
          f.meta += "  Damage " + obj["damage"].asString();
        if (f.sick)
          f.meta += "  Summoning sickness";
        if (obj["token"].asBool())
          f.meta += "  Token";
        f.meta += "  " + counters(obj["counters"]);
      }
    } else if (!engine && obj.isObject() && obj["count"].asInt())
      f.meta = "Counters " + obj["count"].asString();
    return f;
  }
  void clearSelection() {
    pressed.clear();
    grab = false;
    peek.clear();
    hot.clear();
  }
  void focusOn(int who) {
    focus = who;
    expanded = false;
    zoneSeat = zoneIndex = -1;
    clearSelection();
    director.clearVisualsOnly();
    suppressFlights = true;
    dirty = true;
  }
  void sync() {
    if (stress || !net.sync(game.table))
      return;
    bool was = engine;
    engine = v().isMember("engine");
    int total = v()["seats"].size();
    if (!net.ready || total != n || was != engine) {
      focusOn(-1);
      director.reset();
      order.clear();
      rise.clear();
      fullHistory.clear();
      historyOpen = false;
      historyScroll = 0;
      lastSeq = -1;
      paceSynced = false;
      respondOpen = false;
      respondSeq = -1;
      dismissedRespondSeqs.clear();
    }
    n = total;
    if (!net.ready || n < 2 || n > 4) {
      submitted = -1;
      cards.clear();
      return;
    }
    int seq = v()["sequence"].asInt();
    if (engine && lastSeq >= 0 && seq < lastSeq) {
      fullHistory.clear();
      historyScroll = 0;
    }
    lastSeq = seq;
    mergeHistory();
    maybeStartDiceRoll();
    maybeOpenRespond();
    if (engine && !paceSynced && hasSavedPace)
      sendPace();
    // Revalidate inspecting an unchanged object, never keep a stale drag.
    pressed.clear();
    grab = false;
    hot.clear();
    page = 0;
    browsing = false;
    dirty = true;
    if (net.warning.size())
      submitted = -1;
  }
  static float oppHandW(const Layout::Rect &board) {
    return clamp(board.w * .14f, 34.f, 44.f);
  }
  static Pose oppHandAnchor(const Layout::Seat &s) {
    float hw = oppHandW(s.board);
    float hh = hw * 1.393f;
    // Tuck ~3/4 behind the header bar; ~1/4 peeks out at top of playmat.
    return {s.board.cx(), s.header.y + s.header.h - hh * .22f, 0.f};
  }
  void drawOpponentHand(int who, const Layout::Seat &s) {
    int total = player(who)["hand"].asInt();
    if (total <= 0) return;
    int shown = min(12, total);
    float hw = oppHandW(s.board);
    float hh = hw * 1.393f;
    float baseY = s.header.y + s.header.h - hh * .22f;
    float step = shown > 1 ? min(18.f, max(6.f, (s.board.w - hw - 28.f) / float(shown - 1))) : 0.f;
    for (int j = 0; j < shown; ++j) {
      float delta = j - (shown - 1) * .5f;
      // Gentle fan peeking out beneath the header bar.
      card(0, {s.board.cx() + delta * step, baseY + abs(delta) * .45f, delta * 3.f},
           hw, 1.5f, 0, 0, true);
    }
  }
  void rebuild() {
    if (!dirty || n < 2 || n > 4)
      return;
    dirty = false;
    cards.clear();
    region = Layout::tableSeats(n, focus < 0 ? -1 : relative(focus), width);
    for (int rel = 0; rel < n; rel++) {
      auto &area = region[rel];
      if (!area.area.w)
        continue;
      int who = absSeat(rel);
      auto &owner = player(who);
      auto &board = owner["board"];
      vector<Layout::Item> items;
      map<string, int> ids;
      for (int i = 0; i < int(board.size()); ++i)
        if (!identity(board[i]).empty())
          ids[identity(board[i])] = i + 1;
      for (int i = 0; i < int(board.size()); ++i) {
        auto &o = board[i];
        string group;
        // Only the offline stress projection asserts token equivalence. Never
        // infer sameness from art or name when the engine lacks a mechanical
        // state key.
        if (stress && o["token"].asBool() && !o["down"].asBool()) {
          J exemplar = o;
          exemplar.removeMember("id");
          group = exemplar.toStyledString();
        }
        items.push_back({i + 1,
                         engine ? o["tapped"].asBool() : o["a"].asInt() == 90,
                         ids[o["parent"].asString()], group, {},
                         engine && !o["down"].asBool()
                             ? Layout::lane(o["type"].asString()) : 1});
      }
      auto box = area.board;
      for (auto &spot : Layout::battlefield(box, items, expanded)) {
        auto &obj = board[spot.id - 1];
        Face f = item(who, "board", obj, spot.id);
        f.p = {spot.x, spot.y, spot.tapped ? 90.f : 0.f};
        f.w = spot.w;
        f.count = spot.count;
        f.parent = spot.parent;
        if (!engine && !expanded) {
          f.w = min(box.h * .31f, focus < 0 ? 76.f : 138.f);
          float pad = f.w * .71f;
          f.p.x = box.x + pad +
                  clamp((obj["x"].asFloat() - 84) / 1112, 0.f, 1.f) * (box.w - 2 * pad);
          f.p.y = box.y + pad +
                  clamp((obj["y"].asFloat() - 145) / 335, 0.f, 1.f) * (box.h - 2 * pad);
        }
        if (f.parent)
          f.meta += "  Attached to " + board[f.parent - 1]["name"].asString();
        // Real-table orientation: flip opposing playmats 180° across the table
        // so lands sit near their header and creatures face the center.
        if (rel > 0 && oppFlip) {
          f.p.x = 2.f * box.cx() - f.p.x;
          f.p.y = 2.f * box.cy() - f.p.y;
          f.p.a += 180.f;
        }
        cards.push_back(f);
      }
      for (int j : {0, 2, 3}) {
        auto &z = owner[zoneName(j)];
        if (z.empty())
          continue;
        Rect b = Layout::zone(area, j);
        Face f = item(who, zoneName(j), z[int(z.size()) - 1], z.size());
        f.w = min(b.w * .76f, (b.h - 34) * .66f);
        f.p = {b.cx(), b.cy() - 8};
        cards.push_back(f);
      }
    }
    if (zoneSeat >= 0) {
      auto &z = player(zoneSeat)[zoneName(zoneIndex)];
      vector<Layout::Item> list;
      for (int i = 0; i < int(z.size()); i++)
        list.push_back({i + 1});
      cards.clear();
      for (auto &s : Layout::pack({38, 85, 1204, 470}, list)) {
        Face f = item(zoneSeat, zoneName(zoneIndex), z[s.id - 1], s.id);
        f.w = s.w;
        f.p = {s.x, s.y};
        cards.push_back(f);
      }
    }
    vector<Face> hand;
    for (auto &obj : v()["hand"])
      hand.push_back(item(net.me, "hand", obj, hand.size()));
    if (engine) {
      erase_if(order, [&](auto &key) {
        return none_of(hand.begin(), hand.end(),
                       [&](auto &f) { return f.key == key; });
      });
      for (auto &f : hand)
        if (find(order.begin(), order.end(), f.key) == order.end())
          order.push_back(f.key);
      sort(hand.begin(), hand.end(), [&](auto &a, auto &b) {
        return find(order.begin(), order.end(), a.key) <
               find(order.begin(), order.end(), b.key);
      });
    }
    const Rect hr = handRect();
    const float maxSpan = max(40.f, hr.h - 166.f);
    float gap = hand.size() > 1
                    ? min(spread * .62f, maxSpan / float(int(hand.size()) - 1))
                    : 0.f;
    for (int i = 0; i < int(hand.size()); i++) {
      float dy = (i - (int(hand.size()) - 1) * .5f) * gap;
      Face f = hand[i];
      f.w = 112.f;
      f.p = {hr.cx(), hr.cy() + dy, 0.f};
      cards.push_back(f);
    }
    if (engine && !stress && zoneSeat < 0) {
      auto &stack = v()["stack"];
      const int total = int(stack.size());
      // Group pending objects by controller seat so each player's spells/abilities
      // appear and animate strictly inside their own playmat.
      map<int, vector<int>> bySeat;
      for (int i = 0; i < total; ++i) {
        auto &obj = stack[i];
        int who = obj.isObject() && obj.isMember("controller")
                      ? obj["controller"].asInt()
                      : -1;
        int rel = who >= 0 && who < n ? relative(who) : -1;
        int bucket = rel >= 0 && region[rel].board.w > 0 ? who : -1;
        bySeat[bucket].push_back(i);
      }
      for (auto &[bucket, indices] : bySeat) {
        const int count = int(indices.size());
        Rect mat = bucket >= 0 ? region[relative(bucket)].board
                               : (focus >= 0
                                      ? Rect{520, 180, 240, 240}
                                      : Rect{region[0].board.x +
                                                 max(0.f, region[0].board.w - 172.f),
                                             region[0].board.y + 20.f, 156.f,
                                             min(210.f, region[0].board.h - 40.f)});
        float maxW = bucket == net.me ? min(96.f, mat.h * .45f)
                                      : clamp(mat.w * .33f, 64.f, 92.f);
        if (mat.h < 220)
          maxW = min(maxW, (mat.h - 46.f) / 1.393f);
        const float step =
            count > 1
                ? min(maxW * .78f,
                      max(0.f, (mat.w - maxW - 18.f) / float(count - 1)))
                : 0.f;
        const float cy = mat.cy() - 2.f;
        // Push oldest (highest index) first so the lowest order in each seat
        // draws frontmost and hit-tests first.
        for (int k = count - 1; k >= 0; --k) {
          const int i = indices[k];
          auto &obj = stack[i];
          int who = obj.isObject() && obj.isMember("controller")
                        ? obj["controller"].asInt()
                        : -1;
          Face f = item(who, "stack", obj, i);
          f.order = i;
          f.w = i == 0 ? maxW : max(58.f, maxW * .92f);
          float x = mat.cx() + (k - (count - 1) * .5f) * step;
          float pad = f.w * .5f + 6.f;
          x = clamp(x, mat.x + pad, mat.x + mat.w - pad);
          float y = cy + (i == 0 ? -3.f : 2.f);
          float yPad = f.w * .697f + 16.f;
          y = clamp(y, mat.y + yPad, mat.y + mat.h - yPad);
          f.p = {x, y, 0.f};
          cards.push_back(f);
        }
      }
    }
    set<string> active;
    for (auto &f : cards)
      active.insert(f.key);
    if (!active.contains(peek))
      peek.clear();
    erase_if(rise, [&](auto &kv) { return !active.contains(kv.first); });
    if (n >= 2 && n <= 4) {
      vector<int> handCounts(n, 0), deckCounts(n, 0);
      vector<Pose> handAnchors(n, {640, 400, 0}), deckAnchors(n, {640, 400, 0}),
          graveAnchors(n, {640, 400, 0}), exileAnchors(n, {640, 400, 0});
      for (int rel = 0; rel < n; ++rel) {
        int who = absSeat(rel);
        auto &owner = player(who);
        auto &area = region[rel];
        handCounts[who] = engine ? owner["hand"].asInt()
                                 : (who == net.me ? int(v()["hand"].size())
                                                  : owner["hand"].asInt());
        deckCounts[who] = owner["deck"].asInt();
        if (area.area.w) {
          handAnchors[who] =
              rel == 0 ? Pose{hr.cx(), hr.cy(), 0.f} : oppHandAnchor(area);
          auto deckBox = Layout::zone(area, 1);
          auto graveBox = Layout::zone(area, 2);
          auto exileBox = Layout::zone(area, 3);
          deckAnchors[who] = {deckBox.cx(), deckBox.cy() - 8.f, 0.f};
          graveAnchors[who] = {graveBox.cx(), graveBox.cy() - 8.f, 0.f};
          exileAnchors[who] = {exileBox.cx(), exileBox.cy() - 8.f, 0.f};
        }
      }
      vector<Anim::SnapshotCard> snap;
      snap.reserve(cards.size());
      for (const auto &f : cards) {
        snap.push_back({f.key, f.id, f.source, f.zone, f.name, f.who, f.slot,
                        f.hidden, abs(f.p.a) > 45.f, f.p, f.w});
      }
      director.recordTurn(turn(), game.motion);
      director.reconcile(snap, handCounts, deckCounts, handAnchors, deckAnchors,
                         graveAnchors, exileAnchors, game.motion,
                         !stress && zoneSeat < 0 && !suppressFlights);
      suppressFlights = false;
    }
  }
  const Face *byKey(const string &key) const {
    if (key.empty())
      return nullptr;
    for (auto &f : cards)
      if (f.key == key)
        return &f;
    return nullptr;
  }
  const Face *under() const {
    for (auto i = cards.rbegin(); i != cards.rend(); ++i) {
      // Hit-test the confirmed logical footprint so animations never delay input.
      auto pose = i->p;
      float r = pose.a * .017453293f, u = mx - pose.x, v = my - pose.y;
      if (i->zone != "hand")
        v /= .943f;
      if (abs(u * cosf(r) + v * sinf(r)) < i->w * .5f &&
          abs(v * cosf(r) - u * sinf(r)) < i->w * .697f)
        return &*i;
    }
    return nullptr;
  }
  void header(int who, const Layout::Seat &s) {
    auto b = s.header;
    auto a = s.area;
    auto &owner = player(who);
    auto color = colors[who];
    bool active = turn() == who;
    bool priority = engine && v()["prioritySeat"].asInt() == who &&
                    v()["priority"]["open"].asBool();
    bool hover = b.has(mx, my);
    float x = b.x, y = b.cy();
    const bool pulseOn = active && game.motion < Reduced;
    const float breath = pulseOn ? (.5f + .5f * sinf(timeNow * 3.1f)) : .5f;
    const float turnSweep = active ? director.turnPulse : 0.f;
    if (active) {
      // Solid dark backing so opponent hand backs tuck cleanly behind header bar.
      quad(11, {b.cx(), y}, b.w - 2, b.h - 2, 0, 0, 0x0d0e0c, .97f);
      // Full glowing frame around the active player's entire seat region.
      const float railA = min(1.f, .62f + .26f * breath + .25f * turnSweep);
      line(a.cx(), a.y + 1, a.w, 3, color, railA);
      line(a.cx(), a.y + a.h - 1, a.w, 3, color, railA);
      line(a.x + 1, a.cy(), 3, a.h, color, railA);
      line(a.x + a.w - 1, a.cy(), 3, a.h, color, railA);
      quad(12, {b.cx(), y}, b.w * 1.45f, 84, 0, 0, color,
           .24f + .10f * breath + .24f * turnSweep);
      if (turnSweep > 0.01f) {
        float sx = b.x + (1.f - turnSweep) * b.w;
        quad(12, {sx, y}, 180, 62, 0, 0, 0xffffff, turnSweep * .28f);
      }
      quad(11, {b.cx(), y}, b.w - 2, b.h - 2, 0, 0, color,
           .14f + .06f * breath + .16f * turnSweep);
      line(b.cx(), b.y + b.h - 1, b.w - 2, 2.5f, color, 1.f);
    } else {
      quad(11, {b.cx(), y}, b.w - 2, b.h - 2, 0, 0, 0x0b0b09, .96f);
      quad(12, {b.cx(), y}, b.w * 1.6f, 68, 0, 0, 0x060707, hover ? .88 : .76);
      line(b.cx(), b.y + b.h - 1, b.w - 6, 1, color, .35);
      if (hover)
        quad(12, {x + 65, y}, 216, 57, 0, 0, color, .22);
    }
    quad(5, {x + 22, y}, 46, 46, 2, 0, 0xffffff, 1, -.339f);
    const bool beforeDeal = engine && v()["phase"] == "Starting game" &&
                            owner["life"] == 0 && owner["hand"] == 0;
    badge(x + 22, y, beforeDeal ? "—" : owner["life"].asString(), color, 18);
    title(owner["name"].asString() + (who == net.me ? "  ·  You" : ""), x + 97,
          y, 19, 104, active || hover ? 0xffffff : color);
    title("Hand " + owner["hand"].asString(), x + 185, y, 15, 62,
          active ? 0xffffff : paper, false);
    string pool = engine ? counters(owner["mana"])
                         : "Tokens " + owner["tokens"].asString();
    if (pool.empty())
      pool = "Mana 0";
    title(pool, x + 259, y, 15, 73, active ? paper : 0xd5c9b0, false);
    string mark = owner["lost"].asBool() ? "Out"
                  : active && priority && who == net.me ? "YOUR TURN"
                  : active && priority   ? "PLAYING"
                  : active && who == net.me ? "YOUR TURN"
                  : active               ? "TURN"
                  : priority             ? "RESPOND"
                                         : "";
    if (!mark.empty()) {
      float pw = min(102.f, max(66.f, b.w * .24f));
      float px = x + b.w - pw * .5f - 8;
      unsigned pillCol = owner["lost"].asBool() ? 0x998877
                         : active               ? color
                                                : amber;
      line(px, y, pw + 2, 23, pillCol, active ? .96f : .82f);
      line(px, y, pw - 1, 19, 0x10110f, .96f);
      title(mark, px, y, 13, pw - 8, pillCol, false);
    }
    if (b.w > 550) {
      string status = counters(owner["counters"]);
      if (engine)
        for (auto &c : owner["commanders"]) {
          status += "   Commander tax +" + c["tax"].asString();
          for (auto &d : c["damage"])
            status += "    " + d["amount"].asString() + " damage to " +
                      d["name"].asString();
        }
      title(status, x + 304 + (b.w - 425) * .5f, y, 16, b.w - 425, 0xf4d7a3);
    }
  }
  void zones(int who, const Layout::Seat &s) {
    auto &owner = player(who);
    for (int j = 0; j < 4; j++) {
      Rect b = Layout::zone(s, j);
      auto &z = owner[zoneName(j)];
      int count = j == 1 ? z.asInt() : int(z.size());
      float w = min(b.w * .76f, (b.h - 34) * .66f);
      float y = b.cy() - 8;
      string label = j == 0   ? (engine ? "Cmd" : "Show")
                     : j == 1 ? "Lib"
                     : j == 2 ? "Grave"
                              : "Exile";
      if (!engine && j == 3)
        continue;
      if (b.w >= 80)
        label = j == 0   ? (engine ? "Command" : "Shown")
                : j == 1 ? "Library"
                : j == 2 ? "Grave"
                         : "Exile";
      if (j == 1 && count) {
        for (int a = 3; a >= 0; a--)
          card(0, {b.cx(), y + a * 1.3f}, w, a + 1, 0, 0, a == 3);
      } else if (!count) {
        for (float side : {-1.f, 1.f}) {
          line(b.cx() + side * w * .46f, y, 1, w * 1.21f, colors[who], .22);
          line(b.cx(), y + side * w * .61f, w * .91f, 1, colors[who], .22);
        }
      }
      const float baseline = min(b.y + b.h - 10, y + w * .70f + 14);
      title(label + " " + to_string(count), b.cx(), baseline, 14, b.w - 3,
            b.has(mx, my) ? 0xffffff : paper, false);
      if (j == 0 && engine && s.header.w <= 550 &&
          !owner["commanders"].empty()) {
        auto &cmd = owner["commanders"][0];
        string detail = "Tax +" + cmd["tax"].asString();
        for (auto &d : cmd["damage"])
          detail +=
              "   " + d["amount"].asString() + " to " + d["name"].asString();
        title(detail, b.x + b.w, b.y + b.h - 3, 13, 2 * b.w - 5, colors[who],
              false);
      }
    }
  }
  void renderFace(const Face &f, float dt) {
    float &k = rise[f.key];
    k = lerp(k, hot == f.key && !grab ? 1.f : 0.f,
             game.motion == Instant ? 1.f : 1 - expf(-dt * 27));
    if (grab && pressed == f.key)
      return;
    bool hand = f.zone == "hand";
    auto [it, created] = director.tweens.try_emplace(f.key);
    auto &tw = it->second;
    if (created)
      tw.start(f.p, f.w, f.p, f.w, 0.f);
    float lift = tw.advance(dt * clamp(director.speed, 0.25f, 4.f),
                            game.motion == Instant);
    Pose p = tw.cur;
    float w = tw.curW;
    if (hand) {
      p.x += 76 * k;
      w += 78 * k;
      p.a *= 1 - k;
    } else if (f.zone == "stack") {
      p.y -= 8 * k;
      w += 10 * k;
    } else {
      p.y -= 2 * k;
      w += 2 * k;
    }
    w /= 1 + (p.y - 400) * .00018f;
    if (tw.flash > 0.02f && (f.zone == "board" || f.zone == "stack")) {
      unsigned accent = f.who >= 0 && f.who < 4 ? colors[f.who] : amber;
      bool side = abs(p.a) > 45.f;
      quad(12, p, w * (side ? 1.8f : 1.45f), w * (side ? 1.45f : 1.8f), 0, 0,
           accent, tw.flash * .44f);
    }
    if (f.slot || f.hidden)
      card(f.slot, p, w, 3 + lift + k * 19, hand ? -.337f : 0, 0, true,
           f.zone == "board" && f.sick && !f.hidden);
    else {
      quad(4, p, w, w * 1.39, 1 + lift, 0, 0x2e302c);
      title(f.name, p.x, p.y, 14, w - 5);
    }
    if (f.zone == "stack") {
      unsigned accent = f.who >= 0 && f.who < 4 ? colors[f.who] : amber;
      string caster = f.who >= 0 && f.who < n
                          ? player(f.who)["name"].asString()
                          : (f.hidden ? "Hidden" : "Pending");
      float ly = p.y + w * .697f + 13;
      line(p.x, ly, w + 8, 20, 0x10100e, .94);
      line(p.x, ly + 10, w + 8, 2, accent, f.order == 0 ? .95 : .6);
      title(caster, p.x, ly, 13, w + 2, accent, false);
      if (v()["stack"].size() > 1)
        badge(p.x + w * .38f, p.y - w * .56f, to_string(f.order + 1),
              f.order == 0 ? amber : accent, 12);
      return;
    }
    if (f.count > 1)
      badge(p.x - w * .29, p.y - w * (f.counter.empty() ? .43f : .04f),
            "×" + to_string(f.count), colors[f.who], min(16.f, w * .36f));
    if (f.zone == "board" && !f.hidden) {
      if (f.parent)
        disk(p.x - w * .32f, p.y - w * .48f, 3, amber);
      if (!engine && !f.meta.empty())
        badge(p.x + w * .36f, p.y - w * .47f, f.meta.substr(9), amber, 11);
      if (!f.counter.empty())
        badge(p.x - w * .28f, p.y - w * .43f, f.counter, amber,
              min(13.f, w * .32f));
      if (!f.power.empty()) {
        const float bw = clamp(w * .63f, min(24.f, w * .83f), 39.f),
                    x = p.x + min(w * .29f, (w - bw) * .5f),
                    y = p.y + w * (f.p.a > 45 ? .40f : .56f);
        float bh = min(15.f, w * .48f);
        line(x, y, bw + 2, bh, 0xe4c995, .93);
        line(x, y, bw, max(1.f, bh - 2), 0x11110f, 1);
        title(f.power, x, y, bh - 1, bw - 1, paper, false);
      }
    }
  }
  void panel() {
    buttons.clear();
    optionIds.clear();
    const Rect pr = panelRect();
    const float x = pr.cx();
    const float bw = pr.w - 16.f;
    quad(12, {x, pr.cy()}, pr.w * 1.15f, pr.h * 1.15f, 0, 0, 0x090909, .95f);
    line(x, pr.y, pr.w - 4.f, 1.5f, amber, .55f);
    line(pr.x, pr.cy(), 1.f, pr.h - 4.f, amber, .28f);
    if (!net.warning.empty())
      title(net.warning, x, pr.y + 16, 13, bw, 0xffb697, false);
    TableCopy copy(v(), net.me);
    string phase = engine ? copy.phase() : "Free table";
    if (phase.empty())
      phase = "Commander";
    if (turn() >= 0)
      phase = (turn() == net.me ? "Your turn"
                                : player(turn())["name"].asString() + "’s turn") +
              "  ·  " + phase;
    title(phase, x, pr.y + 24, 16, bw, amber);
    auto &p = v()["prompt"];
    auto &opts = p["options"];
    if (stress || focus >= 0 || zoneSeat >= 0) {
      title(zoneSeat >= 0 ? "Esc   Return"
            : focus >= 0  ? "Esc   All players"
                          : "Crowded table",
            x, pr.y + 68, 17, bw);
      title(focus >= 0 ? (expanded ? "E   Group similar" : "E   Expand groups")
                       : "Click a seat to focus",
            x, pr.y + 102, 15, bw, paper, false);
      title("Right-click to inspect", x, pr.y + 134, 14, bw, 0xc5b599, false);
      if (stress)
        title("Grayscale  ·  Summoning sickness", x, pr.y + 166, 13, bw, paper,
              false);
      return;
    }
    if (!engine) {
      title("Draw   D     Pass   Space", x, pr.y + 72, 15, bw);
      title("F  Flip     G  Graveyard", x, pr.y + 108, 14, bw);
      title("Life  + / −    C  Counter", x, pr.y + 144, 14, bw);
      return;
    }
    if (net.warning.empty() && !v()["stack"].empty())
      title("Pending  ·  " + v()["stack"][0]["name"].asString(), x, pr.y + 44,
            13, bw, paper, false);
    if (opts.empty()) {
      string msg =
          v()["engine"] == "Finished" ? v()["result"].asString()
          : v()["paused"].asBool()    ? "Game paused"
          : v()["actor"].asInt() >= 0
              ? player(v()["actor"].asInt())["name"].asString() + " is deciding"
              : v()["engine"].asString();
      title(msg, x, pr.cy() + 8, 17, bw);
      return;
    }
    title(copy.question(), x, pr.y + 48, 14, bw, paper, false);
    int visible = copy.visibleCount(browsing);
    if (copy.passing && !browsing) {
      Rect button{x - (bw * .46f), pr.y + 82, bw * .92f, 48};
      buttons.push_back(button);
      optionIds.push_back(0);
      bool over = button.has(mx, my);
      quad(12, {x, button.cy()}, button.w * 1.35f, 76, 0, 0, 0xb98744,
           over ? .68 : .34);
      line(x, button.y, button.w, 1, amber, over ? .95 : .55);
      line(x, button.y + button.h, button.w, 1, amber, over ? .95 : .55);
      title(copy.next(), x, button.cy(), 21, button.w - 14,
            over ? 0xffffff : paper);
      if (v()["priority"]["go"].isString() &&
          !v()["priority"]["go"].asString().empty())
        title("Skipping to " + v()["priority"]["go"].asString(), x,
              button.y + button.h + 22, 12, bw, amber, false);
      return;
    }
    int pages = (visible + 3) / 4;
    page = clamp(page, 0, pages - 1);
    for (int j = 0; j < 4; j++) {
      int index = page * 4 + j;
      if (index >= visible)
        break;
      float y = pr.y + 74 + 29 * j;
      Rect r{pr.x + 8, y - 13, pr.w - 16, 26};
      buttons.push_back(r);
      optionIds.push_back(index);
      bool over = r.has(mx, my);
      if (over)
        quad(12, {x, y}, r.w * 1.25f, 46, 0, 0, 0xb98744, .46);
      line(x, y + 13, r.w - 8, 1, 0xb68d56, .46);
      badge(r.x + 14, y, to_string(j + 1), over ? paper : amber, 10);
      title(copy.action(index), x + 10, y, 16, r.w - 34,
            over ? 0xffffff : paper);
      if (over && index < int(p["links"].size()) &&
          !p["links"][index].asString().empty()) {
        auto suffix = "/" + p["links"][index].asString();
        for (const Face &f : cards)
          if (!f.hidden && f.key.ends_with(suffix)) {
            hot = f.key;
            break;
          }
      }
    }
    if (pages > 1)
      title("Wheel  " + to_string(page + 1) + " / " + to_string(pages), x,
            pr.y + pr.h - 14, 13, bw, amber, false);
  }
  void drawCenterBar() {
    phasePills.clear();
    const Rect bar = barRect();
    const int activeWho = turn();
    const unsigned accent = activeWho >= 0 && activeWho < 4 ? colors[activeWho] : amber;
    const bool showBar = focus < 0 && zoneSeat < 0;
    if (showBar) {
      quad(11, {bar.cx(), bar.cy()}, bar.w, bar.h, 0, 0, 0x0c0b09, .96f);
      line(bar.cx(), bar.y, bar.w, 1.5f, accent, .65f);
      line(bar.cx(), bar.y + bar.h, bar.w, 1.5f, accent, .65f);

      // Left section: clickable live action ticker -> opens slide-out history drawer.
      const Rect histBtn = historyButtonRect();
      const float tickerW = min(340.f, max(200.f, bar.w * .27f));
      historyTriggerRect = {bar.x + 4.f, bar.y + 3.f, tickerW, bar.h - 6.f};
      bool overHist = historyTriggerRect.has(mx, my) || historyOpen;
      if (overHist)
        quad(11, {historyTriggerRect.cx(), historyTriggerRect.cy()},
             historyTriggerRect.w, historyTriggerRect.h, 0, 0, amber, .16f);
      string latest = "Game started";
      if (!fullHistory.empty())
        latest = fullHistory.back();
      else if (!engine)
        latest = "Free table";
      else if (!v()["stack"].empty())
        latest = "Pending · " + v()["stack"][0]["name"].asString();
      title(latest, historyTriggerRect.x + tickerW * .5f, bar.cy(), 13,
            tickerW - 14.f, overHist ? 0xffffff : paper, false);

      // Center section: active-player badge + clickable phase-jump pills.
      static const pair<const char *, const char *> kPhases[] = {
          {"upkeep", "Upk"},   {"draw", "Draw"},      {"main1", "M1"},
          {"combat", "Cbt"},   {"attackers", "Atk"},  {"blockers", "Blk"},
          {"damage", "Dmg"},   {"main2", "M2"},       {"end", "End"},
          {"turn", "Pass"}};
      const auto &pr = v()["priority"];
      const string curPt = engine ? pr["point"].asString() : "";
      const string goPt = engine ? pr["go"].asString() : "";
      int curIdx = -1;
      for (int i = 0; i < 10; ++i)
        if (curPt == kPhases[i].first) curIdx = i;
      set<string> stops;
      if (engine && pr["stops"].isArray())
        for (const auto &st : pr["stops"]) stops.insert(st.asString());

      const float rightLimit = histBtn.x - 10.f;
      const float leftLimit = historyTriggerRect.x + historyTriggerRect.w + 10.f;
      const float avail = max(240.f, rightLimit - leftLimit);
      const float nameW = min(92.f, avail * .16f);
      const float nx = leftLimit + nameW * .5f;
      string whoLabel = activeWho >= 0 && activeWho < n
                            ? (activeWho == net.me ? "You"
                                                   : player(activeWho)["name"].asString())
                            : "—";
      line(nx, bar.cy(), nameW, 24.f, accent, .95f);
      line(nx, bar.cy(), nameW - 2.f, 22.f, 0x12110e, .96f);
      title(whoLabel, nx, bar.cy(), 13, nameW - 8.f, accent, false);

      const float pxStart = leftLimit + nameW + 8.f;
      const float pillsW = max(120.f, rightLimit - pxStart);
      const float gap = 3.f;
      const float pw = (pillsW - gap * 9.f) / 10.f;
      const bool stackEmpty = !engine || v()["stack"].empty();
      const bool fullCtrl = engine && pr["full"].asBool();
      for (int i = 0; i < 10; ++i) {
        Rect r{pxStart + i * (pw + gap), bar.y + 6.f, pw, bar.h - 12.f};
        string pt = kPhases[i].first;
        phasePills.push_back({r, pt, kPhases[i].second, false});
        bool isCur = i == curIdx;
        bool isGo = !goPt.empty() && pt == goPt;
        bool hasStop = stops.contains(pt);
        bool ahead = engine && curIdx >= 0 && i > curIdx && stackEmpty && !fullCtrl;
        bool over = r.has(mx, my);
        unsigned borderCol = isCur ? accent
                             : isGo ? amber
                             : (over && ahead) ? amber
                                               : 0x5c5040;
        float borderA = isCur || isGo ? 1.f : (over && ahead ? .95f : (ahead ? .55f : .28f));
        unsigned fillCol = isCur ? 0x2e261b
                           : isGo ? 0x3b2c15
                           : (over && ahead) ? 0x241f17
                                             : 0x12110e;
        line(r.cx(), r.cy(), r.w + 1.f, r.h + 1.f, borderCol, borderA);
        line(r.cx(), r.cy(), r.w - 1.f, r.h - 1.f, fillCol, .98f);
        unsigned textCol = isCur ? 0xffffff
                           : isGo ? amber
                           : ahead ? paper
                                   : 0x7d7160;
        title(kPhases[i].second, r.cx(), r.cy() - (hasStop ? 2.f : 0.f), 11.5f,
              r.w - 4.f, textCol, false);
        if (hasStop)
          disk(r.cx(), r.y + r.h - 4.f, 2.2f, amber);
      }

      // Log button in right end of bar.
      bool overLog = histBtn.has(mx, my) || historyOpen;
      line(histBtn.cx(), histBtn.cy(), histBtn.w + 2, histBtn.h + 2, amber,
           overLog ? .95f : .5f);
      line(histBtn.cx(), histBtn.cy(), histBtn.w, histBtn.h,
           overLog ? 0x2a2319 : 0x11110f, .96f);
      string logLabel = "Log · " + to_string(fullHistory.size());
      title(logLabel, histBtn.cx(), histBtn.cy(), 12, histBtn.w - 6,
            overLog ? 0xffffff : amber, false);
    }
  }
  void drawHistoryDrawer() {
    historyCloseRect = {};
    if (historySlide <= 0.01f) return;
    const Rect d = historyDrawerRect();
    // Soft left drop shadow so the slide-out drawer floats cleanly above everything.
    quad(12, {d.x - 10.f, d.cy()}, 48.f, d.h * 1.1f, 0, 0, 0x030303,
         .65f * historySlide);
    line(d.cx(), d.cy(), d.w, d.h, 0x11100d, .97f);
    line(d.x, d.cy(), 2.f, d.h, amber, .85f);
    title("Game History", d.x + 120.f, 28.f, 20.f, 210.f, amber);
    title(to_string(fullHistory.size()) + " events", d.x + 258.f, 28.f, 12.f,
          76.f, 0xc8b89b, false);
    historyCloseRect = {d.x + d.w - 42.f, 14.f, 28.f, 28.f};
    bool overX = historyCloseRect.has(mx, my);
    line(historyCloseRect.cx(), historyCloseRect.cy(), 28, 28, amber,
         overX ? 1.f : .55f);
    line(historyCloseRect.cx(), historyCloseRect.cy(), 26, 26,
         overX ? 0x332818 : 0x181511, .98f);
    title("×", historyCloseRect.cx(), historyCloseRect.cy(), 18, 20,
          overX ? 0xffffff : amber, false);
    line(d.cx(), 52.f, d.w - 28.f, 1.f, amber, .4f);
    const float rowH = 22.f;
    const float listTop = 64.f;
    const float listBot = d.h - 32.f;
    const int cap = max(1, int((listBot - listTop) / rowH));
    const int total = int(fullHistory.size());
    const int maxScroll = max(0, total - cap);
    historyScroll = clamp(historyScroll, 0, maxScroll);
    if (total == 0) {
      title("No events yet", d.cx(), d.cy(), 15, 220, 0xb5a68c, false);
    } else {
      const int end = total - historyScroll;
      const int start = max(0, end - cap);
      for (int i = start; i < end; ++i) {
        float y = listTop + (i - start) * rowH + rowH * .5f;
        bool latest = (i == total - 1);
        if (latest)
          line(d.cx(), y, d.w - 20.f, rowH - 2.f, amber, .14f);
        else if ((i % 2) == 0)
          line(d.cx(), y, d.w - 20.f, rowH - 2.f, 0x1c1a15, .45f);
        title(fullHistory[i], d.x + d.w * .5f, y, 12.f, d.w - 30.f,
              latest ? 0xffffff : paper, false);
      }
    }
    line(d.cx(), d.h - 24.f, d.w - 28.f, 1.f, amber, .25f);
    title(historyScroll > 0 ? "Scroll down for latest  ·  H / Esc closes"
                            : "Live updates  ·  Wheel scrolls  ·  H / Esc closes",
          d.cx(), d.h - 12.f, 11.f, d.w - 24.f, 0xb8a88d, false);
  }
  void drawSettingsButton() {
    auto b = settingsButtonRect();
    bool over = b.has(mx, my) || settingsOpen;
    line(b.cx(), b.cy(), b.w + 2, b.h + 2, amber, over ? .98f : .65f);
    line(b.cx(), b.cy(), b.w, b.h, over ? 0x352a1b : 0x15120e, .98f);
    title("Settings · O", b.cx(), b.cy(), 12, b.w - 8,
          over ? 0xffffff : amber, false);
  }
  void drawSettingsModal() {
    settingButtons.clear();
    if (!settingsOpen) return;
    quad(12, {640, 400}, 1900, 1200, 0, 0, 0x050504, .72f);
    Rect m = settingsModalRect();
    line(m.cx(), m.cy(), m.w + 4, m.h + 4, amber, .85f);
    line(m.cx(), m.cy(), m.w, m.h, 0x13110e, .97f);
    title("Settings", m.cx(), m.y + 34, 24, 300, amber);
    line(m.cx(), m.y + 56, m.w - 48, 1, amber, .45f);
    auto row = [&](float ry, const string &label, const vector<string> &opts,
                   int selected, int group) {
      title(label, m.x + 110, ry, 16, 160, paper, false);
      const float startX = m.x + 204;
      const float totalW = m.w - 228;
      const float gap = 6.f;
      const float bw = (totalW - gap * (opts.size() - 1)) / opts.size();
      for (int i = 0; i < int(opts.size()); ++i) {
        Rect r{startX + i * (bw + gap), ry - 15, bw, 30};
        settingButtons.push_back({r, group, i});
        bool active = i == selected;
        bool over = r.has(mx, my);
        line(r.cx(), r.cy(), r.w + 2, r.h + 2, active ? amber : 0x7d6b4e,
             active ? 1.f : (over ? .8f : .45f));
        line(r.cx(), r.cy(), r.w, r.h,
             active ? 0x3a2e1d : (over ? 0x252019 : 0x181511), .98f);
        title(opts[i], r.cx(), r.cy(), 13, r.w - 6,
              active ? 0xffffff : (over ? amber : paper), false);
      }
    };
    static constexpr float kSpeeds[] = {0.5f, 0.75f, 1.f, 1.5f, 2.f};
    int speedIdx = 2;
    for (int i = 0; i < 5; ++i)
      if (abs(director.speed - kSpeeds[i]) < 0.05f) speedIdx = i;
    row(m.y + 102, "Animation speed", {"0.5×", "0.75×", "1×", "1.5×", "2×"},
        speedIdx, 0);
    int motionIdx = game.motion == Instant ? 2 : game.motion == Reduced ? 1 : 0;
    row(m.y + 162, "Motion style", {"Natural", "Reduced", "Instant"},
        motionIdx, 1);
    static constexpr int kPaces[] = {0, 200, 750, 1400, 2400};
    int paceIdx = 2;
    for (int i = 0; i < 5; ++i)
      if (abs(botPaceMs - kPaces[i]) <= 60) paceIdx = i;
    row(m.y + 222, "Turn speed", {"Instant", "Fast", "Normal", "Relaxed", "Slow"},
        paceIdx, 2);
    row(m.y + 282, "Audio volume", {"Mute", "Normal", "High"},
        clamp(game.volume, 0, 2), 3);
    static constexpr int kRespondSecs[] = {0, 3, 5, 8, 12};
    int respIdx = 2;
    for (int i = 0; i < 5; ++i)
      if (respondTimerSec == kRespondSecs[i]) respIdx = i;
    row(m.y + 342, "Respond timer", {"Off", "3s", "5s", "8s", "12s"},
        respIdx, 6);
    row(m.y + 398, "Opponent mats", {"Tabletop", "Upright"},
        oppFlip ? 0 : 1, 7);
    title("O toggles Settings  ·  M Motion  ·  V Volume  ·  Esc closes", m.cx(),
          m.y + 440, 13, m.w - 36, 0xc8b89b, false);
    Rect close{net.menuMode ? m.cx() + 8 : m.cx() - 62, m.y + 462, 124, 30};
    settingButtons.push_back({close, 4, 0});
    bool over = close.has(mx, my);
    line(close.cx(), close.cy(), close.w + 2, close.h + 2, amber,
         over ? 1.f : .65f);
    line(close.cx(), close.cy(), close.w, close.h, over ? 0x352a1b : 0x1a1610,
         .98f);
    title("Close", close.cx(), close.cy(), 15, 100, over ? 0xffffff : amber,
          false);
    if (net.menuMode) {
      Rect mm{m.cx() - 132, m.y + 462, 124, 30};
      settingButtons.push_back({mm, 5, 0});
      bool overM = mm.has(mx, my);
      line(mm.cx(), mm.cy(), mm.w + 2, mm.h + 2, amber,
           overM ? 1.f : .55f);
      line(mm.cx(), mm.cy(), mm.w, mm.h, overM ? 0x352a1b : 0x1a1610, .98f);
      title("Main Menu", mm.cx(), mm.cy(), 14, 108, overM ? 0xffffff : amber,
            false);
    }
  }
  void drawRespondOverlay(float dt) {
    if (!respondOpen) return;
    const auto &stack = v()["stack"];
    if (!engine || stack.empty() || v()["actor"].asInt() != net.me ||
        menuOpen || isLobbyWaiting() || diceActive) {
      respondOpen = false;
      return;
    }
    const bool pausedTimer = settingsOpen || historyOpen;
    if (respondTimerSec > 0 && !pausedTimer) {
      respondElapsed += max(0.f, min(dt, 0.25f));
      if (respondElapsed >= float(respondTimerSec)) {
        dismissRespond(true);
        return;
      }
    }
    const auto &top = stack[0];
    int ctrl = top.isObject() && top.isMember("controller")
                   ? top["controller"].asInt()
                   : -1;
    unsigned accent = ctrl >= 0 && ctrl < 4 ? colors[ctrl] : amber;
    string caster = ctrl >= 0 && ctrl < n
                        ? player(ctrl)["name"].asString()
                        : "Opponent";
    string rawName = top["name"].asString();
    string lookup = rawName;
    if (auto dot = lookup.find(" · "); dot != string::npos)
      lookup.erase(dot);
    int slot = names.get(lookup, 0).asInt();
    string kindWord = top["kind"].asString() == "ability" ? "activated" : "cast";

    quad(12, {640, 400}, 1900, 1200, 0, 0, 0x050403, .76f);
    title(caster + " " + kindWord + " " + lookup, 640, 74, 24, 720, accent);
    title("Respond?", 640, 108, 30, 360, amber);

    float pop = game.motion == Instant
                    ? 1.f
                    : clamp(respondElapsed / 0.16f, 0.f, 1.f);
    float ease = 1.f - powf(1.f - pop, 3.f);
    float cw = 278.f * (0.86f + 0.14f * ease);
    float cy = 338.f;
    // Subtle luminous halo behind the expanded card.
    line(640, cy, cw + 14.f, cw * 1.393f + 14.f, accent, .55f);
    line(640, cy, cw + 6.f, cw * 1.393f + 6.f, amber, .85f);
    if (slot)
      card(slot, {640, cy, 0.f}, cw, 22, 0.f, 0.f, false);
    else {
      line(640, cy, cw, cw * 1.393f, 0x221d17, .98f);
      title(lookup, 640, cy, 24, cw - 28, paper);
    }

    float barY = 562.f;
    if (respondTimerSec > 0) {
      float frac = clamp(1.f - respondElapsed / float(respondTimerSec), 0.f, 1.f);
      float bw = 340.f;
      line(640, barY, bw + 4.f, 14.f, amber, .65f);
      line(640, barY, bw, 10.f, 0x171410, .98f);
      unsigned fillCol = frac < 0.3f ? 0xe06b52 : amber;
      if (frac > 0.005f)
        line(640 - bw * .5f + (bw * frac) * .5f, barY, bw * frac, 10.f, fillCol,
             .95f);
      char buf[32];
      snprintf(buf, sizeof(buf), "%.1fs remaining",
               max(0.f, float(respondTimerSec) - respondElapsed));
      title(pausedTimer ? "Timer paused" : buf, 640, barY + 22.f, 14, 240,
            pausedTimer ? amber : paper, false);
    } else {
      title("No auto-pass timer  ·  choose Respond or Pass", 640, barY + 8.f,
            14, 420, 0xc8b89b, false);
    }

    respondBtnRect = {640 - 156.f, 608.f, 146.f, 42.f};
    respondPassRect = {640 + 10.f, 608.f, 146.f, 42.f};
    bool overR = respondBtnRect.has(mx, my);
    bool overP = respondPassRect.has(mx, my);
    line(respondBtnRect.cx(), respondBtnRect.cy(), respondBtnRect.w + 3.f,
         respondBtnRect.h + 3.f, amber, overR ? 1.f : .85f);
    line(respondBtnRect.cx(), respondBtnRect.cy(), respondBtnRect.w,
         respondBtnRect.h, overR ? 0x524024 : 0x352a18, .98f);
    title("Respond  (R)", respondBtnRect.cx(), respondBtnRect.cy(), 16, 132,
          overR ? 0xffffff : amber, false);

    line(respondPassRect.cx(), respondPassRect.cy(), respondPassRect.w + 2.f,
         respondPassRect.h + 2.f, 0x8d7f66, overP ? .95f : .6f);
    line(respondPassRect.cx(), respondPassRect.cy(), respondPassRect.w,
         respondPassRect.h, overP ? 0x2c261f : 0x191612, .98f);
    title("Pass  (Space)", respondPassRect.cx(), respondPassRect.cy(), 16, 132,
          overP ? 0xffffff : paper, false);

    title("R to Respond  ·  Space to Pass  ·  O Settings", 640, 676.f, 13, 420,
          0xb8a88d, false);
  }
  void drawMainMenu() {
    menuButtons.clear();
    quad(12, {640, 400}, 1900, 1200, 0, 0, 0x090806, .82f);
    Rect box{240, 82, 800, 636};
    line(box.cx(), box.cy(), box.w + 4, box.h + 4, amber, .85f);
    line(box.cx(), box.cy(), box.w, box.h, 0x14110e, .97f);
    title("Hearth", box.cx(), box.y + 44, 42, 340, amber);
    string sub = menuTab < 0
                     ? "Choose how you want to play"
                     : activeServerLabel() + "   ·   " +
                           (net.hasAuth()
                                ? (net.userName.empty() ? "Player" : net.userName)
                                : "Sign in to play online");
    title(sub, box.cx(), box.y + 82, 14, box.w - 140, 0xc8b89b, false);
    if (menuTab >= 0) {
      Rect backBtn{box.x + 28, box.y + 28, 92, 28};
      menuButtons.push_back({backBtn, 14, 0, ""});
      bool overB = backBtn.has(mx, my);
      line(backBtn.cx(), backBtn.cy(), backBtn.w + 2, backBtn.h + 2, amber,
           overB ? 1.f : .5f);
      line(backBtn.cx(), backBtn.cy(), backBtn.w, backBtn.h,
           overB ? 0x352a1b : 0x1a1610, .98f);
      title("← Mode", backBtn.cx(), backBtn.cy(), 13, 82,
            overB ? 0xffffff : amber, false);
    }
    line(box.cx(), box.y + 104, box.w - 64, 1, amber, .45f);

    if (menuTab < 0) {
      // Home screen: Play Locally or Play Online (no CLI args required).
      auto modeCard = [&](float x, int action, const string &heading,
                          const string &desc1, const string &desc2,
                          bool enabled) {
        Rect r{x, box.y + 178, 324, 268};
        menuButtons.push_back({r, action, 0, ""});
        bool over = r.has(mx, my);
        line(r.cx(), r.cy(), r.w + 4, r.h + 4,
             enabled ? amber : 0x6b604f,
             over ? 1.f : (enabled ? .72f : .42f));
        line(r.cx(), r.cy(), r.w, r.h,
             over ? (enabled ? 0x32281a : 0x221f1a) : 0x191612, .98f);
        title(heading, r.cx(), r.y + 72, 26, r.w - 36,
              enabled ? (over ? 0xffffff : amber) : 0xc2b39a);
        line(r.cx(), r.y + 112, r.w - 90, 1, amber, enabled ? .45f : .22f);
        title(desc1, r.cx(), r.y + 154, 15, r.w - 36, paper, false);
        title(desc2, r.cx(), r.y + 184, 13, r.w - 36, 0xb8a88d, false);
      };
      modeCard(box.cx() - 344, 15, "Play Locally",
               net.hasLocalServer() ? "Solo vs bots or local free play"
                                    : "Requires ./table launcher",
               net.hasLocalServer() ? "Runs on this computer"
                                    : "No local server attached",
               net.hasLocalServer());
      modeCard(box.cx() + 20, 16, "Play Online",
               "Join a hosted Hearth server",
               savedServers.empty() ? "No saved servers yet"
                                    : to_string(savedServers.size()) +
                                          " saved connection(s)",
               true);
    } else {
      const vector<string> tabs = {
          "Create", "Join",
          "Resume (" + to_string(lobbyRooms.size()) + ")", "Server"};
      const float tw = 168.f, tgap = 12.f;
      const float tx0 = box.cx() - (tw * 4 + tgap * 3) * .5f;
      for (int i = 0; i < 4; ++i) {
        Rect r{tx0 + i * (tw + tgap), box.y + 122, tw, 36};
        menuButtons.push_back({r, 0, i, ""});
        bool active = (menuTab == i);
        bool over = r.has(mx, my);
        line(r.cx(), r.cy(), r.w + 2, r.h + 2, active ? amber : 0x7d6b4e,
             active ? 1.f : (over ? .8f : .45f));
        line(r.cx(), r.cy(), r.w, r.h,
             active ? 0x3a2e1d : (over ? 0x252019 : 0x181511), .98f);
        title(tabs[i], r.cx(), r.cy(), 15, r.w - 14,
              active ? 0xffffff : (over ? amber : paper), false);
      }
    }

    auto menuChoiceRow = [&](float ry, const string &label,
                             const vector<string> &opts, int selected,
                             int action) {
      title(label, box.x + 150, ry, 16, 200, paper, false);
      const float sx = box.x + 266, totalW = box.w - 310, gap = 8.f;
      const float bw = (totalW - gap * (opts.size() - 1)) / opts.size();
      for (int i = 0; i < int(opts.size()); ++i) {
        Rect r{sx + i * (bw + gap), ry - 17, bw, 34};
        menuButtons.push_back({r, action, i, ""});
        bool active = (i == selected);
        bool over = r.has(mx, my);
        line(r.cx(), r.cy(), r.w + 2, r.h + 2, active ? amber : 0x7d6b4e,
             active ? 1.f : (over ? .8f : .45f));
        line(r.cx(), r.cy(), r.w, r.h,
             active ? 0x3a2e1d : (over ? 0x252019 : 0x181511), .98f);
        title(opts[i], r.cx(), r.cy(), 14, r.w - 10,
              active ? 0xffffff : (over ? amber : paper), false);
      }
    };

    if (menuTab == -1) {
      // Home cards already rendered above.
    } else if (menuTab == 0) {
      menuChoiceRow(box.y + 224, "Game Mode",
                    {"Starter Commander", "Training", "Free Play"},
                    menuModeIdx, 1);
      menuChoiceRow(box.y + 292, "Table Size", {"2 Seats", "3 Seats", "4 Seats"},
                    menuSeats - 2, 2);
      if (menuModeIdx != 2) {
        menuChoiceRow(box.y + 360, "Players", {"Solo + Bots", "All Humans"},
                      menuAllHumans ? 1 : 0, 3);
      } else {
        title("Free Play uses all human seats with invite-only rejoin.",
              box.cx(), box.y + 360, 14, 520, 0xc8b89b, false);
      }
      if (!serverDecks.empty()) {
        string dlist = "Server decks (" + to_string(serverDecks.size()) + "): ";
        for (size_t i = 0; i < min(size_t(4), serverDecks.size()); ++i)
          dlist += (i ? ", " : "") + serverDecks[i].name;
        if (serverDecks.size() > 4) dlist += "...";
        title(dlist, box.cx(), box.y + 404, 12.5f, box.w - 96, 0xb8a88d, false);
      }
      Rect go{box.cx() - 120, box.y + 440, 240, 44};
      menuButtons.push_back({go, 4, 0, ""});
      bool over = go.has(mx, my);
      line(go.cx(), go.cy(), go.w + 3, go.h + 3, amber, over ? 1.f : .8f);
      line(go.cx(), go.cy(), go.w, go.h, over ? 0x4b3b22 : 0x2d2416, .98f);
      title("Create & Enter Table", go.cx(), go.cy(), 17, go.w - 16,
            over ? 0xffffff : amber, false);
    } else if (menuTab == 1) {
      title("Enter Invite Code", box.cx(), box.y + 220, 19, 320, paper, false);
      Rect field{box.cx() - 210, box.y + 252, 420, 44};
      line(field.cx(), field.cy(), field.w + 2, field.h + 2, amber, .85f);
      line(field.cx(), field.cy(), field.w, field.h, 0x0c0b09, .98f);
      string shown = joinCode.empty() ? "Type or paste invite code..." : joinCode;
      title(shown, field.cx(), field.cy(), 18, field.w - 24,
            joinCode.empty() ? 0x7a7060 : 0xffffff, false);
      Rect joinBtn{box.cx() - 110, box.y + 324, 220, 42};
      menuButtons.push_back({joinBtn, 5, 0, ""});
      bool over = joinBtn.has(mx, my);
      line(joinBtn.cx(), joinBtn.cy(), joinBtn.w + 3, joinBtn.h + 3, amber,
           over ? 1.f : .8f);
      line(joinBtn.cx(), joinBtn.cy(), joinBtn.w, joinBtn.h,
           over ? 0x4b3b22 : 0x2d2416, .98f);
      title("Join Table", joinBtn.cx(), joinBtn.cy(), 16, joinBtn.w - 16,
            over ? 0xffffff : amber, false);
      title("Only original players can rejoin a started game.",
            box.cx(), box.y + 402, 13, 520, 0xc8b89b, false);
      title("Enter submits  ·  Ctrl+V pastes from clipboard",
            box.cx(), box.y + 426, 12, 480, 0x9b8f79, false);
    } else if (menuTab == 2) {
      Rect refBtn{box.x + box.w - 140, box.y + 180, 96, 28};
      menuButtons.push_back({refBtn, 6, 0, ""});
      bool overR = refBtn.has(mx, my);
      line(refBtn.cx(), refBtn.cy(), refBtn.w + 2, refBtn.h + 2, amber,
           overR ? 1.f : .55f);
      line(refBtn.cx(), refBtn.cy(), refBtn.w, refBtn.h,
           overR ? 0x352a1b : 0x1a1610, .98f);
      title("Refresh", refBtn.cx(), refBtn.cy(), 13, 82,
            overR ? 0xffffff : amber, false);
      title("Saved Games", box.x + 114, box.y + 194, 17, 180, paper, false);
      if (lobbyRooms.empty()) {
        title(net.hasAuth() ? "No saved games found. Create one to begin."
                            : "Connect to a server in the Server tab first.",
              box.cx(), box.y + 340, 16, 520, 0xa89b84, false);
      } else {
        int shownCount = min(5, int(lobbyRooms.size()));
        for (int i = 0; i < shownCount; ++i) {
          const auto &lr = lobbyRooms[i];
          Rect row{box.x + 44, box.y + 220 + i * 62.f, box.w - 88, 52};
          menuButtons.push_back({row, 7, i, lr.room});
          bool over = row.has(mx, my);
          line(row.cx(), row.cy(), row.w + 2, row.h + 2,
               lr.paused ? 0xe09b52 : amber, over ? .95f : .45f);
          line(row.cx(), row.cy(), row.w, row.h,
               over ? 0x292218 : 0x1a1712, .96f);
          string players;
          for (size_t k = 0; k < lr.names.size(); ++k)
            players += (k ? ", " : "") + lr.names[k];
          string meta = lr.mode + " · " + to_string(lr.capacity) + " seats · " +
                        "Turn " + to_string(lr.turn) + " · " +
                        (lr.waitingForJoin ? "Waiting for join"
                         : lr.paused       ? "Paused"
                                           : lr.status);
          title(meta, row.x + 240, row.y + 17, 14, 440, paper, false);
          title("Players: " + players + "   ·   Code: " + lr.invite,
                row.x + 240, row.y + 37, 12, 440, 0xc2b39a, false);
          title(lr.paused ? "Rejoin" : "Resume", row.x + row.w - 64, row.cy(),
                14, 96, over ? 0xffffff : amber, false);
        }
      }
    } else {
      // Play Online: saved connections list OR new connection / sign-in form
      const bool showForm = addingConnection || savedServers.empty();
      if (!showForm) {
        title("Saved Connections", box.x + 150, box.y + 194, 19, 240, amber,
              false);
        Rect newBtn{box.x + box.w - 208, box.y + 178, 164, 32};
        menuButtons.push_back({newBtn, 17, 0, ""});
        bool overN = newBtn.has(mx, my);
        line(newBtn.cx(), newBtn.cy(), newBtn.w + 2, newBtn.h + 2, amber,
             overN ? 1.f : .7f);
        line(newBtn.cx(), newBtn.cy(), newBtn.w, newBtn.h,
             overN ? 0x3d301d : 0x1f1a13, .98f);
        title("+ New Connection", newBtn.cx(), newBtn.cy(), 13, 148,
              overN ? 0xffffff : amber, false);

        int shown = min(5, int(savedServers.size()));
        for (int i = 0; i < shown; ++i) {
          const auto &sv = savedServers[i];
          Rect row{box.x + 44, box.y + 224 + i * 62.f, box.w - 132, 50};
          Rect del{row.x + row.w + 8.f, row.y + 9.f, 36.f, 32.f};
          menuButtons.push_back({row, 18, i, ""});
          menuButtons.push_back({del, 19, i, ""});
          bool over = row.has(mx, my), overD = del.has(mx, my);
          line(row.cx(), row.cy(), row.w + 2, row.h + 2, amber,
               over ? .95f : .45f);
          line(row.cx(), row.cy(), row.w, row.h,
               over ? 0x292218 : 0x1a1712, .96f);
          title(sv.url, row.x + 250, row.y + 17, 15, 460,
                over ? 0xffffff : paper, false);
          title("User: " + (sv.user.empty() ? "(enter username)" : sv.user),
                row.x + 250, row.y + 36, 12, 460, 0xc2b39a, false);
          title("Connect", row.x + row.w - 52, row.cy(), 13, 86,
                over ? 0xffffff : amber, false);

          line(del.cx(), del.cy(), del.w + 1, del.h + 1, 0xc27c69,
               overD ? .95f : .45f);
          line(del.cx(), del.cy(), del.w, del.h,
               overD ? 0x3d201a : 0x1d1412, .96f);
          title("×", del.cx(), del.cy(), 16, 24,
                overD ? 0xffffff : 0xffb3a1, false);
        }
        title("Click a saved connection to sign in, or add a new server.",
              box.cx(), box.y + 544, 13, 520, 0x9b8f79, false);
      } else {
        title("Connect to a Remote Hearth Server", box.cx(), box.y + 190, 19,
              520, amber, false);
        auto fieldRow = [&](int idx, float ry, const string &label,
                            const string &val, const string &placeholder,
                            bool secret) {
          title(label, box.x + 132, ry, 15, 160, paper, false);
          Rect r{box.x + 226, ry - 18, box.w - 280, 36};
          menuButtons.push_back({r, 10, idx, ""});
          bool active = (remoteField == idx);
          line(r.cx(), r.cy(), r.w + 2, r.h + 2, active ? amber : 0x7d6b4e,
               active ? 1.f : .5f);
          line(r.cx(), r.cy(), r.w, r.h, 0x0c0b09, .98f);
          string shown = val.empty()
                             ? placeholder
                             : (secret ? string(val.size(), '*') : val);
          title(shown, r.cx(), r.cy(), 15, r.w - 22,
                val.empty() ? 0x7a7060 : 0xffffff, false);
        };
        fieldRow(0, box.y + 242, "Server URL", remoteUrl,
                 "https://host.tailnet.ts.net", false);
        fieldRow(1, box.y + 294, "Username", remoteUser,
                 "Letters, digits, _ or -", false);
        fieldRow(2, box.y + 346, "Password", remotePass,
                 "8+ characters (not saved)", true);
        fieldRow(3, box.y + 398, "Server Code", remoteInvite,
                 "Only needed when registering", false);

        const bool showBack = !savedServers.empty();
        const float bw = showBack ? 148.f : 172.f;
        const float gap = 14.f;
        const int cnt = showBack ? 3 : 2;
        const float sx = box.cx() - (bw * cnt + gap * (cnt - 1)) * .5f;
        auto actionBtn = [&](int i, int action, const string &lbl) {
          Rect b{sx + i * (bw + gap), box.y + 448, bw, 38};
          menuButtons.push_back({b, action, 0, ""});
          bool over = b.has(mx, my);
          line(b.cx(), b.cy(), b.w + 2, b.h + 2, amber, over ? 1.f : .75f);
          line(b.cx(), b.cy(), b.w, b.h, over ? 0x4b3b22 : 0x2a2216, .98f);
          title(lbl, b.cx(), b.cy(), 15, b.w - 14, over ? 0xffffff : amber,
                false);
        };
        actionBtn(0, 11, "Sign In");
        actionBtn(1, 12, "Register");
        if (showBack) actionBtn(2, 20, "← Saved");
        title("Tab switches fields  ·  Ctrl+V pastes  ·  Enter signs in",
              box.cx(), box.y + 506, 12, 520, 0x9b8f79, false);
      }
    }

    if (!menuError.empty())
      title(menuError, box.cx(), box.y + box.h - 86, 14, box.w - 80, 0xff9b85,
            false);
    else if (!menuStatus.empty())
      title(menuStatus, box.cx(), box.y + box.h - 86, 14, box.w - 80, amber,
            false);

    line(box.cx(), box.y + box.h - 62, box.w - 64, 1, amber, .35f);
    Rect setBtn{box.cx() - 134, box.y + box.h - 46, 122, 30};
    Rect quitBtn{box.cx() + 12, box.y + box.h - 46, 122, 30};
    menuButtons.push_back({setBtn, 8, 0, ""});
    menuButtons.push_back({quitBtn, 9, 0, ""});
    bool overS = setBtn.has(mx, my), overQ = quitBtn.has(mx, my);
    line(setBtn.cx(), setBtn.cy(), setBtn.w + 2, setBtn.h + 2, amber,
         overS ? 1.f : .55f);
    line(setBtn.cx(), setBtn.cy(), setBtn.w, setBtn.h,
         overS ? 0x352a1b : 0x1a1610, .98f);
    title("Settings", setBtn.cx(), setBtn.cy(), 14, 100,
          overS ? 0xffffff : amber, false);
    line(quitBtn.cx(), quitBtn.cy(), quitBtn.w + 2, quitBtn.h + 2, 0xc27c69,
         overQ ? 1.f : .55f);
    line(quitBtn.cx(), quitBtn.cy(), quitBtn.w, quitBtn.h,
         overQ ? 0x3d201a : 0x1d1412, .98f);
    title("Quit", quitBtn.cx(), quitBtn.cy(), 14, 100,
          overQ ? 0xffffff : 0xffb3a1, false);
  }
  void drawLobbyPauseOverlay() {
    quad(12, {640, 400}, 1900, 1200, 0, 0, 0x060504, .78f);
    Rect m{300, 140, 680, 500};
    line(m.cx(), m.cy(), m.w + 4, m.h + 4, amber, .9f);
    line(m.cx(), m.cy(), m.w, m.h, 0x14110e, .97f);
    const bool isResume = v()["isResume"].asBool();
    const bool allPresent = v()["allPresent"].asBool();
    const bool waiting = v()["waitingForJoin"].asBool();
    const string hostName = v()["host"].asString();
    const bool isHost = !net.userName.empty() && net.userName == hostName;
    const auto &roster = v()["roster"];

    title(isResume ? "Resume Game Lobby"
          : waiting ? "Game Lobby — Waiting for Players"
                    : "Game Lobby — Ready to Start",
          m.cx(), m.y + 40, 24, m.w - 48, amber);
    line(m.cx(), m.y + 66, m.w - 56, 1, amber, .45f);

    // Player validity & presence roster
    int presentCount = 0;
    const int expected = max(1, v()["expectedHumans"].asInt());
    const int rows = roster.isArray() ? int(roster.size()) : 0;
    for (int i = 0; i < min(4, rows); ++i) {
      const auto &r = roster[i];
      const bool present = r["present"].asBool();
      if (present) presentCount++;
      const string pname = r["name"].asString();
      const bool orig = r["original"].asBool();
      const bool rowHost = (i == 0 && !pname.empty());
      Rect cardBox{m.x + 44, m.y + 88 + i * 50.f, m.w - 88, 42};
      line(cardBox.cx(), cardBox.cy(), cardBox.w + 2, cardBox.h + 2,
           present ? 0x6ac79b : 0x7d6b4e, present ? .85f : .4f);
      line(cardBox.cx(), cardBox.cy(), cardBox.w, cardBox.h,
           present ? 0x18261f : 0x1a1712, .96f);
      disk(cardBox.x + 20, cardBox.cy(), 5.5f, present ? 0x6ce3aa : 0x8f7d62, 1.f);
      title(pname.empty() ? ("Seat " + to_string(i + 1) + "  ·  Waiting for player...")
                          : ("Seat " + to_string(i + 1) + "  ·  " + pname),
            cardBox.x + 195, cardBox.cy(), 14, 300,
            pname.empty() ? 0x9b8f79 : paper, false);
      string badgeTxt = pname.empty() ? "Empty"
                        : orig        ? (present ? "✓ Original · Present"
                                                 : "Original · Absent")
                        : rowHost     ? (present ? "Host · Present" : "Host · Absent")
                                      : (present ? "✓ Ready" : "Absent");
      title(badgeTxt, cardBox.x + cardBox.w - 92, cardBox.cy(), 12.5f, 160,
            present ? 0x8cf0be : 0xe0b37a, false);
    }

    string statusLine = allPresent
                            ? "All " + to_string(expected) + " players verified & present"
                            : to_string(presentCount) + " / " + to_string(expected) +
                                  " players present  ·  Game cannot start until all join";
    title(statusLine, m.cx(), m.y + 306, 14, m.w - 56,
          allPresent ? 0x8cf0be : 0xe0b37a, false);

    string inv = net.roomInvite;
    if (!inv.empty()) {
      title("Invite Code", m.cx() - 120, m.y + 350, 14, 120, 0xc8b89b, false);
      line(m.cx() + 30, m.y + 350, 220, 38, amber, .65f);
      line(m.cx() + 30, m.y + 350, 216, 34, 0x0c0b09, .98f);
      title(inv, m.cx() + 30, m.y + 350, 20, 200, 0xffffff, false);
    }
    title(isResume ? "Only original players passed verification can rejoin this match."
                   : "Share the invite code so every player can join the lobby.",
          m.cx(), m.y + 394, 13, m.w - 48, 0xb8a88d, false);

    // Action buttons: Start/Resume (host + allPresent), Copy Code, Main Menu
    pauseStartRect = {m.cx() - 216, m.y + 428, 174, 38};
    pauseCopyRect = {m.cx() - 24, m.y + 428, 122, 38};
    pauseMenuRect = {m.cx() + 114, m.y + 428, 122, 38};
    const bool canStart = isHost && allPresent;
    bool overSt = pauseStartRect.has(mx, my) && canStart;
    line(pauseStartRect.cx(), pauseStartRect.cy(), pauseStartRect.w + 2,
         pauseStartRect.h + 2, canStart ? 0x7ae3ae : 0x61594b,
         canStart ? (overSt ? 1.f : .85f) : .45f);
    line(pauseStartRect.cx(), pauseStartRect.cy(), pauseStartRect.w,
         pauseStartRect.h,
         canStart ? (overSt ? 0x26523b : 0x1a3829) : 0x1a1714, .98f);
    string startLbl = !isHost      ? ("Host: " + (hostName.empty() ? "..." : hostName))
                      : allPresent ? (isResume ? "Resume Game" : "Start Game")
                                   : "Waiting...";
    title(startLbl, pauseStartRect.cx(), pauseStartRect.cy(), 14, 160,
          canStart ? (overSt ? 0xffffff : 0x9cf5c8) : 0x9b8f79, false);

    bool overC = pauseCopyRect.has(mx, my), overM = pauseMenuRect.has(mx, my);
    line(pauseCopyRect.cx(), pauseCopyRect.cy(), pauseCopyRect.w + 2,
         pauseCopyRect.h + 2, amber, overC ? 1.f : .6f);
    line(pauseCopyRect.cx(), pauseCopyRect.cy(), pauseCopyRect.w,
         pauseCopyRect.h, overC ? 0x352a1b : 0x1a1610, .98f);
    title("Copy Code", pauseCopyRect.cx(), pauseCopyRect.cy(), 14, 108,
          overC ? 0xffffff : amber, false);
    line(pauseMenuRect.cx(), pauseMenuRect.cy(), pauseMenuRect.w + 2,
         pauseMenuRect.h + 2, amber, overM ? 1.f : .6f);
    line(pauseMenuRect.cx(), pauseMenuRect.cy(), pauseMenuRect.w,
         pauseMenuRect.h, overM ? 0x352a1b : 0x1a1610, .98f);
    title("Main Menu", pauseMenuRect.cx(), pauseMenuRect.cy(), 14, 108,
          overM ? 0xffffff : amber, false);
    if (!lobbyError.empty())
      title(lobbyError, m.cx(), m.y + 482, 13, m.w - 48, 0xff9b85, false);
  }
  void drawDiceRoll(float dt) {
    if (!diceActive || diceRolls.empty()) return;
    diceTime += dt * max(0.5f, director.speed);
    const float tumbleEnd = 1.6f;
    const float totalDur = 3.2f;
    if (diceTime >= totalDur) {
      diceActive = false;
      return;
    }
    const bool settled = diceTime >= tumbleEnd;
    if (settled && !diceSoundPlayed) {
      diceSoundPlayed = true;
      cue("tap");
    }
    quad(12, {640, 400}, 1900, 1200, 0, 0, 0x050504, .78f);
    string heading = "Rolling D20 for Turn Order";
    if (settled && diceWinner >= 0 && diceWinner < int(v()["seats"].size()))
      heading = player(diceWinner)["name"].asString() + " goes first!";
    title(heading, 640, 210, 30, 760, amber);
    const int count = int(diceRolls.size());
    const float spacing = min(210.f, 820.f / max(1, count));
    const float startX = 640.f - (count - 1) * spacing * .5f;
    for (int i = 0; i < count; ++i) {
      float cx = startX + i * spacing;
      float cy = 400.f;
      bool win = settled && i == diceWinner;
      unsigned accent = i < 4 ? colors[i] : amber;
      float spin = settled ? 0.f : sinf(diceTime * 15.f + i * 1.9f) * 38.f;
      float bounce = settled ? (win ? -10.f - 4.f * sinf((diceTime - tumbleEnd) * 7.f) : 0.f)
                             : -fabsf(sinf(diceTime * 11.f + i * 1.3f)) * 22.f;
      float sz = win ? 96.f : 82.f;
      if (win)
        disk(cx, cy + bounce, 68.f, amber, .24f);
      quad(11, {cx, cy + bounce, spin}, sz + 6, sz + 6, 0, 0, win ? amber : accent,
           win ? 1.f : .78f);
      quad(11, {cx, cy + bounce, spin + 45.f}, sz * .86f, sz * .86f, 0, 0,
           win ? 0x3b2c12 : 0x1a1713, .96f);
      quad(11, {cx, cy + bounce, spin}, sz * .84f, sz * .84f, 0, 0,
           win ? 0x312511 : 0x181612, .96f);
      int faceVal = settled
                        ? diceRolls[i]
                        : 1 + ((int(diceTime * 17.f) + i * 7 + diceRolls[i]) % 20);
      title(to_string(faceVal), cx, cy + bounce, win ? 38.f : 32.f, 70.f,
            win ? 0xffffff : amber, true);
      string pname = i < int(v()["seats"].size()) ? player(i)["name"].asString()
                                                  : ("Seat " + to_string(i + 1));
      title(pname, cx, cy + 78.f, 17, spacing - 16, accent, false);
      if (win)
        title("FIRST", cx, cy + 104.f, 14, 100, amber, false);
    }
    title("Click or press Space to skip", 640, 590, 14, 340, 0xb8a88d, false);
  }
  void draw(float dt) {
    static const GLint spanUniform = glGetUniformLocation(program, "seatSpan");
    float span = Layout::seatSpan(width);
    glUniform1f(spanUniform, span);
    environment(43 + (span - 1248) * .5f);
    if (menuOpen) {
      drawMainMenu();
      drawSettingsModal();
      return;
    }
    if (!net.ready || n < 2 || n > 4) {
      if (isLobbyWaiting()) {
        drawLobbyPauseOverlay();
        drawSettingsModal();
        return;
      }
      string status = net.offline ? "Disconnected   ·   L to reconnect"
                      : v().isMember("engine") ? v()["engine"].asString()
                                               : "Connecting";
      title(status, 640, 323, 26, 760);
      if (net.menuMode)
        title("Press O for Settings / Main Menu", 640, 368, 14, 360, amber,
              false);
      drawSettingsModal();
      return;
    }
    rebuild();
    director.step(dt, game.motion);
    float slideTarget = historyOpen ? 1.f : 0.f;
    historySlide = lerp(historySlide, slideTarget,
                        game.motion == Instant ? 1.f : 1 - expf(-dt * 16.f));
    if (abs(historySlide - slideTarget) < 0.005f)
      historySlide = slideTarget;
    auto hovered = under();
    hot = hovered ? hovered->key : "";
    if (zoneSeat < 0)
      for (int i = 0; i < n; i++) {
        auto &s = region[i];
        if (!s.area.w)
          continue;
        int who = absSeat(i);
        // Draw opposing hand backs BEFORE header so ~3/4 tucks behind the name/hand/mana bar.
        if (i > 0)
          drawOpponentHand(who, s);
        header(who, s);
        zones(who, s);
        if (i == 0 && zoneSeat < 0) {
          const Rect hr = handRect();
          line(hr.x + hr.w + 3.f, hr.cy(), 1.f, hr.h - 14.f, 0xd9bd84, .36f);
        }
        if (i > 1 && focus < 0)
          line(s.area.x - 6, s.board.cy(), 1, s.board.h - 15, 0xd9bd84, .6);
      }
    else {
      string label = zoneName(zoneIndex);
      if (label == "discard")
        label = "Graveyard";
      title(player(zoneSeat)["name"].asString() + "   ·   " + label +
                "   ·   " +
                to_string(player(zoneSeat)[zoneName(zoneIndex)].size()),
            640, 33, 23, 790);
    }
    panel();
    drawCenterBar();
    const bool showStack =
        engine && !stress && zoneSeat < 0 && !v()["stack"].empty();
    for (auto &f : cards)
      if ((f.key != hot || f.zone != "hand") && f.zone != "stack")
        renderFace(f, dt);
    if (auto raised = byKey(hot); raised && raised->zone == "hand")
      renderFace(*raised, dt);
    if (showStack) {
      // Draw a compact scrim per caster playmat, clamped inside that mat's bounds.
      map<int, vector<const Face *>> groups;
      for (auto &f : cards)
        if (f.zone == "stack") {
          int rel = f.who >= 0 && f.who < n ? relative(f.who) : -1;
          int bucket = rel >= 0 && region[rel].board.w > 0 ? f.who : -1;
          groups[bucket].push_back(&f);
        }
      for (auto &[bucket, list] : groups) {
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        bool hasTop = false;
        for (const Face *f : list) {
          float hw = f->w * .5f + 10.f;
          float hh = f->w * .697f + 22.f;
          minX = min(minX, f->p.x - hw);
          maxX = max(maxX, f->p.x + hw);
          minY = min(minY, f->p.y - hh);
          maxY = max(maxY, f->p.y + hh);
          if (f->order == 0) hasTop = true;
        }
        if (bucket >= 0) {
          const Rect &mat = region[relative(bucket)].board;
          minX = max(minX, mat.x + 2.f);
          maxX = min(maxX, mat.x + mat.w - 2.f);
          minY = max(minY, mat.y + 2.f);
          maxY = min(maxY, mat.y + mat.h - 2.f);
        }
        float cx = (minX + maxX) * .5f, cy = (minY + maxY) * .5f;
        float sw = max(84.f, maxX - minX), sh = max(120.f, maxY - minY);
        unsigned accent = bucket >= 0 && bucket < 4 ? colors[bucket] : amber;
        quad(12, {cx, cy}, sw * 1.06f, sh * 1.06f, 0, 0, 0x070706, .82f);
        line(cx, minY + 11, sw - 12, 1.5f, accent, hasTop ? .85f : .55f);
        title(hasTop ? "Pending  ·  Next" : "Pending", cx, minY + 2, 12,
              sw - 12, hasTop ? amber : accent, false);
      }
      for (auto &f : cards)
        if (f.zone == "stack" && f.key != hot)
          renderFace(f, dt);
      if (auto raised = byKey(hot); raised && raised->zone == "stack")
        renderFace(*raised, dt);
    }
    for (const auto &g : director.ghosts) {
      if (g.delay > 0 || g.alpha < 0.08f)
        continue;
      float gw = g.curW / (1 + (g.cur.y - 400) * .00018f);
      if (g.slot || g.hidden)
        card(g.hidden ? 0 : g.slot, g.cur, gw, 4 + g.lift, 0, 0, true);
      else {
        quad(4, g.cur, gw, gw * 1.39f, 2 + g.lift, 0, 0x2e302c, g.alpha);
        title(g.name, g.cur.x, g.cur.y, 13, gw - 5);
      }
    }
    if (auto f = byKey(hot);
        f && (f->zone == "board" || f->zone == "stack") && !f->hidden &&
        !grab && peek.empty()) {
      auto r = f->bounds();
      unsigned accent = f->who >= 0 && f->who < 4 ? colors[f->who] : amber;
      quad(12, {r.cx(), r.y - 6}, 12, 12, 0, 0, accent, .85);
    }
    if (auto f = byKey(pressed); grab && f) {
      if (f->zone == "board" && (declaringAttackers() || declaringBlockers()) &&
          linked(*f) >= 0) {
        // Draw targeting arrow from creature to cursor for drag-to-attack/block.
        float dx = mx - f->p.x, dy = my - f->p.y;
        float len = hypotf(dx, dy);
        if (len > 8.f) {
          float ang = atan2f(dy, dx) * 57.2957795f;
          unsigned col = declaringAttackers() ? 0xff7052 : 0x7ec8ff;
          quad(11, {(f->p.x + mx) * .5f, (f->p.y + my) * .5f, ang}, len, 5.f, 0,
               0, col, .92f);
          disk(mx, my, 10.f, col, .95f);
          disk(mx, my, 5.f, 0xffffff, .9f);
        }
      } else {
        card(f->slot, {mx, my, f->p.a}, 128, 31, -.15);
      }
    }
    if (auto f = byKey(peek); f && !f->hidden) {
      float x = f->p.x < 640 ? 914 : 337;
      quad(12, {x, 400}, 790, 1120, 0, 0, 0, .95);
      if (f->slot)
        card(f->slot, {x, 384}, 460, 0, -.3393);
      else
        title(f->name, x, 382, 23, 450);
      string ownerName = f->who >= 0 && f->who < n
                             ? player(f->who)["name"].asString()
                             : "Table";
      title(ownerName + "  ·  " + zoneNameFor(*f) + "  " + f->meta,
            x, 735, 18, 552);
      title("Esc   Close", x, 767, 14, 140, amber, false);
    }
    drawSettingsButton();
    if (respondOpen)
      drawRespondOverlay(dt);
    drawHistoryDrawer();
    if (isLobbyWaiting())
      drawLobbyPauseOverlay();
    if (diceActive)
      drawDiceRoll(dt);
    drawSettingsModal();
    if (game.controller) {
      disk(mx, my, 9, 0x19140d);
      disk(mx, my, 6, amber);
    }
  }
  string zoneNameFor(const Face &f) const {
    return f.zone == "board"     ? "Battlefield"
           : f.zone == "hand"    ? "Hand"
           : f.zone == "stack"   ? (f.stackKind == "ability" ? "Pending ability"
                                                             : "Pending spell")
           : f.zone == "discard" ? "Graveyard"
                                 : f.zone;
  }
  void answer(int index) {
    if (!engine || stress || !net.ready ||
        submitted == v()["sequence"].asInt() ||
        v()["actor"].asInt() != net.me || index < 0 ||
        index >= int(v()["prompt"]["options"].size()))
      return;
    J args;
    args["sequence"] = v()["sequence"];
    args["index"] = index;
    args["planVersion"] = v()["priority"]["version"];
    if (net.send("answer", args)) {
      submitted = v()["sequence"].asInt();
      cue("place");
    }
  }
  int linked(const Face &f) {
    if (f.hidden || !engine)
      return -1;
    auto &links = v()["prompt"]["links"];
    string id = f.key.substr(f.key.rfind('/') + 1);
    int match = -1;
    for (int i = 0; i < int(links.size()); i++)
      if (links[i] == id) {
        if (match >= 0)
          return -1;
        match = i;
      }
    return match;
  }
  void manual(string op, int id = 0, int delta = 0) {
    if (engine || !net.ready)
      return;
    J d;
    if (id)
      d["id"] = id;
    if (delta)
      d["delta"] = delta;
    if (net.send(op, d))
      cue(op == "draw" ? "draw" : op == "turn" ? "tap" : "place");
  }
  void dismiss() {
    if (grab || !pressed.empty() || !peek.empty())
      clearSelection();
    else if (zoneSeat >= 0) {
      zoneSeat = zoneIndex = -1;
      suppressFlights = true;
      dirty = true;
    } else
      focusOn(-1);
  }
  void inspect() {
    auto f = under();
    if (!f || f->hidden || peek == f->key) {
      peek.clear();
      return;
    }
    peek = f->key;
  }
  void down() {
    if (settingsOpen) {
      for (const auto &sb : settingButtons)
        if (sb.r.has(mx, my)) {
          applySetting(sb.group, sb.value);
          return;
        }
      if (!settingsModalRect().has(mx, my))
        settingsOpen = false;
      return;
    }
    if (menuOpen) {
      for (const auto &mb : menuButtons)
        if (mb.r.has(mx, my)) {
          if (mb.action == 0) {
            menuTab = mb.value;
            menuError.clear();
            if (menuTab == 2) refreshLobby();
          } else if (mb.action == 1) {
            menuModeIdx = mb.value;
          } else if (mb.action == 2) {
            menuSeats = 2 + mb.value;
          } else if (mb.action == 3) {
            menuAllHumans = (mb.value == 1);
          } else if (mb.action == 4) {
            createFromMenu();
          } else if (mb.action == 5) {
            joinFromMenu();
          } else if (mb.action == 6) {
            refreshLobby();
          } else if (mb.action == 7 && mb.value >= 0 &&
                     mb.value < int(lobbyRooms.size())) {
            enterSavedRoom(lobbyRooms[mb.value].room,
                           lobbyRooms[mb.value].invite);
          } else if (mb.action == 8) {
            toggleSettings();
          } else if (mb.action == 9) {
            game.running = false;
          } else if (mb.action == 10) {
            remoteField = clamp(mb.value, 0, 3);
          } else if (mb.action == 11) {
            connectRemoteAuth(false);
          } else if (mb.action == 12) {
            connectRemoteAuth(true);
          } else if (mb.action == 13) {
            useLocalTable();
          } else if (mb.action == 14) {
            menuTab = -1;
            menuError.clear();
            menuStatus.clear();
          } else if (mb.action == 15) {
            if (net.hasLocalServer()) {
              useLocalTable();
            } else {
              menuError = "Run ./table to start a local server, or choose Play Online";
            }
          } else if (mb.action == 16) {
            menuTab = 3;
            menuError.clear();
            menuStatus.clear();
            addingConnection = savedServers.empty();
            if (remoteUrl.empty()) {
              remoteUrl = defaultServerUrl();
              remoteField = 1; // jump straight to Username
            }
          } else if (mb.action == 17) {
            addingConnection = true;
            remoteField = 1;
            remoteUrl = defaultServerUrl();
            remoteUser.clear();
            remotePass.clear();
            remoteInvite.clear();
            menuError.clear();
          } else if (mb.action == 18 && mb.value >= 0 &&
                     mb.value < int(savedServers.size())) {
            remoteUrl = savedServers[mb.value].url;
            remoteUser = savedServers[mb.value].user;
            remotePass.clear();
            remoteInvite.clear();
            remoteField = 2; // focus Password for quick sign-in
            addingConnection = true;
            menuError.clear();
          } else if (mb.action == 19 && mb.value >= 0 &&
                     mb.value < int(savedServers.size())) {
            savedServers.erase(savedServers.begin() + mb.value);
            saveSettings();
          } else if (mb.action == 20) {
            addingConnection = false;
            menuError.clear();
          }
          return;
        }
      return;
    }
    if (isLobbyWaiting()) {
      if (pauseStartRect.has(mx, my) && v()["allPresent"].asBool() &&
          !net.userName.empty() && net.userName == v()["host"].asString()) {
        startLobbyFromOverlay();
        return;
      }
      if (pauseCopyRect.has(mx, my) && !net.roomInvite.empty()) {
        SDL_SetClipboardText(net.roomInvite.c_str());
        return;
      }
      if (pauseMenuRect.has(mx, my)) {
        returnToMenu();
        return;
      }
      return;
    }
    if (diceActive) {
      diceActive = false;
      maybeOpenRespond();
      return;
    }
    if (!net.ready || n < 2 || n > 4)
      return;
    if (respondOpen && !historyOpen) {
      if (respondBtnRect.has(mx, my)) {
        dismissRespond(false);
        return;
      }
      if (respondPassRect.has(mx, my)) {
        dismissRespond(true);
        return;
      }
      return;
    }
    if (settingsButtonRect().has(mx, my)) {
      toggleSettings();
      return;
    }
    if (historyOpen) {
      if (historyCloseRect.has(mx, my) || !historyDrawerRect().has(mx, my))
        historyOpen = false;
      return;
    }
    if (focus < 0 && zoneSeat < 0) {
      if (historyTriggerRect.has(mx, my) || historyButtonRect().has(mx, my)) {
        toggleHistory();
        return;
      }
      for (const auto &pill : phasePills)
        if (pill.r.has(mx, my)) {
          if (engine)
            sendPlan("go", pill.point);
          return;
        }
    }
    if (auto preview = byKey(peek)) {
      const float cx = preview->p.x < 640 ? 914 : 337;
      peek.clear();
      if (abs(mx - cx) < 235 && my > 55 && my < 790)
        return;
    }
    if (panelRect().has(mx, my)) {
      if (focus >= 0 || zoneSeat >= 0) {
        if (my < panelRect().y + 62.f)
          dismiss();
        else if (focus >= 0) {
          expanded = !expanded;
          dirty = true;
        }
        return;
      }
      for (int i = 0; i < int(buttons.size()); i++)
        if (buttons[i].has(mx, my)) {
          answer(optionIds[i]);
          return;
        }
      if (!engine && my < panelRect().cy())
        manual(mx < panelRect().cx() ? "draw" : "pass");
      return;
    }
    if (auto f = under(); f && f->zone == "stack") {
      if (linked(*f) >= 0) {
        pressed = f->key;
        downX = mx;
        downY = my;
      } else {
        inspect();
      }
      return;
    }
    if (zoneSeat < 0)
      for (int i = 0; i < n; i++) {
        auto &s = region[i];
        int who = absSeat(i);
        if (s.header.has(mx, my)) {
          focusOn(focus == who ? -1 : who);
          return;
        }
        if (s.zones.has(mx, my)) {
          for (int j = 0; j < 4; j++)
            if (Layout::zone(s, j).has(mx, my)) {
              if (j == 1) {
                if (!engine && i == 0)
                  manual("draw");
                return;
              }
              if (!player(who)[zoneName(j)].empty()) {
                if (j == 0 && i == 0 && engine) {
                  if (auto f = under(); f && linked(*f) >= 0) {
                    answer(linked(*f));
                    return;
                  }
                }
                zoneSeat = who;
                zoneIndex = j;
                suppressFlights = true;
                dirty = true;
              }
              return;
            }
        }
      }
    if (auto f = under()) {
      if (f->count > 1) {
        focusOn(f->who);
        expanded = true;
        return;
      }
      if (zoneSeat >= 0) {
        inspect();
        return;
      }
      if ((f->who != net.me || stress) && linked(*f) < 0) {
        inspect();
        return;
      }
      pressed = f->key;
      downX = mx;
      downY = my;
      return;
    }
    if (zoneSeat >= 0) {
      dismiss();
      return;
    }
    for (int i = 0; i < n; i++)
      if (region[i].board.has(mx, my)) {
        int who = absSeat(i);
        focusOn(who == focus ? -1 : who);
        return;
      }
  }
  void up() {
    auto f = byKey(pressed);
    pressed.clear();
    bool dragging = grab;
    grab = false;
    if (!f || !net.ready)
      return;
    if (dragging && mx < region[0].board.x && f->who == net.me) {
      int idx = 0;
      for (auto &h : cards)
        if (h.zone == "hand" && h.key != f->key && h.p.y < my)
          idx++;
      if (engine && f->zone == "hand") {
        erase(order, f->key);
        order.insert(order.begin() + min(idx, int(order.size())), f->key);
        dirty = true;
      } else if (!engine)
        net.hand(f->num, idx);
      return;
    }
    if (engine) {
      int i = linked(*f);
      if (dragging && f->zone == "board" &&
          (declaringAttackers() || declaringBlockers())) {
        // Allow drag-to-attack / drag-to-block by dragging upward toward opponents.
        bool onOpponent = false;
        for (int s = 1; s < n; ++s)
          if (region[s].area.has(mx, my)) onOpponent = true;
        if (i >= 0 && (onOpponent || my < region[0].board.y + 40.f))
          answer(i);
        return;
      }
      if (dragging && !region[0].board.has(mx, my))
        return;
      if (i >= 0)
        answer(i);
      else if (!dragging && !f->hidden)
        peek = f->key;
    } else if (dragging) {
      Rect b = region[0].board;
      if (!b.has(mx, my))
        return;
      float pad = min(b.h * .31f, focus < 0 ? 76.f : 138.f) * .71f;
      Pose p{84 + (mx - b.x - pad) / (b.w - 2 * pad) * 1112,
             145 + (my - b.y - pad) / (b.h - 2 * pad) * 335,
             f->zone == "hand" ? 0 : f->p.a};
      if (net.place(f->num, p, SDL_GetModState() & SDL_KMOD_SHIFT))
        cue("place");
    } else if (f->zone == "board")
      manual("turn", f->num);
    else
      peek = f->key;
  }
  void toggleChoices() {
    if (!engine || focus >= 0 || zoneSeat >= 0 || !peek.empty() ||
        !TableCopy(v(), net.me).passing) return;
    browsing = !browsing;
    buttons.clear();
    optionIds.clear();
    page = 0;
  }
  void event(SDL_Event e) {
    if (e.type == SDL_EVENT_QUIT) {
      game.running = false;
      return;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      clearSelection();
      return;
    }
    if (e.type == SDL_EVENT_GAMEPAD_ADDED ||
        e.type == SDL_EVENT_GAMEPAD_REMOVED) {
      game.event(e);
      clearSelection();
      return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_L && !e.key.repeat &&
        !stress && !menuOpen) {
      clearSelection();
      net.toggle();
      return;
    }
    if (e.type == SDL_EVENT_TEXT_INPUT && typingInMenu() && e.text.text) {
      if (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI))
        return;
      if (menuTab == 1) {
        if (joinCode.size() < 32)
          joinCode += e.text.text;
      } else if (string *dst = activeRemoteField()) {
        size_t lim = remoteField == 0 ? 128 : remoteField == 1 ? 24 : 128;
        if (dst->size() < lim)
          *dst += e.text.text;
      }
      return;
    }
    if (menuOpen || isLobbyWaiting()) {
      if (e.type == SDL_EVENT_MOUSE_MOTION) {
        mx = e.motion.x;
        my = e.motion.y;
        game.controller = false;
      } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                 e.button.button == SDL_BUTTON_LEFT) {
        mx = e.button.x;
        my = e.button.y;
        game.controller = false;
        down();
      } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                 e.button.button == SDL_BUTTON_MIDDLE && typingInMenu()) {
        mx = e.button.x;
        my = e.button.y;
        down();
        string clip = readPasteText();
        if (!clip.empty()) {
          if (menuTab == 1)
            joinCode = clip.substr(0, 32);
          else if (string *dst = activeRemoteField()) {
            size_t lim = remoteField == 0 ? 128 : remoteField == 1 ? 24 : 128;
            *dst = clip.substr(0, lim);
          }
        }
      } else if (e.type == SDL_EVENT_KEY_DOWN) {
        auto k = e.key.key;
        const bool typing = typingInMenu();
        if (!e.key.repeat &&
            (k == SDLK_F2 || (k == SDLK_O && !typing))) {
          toggleSettings();
          return;
        }
        if (settingsOpen) {
          if (!e.key.repeat && k == SDLK_ESCAPE) settingsOpen = false;
          return;
        }
        const bool pasteMod = (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
        if (menuOpen && menuTab == 1) {
          if (k == SDLK_BACKSPACE && !joinCode.empty())
            joinCode.pop_back();
          else if (!e.key.repeat && (k == SDLK_RETURN || k == SDLK_KP_ENTER))
            joinFromMenu();
          else if (!e.key.repeat && k == SDLK_V && pasteMod) {
            string clip = readPasteText();
            if (!clip.empty())
              joinCode = clip.substr(0, 32);
          }
        } else if (menuOpen && menuTab == 3 &&
                   (addingConnection || savedServers.empty())) {
          string *dst = activeRemoteField();
          if (!e.key.repeat && k == SDLK_TAB) {
            remoteField = (remoteField + ((e.key.mod & SDL_KMOD_SHIFT) ? 3 : 1)) % 4;
          } else if (k == SDLK_BACKSPACE && dst && !dst->empty()) {
            dst->pop_back();
          } else if (!e.key.repeat && (k == SDLK_RETURN || k == SDLK_KP_ENTER)) {
            connectRemoteAuth(false);
          } else if (!e.key.repeat && k == SDLK_V && pasteMod && dst) {
            string clip = readPasteText();
            if (!clip.empty()) {
              size_t lim = remoteField == 0 ? 128 : remoteField == 1 ? 24 : 128;
              *dst = clip.substr(0, lim);
            }
          }
        }
      }
      return;
    }
    if (diceActive &&
        ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
          e.button.button == SDL_BUTTON_LEFT) ||
         (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
          (e.key.key == SDLK_SPACE || e.key.key == SDLK_ESCAPE)))) {
      diceActive = false;
      maybeOpenRespond();
      return;
    }
    if (respondOpen && !settingsOpen && !historyOpen &&
        e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
      auto k = e.key.key;
      if (k == SDLK_O || k == SDLK_F2) {
        toggleSettings();
        return;
      }
      if (k == SDLK_H && engine) {
        toggleHistory();
        return;
      }
      if (k == SDLK_R || k == SDLK_TAB || k == SDLK_ESCAPE) {
        dismissRespond(false);
        return;
      }
      if (k == SDLK_SPACE) {
        dismissRespond(true);
        return;
      }
      return;
    }
    if (!net.ready || n < 2 || n > 4)
      return;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
      if (game.controller && !pressed.empty())
        return;
      mx = e.motion.x;
      my = e.motion.y;
      game.controller = false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
        e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      if (game.controller && !pressed.empty()) {
        clearSelection();
        return;
      }
      mx = e.button.x;
      my = e.button.y;
      game.controller = false;
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (e.button.button == SDL_BUTTON_RIGHT) {
          if (grab || !pressed.empty())
            clearSelection();
          else if (!historyOpen && !settingsOpen && focus < 0 && zoneSeat < 0) {
            bool toggled = false;
            for (const auto &pill : phasePills)
              if (pill.r.has(mx, my) && pill.point != "turn") {
                if (engine)
                  sendPlan("stop", pill.point);
                toggled = true;
                break;
              }
            if (!toggled)
              inspect();
          } else
            inspect();
        }
        if (e.button.button == SDL_BUTTON_LEFT)
          down();
      } else if (e.button.button == SDL_BUTTON_LEFT) {
        if (!pressed.empty() && hypotf(mx - downX, my - downY) > 4)
          grab = true;
        up();
      }
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      if (historyOpen && historyDrawerRect().has(mx, my))
        historyScroll = max(0, historyScroll + int(e.wheel.y * 2));
      else if (panelRect().has(mx, my))
        page = max(0, page - int(e.wheel.y));
      else {
        spread = clamp(spread + e.wheel.y * 7, 26.f, 128.f);
        dirty = true;
      }
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
      if (!game.controller && !pressed.empty()) {
        clearSelection();
        return;
      }
      game.controller = true;
      switch (e.gbutton.button) {
      case SDL_GAMEPAD_BUTTON_SOUTH:
        if (pressed.empty())
          down();
        else
          up();
        break;
      case SDL_GAMEPAD_BUTTON_EAST:
        dismiss();
        break;
      case SDL_GAMEPAD_BUTTON_NORTH:
        inspect();
        break;
      case SDL_GAMEPAD_BUTTON_WEST:
        if (auto f = under();
            f && f->who == net.me && !engine && f->zone == "board")
          manual("turn", f->num);
        break;
      case SDL_GAMEPAD_BUTTON_BACK:
        toggleChoices();
        break;
      case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        if (engine)
          page++;
        else
          manual("draw");
        break;
      case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        page = max(page - 1, 0);
        break;
      }
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
      auto k = e.key.key;
      if (k == SDLK_O || k == SDLK_F2) {
        toggleSettings();
        return;
      }
      if (settingsOpen) {
        if (k == SDLK_ESCAPE)
          settingsOpen = false;
        return;
      }
      if (k == SDLK_H && engine) {
        toggleHistory();
        return;
      }
      if (k == SDLK_TAB)
        toggleChoices();
      if (k == SDLK_ESCAPE) {
        if (historyOpen)
          historyOpen = false;
        else if (browsing && peek.empty() && focus < 0 && zoneSeat < 0)
          toggleChoices();
        else
          dismiss();
      }
      if (k == SDLK_I)
        inspect();
      if (k == SDLK_E) {
        expanded = !expanded;
        dirty = true;
      }
      if (k == SDLK_M || k == SDLK_V) {
        game.action(char(k));
        saveSettings();
      }
      if (k == SDLK_SPACE && peek.empty() && focus < 0 && zoneSeat < 0) {
        if (!engine)
          manual("pass");
        else if (v()["priority"]["pass"].asBool())
          answer(0);
      }
      if (k >= SDLK_1 && k <= SDLK_4 && focus < 0 && zoneSeat < 0)
        if (int(k - SDLK_1) < int(optionIds.size()))
          answer(optionIds[k - SDLK_1]);
      if (k == SDLK_PAGEDOWN)
        page++;
      if (k == SDLK_PAGEUP)
        page = max(0, page - 1);
      if (!engine) {
        if (k == SDLK_R) {
          if (auto f = under(); f && f->who == net.me &&
                                (f->zone == "board" || f->zone == "hand"))
            manual("reveal", f->num);
        }
        if (k == SDLK_D)
          manual("draw");
        if (k == SDLK_S)
          manual("shuffle");
        if (k == SDLK_EQUALS || k == SDLK_MINUS)
          manual("life", 0, k == SDLK_EQUALS ? 1 : -1);
        if (auto f = under(); f && f->who == net.me) {
          if (k == SDLK_G && (f->zone == "board" || f->zone == "hand"))
            manual("discard", f->num);
          if (f->zone == "board") {
            if (k == SDLK_T)
              manual("turn", f->num);
            if (k == SDLK_F)
              manual("flip", f->num);
            if (k == SDLK_C)
              manual("counter", f->num,
                     (SDL_GetModState() & SDL_KMOD_SHIFT) ? -1 : 1);
          }
          if (k == SDLK_H)
            net.hand(f->num, int(v()["hand"].size()));
        }
      }
    }
    if (!pressed.empty() && !grab && hypotf(mx - downX, my - downY) > 4) {
      grab = true;
      cue("pickup");
    }
  }
};
int main(int argc, char **argv) try {
  Room room;
  room.stress = argc >= 2 && string(argv[1]) == "--stress";
  room.loadSettings();
  bool proof = room.stress && argc > 2 && string(argv[2]) == "--capture";
  bool bench = room.stress && argc > 2 && string(argv[2]) == "--bench";
  bool remoteArg = argc >= 2 && string(argv[1]) == "--remote";
  bool menuArg = argc >= 2 && string(argv[1]) == "--menu";
  bool standalone = (argc == 1);
  if (room.stress) {
    cin >> room.net.view;
    if (!room.v()["stress"].asBool() || room.v()["seats"].size() != 4)
      return 2;
    room.n = 4;
    room.engine = room.net.ready = true;
    room.net.me = 0;
  } else if (remoteArg) {
    room.net.startRemoteMenu();
    room.menuOpen = true;
    room.menuTab = 3;
    room.addingConnection = room.savedServers.empty();
  } else if (standalone) {
    // No CLI args required: open directly to the Play Locally / Play Online home menu.
    room.net.startRemoteMenu();
    room.menuOpen = true;
    room.menuTab = -1;
  } else if (!room.net.start(cin))
    return 2;
  if (!remoteArg && !standalone && (room.net.menuMode || menuArg)) {
    room.menuOpen = true;
    room.menuTab = -1;
    room.refreshLobby();
  }
  if (auto dir = getenv("HEARTH_FACES")) {
    ifstream mapping(string(dir) +
                     (room.stress ? "/stress.json" : "/names.json"));
    if (mapping)
      mapping >> room.names;
  }
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !TTF_Init())
    throw runtime_error(SDL_GetError());
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  auto window = SDL_CreateWindow("Hearth   ·   Multiplayer", 1280, 800,
                                 SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window)
    throw runtime_error(SDL_GetError());
  if (room.net.menuMode)
    SDL_StartTextInput(window);
  auto context = SDL_GL_CreateContext(window);
  if (!context)
    throw runtime_error(SDL_GetError());
  SDL_GL_SetSwapInterval(bench || proof ? 0 : 1);
  // Load all training prints in fixed order. Never key requests on a seat view.
  faces.start(!room.stress && !room.names.empty() ? int(room.names.size())
                                                  : 40);
  setup();
  CardAudio::init();
  int frame = 0;
  Uint64 last = SDL_GetTicksNS();
  bool titled = false;
  BenchmarkTarget output(bench), desktop(proof);
  if (proof) glBindFramebuffer(GL_FRAMEBUFFER, 0);
  ofstream samples;
  if (bench) {
    samples.open("evidence/UX2/stress.csv");
    samples
        << "frame,width,height,interval_ms,cpu_submit_ms,gpu_frame,gpu_ms\n";
  }
  while (game.running) {
    auto start = SDL_GetTicksNS();
    float dt = (start - last) * 1e-9;
    last = start;
    int w, h, ww, wh;
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w < 1 || h < 1 || ww < 1 || wh < 1) {
      SDL_PumpEvents();
      SDL_Delay(40);
      continue;
    }
    output.begin(w, h);
    if (proof && frame >= 210) desktop.begin(w, h);
    float scale = min(w / 1280.f, h / 800.f);
    if (width != w / scale || height != h / scale) {
      room.dirty = true;
      room.suppressFlights = true;
      room.director.clearVisualsOnly();
    }
    width = w / scale;
    height = h / scale;
    glViewport(0, 0, w, h);
    room.sync();
    bool changed = room.dirty;
    room.rebuild();
    if (room.net.ready && !titled) {
      string name = room.player(room.net.me)["name"].asString();
      SDL_SetWindowTitle(window, ("Hearth   ·   " + name + "   /   " +
                                  (room.stress   ? "Crowded table"
                                   : room.engine ? "Commander"
                                                 : "Free play"))
                                     .c_str());
      titled = true;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 &&
          !e.key.repeat)
        SDL_SetWindowFullscreen(
            window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
      auto convert = [&](float &x, float &y) {
        x = (x / ww - .5f) * width + 640;
        y = (y / wh - .5f) * height + 400;
      };
      if (e.type == SDL_EVENT_MOUSE_MOTION)
        convert(e.motion.x, e.motion.y);
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
          e.type == SDL_EVENT_MOUSE_BUTTON_UP)
        convert(e.button.x, e.button.y);
      if (room.net.ready && (changed || room.dirty) &&
          (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           e.type == SDL_EVENT_KEY_DOWN ||
           e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN))
        continue;
      room.event(e);
    }
    if (game.pad) {
      game.mx = room.mx;
      game.my = room.my;
      game.cursor(min(dt, .05f), (Layout::seatSpan(width) - 1248) * .5f);
      if (game.controller) {
        room.mx = game.mx;
        room.my = game.my;
        if (!room.pressed.empty() &&
            hypotf(room.mx - room.downX, room.my - room.downY) > 4)
          room.grab = true;
      }
    }
    faces.pump();
    if (labels.size() > 420) {
      for (auto &[key, text] : labels)
        glDeleteTextures(1, &text.id);
      labels.clear();
    }
    if (faces.done() && room.net.ready)
      frame++;
    if (game.motion < Reduced)
      timeNow += dt;
    if (proof || bench) {
      if (frame == 100)
        room.focusOn(1);
      if (frame == 160) {
        room.expanded = true;
        room.dirty = true;
      }
      if (frame == 230)
        room.focusOn(-1);
      if (bench) {
        room.mx = 640 + 550 * sin(frame * .031);
        room.my = 170 + 96 * cos(frame * .023);
      }
    }
    output.startTimer(frame);
    room.draw(dt);
    output.present(frame);
    const auto submitted = SDL_GetTicksNS();
    if (proof) {
      if (frame == 75)
        capture(w, h, "crowded", "UX2");
      if (frame == 145)
        capture(w, h, "focus", "UX2");
      if (frame == 210) {
        capture(w, h, "expanded", "UX2");
      }
      if (frame == 260) {
        capture(w, h, "desktop", "UX2");
        break;
      }
    }
    if (bench && frame > 30) {
      samples << frame << "," << w << "," << h << "," << dt * 1000 << ","
              << (submitted - start) / 1e6 << "," << frame - 15 << ","
              << output.delayed(frame) / 1e6 << "\n";
      if (frame == 1230)
        break;
    }
    if (!room.stress && frame == 60 && getenv("HEARTH_CAPTURE")) {
      capture(w, h, "live-" + to_string(room.n) + "-" + to_string(room.net.me),
              "UX2");
      break;
    }
    SDL_GL_SwapWindow(window);
  }
  if (room.net.menuMode)
    room.net.leaveRoom(game.table);
  faces.stop();
  CardAudio::shutdown();
  if (game.pad)
    SDL_CloseGamepad(game.pad);
  for (auto f : fonts)
    TTF_CloseFont(f);
  TTF_Quit();
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
} catch (const exception &e) {
  cerr << e.what() << endl;
  return 1;
}
