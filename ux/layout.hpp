#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace Layout {
struct Rect {
  float x{}, y{}, w{}, h{};
  float cx() const { return x + w * .5f; }
  float cy() const { return y + h * .5f; }
  bool has(float px, float py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
  }
};
struct Seat {
  Rect area, header, board, zones;
};
inline Seat partition(Rect r, float rail) {
  return {r,
          {r.x, r.y, r.w, 36},
          {r.x, r.y + 36, r.w - rail - 6, r.h - 36},
          {r.x + r.w - rail, r.y + 36, rail, r.h - 36}};
}

inline float seatSpan(float viewport) {
  return std::clamp(viewport - 32, 1248.f, 1840.f);
}

inline constexpr float kCenterBarH = 38.f;
inline constexpr float kLocalHandW = 180.f;
inline constexpr float kLocalRailW = 264.f;
inline constexpr float kLocalPanelH = 202.f;

inline float tableSplit(int n) {
  return n == 2 ? 282.f : n == 3 ? 290.f : 298.f;
}

inline Rect centerBar(int n, float viewport = 1280) {
  const float span = seatSpan(viewport);
  const float left = 640 - span / 2;
  return {left, tableSplit(n), span, kCenterBarH};
}

inline Rect localHand(int n, int focus = -1, float viewport = 1280) {
  const float span = seatSpan(viewport);
  const float left = 640 - span / 2;
  if (focus >= 0 && focus < n)
    return {left, 42, kLocalHandW, 752};
  const float top = tableSplit(n) + kCenterBarH + 4.f + 36.f;
  return {left, top, kLocalHandW, 794.f - top};
}

inline Rect localPanel(int n, int focus = -1, float viewport = 1280) {
  const float span = seatSpan(viewport);
  const float left = 640 - span / 2;
  if (focus >= 0 && focus < n)
    return {left + span - kLocalRailW, 794.f - kLocalPanelH, kLocalRailW,
            kLocalPanelH};
  return {left + span - kLocalRailW, 794.f - kLocalPanelH, kLocalRailW,
          kLocalPanelH};
}

// Full-height table layout: opponents sit above a shared action/phase bar, and
// the local player's playmat extends all the way to the bottom of the screen
// with hand on the left and zones + action panel on the right.
inline std::vector<Seat> tableSeats(int n, int focus = -1,
                                    float viewport = 1280) {
  if (n < 2 || n > 4)
    return {};
  std::vector<Seat> result(n);
  const float span = seatSpan(viewport);
  const float left = 640 - span / 2;
  if (focus >= 0 && focus < n) {
    result[focus] = partition({left, 6, span, 788}, kLocalRailW);
    result[focus].board.x += kLocalHandW + 6.f;
    result[focus].board.w -= kLocalHandW + 6.f;
    result[focus].zones.h = 794.f - kLocalPanelH - 6.f - result[focus].zones.y;
    return result;
  }
  const float split = tableSplit(n);
  const float oppRail = n == 2 ? 164 : n == 3 ? 132 : 106;
  const float width = (span - 12 * (n - 2)) / (n - 1);
  const float localTop = split + kCenterBarH + 4.f;
  const float localH = 794.f - localTop;
  const Rect localArea{left, localTop, span, localH};
  result[0] = {
      localArea,
      {left, localTop, span, 36},
      {left + kLocalHandW + 6.f, localTop + 36,
       span - kLocalHandW - kLocalRailW - 12.f, localH - 36},
      {left + span - kLocalRailW, localTop + 36, kLocalRailW,
       localH - 36 - kLocalPanelH - 6.f}};
  for (int i = 1; i < n; ++i)
    result[i] =
        partition({left + (i - 1) * (width + 12), 6, width, split - 10}, oppRail);
  return result;
}

