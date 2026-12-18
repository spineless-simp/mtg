#pragma once
#include "../gesture.hpp"
#include "layout.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace Anim {
constexpr float kPi = 3.14159265f;
constexpr size_t kMaxTransients = 24;

inline float easeOutCubic(float u) {
  u = std::clamp(u, 0.f, 1.f);
  float inv = 1.f - u;
  return 1.f - inv * inv * inv;
}

inline float easeOutBack(float u) {
  u = std::clamp(u, 0.f, 1.f);
  constexpr float c1 = 1.70158f;
  constexpr float c3 = c1 + 1.f;
  float x = u - 1.f;
  return 1.f + c3 * x * x * x + c1 * x * x;
}

struct SnapshotCard {
  std::string key, id, source, zone, name;
  int who = -1, slot = 0;
  bool hidden = false, tapped = false;
  Pose p{};
  float w = 0;
};

struct Tween {
  Pose from{}, to{}, cur{};
  float fromW = 0, toW = 0, curW = 0;
  float elapsed = 0, duration = 0, arcZ = 0, pulseScale = 0;
  float flash = 0; // brief highlight when tapping/untapping/arriving
  bool tapSwing = false;
  bool settled = true;

  void start(Pose startP, float startW, Pose endP, float endW, float dur,
             float arc = 0, float pulse = 0, bool tap = false,
             float flashAmt = 0) {
    from = startP;
    fromW = startW;
    to = endP;
    toW = endW;
    elapsed = 0;
    duration = std::max(0.f, dur);
    arcZ = arc;
    pulseScale = pulse;
    tapSwing = tap;
    flash = std::max(flash, flashAmt);
    if (duration <= 1e-4f) {
      cur = to;
      curW = toW;
      settled = true;
    } else {
      cur = from;
      curW = fromW;
      settled = false;
    }
  }

  // Returns extra lift z above resting plane for this frame.
  float advance(float dt, bool instant) {
    flash = std::max(0.f, flash - dt * (instant ? 100.f : 2.1f));
    if (instant || settled || duration <= 1e-4f) {
      cur = to;
      curW = toW;
      settled = true;
      return 0.f;
    }
    elapsed += std::max(0.f, dt);
    float u = std::clamp(elapsed / duration, 0.f, 1.f);
    float e = tapSwing ? easeOutBack(u) : easeOutCubic(u);
    cur = {lerp(from.x, to.x, e), lerp(from.y, to.y, e),
           lerp(from.a, to.a, e)};
    curW = lerp(fromW, toW, easeOutCubic(u));
    float lift = arcZ * std::sin(kPi * u);
    curW *= 1.f + pulseScale * std::sin(kPi * u);
    if (u >= 1.f) {
      cur = to;
      curW = toW;
      settled = true;
    }
    return lift;
  }
};

struct Ghost {
  int slot = 0, who = -1;
  bool hidden = false;
  std::string name;
  Pose from{}, to{}, cur{};
  float fromW = 48, toW = 48, curW = 48;
  float delay = 0, elapsed = 0, duration = 0.34f, arcZ = 24.f;
  float lift = 0, alpha = 1.f;
  bool fadeOut = false;

  bool active() const { return elapsed >= 0; }
  bool advance(float dt) {
    if (delay > 0) {
      delay -= dt;
      if (delay >= 0)
        return true;
      dt = -delay;
      delay = 0;
    }
    elapsed += std::max(0.f, dt);
    float u = std::clamp(elapsed / std::max(0.01f, duration), 0.f, 1.f);
    float e = easeOutCubic(u);
    cur = {lerp(from.x, to.x, e), lerp(from.y, to.y, e),
           lerp(from.a, to.a, e)};
    curW = lerp(fromW, toW, e);
    lift = arcZ * std::sin(kPi * u);
    alpha = fadeOut ? (1.f - u * u) : 1.f;
    return u < 1.f;
  }
};

struct Director {
  std::map<std::string, Tween> tweens;
  std::vector<SnapshotCard> prev;
  std::vector<int> prevHand, prevDeck;
  std::vector<Ghost> ghosts;
  int lastTurn = -1;
  float turnPulse = 0; // 0..1 sweep when active player changes
  float speed = 1.f;   // 0.5x..2.0x animation playback multiplier
  bool primed = false;

  void reset() {
    tweens.clear();
    prev.clear();
    prevHand.clear();
    prevDeck.clear();
    ghosts.clear();
    turnPulse = 0;
    primed = false;
  }

  void clearVisualsOnly() {
    tweens.clear();
    ghosts.clear();
    turnPulse = 0;
  }

