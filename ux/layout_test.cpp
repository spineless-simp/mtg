// g++ -O2 -Wall -Wextra -std=c++20 ux/layout_test.cpp -o /tmp/layout &&
// /tmp/layout
#include "layout.hpp"
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <set>

using namespace Layout;
using std::vector;

static bool overlap(Rect a, Rect b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
         b.y < a.y + a.h;
}
static bool contains(Rect a, Rect b) {
  return a.x <= b.x + .001f && a.y <= b.y + .001f &&
         a.x + a.w + .001f >= b.x + b.w && a.y + a.h + .001f >= b.y + b.h;
}
// Project the four oblique face corners at rest as in scene.vert. The extra
// shadow and bevel can extend beyond the board, but a face may not.
static void projected(Rect board, const Spot &s) {
  const float d = 2070, c = .943f, sine = .33279f, z = 2;
  const float y = s.y - 400;
  const float wy = (y * (d - z * c) + d * z * sine) / (d * c + y * sine);
  const float wx = (s.x - 640) * (d - wy * sine - z * c) / d;
  for (float dx : {-.5f, .5f})
    for (float dy : {-.5f, .5f}) {
      auto r = s.bounds();
      float py = wy + dy * r.h;
      float k = d / (d - py * sine - z * c);
      assert(
          board.has(640 + (wx + dx * r.w) * k, 400 + (py * c - z * sine) * k));
    }
}
static void verify(Rect board, const vector<Item> &data, bool expanded) {
  auto spots = pack(board, data, expanded);
  std::set<int> ids;
  for (size_t i = 0; i < spots.size(); ++i) {
    auto &s = spots[i];
    projected(board, s);
    assert(s.w > 0 && s.has(s.x, s.y) && contains(board, s.bounds()));
    assert(s.count == int(s.members.size()) && s.id == s.members[0]);
    for (auto id : s.members)
      assert(ids.insert(id).second);
    for (size_t j = i + 1; j < spots.size(); ++j) {
      if (overlap(s.bounds(), spots[j].bounds())) {
        assert(s.parent && !expanded);
        auto edge = s.bounds();
        assert(!spots[j].has(edge.x + .15f * s.w, edge.cy()));
      }
    }
  }
  assert(data.size() == ids.size());
  for (auto &item : data)
    assert(ids.contains(item.id));
  if (expanded)
    assert(spots.size() == data.size());
}
static vector<Item> board(int count) {
  vector<Item> result;
  for (int i = 1; i <= count; i++)
    result.push_back({i, i % 4 == 0});
  return result;
}
static vector<Item> army() {
  auto data = board(17);
  data.push_back({18, false, 3});
  data.push_back({19, true, 3});
  data.push_back({20, false, 18});
  for (int i = 21; i <= 120; i++)
    data.push_back(
        {i, i % 3 == 0, 0, "Soldier", i % 5 == 0 ? "+1/+1" : "Garrison"});
  return data;
}
static void geography() {
  for (int n : {2, 3, 4}) {
    for (int focus = -1; focus < n; focus++) {
      auto table = seats(n, focus);
      assert(int(table.size()) == n);
      for (int i = 0; i < n; ++i) {
        auto &s = table[i];
        if (focus >= 0 && focus != i) {
          assert(!s.area.has(0, 0) && !zone(s, 0).w &&
                 pack(s.board, army()).empty());
          continue;
        }
        assert(contains({16, 6, 1248, 574}, s.area));
        assert(contains(s.area, s.header) && contains(s.area, s.board) &&
               contains(s.area, s.zones));
        assert(!overlap(s.header, s.board) && !overlap(s.zones, s.board));
        assert(s.header.h == 36 && s.board.h >= 210 && s.board.w >= 290);
        for (int k = 0; k < 4; k++) {
          assert(contains(s.zones, zone(s, k)) && zone(s, k).w >= 52);
          for (int j = 0; j < k; ++j)
            assert(!overlap(zone(s, j), zone(s, k)));
        }
        if (focus < 0) {
          for (int j = 0; j < i; j++)
            assert(!overlap(s.area, table[j].area));
          if (i)
            assert(s.area.y < table[0].area.y && s.area.w == table[1].area.w);
        }
        for (int count : {0, 1, 3, 6, 9, 12, 20, 33, 64, 100, 257})
          verify(s.board, board(count), false);
        verify(s.board, army(), false);
        verify(s.board, army(), true);
        auto normal = pack(s.board, army());
        assert(normal.size() == 24);
        if (focus >= 0)
          assert(normal.front().w > pack(seats(n)[i].board, army()).front().w);
      }
    }
  }
  assert(seats(1).empty() && seats(5).empty());
  for (int n : {2, 3, 4}) {
    auto t = tableSeats(n, -1, 1280);
    auto bar = centerBar(n, 1280);
    auto hand = localHand(n, -1, 1280);
    auto pnl = localPanel(n, -1, 1280);
    assert(!overlap(t[1].area, bar) && !overlap(bar, t[0].area));
    assert(!overlap(hand, t[0].board) && !overlap(t[0].board, t[0].zones));
    assert(!overlap(t[0].zones, pnl) && !overlap(t[0].board, pnl));
    assert(t[0].area.y + t[0].area.h == 794.f);
    assert(t[0].board.h >= 400.f && t[0].board.w >= 780.f);
    verify(t[0].board, army(), false);
  }
}
static void grouping() {
  auto r = seats(4)[1].board;
  vector<Item> data = {{1, false, 0, "Elf"},
                       {2, true, 0, "Elf"},
                       {3, false, 0, "Elf", "loyalty 2"},
                       {4, false, 0, "Elf"},
                       {5, false, 0, "Elf"},
                       {6, true, 1},
                       {7, false, 999},
                       {8, false, 6}};
  auto v = pack(r, data);
  assert(v.size() == 7);
  assert(v[0].id == 6 && v[1].id == 8 && v[2].id == 1);
  assert(v[5].members == vector<int>({4, 5}));
  for (bool expanded : {false, true}) {
    verify(r, data, expanded);
    verify(r, {{1, false, 2}, {2, false, 1}, {3, false, 1}}, expanded);
    auto many = board(25);
    for (size_t i = 1; i < many.size(); ++i)
      many[i].parent = 1;
    verify(r, many, expanded);
  }
}
static void compare(const char *label, const vector<Seat> &table,
                    const vector<Item> &data) {
  std::cout << std::setw(16) << label;
  for (auto &s : table) {
    auto v = pack(s.board, data);
    std::cout << std::setw(8) << v[0].w;
  }
  std::cout << '\n';
}
int main() {
  assert(lane("Artifact Creature — Golem") == 0);
  assert(lane("Enchantment") == 1 && lane("Artifact") == 1);
  assert(lane("Basic Land — Swamp") == 2);
  for (float viewport : {1280.f, 1422.f, 1920.f, 2800.f})
    for (int n : {2, 3, 4})
      for (int focus = -1; focus < n; ++focus)
        for (auto seat : seats(n, focus, viewport)) {
          if (!seat.area.w) continue;
          assert(contains({640 - viewport/2, 0, viewport, 580}, seat.area));
          auto data = board(39);
          for (int i = 0; i < 39; ++i) data[i].lane = i % 3;
          auto spots = battlefield(seat.board, data, false);
          assert(spots.size() == data.size());
          for (auto &s : spots) {
            auto band = seat.board;
            band.h /= 3;
            band.y += data[s.id - 1].lane * band.h;
            projected(band, s);
            assert(contains(band, s.bounds()));
          }
        }
  geography();
  grouping();
  // Equal-area four-sided alternative. Rotate the two side cards toward their
  // controllers by exchanging available axes before packing.
  auto middle = partition({0, 0, 612, 283}, 132);
  auto side = partition({0, 0, 574, 306}, 132);
  auto upright = partition({0, 0, 306, 574}, 106);
  std::cout << std::fixed << std::setprecision(1);
  for (auto data : {board(8), board(16), army(), board(36)}) {
    std::cout
        << data.size()
        << " objects per seat, portrait widths (local, left, top, right)\n";
    compare("Wide", seats(4), data);
    compare("Four-sided", {middle, side, middle, side}, data);
    compare("Sides upright", {middle, upright, middle, upright}, data);
    compare("Focused", {seats(4, 1)[1]}, data);
  }
  std::cout << "PASS seat geometry, focus, coverage, counters, taps, grouping, "
               "attachment exposure and expansion\n";
}