// Indices are viewer-relative. The local seat is always zero. Focusing never
// renumbers the other seats and their empty rectangles cannot receive input.
inline std::vector<Seat> seats(int n, int focus = -1, float viewport = 1280) {
  if (n < 2 || n > 4)
    return {};
  std::vector<Seat> result(n);
  const float span = seatSpan(viewport);
  const float left = 640 - span / 2;
  if (focus >= 0 && focus < n) {
    result[focus] = partition({left, 6, span, 574}, 220);
    return result;
  }
  const float split = n == 2 ? 278 : n == 3 ? 302 : 320;
  const float rail = n == 2 ? 164 : n == 3 ? 132 : 106;
  const float width = (span - 12 * (n - 2)) / (n - 1);
  result[0] = partition({left, split + 8, span, 572 - split}, 164);
  for (int i = 1; i < n; ++i)
    result[i] =
        partition({left + (i - 1) * (width + 12), 6, width, split - 6}, rail);
  return result;
}
inline Rect zone(const Seat &s, int index) {
  auto r = s.zones;
  if (index < 0 || index >= 4 || !r.w)
    return {};
  r.w *= .5f;
  r.h *= .5f;
  r.x += (index % 2) * r.w;
  r.y += (index / 2) * r.h;
  return r;
}

struct Item {
  int id; // unique, positive presentation id within this board
  bool tapped = false;
  int parent = 0;
  // Empty keeps an item separate. Supply a nonempty key only for tokens
  // equivalent in all public characteristics, state and available actions.
  std::string group = {}, counters = {};
  int lane = 1;
};
inline constexpr float aspect = 936.f / 672.f;
struct Spot {
  int id;
  float x, y, w;
  int count;
  bool tapped;
  int parent;
  std::vector<int> members;
  Rect bounds() const {
    float dx = w * (tapped ? aspect : 1.f), dy = w * (tapped ? 1.f : aspect);
    return {x - dx * .5f, y - dy * .5f, dx, dy};
  }
  bool has(float px, float py) const { return bounds().has(px, py); }
};

namespace detail {
struct Cluster {
  Spot host;
  std::vector<Spot> children;
  float extent;
};
inline std::vector<Cluster> clusters(const std::vector<Item> &items,
                                     bool expand) {
  std::map<int, int> parents, roots, attached;
  for (const auto &a : items)
    parents[a.id] = a.parent;
  // A missing host can be on a different player's board. Keep the reference
  // for inspection but give its attachment an independent slot here.
  for (const auto &a : items) {
    int root = a.id;
    if (!expand)
      for (size_t step = 0;
           parents.at(root) && parents.contains(parents.at(root)); ++step) {
        if (step >= items.size()) {
          root = a.id;
          break;
        } // stale/cyclic projection
        root = parents.at(root);
      }
    roots[a.id] = root;
    if (root != a.id)
      ++attached[root];
  }
  auto spot = [](const Item &a) {
    return Spot{a.id, 0, 0, 0, 1, a.tapped, a.parent, {a.id}};
  };
  std::vector<Cluster> out;
  std::map<int, size_t> hosts;
  std::map<std::tuple<std::string, bool, std::string>, size_t> groups;
  for (const auto &a : items) {
    // Very tall attachment piles get individual cells to avoid shrinking the
    // entire battlefield around a single host.
    if (roots.at(a.id) != a.id && attached.at(roots.at(a.id)) <= 4)
      continue;
    if (!expand && !a.parent && !a.group.empty() && !attached.contains(a.id)) {
      auto [it, first] = groups.emplace(
          std::make_tuple(a.group, a.tapped, a.counters), out.size());
      if (!first) {
        auto &host = out[it->second].host;
        ++host.count;
        host.members.push_back(a.id);
        continue;
      }
    }
    hosts[a.id] = out.size();
    out.push_back({spot(a), {}, a.tapped ? aspect : 1.f});
  }
  for (const auto &a : items) {
    if (hosts.contains(a.id) || roots.at(a.id) == a.id)
      continue;
    auto &c = out[hosts.at(roots.at(a.id))];
    c.children.push_back(spot(a));
  }
  // Children expose a left strip, even when the host is tapped.
  for (auto &c : out) {
    c.extent += .36f * c.children.size();
    for (size_t i = 0; i < c.children.size(); ++i)
      c.extent =
          std::max(c.extent, .36f * i + (c.children[i].tapped ? aspect : 1.f));
  }
  return out;
}
} // namespace detail

