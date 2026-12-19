// Hearth browser client — zero-build ES module speaking the exact v2 JSON API
// served on the same origin by league/server.py + ux/host_server.py.

const SEAT_COLORS = ["#9ee0cf", "#ffb895", "#aacfff", "#dbbbff"];
const PHASE_NAMES = {
  "Starting game": "Getting started",
  "untap step": "Untap",
  upkeep: "Upkeep",
  "draw step": "Draw",
  "precombat main step": "Main phase",
  "begin combat step": "Combat",
  "declare attackers step": "Attackers",
  "declare blockers step": "Blockers",
  "first combat damage": "First strike damage",
  "combat damage step": "Combat damage",
  "end of combat step": "End of combat",
  "postcombat main step": "Second main phase",
  "end turn step": "End step",
  "end step": "End step",
  "cleanup step": "Cleanup",
};
const PHASE_PILLS = [
  ["upkeep", "Upk"], ["draw", "Draw"], ["main1", "M1"],
  ["combat", "Cbt"], ["attackers", "Atk"], ["blockers", "Blk"],
  ["damage", "Dmg"], ["main2", "M2"], ["end", "End"], ["turn", "Pass"],
];
const AUDIO_FILES = {
  place: ["/assets/audio/card-place-1.wav", "/assets/audio/card-place-2.wav"],
  draw: ["/assets/audio/card-slide-1.wav", "/assets/audio/card-slide-2.wav"],
  tap: ["/assets/audio/card-shove-3.wav", "/assets/audio/card-shove-4.wav"],
  pickup: ["/assets/audio/card-slide-5.wav"],
  shuffle: ["/assets/audio/card-shuffle.wav"],
};

const $ = (id) => document.getElementById(id);

const SETTINGS_KEY = "hearth.settings.v1";
const SESSION_KEY = "hearth.session.v1";
const ART_CACHE_KEY = "hearth.art.v1";
const SEEN_ROLLS_KEY = "hearth.seenRolls.v1";

const DEFAULT_SETTINGS = {
  animSpeed: 1,
  motion: "natural",
  botPaceMs: 750,
  volume: 1,
  respondSec: 10,
  oppFlip: "tabletop",
};

const state = {
  settings: loadJSON(SETTINGS_KEY, DEFAULT_SETTINGS, true),
  token: "",
  user: "",
  roomId: "",
  roomInvite: "",
  view: null,
  lastRoom: "",
  lastRev: -1,
  lastRenderKey: "",
  lastLobbyKey: "",
  waitingKey: "",
  waitingSince: 0,
  waitTimer: null,
  submittedSeq: -1,
  browsing: false,
  historyOpen: false,
  fullHistory: [],
  lastSeq: -1,
  menuMode: "starter",
  menuSeats: 4,
  menuHumans: 1,
  deckCatalog: [],
  selectedDeckId: "",
  previewDeckId: "",
  previewTarget: "create",
  loadingStart: 0,
  loadingTimer: null,
  pollTimer: null,
  pollInFlight: false,
  // D20 roll
  seenRollRooms: new Set(loadJSON(SEEN_ROLLS_KEY, [])),
  diceActive: false,
  diceTimer: null,
  // Respond flow
  respondOpen: false,
  respondSeq: -1,
  respondStackId: "",
  respondStart: 0,
  respondPausedMs: 0,
  respondPauseAt: 0,
  respondTimer: null,
  dismissedRespond: new Set(),
  // Ability / Mode modal
  abilityOpen: false,
  abilitySeq: -1,
  // Search pile modal
  searchOpen: false,
  searchSeq: -1,
  searchMatches: [],
  searchCancelIdx: -1,
  searchIdx: -1,
  // Visual diff positions for flights
  prevRects: new Map(),
  prevHandCounts: new Map(),
  knownCommanders: new Map(),
  lastDrop: null,
  // Dragging
  drag: null,
  // Art & Audio
  artUrls: loadJSON(ART_CACHE_KEY, {}),
  artQueue: [],
  artPending: new Set(),
  artBusy: false,
  audioCtx: null,
  audioBuffers: new Map(),
};

function loadJSON(key, fallback, merge = false) {
  try {
    const raw = localStorage.getItem(key);
    if (!raw) return merge ? { ...fallback } : fallback;
    const parsed = JSON.parse(raw);
    return merge ? { ...fallback, ...parsed } : parsed;
  } catch {
    return merge ? { ...fallback } : fallback;
  }
}

function saveSettings() {
  try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(state.settings)); } catch {}
  applySettingsVisuals();
}

function saveSession(token, user) {
  state.token = token;
  state.user = user;
  try {
    if (token) localStorage.setItem(SESSION_KEY, JSON.stringify({ token, user }));
    else localStorage.removeItem(SESSION_KEY);
  } catch {}
}

function applySettingsVisuals() {
  document.documentElement.style.setProperty("--anim-scale", String(state.settings.animSpeed || 1));
  document.body.classList.toggle("motion-reduced", state.settings.motion === "reduced");
  document.body.classList.toggle("motion-instant", state.settings.motion === "instant");
  document.body.classList.toggle("opp-tabletop", state.settings.oppFlip !== "upright");
  document.querySelectorAll("[data-setting]").forEach((row) => {
    const key = row.dataset.setting;
    const cur = String(state.settings[key]);
    row.querySelectorAll(".seg-btn").forEach((b) => {
      b.classList.toggle("active", b.dataset.val === cur);
    });
  });
}

// ---------- API helper ----------
async function rpc(payload) {
  const body = { v: 2, ...payload };
  if (!body.token && state.token) body.token = state.token;
  const resp = await fetch("/", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });
  return resp.json();
}

function randId() {
  return `${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 10)}`;
}

async function sendAction(cmd, extra = {}) {
  if (!state.view || !state.roomId) return null;
  const res = await rpc({
    op: "action",
    room: state.roomId,
    rev: state.view.rev,
    request: randId(),
    cmd,
    ...extra,
  });
  if (res && !res.error && res.seats) applyView(res);
  return res;
}

async function answerPrompt(index, retried = false) {
  const v = state.view;
  if (!v || !v.engine || v.actor !== v.me || !v.prompt) return false;
  const seq = v.sequence;
  if (state.submittedSeq === seq) return false;
  if (index < 0 || index >= v.prompt.options.length) return false;
  state.submittedSeq = seq;
  playCue("place");
  const res = await sendAction("answer", {
    sequence: seq,
    index,
    planVersion: v.priority ? v.priority.version : 0,
  });
  if (res && res.error) {
    state.submittedSeq = -1;
    if (!retried && String(res.error).includes("Stale view") && state.roomId) {
      try {
        const fresh = await rpc({ op: "view", room: state.roomId });
        if (fresh && !fresh.error && fresh.seats) applyView(fresh);
        if (state.view && state.view.sequence === seq && state.view.actor === state.view.me &&
            state.view.prompt && index < state.view.prompt.options.length) {
          return answerPrompt(index, true);
        }
      } catch {}
    }
    return false;
  }
  return Boolean(res && !res.error);
}

async function sendPlan(mode, point) {
  const v = state.view;
  if (!v || !v.engine || !v.priority) return;
  playCue("place");
  await sendAction("plan", {
    sequence: v.sequence,
    context: v.priority.context,
    planVersion: v.priority.version,
    mode,
    point,
  });
}

async function sendPace() {
  if (!state.view || !state.view.engine) return;
  await sendAction("pace", { ms: Number(state.settings.botPaceMs) || 0 });
}

// ---------- Audio (Kenney Casino Audio via Web Audio API) ----------
function unlockAudio() {
  if (state.audioCtx) {
    if (state.audioCtx.state === "suspended") state.audioCtx.resume().catch(() => {});
    return;
  }
  const Ctx = window.AudioContext || window.webkitAudioContext;
  if (Ctx) state.audioCtx = new Ctx();
}

async function playCue(kind) {
  const vol = Number(state.settings.volume);
  if (!vol || !state.audioCtx || !AUDIO_FILES[kind]) return;
  const files = AUDIO_FILES[kind];
  const url = files[Math.floor(Math.random() * files.length)];
  try {
    let buf = state.audioBuffers.get(url);
    if (!buf) {
      const resp = await fetch(url);
      if (!resp.ok) return;
      buf = await state.audioCtx.decodeAudioData(await resp.arrayBuffer());
      state.audioBuffers.set(url, buf);
    }
    const src = state.audioCtx.createBufferSource();
    src.buffer = buf;
    const gain = state.audioCtx.createGain();
    gain.gain.value = vol === 2 ? 0.65 : 0.3;
    src.connect(gain).connect(state.audioCtx.destination);
    src.start();
  } catch {}
}

// ---------- Dynamic Scryfall card art (direct in browser, polite rate limit) ----------
function stripSuffix(name) {
  const idx = String(name || "").indexOf(" · ");
  return idx >= 0 ? name.slice(0, idx) : String(name || "");
}

function cleanOptionText(raw) {
  // Strip only the short " · a203" object disambiguator while preserving
  // ability/rule text that follows it (e.g. "Sejiri Refuge · a203   {T}: Add {W}.").
  const s = String(raw || "").trim();
  const m = s.match(/^(.*?)\s*·\s*[0-9a-f]{4}\s+(.+)$/i);
  if (m) return `${m[1].trim()} — ${m[2].trim()}`;
  return stripSuffix(s).trim();
}

function requestArt(name) {
  const clean = stripSuffix(name).trim();
  if (!clean || clean === "Object" || clean === "Face-down card") return null;
  if (clean in state.artUrls) return state.artUrls[clean];
  if (!state.artPending.has(clean)) {
    state.artPending.add(clean);
    state.artQueue.push(clean);
    pumpArtQueue();
  }
  return null;
}

async function pumpArtQueue() {
  if (state.artBusy || !state.artQueue.length) return;
  state.artBusy = true;
  while (state.artQueue.length) {
    const name = state.artQueue.shift();
    try {
      const url = `https://api.scryfall.com/cards/named?exact=${encodeURIComponent(name)}`;
      const resp = await fetch(url);
      if (resp.ok) {
        const data = await resp.json();
        const imgUrl =
          (data.image_uris && (data.image_uris.normal || data.image_uris.small)) ||
          (data.card_faces && data.card_faces[0]?.image_uris?.normal) ||
          "";
        state.artUrls[name] = imgUrl;
        try { localStorage.setItem(ART_CACHE_KEY, JSON.stringify(state.artUrls)); } catch {}
        if (imgUrl) {
          document.querySelectorAll(`[data-art-name="${CSS.escape(name)}"]`).forEach((el) => {
            if (!el.querySelector("img")) {
              const img = document.createElement("img");
              img.src = imgUrl;
              img.alt = name;
              img.draggable = false;
              const clearLoading = () => {
                el.classList.remove("art-loading");
                const sp = el.querySelector(".card-spinner");
                if (sp) sp.remove();
                const fb = el.querySelector(".card-fallback");
                if (fb) fb.remove();
              };
              img.addEventListener("load", clearLoading, { once: true });
              img.addEventListener("error", () => {
                el.classList.remove("art-loading");
                const sp = el.querySelector(".card-spinner");
                if (sp) sp.remove();
                img.remove();
              }, { once: true });
              el.prepend(img);
            }
          });
        } else {
          document.querySelectorAll(`[data-art-name="${CSS.escape(name)}"]`).forEach((el) => {
            el.classList.remove("art-loading");
            const sp = el.querySelector(".card-spinner");
            if (sp) sp.remove();
          });
        }
      } else {
        state.artUrls[name] = "";
        document.querySelectorAll(`[data-art-name="${CSS.escape(name)}"]`).forEach((el) => {
          el.classList.remove("art-loading");
          const sp = el.querySelector(".card-spinner");
          if (sp) sp.remove();
        });
      }
    } catch {
      state.artUrls[name] = "";
      document.querySelectorAll(`[data-art-name="${CSS.escape(name)}"]`).forEach((el) => {
        el.classList.remove("art-loading");
        const sp = el.querySelector(".card-spinner");
        if (sp) sp.remove();
      });
    }
    await new Promise((r) => setTimeout(r, 95));
  }
  state.artBusy = false;
}

const MOUSE_LMB_SVG = '<svg class="tip-ico" viewBox="0 0 12 16" aria-hidden="true"><rect x="1" y="1" width="10" height="14" rx="4.5" fill="none" stroke="currentColor" stroke-width="1.4"/><path d="M1.5 7h9M6 1.5V7" stroke="currentColor" stroke-width="1.2"/><path d="M1.5 6.8C1.5 3.6 3.2 1.6 5.8 1.6V6.8z" fill="var(--amber)"/></svg>';
const MOUSE_RMB_SVG = '<svg class="tip-ico" viewBox="0 0 12 16" aria-hidden="true"><rect x="1" y="1" width="10" height="14" rx="4.5" fill="none" stroke="currentColor" stroke-width="1.4"/><path d="M1.5 7h9M6 1.5V7" stroke="currentColor" stroke-width="1.2"/><path d="M10.5 6.8C10.5 3.6 8.8 1.6 6.2 1.6V6.8z" fill="var(--amber)"/></svg>';

function cardPrimaryAction(obj, zone, legalIdx) {
  if (legalIdx < 0) return "";
  if (zone === "hand") return "Play";
  if (zone === "command") return "Cast";
  if (zone === "board") {
    if (declaringAttackers()) return "Attack";
    if (declaringBlockers()) return "Block";
    if (String(obj?.type || "").includes("Land")) return "Tap";
    return "Use";
  }
  return "Pick";
}