  float scaleDur(Motion motion, float natural) const {
    if (motion == Instant)
      return 0.f;
    if (motion == Reduced)
      return natural * 0.45f;
    return natural;
  }

  void pushGhost(Ghost g) {
    if (ghosts.size() >= kMaxTransients)
      ghosts.erase(ghosts.begin());
    ghosts.push_back(std::move(g));
  }

  void step(float dt, Motion motion) {
    if (motion == Instant) {
      ghosts.clear();
      turnPulse = 0;
    } else {
      float sdt = std::max(0.f, dt) * std::clamp(speed, 0.25f, 4.f);
      turnPulse = std::max(0.f, turnPulse - sdt * (motion == Reduced ? 2.4f : 1.35f));
      std::erase_if(ghosts, [&](Ghost &g) { return !g.advance(sdt); });
    }
  }

  Pose currentPose(const std::string &key, Pose fallback) const {
    auto it = tweens.find(key);
    return it == tweens.end() ? fallback : it->second.cur;
  }

  float currentWidth(const std::string &key, float fallback) const {
    auto it = tweens.find(key);
    return it == tweens.end() ? fallback : it->second.curW;
  }

  void recordTurn(int activeTurn, Motion motion) {
    if (activeTurn >= 0 && lastTurn >= 0 && activeTurn != lastTurn &&
        motion != Instant)
      turnPulse = 1.f;
    lastTurn = activeTurn;
  }

