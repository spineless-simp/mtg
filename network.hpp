#pragma once
#include <condition_variable>
#include <curl/curl.h>
#include <deque>
#include <json/json.h>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>
using J = Json::Value;
struct Link {
  std::mutex guard;
  std::condition_variable wake;
  std::thread worker;
  std::deque<J> queue;
  J snapshot;
  int moving = 0;
  std::string warning;
  bool connected = false, offline = false, stop = false, hasRoom = false;
  J savedConfig;
  int generation = 0;
  // Only chain local input across our own acknowledged revisions.
  int ownFrom = -1, ownTo = -1;
  static size_t append(char *data, size_t size, size_t count, void *dest) {
    auto &out = *static_cast<std::string *>(dest);
    if (out.size() + size * count > 262144)
      return 0;
    out.append(data, size * count);
    return size * count;
  }
  static std::string endpoint(const J &config) {
    if (config["url"].isString() && !config["url"].asString().empty()) {
      std::string u = config["url"].asString();
      while (!u.empty() && std::isspace(static_cast<unsigned char>(u.back())))
        u.pop_back();
      while (!u.empty() && std::isspace(static_cast<unsigned char>(u.front())))
        u.erase(u.begin());
      if (u.find("://") == std::string::npos)
        u = "https://" + u;
      if (!u.empty() && u.back() != '/')
        u.push_back('/');
      return u;
    }
    return "https://127.0.0.1:" + config["port"].asString() + "/";
  }
  static bool isRemote(const J &config) {
    if (!config["url"].isString() || config["url"].asString().empty())
      return false;
    std::string u = endpoint(config);
    return u.rfind("https://127.0.0.1:", 0) != 0 &&
           u.rfind("http://127.0.0.1:", 0) != 0;
  }
  static J rpc(const J &config, J msg) {
    J result;
    std::string url = endpoint(config),
                cert = config["cert"].isString() ? config["cert"].asString() : "";
    bool remote = isRemote(config);
    msg["v"] = 2;
    if (!msg.isMember("token") && config["token"].isString() &&
        !config["token"].asString().empty())
      msg["token"] = config["token"];
    std::string body = Json::writeString(Json::StreamWriterBuilder(), msg), out;
    auto headers = curl_slist_append(nullptr, "Content-Type: application/json");
    CURL *http = curl_easy_init();
    if (http) {
      curl_easy_setopt(http, CURLOPT_URL, url.c_str());
      if (!remote)
        curl_easy_setopt(http, CURLOPT_PROXY, "");
      if (!cert.empty())
        curl_easy_setopt(http, CURLOPT_CAINFO, cert.c_str());
      curl_easy_setopt(http, CURLOPT_HTTPHEADER, headers);
      curl_easy_setopt(http, CURLOPT_POSTFIELDS, body.c_str());
      curl_easy_setopt(http, CURLOPT_WRITEFUNCTION, append);
      curl_easy_setopt(http, CURLOPT_WRITEDATA, &out);
      curl_easy_setopt(http, CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(http, CURLOPT_TIMEOUT_MS, remote ? 10000L : 5000L);
      if (curl_easy_perform(http) == CURLE_OK) {
        std::istringstream input(out);
        std::string err;
        Json::parseFromStream(Json::CharReaderBuilder(), input, &result, &err);
      }
      curl_easy_cleanup(http);
    }
    curl_slist_free_all(headers);
    if (!result.isObject())
      result["error"] = "Server unreachable";
    return result;
  }
  void setEndpoint(J config) {
    std::lock_guard lock(guard);
    savedConfig = std::move(config);
    hasRoom = savedConfig.isMember("room") &&
              !savedConfig["room"].asString().empty();
    generation++;
    ownFrom = ownTo = -1;
    connected = false;
    offline = false;
    queue.clear();
    snapshot = J{};
    warning.clear();
    wake.notify_one();
  }
  void setRoom(const std::string &room) {
    std::lock_guard lock(guard);
    savedConfig["room"] = room;
    hasRoom = !room.empty();
    generation++;
    ownFrom = ownTo = -1;
    connected = false;
    offline = false;
    queue.clear();
    snapshot = J{};
    warning.clear();
    wake.notify_one();
  }
  void start(J config) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    savedConfig = config;
    hasRoom = config.isMember("room") && !config["room"].asString().empty();
    worker = std::thread([this] {
      std::string activeUrl;
      auto headers =
          curl_slist_append(nullptr, "Content-Type: application/json");
      CURL *http = nullptr;
      std::unique_lock lock(guard);
      while (!stop) {
        if (offline || !hasRoom) {
          if (http)
            curl_easy_cleanup(http);
          http = nullptr;
          activeUrl.clear();
          wake.wait(lock, [&] { return (!offline && hasRoom) || stop; });
          continue;
        }
        std::string url = endpoint(savedConfig);
        std::string cert = savedConfig["cert"].isString()
                               ? savedConfig["cert"].asString()
                               : "";
        bool remote = isRemote(savedConfig);
        J msg;
        if (queue.empty())
          msg["op"] = "view";
        else {
          msg = queue.front();
          queue.pop_front();
        }
        if (msg.isMember("cmd") &&
            (msg["cmd"] == "place" || msg["cmd"] == "hand"))
          moving = msg["id"].asInt();
        msg["v"] = 2;
        msg["room"] = savedConfig["room"];
        msg["token"] = savedConfig["token"];
        int epoch = generation;
        lock.unlock();
        if (http && activeUrl != url) {
          curl_easy_cleanup(http);
          http = nullptr;
        }
        if (!http) {
          http = curl_easy_init();
          activeUrl = url;
          curl_easy_setopt(http, CURLOPT_URL, url.c_str());
          if (!remote)
            curl_easy_setopt(http, CURLOPT_PROXY, "");
          if (!cert.empty())
            curl_easy_setopt(http, CURLOPT_CAINFO, cert.c_str());
          curl_easy_setopt(http, CURLOPT_HTTPHEADER, headers);
          curl_easy_setopt(http, CURLOPT_WRITEFUNCTION, append);
          curl_easy_setopt(http, CURLOPT_NOSIGNAL, 1L);
          curl_easy_setopt(http, CURLOPT_TIMEOUT_MS, remote ? 4500L : 1800L);
        }
        std::string body = Json::writeString(Json::StreamWriterBuilder(), msg),
                    out;
        curl_easy_setopt(http, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(http, CURLOPT_WRITEDATA, &out);
        J result;
        std::string err;
        std::istringstream input;
        bool ok;
#ifdef HEARTH_TEST_TRANSPORT
        if (std::getenv("HEARTH_TEST_TX")) {
          static FILE *tx =
              fdopen(std::atoi(std::getenv("HEARTH_TEST_TX")), "w");
          static FILE *rx =
              fdopen(std::atoi(std::getenv("HEARTH_TEST_RX")), "r");
          Json::StreamWriterBuilder compact;
          compact["indentation"] = "";
          fprintf(tx, "%s\n", Json::writeString(compact, msg).c_str());
          fflush(tx);
          char *line = nullptr;
          size_t size = 0;
          ok = getline(&line, &size, rx) > 0;
          if (ok)
            out.assign(line);
          free(line);
        } else
#endif
          ok = curl_easy_perform(http) == CURLE_OK;
        input.str(out);
        ok = ok && Json::parseFromStream(Json::CharReaderBuilder(), input,
                                         &result, &err);
        lock.lock();
        moving = 0;
        if (epoch != generation)
          continue;
        if (!ok || !result["seats"].isArray()) {
          warning = ok ? result["error"].asString() : "Connection lost";
          queue.clear();
          ownFrom = ownTo = -1;
          if (!ok || msg["op"] == "view")
            connected = false;
        } else {
          int revision = result["rev"].asInt();
          if (msg["op"] == "action") {
            int base = msg["rev"].asInt();
            if (ownTo != base)
              ownFrom = base;
            ownTo = revision;
            for (auto &pending : queue) {
              if (pending["rev"].asInt() != base)
                continue;
              // A stop immediately followed by Go (or Keep then cast) may
              // already be queued. Chain only our private acknowledgement
              // at this same rendered decision. Never retarget a pass.
              if (pending.isMember("sequence")) {
                bool revoke = pending.isMember("mode") &&
                              (pending["mode"] == "cancel" || pending["mode"] == "hold");
                if (msg["cmd"] == "plan" && (revision == base || revoke) &&
                    pending["sequence"] == result["sequence"] &&
                    pending["planVersion"] == msg["planVersion"] &&
                    msg["context"] == result["priority"]["context"])
                  pending["planVersion"] = result["priority"]["version"];
                continue;
              }
              pending["rev"] = revision;
            }
          } else if (revision != ownTo)
            ownFrom = ownTo = -1;
          snapshot = std::move(result);
          connected = true;
        }
        wake.wait_for(lock,
                      std::chrono::milliseconds(!connected ? 450
                                                : remote   ? 120
                                                           : 65),
                      [&] { return stop || offline || !queue.empty(); });
      }
      if (http)
        curl_easy_cleanup(http);
      curl_slist_free_all(headers);
    });
  }
  void toggle() {
    std::lock_guard lock(guard);
    offline = !offline;
    generation++;
    ownFrom = ownTo = -1;
    connected = false;
    queue.clear();
    wake.notify_one();
  }
  bool send(J msg, int rev) {
    std::lock_guard lock(guard);
    if (!connected || queue.size() > 12)
      return false;
    static std::mt19937_64 rng(std::random_device{}());
    msg["rev"] = !msg.isMember("sequence") && ownFrom >= 0 && rev >= ownFrom &&
                         rev < ownTo
                     ? ownTo
                     : rev;
    msg["request"] = std::to_string(rng()) + "-" + std::to_string(rng());
    msg["op"] = "action";
    queue.push_back(msg);
    wake.notify_one();
    return true;
  }
  ~Link() {
    if (!worker.joinable())
      return;
    {
      std::lock_guard lock(guard);
      stop = true;
      wake.notify_one();
    }
    worker.join();
    curl_global_cleanup();
  }
};