// ---------- Card element factory ----------
function makeCardEl(obj, { zone = "board", owner = 0, hidden = false, legalIdx = -1, attacking = false, stackOrder = -1, showTip = true } = {}) {
  const el = document.createElement("div");
  el.className = "card";
  if (hidden) {
    el.classList.add("back");
    return el;
  }
  const rawName = obj.name || (typeof obj === "number" ? `Card #${obj}` : "Card");
  const cleanName = stripSuffix(rawName);
  el.dataset.artName = cleanName;
  if (obj.id != null) el.dataset.cardKey = `${owner}/${zone}/${obj.id}`;
  if (obj.tapped || obj.a === 90) el.classList.add("tapped");
  if (zone === "board" && obj.sick && String(obj.type || "").includes("Creature"))
    el.classList.add("sick");
  if (legalIdx >= 0) el.classList.add("legal");
  if (attacking) el.classList.add("attacking");

  const imgUrl = requestArt(cleanName);
  const stillFetching = cleanName && cleanName !== "Object" && cleanName !== "Face-down card" && !(cleanName in state.artUrls);
  if (imgUrl) {
    const img = document.createElement("img");
    img.src = imgUrl;
    img.alt = cleanName;
    img.draggable = false;
    el.appendChild(img);
  } else {
    if (stillFetching) el.classList.add("art-loading");
    const fb = document.createElement("div");
    fb.className = "card-fallback";
    fb.innerHTML = `<span class="cf-name">${esc(cleanName)}</span><span class="cf-type">${esc(obj.type || "")}</span>`;
    el.appendChild(fb);
    if (stillFetching) {
      const sp = document.createElement("span");
      sp.className = "card-spinner";
      el.appendChild(sp);
    }
  }

  if (stackOrder >= 0) {
    const b = document.createElement("span");
    b.className = "stack-badge";
    b.textContent = String(stackOrder + 1);
    el.appendChild(b);
  }
  if (obj.pt) {
    const pt = document.createElement("span");
    pt.className = "card-pt";
    pt.textContent = obj.pt;
    el.appendChild(pt);
  }
  const ctext = formatCounters(obj.counters);
  if (ctext) {
    const c = document.createElement("span");
    c.className = "card-counters";
    c.textContent = ctext;
    el.appendChild(c);
  }
  if (showTip) {
    const tip = document.createElement("div");
    tip.className = "card-hover-tip";
    const act = cardPrimaryAction(obj, zone, legalIdx);
    tip.innerHTML = (act ? `<span class="tip-item">${MOUSE_LMB_SVG}<span>${act}</span></span>` : "")
      + `<span class="tip-item">${MOUSE_RMB_SVG}<span>View</span></span>`;
    el.appendChild(tip);
  }

  el.addEventListener("contextmenu", (e) => {
    e.preventDefault();
    openInspect(obj, owner, zone);
  });

  return el;
}

function esc(s) {
  return String(s).replace(/[&<>"']/g, (ch) => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;",
  }[ch]));
}

function formatCounters(map) {
  if (!map || typeof map !== "object") return "";
  const parts = [];
  for (const [k, v] of Object.entries(map)) {
    if (v) parts.push(`${k} ${v}`);
  }
  return parts.join(" ");
}

function laneOf(typeStr) {
  const t = String(typeStr || "");
  if (t.includes("Creature")) return "creatures";
  if (t.includes("Land")) return "lands";
  return "supports";
}

function linkedIndex(obj) {
  const v = state.view;
  if (!v || !v.engine || !v.prompt || !Array.isArray(v.prompt.links) || obj?.id == null)
    return -1;
  const id = String(obj.id);
  let match = -1;
  for (let i = 0; i < v.prompt.links.length; i++) {
    if (v.prompt.links[i] === id) {
      if (match >= 0) return -1;
      match = i;
    }
  }
  return match;
}

function declaringAttackers() {
  return Boolean(state.view?.engine && state.view.actor === state.view.me &&
    state.view.prompt?.message === "Select attackers");
}
function declaringBlockers() {
  return Boolean(state.view?.engine && state.view.actor === state.view.me &&
    state.view.prompt?.message === "Select blockers");
}

// ---------- History merging ----------
function mergeHistory(incoming) {
  if (!Array.isArray(incoming) || !incoming.length) return;
  if (!state.fullHistory.length) {
    state.fullHistory = [...incoming];
  } else {
    const maxK = Math.min(state.fullHistory.length, incoming.length);
    let overlap = 0;
    for (let k = maxK; k > 0; k--) {
      let ok = true;
      for (let i = 0; i < k; i++) {
        if (state.fullHistory[state.fullHistory.length - k + i] !== incoming[i]) {
          ok = false;
          break;
        }
      }
      if (ok) { overlap = k; break; }
    }
    for (let i = overlap; i < incoming.length; i++) state.fullHistory.push(incoming[i]);
    if (state.fullHistory.length > 2000)
      state.fullHistory = state.fullHistory.slice(state.fullHistory.length - 2000);
  }
  const latest = state.fullHistory[state.fullHistory.length - 1] || "Game started";
  $("ticker-text").textContent = latest;
  $("log-btn").textContent = `Log · ${state.fullHistory.length}`;
  if (state.historyOpen) renderHistory();
}

function renderHistory() {
  const list = $("history-list");
  list.innerHTML = "";
  const total = state.fullHistory.length;
  $("history-count").textContent = `${total} event${total === 1 ? "" : "s"}`;
  if (!total) {
    const empty = document.createElement("p");
    empty.className = "muted-note";
    empty.textContent = "No events yet";
    list.appendChild(empty);
    return;
  }
  const frag = document.createDocumentFragment();
  state.fullHistory.forEach((line, i) => {
    const row = document.createElement("div");
    row.className = "history-row" + (i === total - 1 ? " latest" : "");
    row.textContent = line;
    frag.appendChild(row);
  });
  list.appendChild(frag);
  list.scrollTop = list.scrollHeight;
}

// ---------- Cross-zone flight & tap animations ----------
function captureRects() {
  const map = new Map();
  document.querySelectorAll("[data-card-key]").forEach((el) => {
    const r = el.getBoundingClientRect();
    if (r.width > 0 && r.height > 0) map.set(el.dataset.cardKey, r);
  });
  return map;
}

function captureTapped() {
  const map = new Map();
  document.querySelectorAll(".board-mat .card[data-card-key]").forEach((el) => {
    map.set(el.dataset.cardKey, el.classList.contains("tapped"));
  });
  return map;
}

function animateTapChanges(prevTapped) {
  if (state.settings.motion === "instant" || !prevTapped.size) return;
  const speed = Math.max(0.5, Number(state.settings.animSpeed) || 1);
  const dur = (state.settings.motion === "reduced" ? 130 : 260) / speed;
  document.querySelectorAll(".board-mat .card[data-card-key]").forEach((el) => {
    const key = el.dataset.cardKey;
    if (!prevTapped.has(key)) return;
    const was = prevTapped.get(key);
    const now = el.classList.contains("tapped");
    if (was === now) return;
    const fromT = was ? "rotate(90deg) scale(0.92)" : "rotate(0deg) scale(1)";
    const toT = now ? "rotate(90deg) scale(0.92)" : "rotate(0deg) scale(1)";
    el.animate([
      { transform: fromT },
      { transform: toT },
    ], { duration: dur, easing: "cubic-bezier(0.22, 1.32, 0.45, 1)" });
    playCue("tap");
  });
}

function launchFlights(before, after, prevHands, v) {
  if (state.settings.motion === "instant" || !before.size) return;
  const speed = Math.max(0.5, Number(state.settings.animSpeed) || 1);
  const dur = (state.settings.motion === "reduced" ? 180 : 340) / speed;
  const layer = $("flight-layer");
  let spawned = 0;

  // Match card IDs moving between zones (board <-> stack <-> hand)
  const byIdBefore = new Map();
  for (const [k, r] of before.entries()) {
    const id = k.slice(k.lastIndexOf("/") + 1);
    if (id && !byIdBefore.has(id)) byIdBefore.set(id, { key: k, rect: r });
  }
  const freshDrop = state.lastDrop && (Date.now() - state.lastDrop.at < 4000) ? state.lastDrop : null;
  for (const [k, to] of after.entries()) {
    if (spawned >= 10) break;
    const prev = before.get(k);
    if (prev) continue;
    const id = k.slice(k.lastIndexOf("/") + 1);
    const hit = byIdBefore.get(id);
    if (!hit && !(freshDrop && freshDrop.id === id)) continue;
    const fromDrop = Boolean(freshDrop && freshDrop.id === id);
    const from = fromDrop ? freshDrop.rect : hit.rect;
    if (fromDrop) state.lastDrop = null;
    if (!fromDrop && Math.hypot(to.left - from.left, to.top - from.top) < 28) continue;
    spawnFlight(layer, from, to, k, fromDrop ? Math.max(120, dur * 0.72) : dur, false, fromDrop);
    spawned++;
  }

  // Opponent face-down draws flying into peeking hand fan
  if (v && Array.isArray(v.seats)) {
    v.seats.forEach((seat, idx) => {
      if (idx === v.me || spawned >= 12) return;
      const oldH = prevHands.get(idx);
      const newH = typeof seat.hand === "number" ? seat.hand : 0;
      if (oldH != null && newH > oldH) {
        const area = document.querySelector(`[data-seat="${idx}"]`);
        const fan = area?.querySelector(".opp-hand-fan");
        const deck = area?.querySelector('[data-zone="deck"]');
        if (fan && deck) {
          spawnFlight(layer, deck.getBoundingClientRect(), fan.getBoundingClientRect(), "", dur, true);
          playCue("draw");
          spawned++;
        }
      }
    });
  }
}

function spawnFlight(layer, from, to, key, dur, hidden, isDrop = false) {
  const ghost = document.createElement("div");
  ghost.className = "flight-card";
  const w = Math.max(46, Math.min(92, to.width));
  ghost.style.width = `${w}px`;
  ghost.style.left = `${from.left}px`;
  ghost.style.top = `${from.top}px`;
  if (hidden) {
    ghost.style.background = "radial-gradient(circle at center, #3e2d1d 0%, #1d150e 72%)";
  } else {
    const el = document.querySelector(`[data-card-key="${CSS.escape(key)}"]`);
    const name = el?.dataset.artName || "";
    const src = state.artUrls[name];
    if (src) {
      const img = document.createElement("img");
      img.src = src;
      ghost.appendChild(img);
    }
  }
  layer.appendChild(ghost);
  const dx = (to.left + to.width * 0.5) - (from.left + from.width * 0.5);
  const dy = (to.top + to.height * 0.5) - (from.top + from.height * 0.5);
  const frames = isDrop
    ? [
        { transform: "translate(0px, 0px) scale(1.08)", opacity: 0.98 },
        { transform: `translate(${dx}px, ${dy}px) scale(1)`, opacity: 0.94 },
      ]
    : [
        { transform: "translate(0px, 0px) scale(0.95)", opacity: 0.96 },
        { transform: `translate(${dx * 0.5}px, ${dy * 0.5 - 26}px) scale(1.08)`, opacity: 1, offset: 0.5 },
        { transform: `translate(${dx}px, ${dy}px) scale(1)`, opacity: 0.92 },
      ];
  const anim = ghost.animate(frames, {
    duration: dur,
    easing: isDrop ? "cubic-bezier(0.2, 0.9, 0.3, 1)" : "cubic-bezier(0.22, 0.85, 0.35, 1)",
  });
  anim.onfinish = () => ghost.remove();
  anim.oncancel = () => ghost.remove();
}

// ---------- Rendering ----------
function startTableLoading(stageLabel = "Starting") {
  const wrap = $("table-loading-wrap");
  if (!wrap) return;
  if (!state.loadingStart) state.loadingStart = Date.now();
  wrap.hidden = false;
  const update = () => {
    if (!state.loadingStart) return;
    const elapsed = (Date.now() - state.loadingStart) / 1000;
    const pct = Math.min(92, Math.round(12 + 80 * (1 - Math.exp(-elapsed / 6.5))));
    let text = "Connecting to table...";
    if (stageLabel === "Recovering") text = "Restoring saved match...";
    else if (elapsed >= 7) text = "Dealing opening hands...";
    else if (elapsed >= 2) text = "Starting rules engine & building 400 cards...";
    else text = "Launching rules engine...";
    $("table-loading-fill").style.width = `${pct}%`;
    $("table-loading-label").textContent = `${text} (${elapsed.toFixed(1)}s)`;
  };
  update();
  if (!state.loadingTimer) state.loadingTimer = setInterval(update, 180);
}

function stopTableLoading() {
  if (state.loadingTimer) { clearInterval(state.loadingTimer); state.loadingTimer = null; }
  state.loadingStart = 0;
  const wrap = $("table-loading-wrap");
  if (wrap) wrap.hidden = true;
}

function buildLobbyKey(v) {
  const roster = (v.roster || []).map((r) => `${r.seat}:${r.name}:${r.present ? 1 : 0}:${r.original ? 1 : 0}:${r.isBot ? 1 : 0}:${r.deck || ""}:${r.ready ? 1 : 0}`).join(",");
  return `${v.room}|${v.rev}|${v.inLobby ? 1 : 0}|${v.waitingForJoin ? 1 : 0}|${v.paused ? 1 : 0}|${v.allPresent ? 1 : 0}|${v.allDecksSelected ? 1 : 0}|${v.allReady ? 1 : 0}|${v.host || ""}|${v.isResume ? 1 : 0}|${v.engineError || ""}|${roster}`;
}

function buildRenderKey(v) {
  const histLen = Array.isArray(v.history) ? v.history.length : 0;
  const prVer = v.priority ? v.priority.version : 0;
  return `${v.room}|${v.rev}|${v.engine || ""}|${v.sequence || 0}|${v.paused ? 1 : 0}|${state.browsing ? 1 : 0}|${prVer}|${histLen}|${v.engineError || ""}`;
}

function syncWaitTimer(v) {
  const waiting = Boolean(
    v && v.engine && v.engine !== "Finished" && !v.paused &&
    v.actor >= 0 && v.actor !== v.me
  );
  if (!waiting) {
    state.waitingKey = "";
    state.waitingSince = 0;
    if (state.waitTimer) { clearInterval(state.waitTimer); state.waitTimer = null; }
    return;
  }
  const key = `${v.room}|${v.sequence}|${v.actor}`;
  if (key !== state.waitingKey) {
    state.waitingKey = key;
    state.waitingSince = Date.now();
  }
  if (!state.waitTimer) {
    state.waitTimer = setInterval(() => {
      const q = document.querySelector("#action-panel .panel-question[data-wait-name]");
      if (!q || !state.waitingSince) return;
      const secs = Math.max(0, Math.floor((Date.now() - state.waitingSince) / 1000));
      const base = q.dataset.waitName;
      q.textContent = secs > 0 ? `${base} (${secs}s)` : `${base}...`;
    }, 1000);
  }
}