  // Reconcile the newly built snapshot cards against the previous snapshot.
  // Never blocks or delays user input; all transitions are purely visual.
  void reconcile(const std::vector<SnapshotCard> &next,
                 const std::vector<int> &handCounts,
                 const std::vector<int> &deckCounts,
                 const std::vector<Pose> &handAnchors,
                 const std::vector<Pose> &deckAnchors,
                 const std::vector<Pose> &graveAnchors,
                 const std::vector<Pose> &exileAnchors,
                 Motion motion, bool allowFlights) {
    const bool first = !primed || prevHand.size() != handCounts.size() ||
                       prevDeck.size() != deckCounts.size();
    const bool animate = allowFlights && !first && motion != Instant;
    const bool reduced = motion == Reduced;

    // Index previous cards by key and by visible object id/name for cross-zone matching.
    std::map<std::string, const SnapshotCard *> prevByKey, prevById;
    for (const auto &c : prev) {
      prevByKey[c.key] = &c;
      if (!c.hidden && !c.id.empty())
        prevById[c.id] = &c;
    }

    // Track which previous cards were claimed by a live destination card.
    std::map<std::string, bool> claimed;

    // Helper: pick a hand/deck anchor for seat who safely.
    auto safeAnchor = [](const std::vector<Pose> &list, int who) -> Pose {
      if (who >= 0 && who < int(list.size()))
        return list[who];
      return {640, 400, 0};
    };

    // Match new cards against previous cards (same key first, then cross-zone ID,
    // then disappearing stack/hand origin for opponents and spells).
    std::map<std::string, Tween> nextTweens;
    std::map<std::string, bool> matchedNew;

    // 1. Exact same key (slide, tap, untap).
    for (const auto &c : next) {
      auto pk = prevByKey.find(c.key);
      if (pk == prevByKey.end())
        continue;
      matchedNew[c.key] = true;
      claimed[pk->second->key] = true;
      const auto *old = pk->second;
      Tween tw;
      auto curIt = tweens.find(c.key);
      Pose startP = curIt != tweens.end() ? curIt->second.cur : old->p;
      float startW = curIt != tweens.end() ? curIt->second.curW : old->w;
      float oldFlash = curIt != tweens.end() ? curIt->second.flash : 0.f;
      bool angleChanged = std::abs(c.p.a - old->p.a) > 20.f;
      bool posChanged =
          std::hypot(c.p.x - old->p.x, c.p.y - old->p.y) > 2.5f ||
          std::abs(c.w - old->w) > 1.5f;
      if (animate && angleChanged && c.zone == "board") {
        // Dedicated tap / untap swing with subtle lift and glow for ALL seats.
        tw.start(startP, startW, c.p, c.w, scaleDur(motion, 0.27f),
                 reduced ? 4.f : 16.f, reduced ? 0.02f : 0.08f, true, 0.85f);
      } else if (animate && (posChanged || angleChanged)) {
        tw.start(startP, startW, c.p, c.w, scaleDur(motion, 0.24f),
                 reduced ? 0.f : 3.f, 0.f, false, oldFlash);
      } else if (animate && curIt != tweens.end() && !curIt->second.settled) {
        // Keep ongoing cross-zone flight or tap swing running across unrelated updates.
        tw = curIt->second;
      } else {
        tw.start(c.p, c.w, c.p, c.w, 0.f, 0.f, 0.f, false, oldFlash);
      }
      nextTweens[c.key] = tw;
    }

    // 2. Cross-zone exact card ID match (hand->board, board->discard, etc.).
    for (const auto &c : next) {
      if (matchedNew[c.key] || c.hidden || c.id.empty())
        continue;
      auto pi = prevById.find(c.id);
      if (pi == prevById.end() || claimed[pi->second->key])
        continue;
      const auto *old = pi->second;
      matchedNew[c.key] = true;
      claimed[old->key] = true;
      Tween tw;
      auto curIt = tweens.find(old->key);
      Pose startP = curIt != tweens.end() ? curIt->second.cur : old->p;
      float startW = curIt != tweens.end() ? curIt->second.curW : old->w;
      if (animate) {
        tw.start(startP, startW, c.p, c.w, scaleDur(motion, 0.36f),
                 reduced ? 6.f : 28.f, reduced ? 0.02f : 0.12f, false, 0.7f);
      } else {
        tw.start(c.p, c.w, c.p, c.w, 0.f);
      }
      nextTweens[c.key] = tw;
    }

    // 3. Remaining newly appeared cards (e.g., resolving stack spell -> board/discard
    //    with new permanent UUID, opponent land/spell from hidden hand, ability -> stack,
    //    or newly created token).
    for (const auto &c : next) {
      if (matchedNew[c.key])
        continue;
      Tween tw;
      if (!animate) {
        tw.start(c.p, c.w, c.p, c.w, 0.f);
        nextTweens[c.key] = tw;
        continue;
      }

      // 3a. Match a disappearing stack spell/ability by exact source UUID, then (name, who).
      const SnapshotCard *origin = nullptr;
      if (c.zone == "board" || c.zone == "discard" || c.zone == "exile") {
        if (!c.id.empty()) {
          for (const auto &old : prev) {
            if (claimed[old.key] || old.zone != "stack" || old.hidden)
              continue;
            if (!old.source.empty() && old.source == c.id) {
              origin = &old;
              break;
            }
          }
        }
        if (!origin && !c.hidden) {
          for (const auto &old : prev) {
            if (claimed[old.key] || old.zone != "stack" || old.hidden)
              continue;
            if (old.name == c.name && (old.who == c.who || old.who < 0)) {
              origin = &old;
              break;
            }
          }
        }
      }
      // 3b. Match an ability entering the stack from its exact source permanent on board.
      if (!origin && c.zone == "stack" && !c.hidden) {
        if (!c.source.empty()) {
          for (const auto &old : prev) {
            if (old.zone == "board" && !old.hidden && old.id == c.source) {
              origin = &old;
              break;
            }
          }
        }
        if (!origin) {
          std::string base = c.name;
          if (auto dot = base.find(" · "); dot != std::string::npos)
            base.erase(dot);
          for (const auto &old : prev) {
            if (old.zone == "board" && old.who == c.who && !old.hidden &&
                old.name == base) {
              origin = &old;
              break;
            }
          }
        }
      }
      if (origin) {
        claimed[origin->key] = true;
        auto curIt = tweens.find(origin->key);
        Pose startP = curIt != tweens.end() ? curIt->second.cur : origin->p;
        float startW =
            curIt != tweens.end() ? curIt->second.curW : origin->w;
        tw.start(startP, startW, c.p, c.w, scaleDur(motion, 0.36f),
                 reduced ? 6.f : 32.f, reduced ? 0.02f : 0.12f, false, 0.75f);
      } else if ((c.zone == "board" || c.zone == "stack") && c.who >= 0 &&
                 c.who < int(handCounts.size()) &&
                 prevHand[c.who] + std::max(0, prevDeck[c.who] - deckCounts[c.who]) >
                     handCounts[c.who]) {
        // Played/cast from a hidden hand (opponents!), including draw+cast coalescing.
        Pose startP = safeAnchor(handAnchors, c.who);
        tw.start(startP, 48.f, c.p, c.w, scaleDur(motion, 0.36f),
                 reduced ? 6.f : 28.f, reduced ? 0.02f : 0.12f, false, 0.7f);
      } else if (c.zone == "hand" && c.who >= 0 &&
                 c.who < int(deckCounts.size()) &&
                 deckCounts[c.who] < prevDeck[c.who]) {
        // Local player drew a card into their own hand.
        Pose startP = safeAnchor(deckAnchors, c.who);
        tw.start(startP, 48.f, c.p, c.w, scaleDur(motion, 0.36f),
                 reduced ? 5.f : 24.f, reduced ? 0.02f : 0.08f, false, 0.5f);
      } else if (c.zone == "board" || c.zone == "stack") {
        // Token or unexpected entrance: gentle settle from slightly above.
        Pose startP = {c.p.x, c.p.y - (reduced ? 6.f : 20.f), c.p.a};
        tw.start(startP, c.w * (reduced ? 1.04f : 1.18f), c.p, c.w,
                 scaleDur(motion, 0.28f), reduced ? 4.f : 14.f, 0.f, false,
                 0.65f);
      } else {
        tw.start(c.p, c.w, c.p, c.w, 0.f);
      }
      nextTweens[c.key] = tw;
    }

    // 4. Departing cards without a live destination (e.g. shuffled to library,
    //    bounced to opponent's hidden hand, or removed from stack/board).
    if (animate) {
      for (const auto &old : prev) {
        if (claimed[old.key])
          continue;
        if (old.zone != "board" && old.zone != "stack" &&
            old.zone != "discard" && old.zone != "exile" && old.zone != "hand")
          continue;
        auto curIt = tweens.find(old.key);
        Pose startP = curIt != tweens.end() ? curIt->second.cur : old.p;
        float startW = curIt != tweens.end() ? curIt->second.curW : old.w;
        Pose dest = startP;
        float destW = std::min(46.f, startW);
        bool fade = false;
        if (old.who >= 0 && old.who < int(deckCounts.size()) &&
            deckCounts[old.who] > prevDeck[old.who]) {
          dest = safeAnchor(deckAnchors, old.who);
        } else if (old.who >= 0 && old.who < int(handCounts.size()) &&
                   handCounts[old.who] > prevHand[old.who]) {
          dest = safeAnchor(handAnchors, old.who);
        } else if (old.zone == "board" || old.zone == "stack") {
          dest = safeAnchor(old.zone == "board" ? graveAnchors : exileAnchors,
                            old.who);
          fade = true;
        } else {
          continue;
        }
        Ghost g;
        g.slot = old.slot;
        g.who = old.who;
        g.hidden = old.hidden;
        g.name = old.name;
        g.from = startP;
        g.to = dest;
        g.cur = startP;
        g.fromW = startW;
        g.toW = destW;
        g.curW = startW;
        g.duration = scaleDur(motion, 0.34f);
        g.arcZ = reduced ? 4.f : 20.f;
        g.fadeOut = fade;
        pushGhost(std::move(g));
      }

      // 5. Opponent draws (face-down transient flights from Library to hand fan).
      for (int who = 0; who < int(handCounts.size()); ++who) {
        int deckDrop = prevDeck[who] - deckCounts[who];
        if (deckDrop <= 0)
          continue;
        int enteredFromHand = 0;
        for (const auto &c : next) {
          if (c.who == who && !prevByKey.count(c.key) &&
              (c.zone == "board" || c.zone == "stack") &&
              (c.id.empty() || !prevById.count(c.id)))
            ++enteredFromHand;
        }
        int drew = std::min(
            deckDrop,
            std::max(0, (handCounts[who] - prevHand[who]) + enteredFromHand));
        if (drew <= 0)
          continue;
        // Skip local player if their drawn cards already animated into hand above.
        bool localHadNewHand = std::any_of(next.begin(), next.end(), [&](const auto &c) {
          return c.zone == "hand" && c.who == who && !prevByKey.count(c.key);
        });
        if (localHadNewHand)
          continue;
        drew = std::min(drew, 7);
        Pose src = safeAnchor(deckAnchors, who);
        Pose dst = safeAnchor(handAnchors, who);
        for (int i = 0; i < drew; ++i) {
          Ghost g;
          g.slot = 0;
          g.who = who;
          g.hidden = true;
          g.from = src;
          g.to = {dst.x + (i - (drew - 1) * 0.5f) * 10.f, dst.y, 0.f};
          g.cur = src;
          g.fromW = 44.f;
          g.toW = 44.f;
          g.curW = 44.f;
          g.delay = reduced ? 0.f : i * 0.045f;
          g.duration = scaleDur(motion, 0.32f);
          g.arcZ = reduced ? 4.f : 22.f;
          pushGhost(std::move(g));
        }
      }
    }

    tweens = std::move(nextTweens);
    prev = next;
    prevHand = handCounts;
    prevDeck = deckCounts;
    primed = true;
  }
};
} // namespace Anim
