#pragma once
#include <algorithm>
#include <cassert>
#include <random>
#include <vector>
using namespace std;
struct Pose {
  float x = 1120, y = 308, a = 0;
};
struct Piece {
  int id;
  Pose p;
};
struct State {
  vector<int> deck, hand;
  vector<Piece> board;
};
struct Table {
  mt19937 rng{random_device{}()};
  State s;
  vector<State> history;
  void save() {
    if (history.size() == 80)
      history.erase(history.begin());
    history.push_back(s);
  }
  void undo() {
    if (!history.empty()) {
      s = history.back();
      history.pop_back();
    }
  }
  void mix() {
    shuffle(s.deck.begin(), s.deck.end(), rng);
    history.clear();
  }
  void deal() {
    s = {};
    for (int i = 1; i <= 40; i++)
      s.deck.push_back(i);
    mix();
    for (int i = 0; i < 7; i++)
      draw();
  }
  int draw() {
    if (s.deck.empty())
      return 0;
    history.clear();
    int i = s.deck.back();
    s.deck.pop_back();
    s.hand.push_back(i);
    return i;
  }
  bool held(int i) const {
    return find(s.hand.begin(), s.hand.end(), i) != s.hand.end();
  }
  void place(int i, Pose p, int index = -1) {
    if (!held(i) && none_of(s.board.begin(), s.board.end(),
                            [&](auto c) { return c.id == i; }))
      return;
    save();
    erase(s.hand, i);
    erase_if(s.board, [&](auto c) { return c.id == i; });
    if (index >= 0)
      s.hand.insert(s.hand.begin() + min(index, int(s.hand.size())), i);
    else
      s.board.push_back({i, p});
  }
  bool mixPile(int i) {
    auto it = find_if(s.board.begin(), s.board.end(),
                      [&](auto c) { return c.id == i; });
    if (it == s.board.end())
      return false;
    vector<int> ids;
    for (auto c : s.board)
      if (c.p.x == it->p.x && c.p.y == it->p.y)
        ids.push_back(c.id);
    if (ids.size() < 2)
      return false;
    shuffle(ids.begin(), ids.end(), rng);
    history.clear();
    for (auto &c : s.board)
      if (c.p.x == it->p.x && c.p.y == it->p.y) {
        c.id = ids.back();
        ids.pop_back();
      }
    return true;
  }
  void turn(int i) {
    for (auto &c : s.board)
      if (c.id == i) {
        save();
        c.p.a = 90 - c.p.a;
        return;
      }
  }
};