function applyView(v) {
  // Ignore responses after leaving the room or from a different room.
  if (!state.roomId || (v.room && v.room !== state.roomId)) {
    return;
  }
  // Ignore stale out-of-order responses for the same room so the board never jumps backward.
  if (typeof v.rev === "number" && v.room && v.room === state.lastRoom && v.rev < state.lastRev) {
    return;
  }
  if (v.room) state.lastRoom = v.room;
  if (typeof v.rev === "number") state.lastRev = v.rev;

  state.view = v;
  if (v.invite) state.roomInvite = v.invite;

  if (v.engineError) {
    stopPolling();
    stopTableLoading();
    setMenuMsg(v.engineError, true);
  }
  const isLobby = Boolean(state.roomId && (v.inLobby || v.waitingForJoin || (v.paused && v.missingPlayers?.length)));
  if (isLobby) {
    stopTableLoading();
    $("table").hidden = true;
    $("floating-settings-btn").hidden = false;
    state.lastRenderKey = "";
    syncWaitTimer(null);
    closeRespond();
    closeAbilityModal();
    closeSearchModal();
    const cp = $("center-prompt");
    if (cp) { cp.innerHTML = ""; cp.hidden = true; }
    const lkey = buildLobbyKey(v);
    if (lkey !== state.lastLobbyKey) {
      state.lastLobbyKey = lkey;
      renderLobbyOverlay(v);
    }
    if (v.engineError) $("lobby-error").textContent = v.engineError;
    return;
  }
  state.lastLobbyKey = "";
  $("lobby-overlay").hidden = true;

  const seats = v.seats || [];
  if (seats.length < 2) {
    $("table").hidden = true;
    $("floating-settings-btn").hidden = false;
    $("menu-overlay").hidden = false;
    state.lastRenderKey = "";
    syncWaitTimer(null);
    if (!v.engineError) {
      startTableLoading(v.engine || "Starting");
    }
    return;
  }

  stopTableLoading();
  $("menu-overlay").hidden = true;
  $("floating-settings-btn").hidden = true;
  $("table").hidden = false;

  if (v.engine && state.lastSeq >= 0 && v.sequence < state.lastSeq) {
    state.fullHistory = [];
    state.submittedSeq = -1;
    state.dismissedRespond.clear();
  }
  if (v.engine) {
    state.lastSeq = v.sequence;
  }
  if (state.submittedSeq !== v.sequence) state.submittedSeq = -1;

  syncWaitTimer(v);
  maybeStartDiceRoll(v);
  const wasAbility = state.abilityOpen;
  const wasRespond = state.respondOpen;
  const wasSearch = state.searchOpen;
  maybeOpenSearchModal(v);
  maybeOpenAbilityModal(v);
  maybeOpenRespond(v);

  // Only rebuild the table DOM when game state actually changed.
  // Rebuilding on every unchanged poll dropped mouse clicks and restarted CSS hover transitions.
  const rkey = buildRenderKey(v);
  if (rkey !== state.lastRenderKey) {
    state.lastRenderKey = rkey;
    if (v.engine && v.history) mergeHistory(v.history);
    const prevRects = captureRects();
    const prevTapped = captureTapped();
    const prevHands = new Map(state.prevHandCounts);
    state.prevHandCounts.clear();
    seats.forEach((s, i) => state.prevHandCounts.set(i, typeof s.hand === "number" ? s.hand : 0));

    renderTable(v);
    const nextRects = captureRects();
    launchFlights(prevRects, nextRects, prevHands, v);
    animateTapChanges(prevTapped);
    state.prevRects = nextRects;
  } else if (wasAbility !== state.abilityOpen || wasRespond !== state.respondOpen || wasSearch !== state.searchOpen) {
    renderActionPanel(v);
  }
}

function renderTable(v) {
  const me = v.me;
  const n = v.seats.length;
  const activeSeat = v.engine ? v.active : v.turn;
  const isMyTurn = activeSeat === me;
  const stack = v.stack || [];

  // Group stack objects by controller seat
  const stackBySeat = new Map();
  stack.forEach((obj, idx) => {
    const c = typeof obj.controller === "number" ? obj.controller : me;
    if (!stackBySeat.has(c)) stackBySeat.set(c, []);
    stackBySeat.get(c).push({ obj, idx });
  });

  // Opponents row
  const oppRow = $("opponents-row");
  oppRow.innerHTML = "";
  for (let rel = 1; rel < n; rel++) {
    const who = (me + rel) % n;
    const seat = v.seats[who];
    const area = document.createElement("div");
    area.className = "seat-area" + (activeSeat === who ? " active-turn" : "");
    area.dataset.seat = String(who);
    area.style.setProperty("--accent", SEAT_COLORS[who % 4]);

    // Peeking opponent hand fan (~3/4 tucked behind opaque header)
    const hcount = typeof seat.hand === "number" ? seat.hand : 0;
    if (hcount > 0) {
      const fan = document.createElement("div");
      fan.className = "opp-hand-fan";
      const shown = Math.min(10, hcount);
      for (let j = 0; j < shown; j++) {
        const back = document.createElement("div");
        back.className = "opp-hand-back";
        const delta = j - (shown - 1) * 0.5;
        back.style.transform = `rotate(${delta * 3.5}deg) translateY(${Math.abs(delta) * 0.7}px)`;
        fan.appendChild(back);
      }
      area.appendChild(fan);
    }

    const hdr = document.createElement("div");
    hdr.className = "seat-header";
    hdr.innerHTML = `
      <div class="seat-name-wrap">
        <span class="seat-dot"></span>
        <span class="seat-name">${esc(seat.name)}</span>
        ${activeSeat === who ? '<span class="turn-pill">Turn</span>' : ""}
      </div>
      <div class="seat-stats">
        <span><strong>${seat.life ?? "—"}</strong> life</span>
        <span>H ${hcount}</span>
        <span>D ${seat.deck ?? 0}</span>
      </div>`;
    area.appendChild(hdr);

    const body = document.createElement("div");
    body.className = "opp-body";
    const mat = buildBoardMat(who, seat, stackBySeat.get(who) || [], v);
    body.appendChild(mat);
    const zg = buildZoneGrid(who, seat, v, true);
    body.appendChild(zg);
    area.appendChild(body);
    oppRow.appendChild(area);
  }

  // Center bar
  const badge = $("turn-badge");
  badge.style.setProperty("--accent", SEAT_COLORS[(activeSeat >= 0 ? activeSeat : 0) % 4]);
  badge.textContent = activeSeat === me ? "You" : (v.seats[activeSeat]?.name || "—");

  const pills = $("phase-pills");
  pills.innerHTML = "";
  const pr = v.priority || {};
  const curPt = v.engine ? (pr.point || "") : "";
  const curIdx = PHASE_PILLS.findIndex(([id]) => id === curPt);
  const stops = new Set(Array.isArray(pr.stops) ? pr.stops : []);
  const stackEmpty = !v.engine || !stack.length;
  const fullCtrl = Boolean(v.engine && pr.full);

  PHASE_PILLS.forEach(([pt, label], i) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "phase-pill";
    const ahead = v.engine && curIdx >= 0 && i > curIdx && stackEmpty && !fullCtrl;
    if (i === curIdx) btn.classList.add("current");
    if (pr.go === pt) btn.classList.add("go");
    if (ahead) btn.classList.add("ahead");
    if (stops.has(pt)) btn.classList.add("has-stop");
    btn.textContent = label;
    btn.addEventListener("click", () => {
      if (v.engine && ahead) sendPlan("go", pt);
    });
    btn.addEventListener("contextmenu", (e) => {
      e.preventDefault();
      if (v.engine && pt !== "turn") sendPlan("stop", pt);
    });
    pills.appendChild(btn);
  });

  // Local seat
  const mySeat = v.seats[me];
  const localArea = $("local-seat");
  localArea.classList.toggle("active-turn", isMyTurn);
  localArea.style.setProperty("--accent", SEAT_COLORS[me % 4]);

  const lhdr = $("local-header");
  const manaPool = formatMana(mySeat.mana);
  lhdr.innerHTML = `
    <div class="seat-name-wrap">
      <span class="seat-dot"></span>
      <span class="seat-name">${esc(mySeat.name)} (You)</span>
      ${isMyTurn ? '<span class="turn-pill">Your Turn</span>' : ""}
      ${v.engine && v.actor === me && !isMyTurn && stack.length > 0 ? '<span class="turn-pill respond">Respond</span>' : ""}
    </div>
    <div class="seat-stats">
      ${manaPool ? `<span class="mana-tag">${manaPool}</span>` : ""}
      <span><strong>${mySeat.life ?? "—"}</strong> life</span>
      <span>Hand ${(v.hand || []).length}</span>
      <span>Deck ${mySeat.deck ?? 0}</span>
    </div>`;

  // Bottom horizontal hand row — skip DOM rebuild when hand cards and legality are unchanged
  const handEl = $("local-hand");
  const handItems = (v.hand || []).map((obj) => ({ obj, li: linkedIndex(obj) }));
  const handKey = `${me}|${handItems.map(({ obj, li }) => `${obj.id ?? obj}:${obj.name ?? ""}:${li}`).join(",")}`;
  if (handEl.dataset.handKey !== handKey) {
    handEl.dataset.handKey = handKey;
    handEl.innerHTML = "";
    handItems.forEach(({ obj, li }) => {
      const el = makeCardEl(obj, { zone: "hand", owner: me, legalIdx: li });
      wireHandCard(el, obj, li);
      handEl.appendChild(el);
    });
  }
  layoutHandFan();

  // Local battlefield
  const localBoard = $("local-board");
  localBoard.innerHTML = "";
  const localMat = buildBoardMat(me, mySeat, stackBySeat.get(me) || [], v);
  localBoard.replaceWith(localMat);
  localMat.id = "local-board";

  // Local zones, always-visible Commander slot & action panel
  const lzones = $("local-zones");
  lzones.innerHTML = "";
  lzones.classList.toggle("four-col", !v.engine);
  lzones.append(...buildZoneGrid(me, mySeat, v, false, Boolean(v.engine)).childNodes);
  renderCommanderSlot(v);
  renderActionPanel(v);
}

function layoutHandFan() {
  const handEl = $("local-hand");
  if (!handEl) return;
  const cards = Array.from(handEl.querySelectorAll(":scope > .card"));
  if (!cards.length) return;
  const n = cards.length;
  const avail = Math.max(180, handEl.clientWidth - 24);
  // Compute each card's natural width from the hand height & card aspect ratio.
  const cardH = Math.max(96, handEl.clientHeight - 10);
  const cardW = Math.min(156, cardH * (672 / 936));
  const normalGap = 8;
  let marginLeft = normalGap;
  if (n > 1 && n * cardW + (n - 1) * normalGap > avail) {
    const step = Math.max(36, (avail - cardW) / (n - 1));
    marginLeft = Math.min(normalGap, step - cardW);
  }
  const nextMargin = (i) => (i === 0 ? "0px" : `${marginLeft.toFixed(1)}px`);
  cards.forEach((c, i) => {
    const val = nextMargin(i);
    if (c.style.marginLeft !== val) c.style.marginLeft = val;
  });
}

function renderCommanderSlot(v) {
  const slot = $("commander-slot");
  if (!slot) return;
  if (!v || !v.engine) {
    slot.hidden = true;
    slot.innerHTML = "";
    return;
  }
  slot.hidden = false;
  slot.innerHTML = "";
  const me = v.me;
  const mySeat = v.seats[me] || {};
  const cmdZone = Array.isArray(mySeat.command) ? mySeat.command : [];
  const key = `${v.room || state.roomId}/${me}`;
  if (cmdZone.length) {
    state.knownCommanders.set(key, cmdZone[cmdZone.length - 1]);
  }
  const remembered = state.knownCommanders.get(key) || null;
  const cmdName = remembered ? stripSuffix(remembered.name || "") : "";
  const findByName = (arr) => Array.isArray(arr) && cmdName
    ? arr.find((c) => stripSuffix(c.name || "") === cmdName)
    : null;

  let liveObj = cmdZone.length ? cmdZone[cmdZone.length - 1] : null;
  let where = liveObj ? "Command zone" : "";
  let zoneKey = "command";
  if (!liveObj && cmdName) {
    const onBoard = findByName(mySeat.board);
    if (onBoard) { liveObj = onBoard; where = "On battlefield"; zoneKey = "board"; }
    else {
      const onStack = (v.stack || []).find((c) => c.controller === me && stripSuffix(c.name || "") === cmdName);
      if (onStack) { liveObj = onStack; where = "On the stack"; zoneKey = "stack"; }
      else {
        const inHand = findByName(v.hand);
        if (inHand) { liveObj = inHand; where = "In hand"; zoneKey = "hand"; }
        else {
          const inGrave = findByName(mySeat.discard);
          if (inGrave) { liveObj = inGrave; where = "Graveyard"; zoneKey = "discard"; }
          else {
            const inExile = findByName(mySeat.exile);
            if (inExile) { liveObj = inExile; where = "Exile"; zoneKey = "exile"; }
          }
        }
      }
    }
  }
  const shown = liveObj || remembered;
  const li = liveObj && (zoneKey === "command" || zoneKey === "board" || zoneKey === "hand")
    ? linkedIndex(liveObj)
    : -1;
  const cmdInfo = Array.isArray(mySeat.commanders) ? mySeat.commanders[0] : null;
  const tax = cmdInfo && typeof cmdInfo.tax === "number" ? cmdInfo.tax : 0;

  if (shown) {
    const cardEl = makeCardEl(shown, { zone: zoneKey, owner: me, legalIdx: li });
    if (zoneKey !== "command") cardEl.classList.add("away");
    cardEl.addEventListener("click", () => {
      if (li >= 0) answerPrompt(li);
      else openInspect(shown, me, zoneKey);
    });
    slot.appendChild(cardEl);
  } else {
    const ph = document.createElement("div");
    ph.className = "commander-placeholder";
    ph.textContent = "Commander";
    slot.appendChild(ph);
  }

  const meta = document.createElement("div");
  meta.className = "commander-meta";
  const lbl = document.createElement("div");
  lbl.className = "commander-label";
  lbl.textContent = "Commander";
  const nm = document.createElement("div");
  nm.className = "commander-name";
  nm.textContent = shown ? stripSuffix(shown.name || "Commander") : "—";
  const st = document.createElement("div");
  st.className = "commander-status" + (li >= 0 && zoneKey === "command" ? " ready" : "");
  st.textContent = li >= 0 && zoneKey === "command"
    ? "Castable · click"
    : (where || (shown ? "In deck" : "Waiting..."));
  meta.append(lbl, nm, st);
  if (tax > 0) {
    const tx = document.createElement("span");
    tx.className = "commander-tax";
    tx.textContent = `Tax +${tax}`;
    meta.appendChild(tx);
  }
  slot.appendChild(meta);
}

