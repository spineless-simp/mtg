// Combat overlay helpers included inside namespace Match after board().
inline const Target *combatTarget(const string &id) {
  if (!id.empty())
    for (const auto &t : targets)
      if (!t.object.isNull() && t.object["id"].asString() == id)
        return &t;
  return nullptr;
}
// Computes the point on a rotated card Target's outer rim facing (tx, ty).
inline SDL_FPoint cardEdge(const Target &t, float tx, float ty,
                           float pad = 2.f) {
  float cx = t.x + t.w * .5f, cy = t.y + t.h * .5f;
  float dx = tx - cx, dy = ty - cy, len = sqrtf(dx * dx + dy * dy);
  if (len < 1.f)
    return {cx, cy};
  float ux = dx / len, uy = dy / len, rad = t.angle * 0.01745329252f;
  float cs = cosf(rad), sn = sinf(rad), lx = fabsf(ux * cs + uy * sn),
        ly = fabsf(uy * cs - ux * sn);
  float d = min(lx > 1e-4f ? t.w * .5f / lx : 1e9f,
                ly > 1e-4f ? t.h * .5f / ly : 1e9f) +
            pad;
  return {cx + ux * d, cy + uy * d};
}
// Renders a curved directional arrow with dark contrast outline and dart tip.
inline void drawAim(float ax, float ay, float bx, float by, Color color,
                    bool clipStrip) {
  float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
  if (len < 4.f)
    return;
  float nx = -dy / len, ny = dx / len;
  if (fabsf(dx) > fabsf(dy) && ((ay < 292.f && by < 292.f && ny < 0.f) ||
                                (ay > 365.f && by > 365.f && ny > 0.f)))
    nx = -nx, ny = -ny;
  float bend = clamp(len * .13f, 8.f, 32.f);
  float cx = (ax + bx) * .5f + nx * bend, cy = (ay + by) * .5f + ny * bend;
  if (clipStrip && ay < 292.f && by < 292.f)
    cy = min(cy, 284.f);
  float tx = bx - cx, ty = by - cy, tl = max(1e-4f, sqrtf(tx * tx + ty * ty));
  tx /= tl, ty /= tl;
  float px = -ty, py = tx, head = min(10.5f, len * .35f), wing = head * .48f;
  float sx = bx - tx * (head * .72f), sy = by - ty * (head * .72f);
  constexpr int N = 24;
  SDL_FPoint pts[N + 1], nrm[N + 1];
  for (int i = 0; i <= N; i++) {
    float t = float(i) / N, u = 1.f - t;
    pts[i] = {u * u * ax + 2 * u * t * cx + t * t * sx,
              u * u * ay + 2 * u * t * cy + t * t * sy};
  }
  for (int i = 0; i <= N; i++) {
    float ex = pts[min(i + 1, N)].x - pts[max(i - 1, 0)].x,
          ey = pts[min(i + 1, N)].y - pts[max(i - 1, 0)].y;
    float el = max(1e-4f, sqrtf(ex * ex + ey * ey));
    nrm[i] = {-ey / el, ex / el};
  }
  auto stroke = [&](Color c, float a, float hw, float pad) {
    SDL_FColor fc{((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f,
                  (c & 255) / 255.f, a};
    SDL_Vertex vs[N * 4 + 4];
    int ix[N * 6 + 6], nv = 0, ni = 0;
    for (int i = 0; i < N; i++) {
      if (clipStrip && max(pts[i].y, pts[i + 1].y) > 292.f &&
          min(pts[i].y, pts[i + 1].y) < 365.f)
        continue;
      int b = nv;
      for (int k : {i, i + 1}) {
        vs[nv++] = {
            {pts[k].x + nrm[k].x * hw, pts[k].y + nrm[k].y * hw}, fc, {}};
        vs[nv++] = {
            {pts[k].x - nrm[k].x * hw, pts[k].y - nrm[k].y * hw}, fc, {}};
      }
      for (int m : {b, b + 1, b + 2, b + 1, b + 3, b + 2})
        ix[ni++] = m;
    }
    if (!clipStrip || by <= 292.f || by >= 365.f) {
      int b = nv;
      float hl = head + pad, hw2 = wing + pad;
      vs[nv++] = {{bx + tx * pad * 1.4f, by + ty * pad * 1.4f}, fc, {}};
      vs[nv++] = {{bx - tx * hl + px * hw2, by - ty * hl + py * hw2}, fc, {}};
      vs[nv++] = {{sx - tx * pad * .4f, sy - ty * pad * .4f}, fc, {}};
      vs[nv++] = {{bx - tx * hl - px * hw2, by - ty * hl - py * hw2}, fc, {}};
      for (int m : {b, b + 1, b + 2, b, b + 2, b + 3})
        ix[ni++] = m;
    }
    if (ni)
      SDL_RenderGeometry(r, nullptr, vs, nv, ix, ni);
  };
  stroke(dark, .78f, 2.5f, 1.4f);
  stroke(color, .94f, 1.35f, 0.f);
}
// Draws a directional curved aim arrow from (ax, ay) to (bx, by).
inline void aimLine(float ax, float ay, float bx, float by, Color color) {
  drawAim(ax, ay, bx, by, color, false);
}
// Draws gold attacker-to-seat arrows and turquoise blocker-to-attacker
// connectors.
inline void battleLines() {
  if (!ready || state()["seats"].size() != 3 || state()["combat"].empty())
    return;
  constexpr Color turq = 0x45d8c8;
  auto center = [](const Target &t) -> SDL_FPoint {
    return {t.x + t.w * .5f, t.y + t.h * .5f};
  };
  auto edgeTo = [&](const Target &src, float tx, float ty, bool drop) {
    auto c = center(src);
    return drop ? cardEdge(src, c.x + (tx > c.x ? 20.f : -20.f), c.y + 80.f)
                : cardEdge(src, tx, ty);
  };
  for (const auto &g : state()["combat"]) {
    int d = g["defender"].isNull() ? -1 : g["defender"].asInt(),
        dSlot = (d >= 0 && d < 3) ? (d - me + 3) % 3 : -1;
    for (const auto &a : g["attackers"]) {
      const Target *atk = combatTarget(a["id"].asString());
      if (!atk)
        continue;
      auto ac = center(*atk);
      int aSlot = ac.y >= 365.f ? 0 : ac.x < 595.f ? 1 : 2;
      if (dSlot >= 0 && aSlot != dSlot) {
        float bx =
            dSlot == 0   ? clamp(ac.x, 150.f, 1166.f)
            : aSlot != 0 ? (dSlot == 2 ? 600.f : 590.f)
            : dSlot == 1
                ? 156.f + clamp((ac.x - 138.f) / 1040.f, 0.f, 1.f) * 412.f
                : 740.f + clamp((ac.x - 138.f) / 1040.f, 0.f, 1.f) * 420.f;
        float by = dSlot == 0 ? 377.f : aSlot == 0 ? 278.f : 272.f;
        auto s = edgeTo(*atk, bx, by, aSlot != 0 && dSlot != 0);
        drawAim(s.x, s.y, bx, by, gold, true);
      }
      for (const auto &b : g["blockers"]) {
        const Target *blk = combatTarget(b["id"].asString());
        if (!blk)
          continue;
        auto bc = center(*blk);
        bool topBoth = ac.y < 292.f && bc.y < 292.f;
        auto s = edgeTo(*blk, ac.x, ac.y, topBoth),
             e = edgeTo(*atk, bc.x, bc.y, topBoth);
        drawAim(s.x, s.y, e.x, e.y, turq, true);
      }
    }
  }
}