// Logical coordinates match scene.vert. Reserve extra room for oblique
// projection, physical edges and counter badges. Preserve engine order within
// each row and draw attachments before their host. Hit-test in reverse.
inline std::vector<Spot> pack(Rect board, const std::vector<Item> &items,
                              bool expand = false) {
  if (items.empty() || board.w <= 0 || board.h <= 0)
    return {};
  auto cells = detail::clusters(items, expand);
  auto pitch = [](const detail::Cluster &c, float width) {
    return (c.extent + .19f) * width + std::min(4.f, width * .2f);
  };
  auto line = [](float width) {
    return width * 1.49f + std::min(4.f, width * .2f);
  };
  auto rows = [&](float width, float limit) {
    int count = 1;
    float used = 0;
    for (const auto &c : cells) {
      float step = pitch(c, width);
      if (step > limit)
        return int(items.size() + 1);
      if (used + step > limit) {
        ++count;
        used = 0;
      }
      used += step;
    }
    return count;
  };
  float lo = 0, hi = board.h > 400 ? 190.f : 128.f;
  for (int k = 0; k < 18; ++k) {
    float mid = (lo + hi) * .5f;
    int n = rows(mid, board.w);
    if (n <= int(items.size()) && n * line(mid) <= board.h)
      lo = mid;
    else
      hi = mid;
  }
  const float width = lo;
  const int lines = rows(width, board.w);
  // Among solutions with the same card size, prefer balanced row lengths.
  lo = 0;
  hi = board.w;
  if (lines > 1)
    for (int k = 0; k < 14; ++k) {
      float mid = (lo + hi) * .5f;
      if (rows(width, mid) <= lines)
        hi = mid;
      else
        lo = mid;
    }
  std::vector<Spot> result;
  result.reserve(items.size());
  float y = board.cy() - (lines - 1) * line(width) * .5f;
  for (size_t i = 0; i < cells.size(); y += line(width)) {
    size_t end = i;
    float used = 0;
    while (end < cells.size() && used + pitch(cells[end], width) <= hi)
      used += pitch(cells[end++], width);
    float x = board.cx() - used * .5f;
    for (; i < end; ++i) {
      auto &c = cells[i];
      float left = x + (pitch(c, width) - c.extent * width) * .5f;
      auto emit = [&](Spot &s) {
        s.w = width;
        s.x = left + (s.tapped ? aspect : 1.f) * width * .5f;
        s.y = y;
        result.push_back(std::move(s));
        left += .36f * width;
      };
      for (auto &child : c.children)
        emit(child);
      emit(c.host);
      x += pitch(c, width);
    }
  }
  return result;
}
// Only public card types determine placement. Creature lands fight up front.
inline bool isCreature(const std::string &type) {
  // XMage uses a hyphen and Scryfall uses an em dash before subtypes.
  auto end = std::min(type.find(" - "), type.find("—"));
  return type.find("Creature") < end;
}
inline int lane(std::string type) {
  if (isCreature(type)) return 0;
  type = type.substr(0, type.find("—"));
  return type.find("Land") != std::string::npos ? 2 : 1;
}
inline std::vector<Spot> battlefield(Rect board, const std::vector<Item>& items,
                                     bool expanded) {
  std::map<int, const Item*> byId;
  for (auto &a : items) byId[a.id] = &a;
  std::vector<Item> rows[3];
  for (auto &a : items) {
    auto host = &a;
    for (size_t i = 0; !expanded && i < items.size() && host->parent &&
                       byId.contains(host->parent); ++i)
      host = byId.at(host->parent);
    rows[host->lane].push_back(a);
  }
  std::vector<Spot> result;
  float step = board.h / 3;
  for (int i = 0; i < 3; ++i) {
    Rect band{board.x + 9, board.y + i * step + 5, board.w - 18, step - 10};
    for (auto &s : pack(band, rows[i], expanded))
      result.push_back(std::move(s));
  }
  return result;
}
} // namespace Layout