function formatMana(m) {
  if (!m || typeof m !== "object") return "";
  const syms = [];
  for (const [k, n] of Object.entries(m)) {
    if (n > 0) syms.push(`${n}${k[0]}`);
  }
  return syms.join(" ");
}

function buildBoardMat(who, seat, pendingList, v) {
  const mat = document.createElement("div");
  mat.className = "board-mat";
  const lanes = { creatures: [], supports: [], lands: [] };
  (seat.board || []).forEach((obj) => {
    const lane = v.engine ? laneOf(obj.type) : "creatures";
    lanes[lane].push(obj);
  });
  ["creatures", "supports", "lands"].forEach((key) => {
    const row = document.createElement("div");
    row.className = `lane lane-${key}`;
    lanes[key].forEach((obj) => {
      const li = linkedIndex(obj);
      const attacking = Boolean(obj.attacking);
      const el = makeCardEl(obj, { zone: "board", owner: who, legalIdx: li, attacking });
      wireBoardCard(el, obj, who, li);
      row.appendChild(el);
    });
    mat.appendChild(row);
  });

  if (pendingList.length) {
    const wrap = document.createElement("div");
    wrap.className = "pending-stack";
    const lbl = document.createElement("div");
    lbl.className = "pending-label";
    lbl.textContent = pendingList.some((p) => p.idx === 0) ? "On Stack · Resolves Next" : "On Stack";
    wrap.appendChild(lbl);
    const cardsRow = document.createElement("div");
    cardsRow.className = "pending-cards";
    pendingList.forEach(({ obj, idx }) => {
      const li = linkedIndex(obj);
      const el = makeCardEl(obj, { zone: "stack", owner: who, legalIdx: li, stackOrder: idx });
      el.addEventListener("click", () => {
        if (li >= 0) answerPrompt(li);
        else openInspect(obj, who, "stack");
      });
      cardsRow.appendChild(el);
    });
    wrap.appendChild(cardsRow);
    const topItem = pendingList.find((p) => p.idx === 0)?.obj || pendingList[0].obj;
    if (Array.isArray(topItem.targets) && topItem.targets.length) {
      const tEl = document.createElement("div");
      tEl.className = "pending-target";
      tEl.textContent = "→ " + topItem.targets.map(cleanOptionText).join(", ");
      wrap.appendChild(tEl);
    }
    mat.appendChild(wrap);
  }
  return mat;
}

function buildZoneGrid(who, seat, v, compact, hideCommand = false) {
  const zg = document.createElement("div");
  zg.className = "zone-grid";
  const defs = [
    ["command", v.engine ? "Command" : "Reveal"],
    ["deck", "Library"],
    ["discard", "Grave"],
    ["exile", "Exile"],
  ].filter(([k]) => !(hideCommand && k === "command"));
  defs.forEach(([key, label]) => {
    const val = seat[key];
    const count = Array.isArray(val) ? val.length : (Number(val) || 0);
    const slot = document.createElement("button");
    slot.type = "button";
    slot.dataset.zone = key;
    slot.className = "zone-slot" + (count > 0 ? " occupied" : "");
    slot.innerHTML = compact
      ? `<span>${label}</span><span class="zone-count">${count}</span>`
      : `<span class="zone-count">${count}</span><span>${label}</span>`;
    slot.addEventListener("click", () => {
      if (key === "deck") {
        if (!v.engine && who === v.me) sendAction("draw");
        return;
      }
      if (Array.isArray(val) && val.length) {
        if (key === "command" && who === v.me && v.engine) {
          const cmdObj = val[val.length - 1];
          const li = linkedIndex(cmdObj);
          if (li >= 0) { answerPrompt(li); return; }
        }
        openZoneBrowser(who, label, val, key);
      }
    });
    zg.appendChild(slot);
  });
  return zg;
}

function renderActionPanel(v) {
  const panel = $("action-panel");
  const cp = $("center-prompt");
  panel.innerHTML = "";
  if (cp) { cp.innerHTML = ""; cp.hidden = true; }
  $("table")?.classList.remove("picking-target");
  document.querySelectorAll(".seat-header.targetable-seat").forEach((hdr) => {
    hdr.classList.remove("targetable-seat");
    hdr.onclick = null;
  });
  document.querySelectorAll(".card.choice-hover").forEach((c) => c.classList.remove("choice-hover"));

  const phase = PHASE_NAMES[v.phase] || v.phase || "Free play";
  const phEl = document.createElement("div");
  phEl.className = "panel-phase";
  phEl.textContent = phase;
  panel.appendChild(phEl);

  const modalBlocking = Boolean(state.abilityOpen || state.respondOpen || state.searchOpen || state.diceActive);

  if (!v.engine) {
    const q = document.createElement("div");
    q.className = "panel-question";
    q.textContent = "Free table";
    panel.appendChild(q);
    if (cp && !modalBlocking && !v.paused) {
      const bar = document.createElement("div");
      bar.className = "cp-bar";
      const row = document.createElement("div");
      row.className = "cp-buttons";
      const dBtn = document.createElement("button");
      dBtn.type = "button";
      dBtn.className = "opt-btn";
      dBtn.textContent = "Draw Card (D)";
      dBtn.onclick = () => sendAction("draw");
      const pBtn = document.createElement("button");
      pBtn.type = "button";
      pBtn.className = "opt-btn primary";
      pBtn.textContent = "Pass Turn (Space)";
      pBtn.onclick = () => sendAction("pass");
      row.append(dBtn, pBtn);
      bar.appendChild(row);
      cp.appendChild(bar);
      cp.hidden = false;
    }
    return;
  }

  const waitLabel = (who) => {
    if (v.actor === v.me) return "Resolving";
    const top = (v.stack || [])[0];
    if (top) return `Waiting for ${who} to respond to ${stripSuffix(top.name || "spell")}`;
    return `Waiting for ${who} · ${phase}`;
  };
  const prompt = v.prompt;
  const isMyPrompt = v.actor === v.me && prompt && Array.isArray(prompt.options) && prompt.options.length;
  if (!isMyPrompt) {
    const who = v.actor >= 0 ? (v.seats[v.actor]?.name || "Opponent") : "Table";
    const q = document.createElement("div");
    q.className = "panel-question";
    if (v.engine === "Finished") {
      q.textContent = `Game over · ${v.result || ""}`;
    } else if (v.paused) {
      q.textContent = `Paused · waiting for ${who}`;
    } else {
      const base = waitLabel(who);
      q.dataset.waitName = base;
      const secs = state.waitingSince ? Math.max(0, Math.floor((Date.now() - state.waitingSince) / 1000)) : 0;
      q.textContent = secs > 0 ? `${base} (${secs}s)` : `${base}...`;
    }
    panel.appendChild(q);
    return;
  }

  const q = document.createElement("div");
  q.className = "panel-question";
  q.textContent = MODAL_PROMPT_TYPES.has(prompt.type) ? "Choose center screen" : "Your turn";
  panel.appendChild(q);

  // Blocking prompts render in the dimmed center-screen overlay, not in #center-prompt.
  if (!cp || modalBlocking || MODAL_PROMPT_TYPES.has(prompt.type) || v.paused) return;

  const passing = prompt.type === "SELECT" && prompt.options[0] === "Pass priority";
  const isTargeting = Boolean(
    v.engine && v.actor === v.me && prompt &&
    (prompt.type === "PICK_TARGET" || prompt.meta?.step === "pick_target")
  );
  $("table").classList.toggle("picking-target", isTargeting);
  const seatTargets = new Map();
  if (isTargeting && Array.isArray(prompt.targetSeats)) {
    prompt.targetSeats.forEach((seatIdx, optIdx) => {
      if (typeof seatIdx === "number" && seatIdx >= 0 && !seatTargets.has(seatIdx)) {
        seatTargets.set(seatIdx, optIdx);
      }
    });
  }
  document.querySelectorAll(".seat-header").forEach((hdr) => {
    hdr.classList.remove("targetable-seat");
    hdr.onclick = null;
  });
  seatTargets.forEach((optIdx, seatIdx) => {
    const hdr = seatIdx === v.me
      ? $("local-header")
      : document.querySelector(`[data-seat="${seatIdx}"] .seat-header`);
    if (hdr) {
      hdr.classList.add("targetable-seat");
      hdr.onclick = () => answerPrompt(optIdx);
    }
  });

  const bar = document.createElement("div");
  bar.className = "cp-bar";
  const qText = promptSubtitleFor(prompt, v);
  if (qText) {
    const lbl = document.createElement("div");
    lbl.className = "cp-label";
    lbl.textContent = qText;
    bar.appendChild(lbl);
  }

  const hint = document.createElement("div");
  hint.className = "cp-hint";

  if (passing && state.browsing && prompt.options.length > 1) {
    // Primary advance button stays pinned at top; remaining choices are grouped by action category.
    const topRow = document.createElement("div");
    topRow.className = "cp-buttons";
    const advBtn = document.createElement("button");
    advBtn.type = "button";
    advBtn.className = "opt-btn primary";
    advBtn.textContent = friendlyOption(prompt.options[0], prompt, v, 0);
    advBtn.addEventListener("click", () => answerPrompt(0));
    topRow.appendChild(advBtn);
    bar.appendChild(topRow);

    const mySeat = v.seats?.[v.me] || {};
    const handById = new Map((v.hand || []).map((c) => [String(c.id), c]));
    const boardById = new Map((mySeat.board || []).map((c) => [String(c.id), c]));
    const cmdById = new Map((mySeat.command || []).map((c) => [String(c.id), c]));
    const links = Array.isArray(prompt.links) ? prompt.links : [];

    const groups = [
      { key: "land", label: "Play Land", items: [] },
      { key: "cast", label: "Cast Spell", items: [] },
      { key: "mana", label: "Tap / Mana", items: [] },
      { key: "ability", label: "Activate", items: [] },
      { key: "other", label: "Other", items: [] },
    ];
    const byKey = Object.fromEntries(groups.map((g) => [g.key, g]));

    for (let i = 1; i < prompt.options.length; i++) {
      const raw = String(prompt.options[i] || "");
      const link = String(links[i] || "");
      let cat = "other";
      if (raw.startsWith("Untap ")) {
        cat = "mana";
      } else if (handById.has(link)) {
        cat = String(handById.get(link).type || "").includes("Land") ? "land" : "cast";
      } else if (cmdById.has(link)) {
        cat = "cast";
      } else if (boardById.has(link)) {
        cat = String(boardById.get(link).type || "").includes("Land") ? "mana" : "ability";
      }
      byKey[cat].items.push({ idx: i, raw, link });
    }

    const groupsWrap = document.createElement("div");
    groupsWrap.className = "cp-groups";
    groups.forEach((g) => {
      if (!g.items.length) return;
      const sec = document.createElement("div");
      sec.className = `cp-group cp-group-${g.key}`;
      const glbl = document.createElement("div");
      glbl.className = "cp-group-label";
      glbl.textContent = g.label;
      sec.appendChild(glbl);
      const grow = document.createElement("div");
      grow.className = "cp-group-items";
      g.items.forEach(({ idx, raw, link }) => {
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = "opt-btn";
        const label = friendlyOption(raw, prompt, v, idx);
        btn.innerHTML = `<span class="opt-key">${idx + 1}</span><span>${esc(label)}</span>`;
        btn.addEventListener("click", () => answerPrompt(idx));
        if (link) {
          const setHover = (on) => {
            document.querySelectorAll(`[data-card-key$="/${CSS.escape(link)}"]`).forEach((c) => {
              c.classList.toggle("choice-hover", on);
            });
          };
          btn.addEventListener("pointerenter", () => setHover(true));
          btn.addEventListener("pointerleave", () => setHover(false));
        }
        grow.appendChild(btn);
      });
      sec.appendChild(grow);
      groupsWrap.appendChild(sec);
    });
    bar.appendChild(groupsWrap);
    hint.textContent = "Space: advance · Tab: hide choices · Hover to highlight card";
  } else {
    const row = document.createElement("div");
    row.className = "cp-buttons";
    const count = passing && !state.browsing ? 1 : prompt.options.length;
    for (let i = 0; i < count; i++) {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "opt-btn" + ((passing || prompt.options[i] === "Done") && i === 0 ? " primary" : "");
      const label = friendlyOption(prompt.options[i], prompt, v, i);
      btn.innerHTML = (passing && i === 0)
        ? esc(label)
        : `<span class="opt-key">${i + 1}</span><span>${esc(label)}</span>`;
      btn.addEventListener("click", () => answerPrompt(i));
      row.appendChild(btn);
    }
    bar.appendChild(row);
    hint.textContent = passing ? "Space: advance · Tab: all choices" : "1–4: pick · Click cards directly";
  }

  bar.appendChild(hint);

  cp.appendChild(bar);
  cp.hidden = false;
}

function friendlyQuestion(prompt, v) {
  const m = String(prompt.message || "");
  if (prompt.type === "SELECT" && prompt.options[0] === "Pass priority") {
    const top = (v.stack || [])[0];
    if (top) {
      const name = stripSuffix(top.name || "spell");
      const tgt = Array.isArray(top.targets) && top.targets.length
        ? ` → ${top.targets.map(cleanOptionText).join(", ")}`
        : "";
      return `Waiting to resolve: ${name}${tgt}`;
    }
    const mana = formatMana(v.seats?.[v.me]?.mana);
    return mana ? `Unspent mana: ${mana}` : "";
  }
  if (prompt.type === "ASK" && m.includes("ulligan")) return "Keep this hand?";
  if (m === "Select attackers") return "Drag creatures up to attack";
  if (m === "Select blockers") return "Drag creatures up to block";
  return m.replace(/\s*\[[0-9a-f]{3,6}\]\s*$/i, "").trim();
}

function friendlyOption(raw, prompt, v, i) {
  const clean = cleanOptionText(raw);
  const passing = prompt.type === "SELECT" && prompt.options[0] === "Pass priority";
  if (passing && i === 0) {
    if ((v.stack || []).length || v.active !== v.me) return "Continue";
    const map = {
      "precombat main step": "To combat",
      "postcombat main step": "To end step",
      upkeep: "To draw",
      "draw step": "To main phase",
      "begin combat step": "To attackers",
      "end of combat step": "To second main",
    };
    return map[v.phase] || "Next";
  }
  if (prompt.type === "SELECT" && clean === "Done") {
    if (prompt.message === "Select attackers") return "Confirm attackers";
    if (prompt.message === "Select blockers") return "Confirm blockers";
  }
  return clean;
}

// ---------- Pointer drag-to-play & drag-to-attack ----------
function createDragGhost(sourceEl, x, y) {
  const layer = $("flight-layer");
  const ghost = sourceEl.cloneNode(true);
  ghost.classList.remove("tapped", "sick", "attacking", "dragging");
  ghost.classList.add("drag-ghost");
  const rect = sourceEl.getBoundingClientRect();
  const w = Math.max(96, Math.min(138, rect.width || 124));
  ghost.style.width = `${w}px`;
  ghost.style.left = `${x - w * 0.5}px`;
  ghost.style.top = `${y - w * (936 / 672) * 0.5}px`;
  layer.appendChild(ghost);
  return { ghost, halfW: w * 0.5, halfH: w * (936 / 672) * 0.5 };
}

function wireHandCard(el, obj, legalIdx) {
  el.addEventListener("pointerdown", (e) => {
    if (e.button !== 0) return;
    e.preventDefault();
    unlockAudio();
    const pid = e.pointerId;
    const startX = e.clientX, startY = e.clientY;
    let moved = false;
    let drag = null;
    const cleanup = () => {
      window.removeEventListener("pointermove", onMove);
      window.removeEventListener("pointerup", onUp);
      window.removeEventListener("pointercancel", onCancel);
      if (drag) { drag.ghost.remove(); drag = null; }
      el.classList.remove("dragging");
      $("local-board")?.classList.remove("drop-active");
    };
    const onMove = (me) => {
      if (me.pointerId !== pid) return;
      if (!moved && Math.hypot(me.clientX - startX, me.clientY - startY) > 6) {
        moved = true;
        drag = createDragGhost(el, me.clientX, me.clientY);
        el.classList.add("dragging");
      }
      if (drag) {
        drag.ghost.style.left = `${me.clientX - drag.halfW}px`;
        drag.ghost.style.top = `${me.clientY - drag.halfH}px`;
        const board = $("local-board");
        if (board) {
          const over = legalIdx >= 0 && me.clientY <= board.getBoundingClientRect().bottom;
          board.classList.toggle("drop-active", over);
        }
      }
    };
    const onCancel = (ce) => {
      if (ce.pointerId !== pid) return;
      cleanup();
    };
    const onUp = (ue) => {
      if (ue.pointerId !== pid) return;
      const boardRect = $("local-board")?.getBoundingClientRect();
      const droppedOnBoard = Boolean(boardRect && ue.clientY <= boardRect.bottom);
      const dropRect = drag ? drag.ghost.getBoundingClientRect() : null;
      cleanup();
      if (legalIdx >= 0) {
        if (!moved || droppedOnBoard) {
          if (moved && dropRect && obj?.id != null) {
            state.lastDrop = {
              id: String(obj.id),
              rect: { left: dropRect.left, top: dropRect.top, width: dropRect.width, height: dropRect.height },
              at: Date.now(),
            };
          }
          answerPrompt(legalIdx);
        }
      } else if (!moved) {
        openInspect(obj, state.view.me, "hand");
      }
    };
    window.addEventListener("pointermove", onMove);
    window.addEventListener("pointerup", onUp);
    window.addEventListener("pointercancel", onCancel);
  });
}

function wireBoardCard(el, obj, who, legalIdx) {
  el.addEventListener("pointerdown", (e) => {
    if (e.button !== 0) return;
    e.preventDefault();
    unlockAudio();
    const v = state.view;
    if (!v.engine) {
      if (who === v.me) sendAction("turn", { id: obj.id });
      return;
    }
    const pid = e.pointerId;
    const isCombat = (declaringAttackers() || declaringBlockers()) && legalIdx >= 0;
    const r = el.getBoundingClientRect();
    const ox = r.left + r.width * 0.5;
    const oy = r.top + r.height * 0.5;
    const startX = e.clientX, startY = e.clientY;
    let moved = false;
    const line = $("target-line");
    const cleanup = () => {
      window.removeEventListener("pointermove", onMove);
      window.removeEventListener("pointerup", onUp);
      window.removeEventListener("pointercancel", onCancel);
      line.hidden = true;
      el.classList.remove("dragging");
      $("opponents-row")?.classList.remove("drop-active");
    };
    const onMove = (me) => {
      if (me.pointerId !== pid) return;
      if (Math.hypot(me.clientX - startX, me.clientY - startY) > 8) moved = true;
      if (isCombat && moved) {
        const col = declaringAttackers() ? "#ff6b4a" : "#6fc7ff";
        line.setAttribute("x1", ox);
        line.setAttribute("y1", oy);
        line.setAttribute("x2", me.clientX);
        line.setAttribute("y2", me.clientY);
        line.setAttribute("stroke", col);
        line.setAttribute("marker-end", declaringAttackers() ? "url(#arrow-red)" : "url(#arrow-blue)");
        line.hidden = false;
        el.classList.add("dragging");
        const localTop = $("local-board")?.getBoundingClientRect().top ?? 0;
        $("opponents-row")?.classList.toggle("drop-active", me.clientY < localTop + 40);
      }
    };
    const onCancel = (ce) => {
      if (ce.pointerId !== pid) return;
      cleanup();
    };
    const onUp = (ue) => {
      if (ue.pointerId !== pid) return;
      const localTop = $("local-board")?.getBoundingClientRect().top ?? 0;
      cleanup();
      if (legalIdx >= 0) {
        if (isCombat && moved) {
          if (ue.clientY < localTop + 40) answerPrompt(legalIdx);
        } else {
          answerPrompt(legalIdx);
        }
      } else if (!moved) {
        openInspect(obj, who, "board");
      }
    };
    window.addEventListener("pointermove", onMove);
    window.addEventListener("pointerup", onUp);
    window.addEventListener("pointercancel", onCancel);
  });
}

// ---------- Inspect & Zone browser ----------
function openInspect(obj, owner, zone) {
  const wrap = $("inspect-card-wrap");
  wrap.innerHTML = "";
  const cardEl = makeCardEl(obj, { zone, owner, showTip: false });
  cardEl.classList.remove("tapped", "sick", "attacking");
  wrap.appendChild(cardEl);
  const name = state.view?.seats?.[owner]?.name || "Table";
  const zname = zone === "discard" ? "Graveyard" : zone === "stack" ? "Pending" : zone;
  $("inspect-meta").textContent = `${name} · ${zname}${obj.pt ? ` · ${obj.pt}` : ""}`;
  $("inspect-overlay").hidden = false;
}

function openZoneBrowser(who, label, items, key) {
  $("zone-title").textContent = `${state.view.seats[who]?.name || ""} · ${label} (${items.length})`;
  const grid = $("zone-grid-view");
  grid.innerHTML = "";
  items.forEach((obj) => {
    const el = makeCardEl(obj, { zone: key, owner: who });
    el.addEventListener("click", () => openInspect(obj, who, key));
    grid.appendChild(el);
  });
  $("zone-overlay").hidden = false;
}

// ---------- Lobby overlay ----------
function renderLobbyOverlay(v) {
  $("menu-overlay").hidden = true;
  $("lobby-overlay").hidden = false;
  const isResume = Boolean(v.isResume);
  const allPresent = Boolean(v.allPresent);
  const allDecksSelected = v.allDecksSelected !== false;
  const allReady = v.allReady !== false;
  const needDeckPick = v.menuMode === "starter" && !isResume;
  const host = v.host || "";
  const isHost = Boolean(state.user && state.user === host);
  $("lobby-title").textContent = isResume
    ? "Resume Game Lobby"
    : v.waitingForJoin
      ? "Game Lobby — Waiting for Players"
      : !allDecksSelected
        ? "Game Lobby — Choose Your Deck"
        : !allReady
          ? "Game Lobby — Ready Up"
          : "Game Lobby — Ready to Start";

  const deckNameById = (did) => {
    if (did === "random") return "Random deck";
    return state.deckCatalog.find((d) => d.id === did)?.name || did;
  };
  const roster = $("lobby-roster");
  roster.innerHTML = "";
  let presentCount = 0;
  (v.roster || []).forEach((r, idx) => {
    if (!r.isBot && r.present) presentCount++;
    const row = document.createElement("div");
    row.className = "roster-row" + (r.present ? " present" : "");
    const label = r.isBot
      ? `Seat ${idx + 1} · ${r.name} (Bot)`
      : (r.name ? `Seat ${idx + 1} · ${r.name}` : `Seat ${idx + 1} · Waiting for player...`);
    const deckTag = needDeckPick && r.name
      ? (r.deck ? ` · ${deckNameById(r.deck)}` : " · Pick deck")
      : "";
    const badge = r.isBot
      ? "✓ Auto-ready"
      : !r.name
        ? "Empty"
        : r.original
          ? (r.present ? "✓ Original" : "Absent")
          : needDeckPick
            ? (r.ready ? "✓ Ready" : (r.deck ? "Not ready" : "Picking deck"))
            : (r.present ? "✓ Present" : "Absent");
    row.innerHTML = `<div class="roster-left"><span class="roster-dot"></span><span>${esc(label + deckTag)}</span></div><span class="roster-badge">${esc(badge)}</span>`;
    roster.appendChild(row);
  });

  const myChoice = (v.deckChoices || {})[state.user] || "";
  const myReady = Boolean((v.readyMap || {})[state.user]);
  const deckSec = $("lobby-deck-section");
  if (deckSec) {
    deckSec.hidden = !needDeckPick;
    if (needDeckPick) {
      renderDeckPicker($("lobby-deck-list"), myChoice, "lobby", async (did) => {
        $("lobby-error").textContent = "";
        const res = await rpc({ op: "select_deck", room: state.roomId, deckId: did });
        if (res.error) $("lobby-error").textContent = res.error;
        else if (res.seats) applyView(res);
      });
    }
  }

  const readyBtn = $("lobby-ready-btn");
  if (readyBtn) {
    readyBtn.hidden = !needDeckPick;
    readyBtn.disabled = !myChoice;
    readyBtn.textContent = myReady ? "Unready" : "Ready Up";
    readyBtn.classList.toggle("primary-btn", Boolean(myChoice && !myReady));
    readyBtn.classList.toggle("secondary-btn", !myChoice || myReady);
  }

  const expected = v.expectedHumans || (v.roster || []).length || 2;
  $("lobby-status").textContent = !allPresent
    ? `${presentCount} / ${expected} human players present · Waiting for everyone to join`
    : !allDecksSelected
      ? "Select a deck box to continue (click its card stack to preview)"
      : !allReady
        ? "All decks selected · Everyone must click Ready Up before starting"
        : "All players ready!";
  $("lobby-invite").textContent = state.roomInvite || v.invite || "—";
  $("lobby-note").textContent = isResume
    ? "Only original players passing verification can rejoin this match."
    : "Bots pick random decks and auto-ready.";

  const startBtn = $("lobby-start-btn");
  startBtn.disabled = !(isHost && allPresent && allDecksSelected && allReady);
  startBtn.textContent = !isHost
    ? `Host: ${host || "..."}`
    : !allPresent
      ? "Waiting for players..."
      : !allDecksSelected
        ? "Waiting for decks..."
        : !allReady
          ? "Waiting for Ready..."
          : (isResume ? "Resume Game" : "Start Game");
  $("lobby-delete-btn").hidden = !isHost;
}

// ---------- Animated D20 turn-order roll ----------
function markRollSeen(roomId) {
  if (!roomId) return;
  state.seenRollRooms.add(roomId);
  try {
    const arr = Array.from(state.seenRollRooms).slice(-100);
    localStorage.setItem(SEEN_ROLLS_KEY, JSON.stringify(arr));
  } catch {}
}

function maybeStartDiceRoll(v) {
  if (!v.diceRoll || !Array.isArray(v.diceRoll.rolls) || !state.roomId) return;
  if (state.seenRollRooms.has(state.roomId)) return;
  markRollSeen(state.roomId);
  // Never replay the opening turn-order roll when rejoining a game already past turn 1.
  if (typeof v.turn === "number" && v.turn > 1) return;
  if (state.settings.motion === "instant") return;
  const rolls = v.diceRoll.rolls;
  const winner = v.diceRoll.winner;
  const overlay = $("dice-overlay");
  const row = $("dice-row");
  const heading = $("dice-heading");
  heading.textContent = "Rolling D20 for Turn Order";
  row.innerHTML = "";
  const slots = rolls.map((val, i) => {
    const slot = document.createElement("div");
    slot.className = "die-slot";
    slot.style.setProperty("--accent", SEAT_COLORS[i % 4]);
    slot.innerHTML = `<div class="d20">20</div><div class="die-name">${esc(v.seats[i]?.name || `Seat ${i + 1}`)}</div>`;
    row.appendChild(slot);
    return { slot, die: slot.querySelector(".d20"), val };
  });
  state.diceActive = true;
  overlay.hidden = false;

  const start = performance.now();
  const speed = Math.max(0.5, Number(state.settings.animSpeed) || 1);
  const tumbleMs = 1500 / speed;
  const totalMs = 3100 / speed;
  let settled = false;

  clearInterval(state.diceTimer);
  state.diceTimer = setInterval(() => {
    const elapsed = performance.now() - start;
    if (!state.diceActive || elapsed >= totalMs) {
      skipDiceRoll();
      return;
    }
    if (elapsed < tumbleMs) {
      slots.forEach((s, i) => {
        s.die.textContent = String(1 + Math.floor(Math.random() * 20));
        s.die.style.transform = `rotate(${Math.sin(elapsed * 0.015 + i * 2) * 24}deg)`;
      });
    } else if (!settled) {
      settled = true;
      playCue("tap");
      heading.textContent = `${v.seats[winner]?.name || "Winner"} goes first!`;
      slots.forEach((s, i) => {
        s.die.textContent = String(s.val);
        s.die.style.transform = "rotate(0deg)";
        if (i === winner) {
          s.slot.classList.add("winner");
          const tag = document.createElement("div");
          tag.className = "die-first";
          tag.textContent = "FIRST";
          s.slot.appendChild(tag);
        }
      });
    }
  }, 55);
}

function skipDiceRoll() {
  clearInterval(state.diceTimer);
  state.diceTimer = null;
  state.diceActive = false;
  $("dice-overlay").hidden = true;
  if (state.view) {
    maybeOpenAbilityModal(state.view);
    maybeOpenRespond(state.view);
  }
}

// ---------- Center-screen Respond flow ----------
function maybeOpenRespond(v) {
  if (!v.engine || state.diceActive || !$("lobby-overlay").hidden || !$("menu-overlay").hidden) {
    closeRespond();
    return;
  }
  const stack = v.stack || [];
  const eligible =
    v.actor === v.me &&
    v.canRespond === true &&
    stack.length > 0 &&
    v.priority?.pass &&
    !v.priority?.full &&
    !v.paused &&
    state.submittedSeq !== v.sequence;

  if (!eligible) {
    closeRespond();
    return;
  }
  if (v.sequence < state.respondSeq || state.dismissedRespond.size > 32)
    state.dismissedRespond.clear();
  if (state.dismissedRespond.has(v.sequence)) {
    closeRespond();
    return;
  }
  const top = stack[0];
  // Never prompt a player to respond to their own spell/ability on the stack.
  if (typeof top.controller === "number" && top.controller === v.me) {
    closeRespond();
    return;
  }
  const topId = String(top.id || "");
  if (state.respondOpen && v.sequence === state.respondSeq && topId === state.respondStackId)
    return;

  state.respondOpen = true;
  const cp = $("center-prompt");
  if (cp) cp.hidden = true;
  state.respondSeq = v.sequence;
  state.respondStackId = topId;
  state.respondStart = Date.now();
  state.respondPausedMs = 0;
  state.respondPauseAt = 0;

  const ctrl = typeof top.controller === "number" ? top.controller : -1;
  const caster = ctrl >= 0 ? (v.seats[ctrl]?.name || "Opponent") : "Opponent";
  const casterEl = $("respond-caster");
  casterEl.style.color = ctrl >= 0 ? SEAT_COLORS[ctrl % 4] : "var(--amber)";
  casterEl.textContent = `${caster} ${top.kind === "ability" ? "activated" : "cast"} ${stripSuffix(top.name || "spell")}`;

  const wrap = $("respond-card-wrap");
  wrap.innerHTML = "";
  wrap.appendChild(makeCardEl(top, { zone: "stack", owner: ctrl >= 0 ? ctrl : 0, showTip: false }));

  const secs = Number(state.settings.respondSec) || 0;
  $("respond-timer-wrap").hidden = secs <= 0;
  $("respond-overlay").hidden = false;

  clearInterval(state.respondTimer);
  const tick = () => {
    if (!state.respondOpen) return;
    const totalSec = Number(state.settings.respondSec) || 0;
    const imgEl = wrap.querySelector("img");
    const artLoading = Boolean(wrap.querySelector(".card.art-loading") || (imgEl && !imgEl.complete));
    const paused = !$("settings-overlay").hidden || state.historyOpen || artLoading;
    if (paused && !state.respondPauseAt) state.respondPauseAt = Date.now();
    if (!paused && state.respondPauseAt) {
      state.respondPausedMs += Date.now() - state.respondPauseAt;
      state.respondPauseAt = 0;
    }
    if (totalSec > 0) {
      const ref = paused ? state.respondPauseAt : Date.now();
      const elapsed = Math.max(0, (ref - state.respondStart - state.respondPausedMs) / 1000);
      const rem = Math.max(0, totalSec - elapsed);
      const frac = Math.min(1, rem / totalSec);
      const fill = $("respond-timer-fill");
      fill.style.width = `${frac * 100}%`;
      fill.classList.toggle("urgent", frac < 0.3);
      $("respond-timer-label").textContent = artLoading
        ? "Loading card art..."
        : (paused ? "Timer paused" : `${rem.toFixed(1)}s remaining`);
      if (!paused && rem <= 0) {
        dismissRespond(true);
      }
    }
  };
  tick();
  state.respondTimer = setInterval(tick, 100);
}

async function dismissRespond(passNow) {
  const seq = state.respondSeq;
  if (seq >= 0) state.dismissedRespond.add(seq);
  closeRespond();
  if (passNow) {
    const ok = await answerPrompt(0);
    // If passing failed, do not strand the prompt behind dismissedRespond.
    if (!ok && state.view && state.view.sequence === seq && state.view.actor === state.view.me) {
      state.dismissedRespond.delete(seq);
      maybeOpenRespond(state.view);
    }
  } else if (state.view) {
    renderActionPanel(state.view);
  }
}

function closeRespond() {
  clearInterval(state.respondTimer);
  state.respondTimer = null;
  state.respondOpen = false;
  $("respond-overlay").hidden = true;
}

// ---------- Center-screen blocking decision modal ----------
const MODAL_PROMPT_TYPES = new Set([
  "ASK", "CHOOSE_ABILITY", "PICK_ABILITY", "CHOOSE_MODE",
  "CHOOSE_CHOICE", "AMOUNT", "CHOOSE_PILE", "MULTI_AMOUNT",
  "PLAY_MANA", "PLAY_X_MANA",
]);

function modalHeadingFor(prompt) {
  const step = prompt.meta?.step || "";
  if (step === "choose_mode" || prompt.type === "CHOOSE_MODE") return "Choose Mode";
  if (step === "choose_ability" || prompt.type === "CHOOSE_ABILITY" || prompt.type === "PICK_ABILITY") return "Choose Ability";
  if (step === "pay_mana" || prompt.type === "PLAY_MANA" || prompt.type === "PLAY_X_MANA") return "Pay Mana";
  if (step === "mulligan" || (prompt.type === "ASK" && String(prompt.message || "").includes("ulligan"))) return "Opening Hand";
  if (step === "pick_target" || prompt.type === "PICK_TARGET") return "Choose Target";
  return "Choose";
}

function promptSubtitleFor(prompt, v) {
  const meta = prompt?.meta || {};
  const srcName = meta.sourceName ? stripSuffix(meta.sourceName).trim() : "";
  if (meta.step === "pay_mana") {
    const unpaid = meta.unpaidMana ? ` · ${meta.unpaidMana} left` : "";
    return srcName ? `Paying for ${srcName}${unpaid}` : (unpaid ? `Remaining${unpaid}` : friendlyQuestion(prompt, v));
  }
  if (meta.step === "pick_target") {
    const min = Number(meta.targetMin) || 0;
    const max = Number(meta.targetMax) || 0;
    const countTxt = max > 1 ? `Pick up to ${max} targets` : (min === 0 && !meta.targetRequired ? "Optional target" : "Pick 1 target");
    return srcName ? `${srcName} · ${countTxt}` : `${countTxt} · ${friendlyQuestion(prompt, v)}`.trim();
  }
  if ((meta.step === "choose_ability" || meta.step === "choose_mode") && srcName) {
    return srcName;
  }
  return friendlyQuestion(prompt, v) || "";
}

function findSourceCardForAbility(v, prompt) {
  if (!v || !prompt) return null;
  const meta = prompt.meta || {};
  const srcId = meta.sourceId || "";
  const firstOpt = Array.isArray(prompt.options)
    ? prompt.options.find((o) => o && o !== "Cancel" && o.includes(" · "))
    : "";
  const name = (meta.sourceName ? stripSuffix(meta.sourceName) : (firstOpt ? stripSuffix(firstOpt) : "")).trim();
  const pools = [];
  (v.seats || []).forEach((s, idx) => {
    pools.push([s.board, "board", idx]);
    pools.push([s.command, "command", idx]);
    pools.push([s.discard, "discard", idx]);
  });
  pools.push([v.hand, "hand", v.me]);
  pools.push([v.stack, "stack", v.me]);
  if (srcId) {
    for (const [arr, zone, owner] of pools) {
      if (!Array.isArray(arr)) continue;
      const hit = arr.find((c) => c && String(c.id || "") === srcId);
      if (hit) return { obj: hit, zone, owner };
    }
  }
  if (name) {
    for (const [arr, zone, owner] of pools) {
      if (!Array.isArray(arr)) continue;
      const hit = arr.find((c) => stripSuffix(c?.name || "").trim() === name);
      if (hit) return { obj: hit, zone, owner };
    }
  }
  // Fallback: if a spell/ability is currently on the stack, show it as the causing card.
  if (Array.isArray(v.stack) && v.stack.length > 0 && v.stack[0]) {
    const top = v.stack[0];
    return { obj: top, zone: "stack", owner: typeof top.controller === "number" ? top.controller : v.me };
  }
  return null;
}

function maybeOpenAbilityModal(v) {
  const prompt = v?.prompt;
  const isMulligan = Boolean(prompt && (prompt.meta?.step === "mulligan" || (prompt.type === "ASK" && String(prompt.message || "").toLowerCase().includes("ulligan"))));
  const eligible = Boolean(
    v && v.engine && !state.diceActive &&
    $("lobby-overlay").hidden && $("menu-overlay").hidden &&
    !v.paused && v.actor === v.me &&
    prompt && MODAL_PROMPT_TYPES.has(prompt.type) &&
    Array.isArray(prompt.options) && prompt.options.length > 0 &&
    state.submittedSeq !== v.sequence
  );
  if (!eligible) {
    closeAbilityModal();
    return;
  }
  if (state.abilityOpen && state.abilitySeq === v.sequence) return;
  state.abilityOpen = true;
  state.abilitySeq = v.sequence;
  closeRespond();
  const cp = $("center-prompt");
  if (cp) cp.hidden = true;

  const overlay = $("ability-overlay");
  overlay.classList.remove("peeking");
  overlay.classList.toggle("mulligan-mode", isMulligan);

  $("ability-heading").textContent = modalHeadingFor(prompt);
  $("ability-subtitle").textContent = promptSubtitleFor(prompt, v);

  const cardWrap = $("ability-card-wrap");
  cardWrap.innerHTML = "";
  cardWrap.classList.toggle("hand-spread", isMulligan);
  const peekBtn = $("ability-peek-btn");
  if (peekBtn) peekBtn.hidden = isMulligan;
  if (isMulligan && Array.isArray(v.hand) && v.hand.length) {
    // Show commander beside a 4-top + 3-bottom opening hand layout.
    const mySeat = v.seats?.[v.me] || {};
    const cmdArr = Array.isArray(mySeat.command) ? mySeat.command : [];
    const cmdObj = cmdArr.length ? cmdArr[cmdArr.length - 1] : state.knownCommanders.get(`${v.room || state.roomId}/${v.me}`);
    if (cmdObj) {
      const cmdCol = document.createElement("div");
      cmdCol.className = "mulligan-cmd-col";
      const lbl = document.createElement("span");
      lbl.className = "mulligan-cmd-label";
      lbl.textContent = "Commander";
      const cEl = makeCardEl(cmdObj, { zone: "command", owner: v.me, showTip: false });
      cEl.addEventListener("click", () => openInspect(cmdObj, v.me, "command"));
      cmdCol.append(lbl, cEl);
      cardWrap.appendChild(cmdCol);
    }
    const rowsWrap = document.createElement("div");
    rowsWrap.className = "mulligan-hand-rows";
    const topRow = document.createElement("div");
    topRow.className = "mulligan-hand-row";
    const botRow = document.createElement("div");
    botRow.className = "mulligan-hand-row";
    v.hand.forEach((obj, i) => {
      const c = makeCardEl(obj, { zone: "hand", owner: v.me, showTip: false });
      c.addEventListener("click", () => openInspect(obj, v.me, "hand"));
      (i < 4 ? topRow : botRow).appendChild(c);
    });
    rowsWrap.appendChild(topRow);
    if (botRow.childNodes.length) rowsWrap.appendChild(botRow);
    cardWrap.appendChild(rowsWrap);
    cardWrap.hidden = false;
  } else {
    const src = findSourceCardForAbility(v, prompt);
    if (src) {
      cardWrap.appendChild(makeCardEl(src.obj, { zone: src.zone, owner: src.owner, showTip: false }));
      cardWrap.hidden = false;
    } else {
      cardWrap.hidden = true;
    }
  }

  const optsEl = $("ability-options");
  optsEl.innerHTML = "";
  if (isMulligan) optsEl.classList.add("row");
  else optsEl.classList.remove("row");
  const srcName = (!isMulligan && cardWrap.querySelector(".card")) ? (cardWrap.querySelector(".card").dataset.artName || "") : "";
  prompt.options.forEach((raw, idx) => {
    const isCancel = raw === "Cancel" || raw === "Cancel payment" || raw === "Done / cancel";
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "ability-opt-btn" + (isCancel ? " cancel" : "");
    let label = cleanOptionText(raw);
    if (srcName && label.startsWith(`${srcName} — `)) {
      label = label.slice(srcName.length + 3);
    }
    btn.innerHTML = isCancel
      ? esc(label)
      : `<span class="opt-key">${idx + 1}</span><span>${esc(label)}</span>`;
    btn.addEventListener("click", () => {
      closeAbilityModal();
      answerPrompt(idx);
    });
    optsEl.appendChild(btn);
  });

  $("ability-overlay").hidden = false;
}

function closeAbilityModal() {
  state.abilityOpen = false;
  state.abilitySeq = -1;
  const overlay = $("ability-overlay");
  overlay.classList.remove("peeking", "mulligan-mode");
  overlay.hidden = true;
  const peekBtn = $("ability-peek-btn");
  if (peekBtn) {
    peekBtn.hidden = false;
    peekBtn.textContent = "Peek Board";
  }
}

// ---------- Center-screen Search Library / Graveyard pile ----------
function isSearchPrompt(prompt) {
  if (!prompt || prompt.type !== "PICK_TARGET") return false;
  const m = String(prompt.message || "").toLowerCase();
  return m.includes("search") && (m.includes("library") || m.includes("deck") || m.includes("graveyard"));
}

function maybeOpenSearchModal(v) {
  const prompt = v?.prompt;
  const eligible = Boolean(
    v && v.engine && !state.diceActive &&
    $("lobby-overlay").hidden && $("menu-overlay").hidden &&
    !v.paused && v.actor === v.me &&
    isSearchPrompt(prompt) &&
    Array.isArray(prompt.options) && prompt.options.length > 0 &&
    state.submittedSeq !== v.sequence
  );
  if (!eligible) {
    closeSearchModal();
    return;
  }
  if (state.searchOpen && state.searchSeq === v.sequence) return;

  const matches = [];
  let cancelIdx = -1;
  prompt.options.forEach((raw, idx) => {
    const low = String(raw || "").toLowerCase();
    if (low === "cancel" || low === "done / cancel" || low === "cancel payment") {
      cancelIdx = idx;
    } else {
      matches.push({ idx, raw, name: stripSuffix(raw).trim(), id: (prompt.links || [])[idx] || "" });
    }
  });

  state.searchOpen = true;
  state.searchSeq = v.sequence;
  state.searchMatches = matches;
  state.searchCancelIdx = cancelIdx;
  state.searchIdx = -1;
  closeRespond();
  closeAbilityModal();
  const cp = $("center-prompt");
  if (cp) cp.hidden = true;

  const lowMsg = String(prompt.message || "").toLowerCase();
  $("search-heading").textContent = lowMsg.includes("graveyard") ? "Search Graveyard" : "Search Library";
  $("search-subtitle").textContent = promptSubtitleFor(prompt, v);
  $("search-pile-count").textContent = String(matches.length);
  $("search-card-wrap").innerHTML = `<div class="search-placeholder">${matches.length ? `Click the pile to shuffle through ${matches.length} matching card${matches.length === 1 ? "" : "s"}` : "No matching cards found"}</div>`;
  $("search-index-label").textContent = matches.length ? `0 / ${matches.length} revealed` : "Click Cancel / Done to continue";
  $("search-pick-btn").disabled = true;
  $("search-next-btn").disabled = matches.length === 0;
  const cancelBtn = $("search-cancel-btn");
  if (cancelBtn) {
    cancelBtn.hidden = cancelIdx < 0;
    cancelBtn.textContent = cancelIdx >= 0 ? cleanOptionText(prompt.options[cancelIdx]) : "Cancel";
  }
  $("search-overlay").hidden = false;
}

function advanceSearchPile() {
  if (!state.searchOpen || !state.searchMatches.length) return;
  playCue("shuffle");
  const pileBtn = $("search-pile-btn");
  if (pileBtn) {
    pileBtn.classList.remove("shuffling");
    void pileBtn.offsetWidth;
    pileBtn.classList.add("shuffling");
  }
  state.searchIdx = (state.searchIdx + 1) % state.searchMatches.length;
  const cur = state.searchMatches[state.searchIdx];
  const wrap = $("search-card-wrap");
  wrap.innerHTML = "";
  const el = makeCardEl({ id: cur.id, name: cur.name, type: "" }, { zone: "command", owner: state.view?.me || 0, showTip: false });
  wrap.appendChild(el);
  $("search-index-label").textContent = `${state.searchIdx + 1} / ${state.searchMatches.length} · ${cur.name}`;
  $("search-pick-btn").disabled = false;
}

function closeSearchModal() {
  state.searchOpen = false;
  state.searchSeq = -1;
  state.searchMatches = [];
  state.searchCancelIdx = -1;
  state.searchIdx = -1;
  const ov = $("search-overlay");
  if (ov) ov.hidden = true;
}

// ---------- Menu / Auth / Polling ----------
function setMenuMsg(text, isErr = false) {
  const el = $("menu-msg");
  el.textContent = text || "";
  el.classList.toggle("error", isErr);
}

function showMenu() {
  stopPolling();
  stopTableLoading();
  state.roomId = "";
  state.roomInvite = "";
  state.lastRoom = "";
  state.lastRev = -1;
  state.lastRenderKey = "";
  state.lastLobbyKey = "";
  state.knownCommanders.clear();
  syncWaitTimer(null);
  state.view = null;
  state.fullHistory = [];
  closeRespond();
  closeAbilityModal();
  closeSearchModal();
  $("dice-overlay").hidden = true;
  $("inspect-overlay").hidden = true;
  $("zone-overlay").hidden = true;
  const dp = $("deck-preview-overlay");
  if (dp) dp.hidden = true;
  const cp = $("center-prompt");
  if (cp) { cp.innerHTML = ""; cp.hidden = true; }
  $("lobby-overlay").hidden = true;
  $("table").hidden = true;
  $("settings-menu-btn").hidden = true;
  $("floating-settings-btn").hidden = true;
  $("menu-overlay").hidden = false;

  const authed = Boolean(state.token);
  $("auth-view").hidden = authed;
  $("main-menu-view").hidden = !authed;
  $("menu-signout-btn").hidden = !authed;
  $("menu-subtitle").textContent = authed
    ? `Signed in as ${state.user} · ${location.host}`
    : `Sign in to ${location.host}`;
  if (authed) {
    refreshLobby();
    refreshDecks();
  }
}

async function refreshLobby() {
  if (!state.token) return;
  const res = await rpc({ op: "lobby" });
  if (res.error) {
    if (String(res.error).includes("Sign in again")) {
      saveSession("", "");
      showMenu();
    }
    setMenuMsg(res.error, true);
    return;
  }
  const rooms = res.rooms || [];
  $("resume-count").textContent = String(rooms.length);
  const list = $("resume-list");
  list.innerHTML = "";
  if (!rooms.length) {
    list.innerHTML = `<p class="muted-note">No saved games yet. Create one to start!</p>`;
    return;
  }
  rooms.forEach((r) => {
    const wrap = document.createElement("div");
    wrap.className = "resume-row";
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "resume-item" + (r.paused ? " paused" : "");
    const status = r.waitingForJoin ? "Waiting for join" : (r.paused ? "Paused" : r.status);
    const bots = Math.max(0, (r.capacity || 0) - (r.expectedHumans || r.capacity || 0));
    const comp = bots > 0 ? `${r.expectedHumans}H+${bots}B` : `${r.capacity}H`;
    btn.innerHTML = `
      <div>
        <strong>${esc(r.mode)} · ${comp} · Turn ${r.turn} · ${esc(status)}</strong>
        <small>Players: ${esc((r.names || []).join(", "))} · Code: ${esc(r.invite || "")}</small>
      </div>
      <span class="bar-btn">${r.paused ? "Rejoin" : "Resume"}</span>`;
    btn.addEventListener("click", () => enterRoom(r.room, r.invite));
    wrap.appendChild(btn);
    if (r.host && r.host === state.user) {
      const del = document.createElement("button");
      del.type = "button";
      del.className = "resume-del-btn";
      del.textContent = "Delete";
      del.addEventListener("click", async () => {
        if (!confirm(`Delete this ${r.mode} game permanently?`)) return;
        const dr = await rpc({ op: "delete_room", room: r.room });
        if (dr.error) setMenuMsg(dr.error, true);
        else { setMenuMsg("Game deleted."); refreshLobby(); }
      });
      wrap.appendChild(del);
    }
    list.appendChild(wrap);
  });
}

const DECK_ACCENT = {
  W: "#f5ecc8", U: "#5caee8", B: "#9a8bb0", R: "#e36c4f", G: "#5fb46f",
};

function renderDeckPicker(container, selectedId, target, onSelect) {
  if (!container) return;
  container.innerHTML = "";
  const starterDecks = state.deckCatalog.filter((d) => String(d.id || "").startsWith("scd:"));
  if (!starterDecks.length) {
    container.innerHTML = '<p class="muted-note">No Commander decks available on this server yet.</p>';
    return;
  }
  starterDecks.forEach((d) => {
    const colors = String(d.colors || "").split("");
    const accent = DECK_ACCENT[colors[0]] || "var(--amber)";
    const tile = document.createElement("div");
    tile.className = "deck-shelf-tile" + (selectedId === d.id ? " selected" : "");
    tile.style.setProperty("--deck-accent", accent);

    // Left: 3D deck box with commander art + title + pips + official flavor text
    const boxBtn = document.createElement("button");
    boxBtn.type = "button";
    boxBtn.className = "deck-box-btn";

    const box3d = document.createElement("div");
    box3d.className = "deck-box-3d";
    const cmdName = stripSuffix(d.commander || "").trim();
    box3d.dataset.artName = cmdName;
    const artUrl = requestArt(cmdName);
    if (artUrl) {
      const img = document.createElement("img");
      img.src = artUrl;
      img.alt = cmdName;
      img.draggable = false;
      box3d.appendChild(img);
    } else if (cmdName && !(cmdName in state.artUrls)) {
      box3d.classList.add("art-loading");
      const sp = document.createElement("span");
      sp.className = "card-spinner";
      box3d.appendChild(sp);
    }
    const band = document.createElement("div");
    band.className = "deck-box-title-band";
    band.textContent = d.name;
    box3d.appendChild(band);

    const meta = document.createElement("div");
    meta.className = "deck-box-meta";
    const pipsHtml = colors.map((c) => `<span class="mana-pip pip-${c}">${c}</span>`).join("");
    const flavor = d.flavorText ? d.flavorText : (d.commanderText || "");
    meta.innerHTML = `
      <div class="deck-box-head">
        <span class="deck-card-name">${esc(d.name)}</span>
        <span class="deck-pips">${pipsHtml}</span>
      </div>
      <span class="deck-card-cmd">${esc(d.commander || "")}</span>
      ${flavor ? `<span class="deck-flavor">${esc(flavor)}</span>` : ""}`;
    boxBtn.append(box3d, meta);
    boxBtn.addEventListener("click", () => onSelect(d.id));

    // Right: clickable stack of cards that expands the full visual deck preview
    const stackBtn = document.createElement("button");
    stackBtn.type = "button";
    stackBtn.className = "deck-stack-btn";
    stackBtn.title = `Preview all 100 cards in ${d.name}`;
    stackBtn.innerHTML = `
      <span class="deck-stack-card s3"></span>
      <span class="deck-stack-card s2"></span>
      <span class="deck-stack-card s1"><strong>100</strong><span>Preview</span></span>`;
    stackBtn.addEventListener("click", (e) => {
      e.stopPropagation();
      openDeckPreview(d.id, target);
    });

    tile.append(boxBtn, stackBtn);
    container.appendChild(tile);
  });
}

function renderCreateDeckPicker() {
  // Deck picking now lives exclusively in the Lobby.
}

async function openDeckPreview(deckId, target) {
  state.previewDeckId = deckId;
  state.previewTarget = target;
  $("deck-preview-title").textContent = "Loading deck...";
  $("deck-preview-sub").textContent = "";
  $("deck-preview-commander").innerHTML = "";
  $("deck-preview-list").innerHTML = "";
  $("deck-preview-overlay").hidden = false;
  const res = await rpc({ op: "deck_preview", deckId });
  if (res.error || !res.deck) {
    $("deck-preview-title").textContent = res.error || "Preview unavailable";
    return;
  }
  const deck = res.deck;
  $("deck-preview-title").textContent = deck.name;
  $("deck-preview-sub").textContent = `Commander: ${deck.commander} · ${deck.cardCount || 100} cards${deck.colors ? ` · ${deck.colors}` : ""}`;
  if (deck.commander) {
    const cmdWrap = $("deck-preview-commander");
    const cmdEl = makeCardEl({ name: deck.commander, type: "Commander" }, { zone: "command", showTip: false });
    cmdEl.addEventListener("click", () => openInspect({ name: deck.commander, type: "Commander" }, 0, "command"));
    cmdWrap.appendChild(cmdEl);
    if (deck.flavorText) {
      const fl = document.createElement("p");
      fl.className = "deck-preview-flavor";
      fl.textContent = deck.flavorText;
      cmdWrap.appendChild(fl);
    }
  }
  const list = $("deck-preview-list");
  list.innerHTML = "";
  (deck.cards || []).filter((c) => c.zone !== "Commander").forEach((c) => {
    const tile = document.createElement("div");
    tile.className = "deck-preview-tile";
    const cardEl = makeCardEl({ name: c.name, type: c.type || "" }, { zone: "hand", showTip: false });
    cardEl.addEventListener("click", () => openInspect({ name: c.name, type: c.type || "" }, 0, "hand"));
    tile.appendChild(cardEl);
    if (c.count > 1) {
      const badge = document.createElement("span");
      badge.className = "deck-preview-cnt";
      badge.textContent = `×${c.count}`;
      tile.appendChild(badge);
    }
    list.appendChild(tile);
  });
}

async function refreshDecks() {
  if (!state.token) return;
  const res = await rpc({ op: "decks" });
  if (res && Array.isArray(res.decks) && res.decks.length) {
    state.deckCatalog = res.decks;
    const starterDecks = res.decks.filter((d) => String(d.id || "").startsWith("scd:"));
    $("server-decks-note").textContent = starterDecks.length
      ? `${starterDecks.length} Commander decks available — pick yours in the lobby (bots pick randomly).`
      : `Server decks (${res.decks.length}): ${res.decks.slice(0, 4).map((d) => d.name).join(", ")}`;
  }
}

async function enterRoom(roomId, invite = "") {
  if (invite) {
    const j = await rpc({ op: "join", invite });
    if (j.error) { setMenuMsg(j.error, true); return; }
  }
  state.roomId = roomId;
  state.roomInvite = invite || state.roomInvite;
  state.lastRoom = roomId;
  state.lastRev = -1;
  state.lastRenderKey = "";
  state.lastLobbyKey = "";
  state.knownCommanders.clear();
  syncWaitTimer(null);
  state.fullHistory = [];
  state.submittedSeq = -1;
  state.dismissedRespond.clear();
  $("settings-menu-btn").hidden = false;
  startPolling();
}

async function pollNow() {
  const room = state.roomId;
  if (!room || state.pollInFlight) return;
  state.pollInFlight = true;
  try {
    const res = await rpc({ op: "view", room });
    if (state.roomId === room && res && !res.error && res.seats) applyView(res);
  } catch {}
  state.pollInFlight = false;
}

function startPolling() {
  stopPolling();
  pollNow();
  state.pollTimer = setInterval(pollNow, 220);
}

function stopPolling() {
  if (state.pollTimer) { clearInterval(state.pollTimer); state.pollTimer = null; }
}

async function leaveRoomToMenu() {
  const room = state.roomId;
  stopPolling();
  if (room && state.token) {
    rpc({ op: "leave", room }).catch(() => {});
  }
  showMenu();
}

// ---------- Wire UI events ----------
function wireEvents() {
  // Auth
  async function handleAuth(op) {
    unlockAudio();
    const name = $("auth-user").value.trim();
    const password = $("auth-pass").value;
    const invite = $("auth-invite").value.trim();
    if (!name || password.length < 8) {
      setMenuMsg("Enter username and password (8+ characters).", true);
      return;
    }
    const payload = { op, name, password };
    if (op === "register") {
      if (!invite) { setMenuMsg("Enter the Server Code from the host.", true); return; }
      payload.invite = invite;
    }
    setMenuMsg(op === "register" ? "Registering..." : "Signing in...");
    const res = await rpc(payload);
    if (res.error) { setMenuMsg(res.error, true); return; }
    saveSession(res.token, name);
    $("auth-pass").value = "";
    setMenuMsg("");
    showMenu();
  }
  $("auth-form").addEventListener("submit", (e) => { e.preventDefault(); handleAuth("login"); });
  $("register-btn").addEventListener("click", () => handleAuth("register"));
  $("menu-signout-btn").addEventListener("click", async () => {
    if (state.token) await rpc({ op: "logout" }).catch(() => {});
    saveSession("", "");
    showMenu();
  });

  // Tabs
  document.querySelectorAll(".tab-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".tab-btn").forEach((b) => b.classList.toggle("active", b === btn));
      const tab = btn.dataset.tab;
      $("tab-create").hidden = tab !== "create";
      $("tab-join").hidden = tab !== "join";
      $("tab-resume").hidden = tab !== "resume";
      setMenuMsg("");
      if (tab === "resume") refreshLobby();
    });
  });

  const syncComposition = () => {
    if (state.menuHumans > state.menuSeats) state.menuHumans = state.menuSeats;
    const hRow = document.querySelector('[data-group="humans"]');
    if (hRow) {
      hRow.querySelectorAll(".seg-btn").forEach((b) => {
        const val = Number(b.dataset.val);
        b.disabled = val > state.menuSeats;
        b.classList.toggle("active", val === state.menuHumans);
      });
    }
    const note = $("composition-note");
    if (!note) return;
    if (state.menuMode === "manual") {
      note.textContent = `Free Play uses ${state.menuSeats} human seats (invite-only rejoin)`;
    } else {
      const bots = state.menuSeats - state.menuHumans;
      const hLbl = `${state.menuHumans} human${state.menuHumans === 1 ? "" : "s"}`;
      note.textContent = bots > 0 ? `${hLbl} + ${bots} bot${bots === 1 ? "" : "s"}` : `${hLbl} (no bots)`;
    }
  };
  syncComposition();

  // Create form segments
  document.querySelectorAll("[data-group]").forEach((row) => {
    row.addEventListener("click", (e) => {
      const btn = e.target.closest(".seg-btn");
      if (!btn || btn.disabled) return;
      row.querySelectorAll(".seg-btn").forEach((b) => b.classList.toggle("active", b === btn));
      if (row.dataset.group === "mode") {
        state.menuMode = btn.dataset.val;
        $("humans-group").hidden = state.menuMode === "manual";
        const dg = $("create-deck-group");
        if (dg) dg.hidden = state.menuMode !== "starter";
      } else if (row.dataset.group === "seats") {
        state.menuSeats = Number(btn.dataset.val);
      } else if (row.dataset.group === "humans") {
        state.menuHumans = Number(btn.dataset.val);
      }
      syncComposition();
    });
  });

  $("create-game-btn").addEventListener("click", async () => {
    unlockAudio();
    const humans = state.menuMode === "manual" ? state.menuSeats : Math.min(state.menuSeats, Math.max(1, state.menuHumans));
    setMenuMsg("");
    const useLobby = humans > 1 || state.menuMode === "starter";
    if (!useLobby) startTableLoading("Starting");
    const payload = {
      op: "create",
      capacity: state.menuSeats,
      requirePresence: true,
      expectedHumans: humans,
      menuMode: state.menuMode,
      useLobby,
    };
    const res = await rpc(payload);
    if (res.error) { stopTableLoading(); setMenuMsg(res.error, true); return; }
    state.roomInvite = res.invite || "";
    enterRoom(res.room, "");
  });

  $("join-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    unlockAudio();
    const code = $("join-code-input").value.trim();
    if (!code) return;
    setMenuMsg("Joining...");
    const res = await rpc({ op: "join", invite: code });
    if (res.error) { setMenuMsg(res.error, true); return; }
    setMenuMsg("");
    enterRoom(res.room, code);
  });

  $("refresh-lobby-btn").addEventListener("click", refreshLobby);

  // Lobby overlay
  $("copy-invite-btn").addEventListener("click", () => {
    const code = state.roomInvite || state.view?.invite || "";
    if (code) navigator.clipboard?.writeText(code).catch(() => {});
  });
  $("lobby-ready-btn")?.addEventListener("click", async () => {
    $("lobby-error").textContent = "";
    const curReady = Boolean((state.view?.readyMap || {})[state.user]);
    const res = await rpc({ op: "ready", room: state.roomId, ready: !curReady });
    if (res.error) $("lobby-error").textContent = res.error;
    else if (res.seats) applyView(res);
  });
  $("lobby-start-btn").addEventListener("click", async () => {
    $("lobby-error").textContent = "";
    const res = await rpc({ op: "start_lobby", room: state.roomId });
    if (res.error) $("lobby-error").textContent = res.error;
  });
  $("lobby-delete-btn").addEventListener("click", async () => {
    if (!state.roomId || !confirm("Delete this game permanently for all players?")) return;
    const res = await rpc({ op: "delete_room", room: state.roomId });
    if (res.error) { $("lobby-error").textContent = res.error; return; }
    stopPolling();
    showMenu();
    setMenuMsg("Game deleted.");
  });
  $("lobby-leave-btn").addEventListener("click", leaveRoomToMenu);

  // D20 & Respond & Inspect & Zone
  $("dice-overlay").addEventListener("click", skipDiceRoll);
  $("respond-yes-btn").addEventListener("click", () => dismissRespond(false));
  $("respond-pass-btn").addEventListener("click", () => dismissRespond(true));
  $("search-pile-btn")?.addEventListener("click", advanceSearchPile);
  $("search-next-btn")?.addEventListener("click", advanceSearchPile);
  $("search-pick-btn")?.addEventListener("click", () => {
    if (state.searchIdx >= 0 && state.searchMatches[state.searchIdx]) {
      const optIdx = state.searchMatches[state.searchIdx].idx;
      closeSearchModal();
      answerPrompt(optIdx);
    }
  });
  $("search-cancel-btn")?.addEventListener("click", () => {
    if (state.searchCancelIdx >= 0) {
      const cIdx = state.searchCancelIdx;
      closeSearchModal();
      answerPrompt(cIdx);
    }
  });
  $("ability-peek-btn")?.addEventListener("click", () => {
    const ov = $("ability-overlay");
    ov.classList.toggle("peeking");
    $("ability-peek-btn").textContent = ov.classList.contains("peeking") ? "Back to Choice" : "Peek Board";
  });
  const closeDeckPreview = () => { $("deck-preview-overlay").hidden = true; };
  $("deck-preview-close-btn")?.addEventListener("click", closeDeckPreview);
  $("deck-preview-done-btn")?.addEventListener("click", closeDeckPreview);
  $("deck-preview-overlay")?.addEventListener("click", (e) => {
    if (e.target.id === "deck-preview-overlay") closeDeckPreview();
  });
  $("deck-preview-select-btn")?.addEventListener("click", async () => {
    const did = state.previewDeckId;
    closeDeckPreview();
    if (!did) return;
    if (state.previewTarget === "lobby" && state.roomId) {
      const res = await rpc({ op: "select_deck", room: state.roomId, deckId: did });
      if (res.error) $("lobby-error").textContent = res.error;
      else if (res.seats) applyView(res);
    } else {
      state.selectedDeckId = did;
      renderCreateDeckPicker();
    }
  });
  $("inspect-overlay").addEventListener("click", () => { $("inspect-overlay").hidden = true; });
  $("zone-close-btn").addEventListener("click", () => { $("zone-overlay").hidden = true; });
  $("zone-overlay").addEventListener("click", (e) => {
    if (e.target.id === "zone-overlay") $("zone-overlay").hidden = true;
  });

  // History drawer
  const toggleHistory = () => {
    state.historyOpen = !state.historyOpen;
    $("history-drawer").classList.toggle("open", state.historyOpen);
    if (state.historyOpen) renderHistory();
  };
  $("ticker-btn").addEventListener("click", toggleHistory);
  $("log-btn").addEventListener("click", toggleHistory);
  $("history-close-btn").addEventListener("click", () => {
    state.historyOpen = false;
    $("history-drawer").classList.remove("open");
  });

  // Settings
  const toggleSettings = () => {
    $("settings-overlay").hidden = !$("settings-overlay").hidden;
  };
  $("settings-btn").addEventListener("click", toggleSettings);
  $("floating-settings-btn").addEventListener("click", toggleSettings);
  $("menu-settings-btn").addEventListener("click", toggleSettings);
  $("settings-close-btn").addEventListener("click", () => { $("settings-overlay").hidden = true; });
  $("settings-menu-btn").addEventListener("click", () => {
    $("settings-overlay").hidden = true;
    leaveRoomToMenu();
  });
  $("settings-overlay").addEventListener("click", (e) => {
    if (e.target.id === "settings-overlay") $("settings-overlay").hidden = true;
  });
  document.querySelectorAll("[data-setting]").forEach((row) => {
    row.addEventListener("click", (e) => {
      const btn = e.target.closest(".seg-btn");
      if (!btn) return;
      const key = row.dataset.setting;
      const raw = btn.dataset.val;
      state.settings[key] = ["motion", "oppFlip"].includes(key) ? raw : Number(raw);
      saveSettings();
      if (key === "botPaceMs") sendPace();
    });
  });

  // Keyboard shortcuts (NEVER hijack typing inside input fields!)
  window.addEventListener("keydown", (e) => {
    const tag = e.target?.tagName;
    if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT") return;
    const k = e.key.toLowerCase();
    if (k === "o" || e.key === "F2") {
      e.preventDefault();
      toggleSettings();
      return;
    }
    if (!$("settings-overlay").hidden) {
      if (e.key === "Escape") $("settings-overlay").hidden = true;
      return;
    }
    if (state.diceActive && (e.key === " " || e.key === "Escape")) {
      e.preventDefault();
      skipDiceRoll();
      return;
    }
    if (state.searchOpen) {
      if (e.key === " " || e.key === "ArrowRight") {
        e.preventDefault();
        advanceSearchPile();
      } else if (e.key === "Enter" && state.searchIdx >= 0 && state.searchMatches[state.searchIdx]) {
        e.preventDefault();
        const optIdx = state.searchMatches[state.searchIdx].idx;
        closeSearchModal();
        answerPrompt(optIdx);
      } else if (e.key === "Escape" && state.searchCancelIdx >= 0) {
        e.preventDefault();
        const cIdx = state.searchCancelIdx;
        closeSearchModal();
        answerPrompt(cIdx);
      }
      return;
    }
    if (state.abilityOpen && state.view?.prompt?.options) {
      const opts = state.view.prompt.options;
      if (e.key === "Escape") {
        const cancelIdx = opts.findLastIndex((o) => o === "Cancel" || o === "Cancel payment" || o === "Done / cancel");
        if (cancelIdx >= 0) {
          e.preventDefault();
          closeAbilityModal();
          answerPrompt(cancelIdx);
        }
        return;
      }
      if (/^[1-9]$/.test(e.key)) {
        const idx = Number(e.key) - 1;
        if (opts[idx] !== undefined) {
          e.preventDefault();
          closeAbilityModal();
          answerPrompt(idx);
        }
        return;
      }
      return;
    }
    if (state.respondOpen) {
      if (k === "r" || e.key === "Tab" || e.key === "Escape") {
        e.preventDefault();
        dismissRespond(false);
      } else if (e.key === " ") {
        e.preventDefault();
        dismissRespond(true);
      }
      return;
    }
    if (e.key === "Escape") {
      if (!$("deck-preview-overlay")?.hidden) $("deck-preview-overlay").hidden = true;
      else if (!$("inspect-overlay").hidden) $("inspect-overlay").hidden = true;
      else if (!$("zone-overlay").hidden) $("zone-overlay").hidden = true;
      else if (state.historyOpen) {
        state.historyOpen = false;
        $("history-drawer").classList.remove("open");
      } else if (state.browsing) {
        state.browsing = false;
        if (state.view) renderActionPanel(state.view);
      }
      return;
    }
    if (k === "h" && state.roomId) { toggleHistory(); return; }
    if (k === "m") {
      const order = ["natural", "reduced", "instant"];
      state.settings.motion = order[(order.indexOf(state.settings.motion) + 1) % 3];
      saveSettings();
    }
    if (k === "v") {
      state.settings.volume = (Number(state.settings.volume) + 1) % 3;
      saveSettings();
    }
    if (e.key === "Tab" && state.view?.engine) {
      e.preventDefault();
      state.browsing = !state.browsing;
      renderActionPanel(state.view);
    }
    if (e.key === " " && state.view) {
      e.preventDefault();
      if (!state.view.engine) sendAction("pass");
      else if (state.view.priority?.pass) answerPrompt(0);
    }
    if (["1", "2", "3", "4"].includes(e.key) && state.view?.engine && state.view.actor === state.view.me) {
      const idx = Number(e.key) - 1;
      if (state.view.prompt?.options?.[idx] !== undefined) answerPrompt(idx);
    }
    if (k === "d" && state.view && !state.view.engine) sendAction("draw");
  });

  // Refit hand fan cleanly on viewport resize.
  window.addEventListener("resize", () => layoutHandFan());

  // Refresh immediately when returning to the tab.
  document.addEventListener("visibilitychange", () => {
    if (!document.hidden && state.roomId) pollNow();
  });

  // Notify server immediately on tab close so multi-human games pause cleanly.
  window.addEventListener("pagehide", () => {
    if (state.roomId && state.token && navigator.sendBeacon) {
      navigator.sendBeacon(
        "/",
        new Blob([JSON.stringify({ v: 2, op: "leave", token: state.token, room: state.roomId })],
          { type: "application/json" })
      );
    }
  });
}

// ---------- Boot ----------
function init() {
  applySettingsVisuals();
  wireEvents();
  const saved = loadJSON(SESSION_KEY, null);
  if (saved?.token && saved?.user) {
    state.token = saved.token;
    state.user = saved.user;
  }
  showMenu();
}

init();
