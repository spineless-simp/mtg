import java.util.*;
import java.util.regex.Pattern;
import mage.cards.Card;
import mage.constants.Zone;
import mage.game.Game;
import mage.game.permanent.Permanent;
import mage.game.stack.Spell;
import mage.game.stack.StackObject;
import mage.players.Player;
import mage.view.*;

/** Allowlisted snapshot. Call only on an engine thread at a decision boundary. */
public final class Project {
    private Project() {}

    private static final Pattern MARKUP = Pattern.compile("<[^>]*>");
    private static String plain(String s) {
        if (s == null) return "";
        return MARKUP.matcher(s).replaceAll("").replace("&nbsp;", " ")
                .replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">").trim();
    }

    private static Map<String,Integer> counters(List<CounterView> values) {
        Map<String,Integer> out = new LinkedHashMap<>();
        if (values != null) {
            for (CounterView c : values) out.merge(c.getName(), c.getCount(), Integer::sum);
        }
        return out;
    }

    private static boolean hidden(CardView c) {
        return c == null || c.isFaceDown() || c.hideInfo();
    }

    private static Map<String,Object> card(CardView c) {
        boolean tapped = c instanceof PermanentView p && p.isTapped();
        if (hidden(c) || (c instanceof StackAbilityView a && a.getSourceCard() != null
                && hidden(a.getSourceCard()))) {
            // Even the engine ID would link this object to an earlier visible card.
            return Map.of("id", "", "name", "Face down", "text", "", "tapped", tapped,
                    "pt", "", "cost", "", "down", true, "type", "", "counters", Map.of());
        }
        Map<String,Object> out = new LinkedHashMap<>();
        out.put("id", Objects.toString(c.getId(), ""));
        out.put("name", plain(c.getName()));
        out.put("text", c.getRules() == null ? "" : plain(String.join("\n", c.getRules())));
        out.put("tapped", tapped);
        out.put("pt", c.showPT() ? c.getPower() + "/" + c.getToughness() : "");
        out.put("cost", plain(c.getManaCostStr()));
        out.put("type", plain(c.getTypeText()));
        out.put("counters", counters(c.getCounters()));
        out.put("down", false);
        if (c instanceof PermanentView p) {
            out.put("damage", p.getDamage());
            out.put("sick", p.hasSummoningSickness());
            out.put("token", p.isToken());
        }
        return out;
    }

    private static List<Map<String,Object>> cards(Collection<? extends CardView> values) {
        List<Map<String,Object>> result = new ArrayList<>();
        for (CardView c : values) result.add(card(c));
        return result;
    }

    private static int index(Player[] players, UUID id) {
        for (int i = 0; i < players.length; i++)
            if (players[i].getId().equals(id)) return i;
        return -1;
    }

    private static Map<String,Object> publicSeat(PlayerView p, Player current) {
        Map<String,Object> out = new LinkedHashMap<>();
        out.put("name", p.getName());
        out.put("life", p.getLife());
        out.put("deck", p.getLibraryCount());
        out.put("hand", p.getHandCount());
        out.put("board", cards(p.getBattlefield().values()));
        out.put("discard", cards(p.getGraveyard().values()));
        out.put("exile", cards(p.getExile().values()));
        List<Map<String,Object>> command = new ArrayList<>();
        for (CommandObjectView item : p.getCommandObjectList()) {
            if (item instanceof CardView c) command.add(card(c));
            else if (item instanceof EmblemView emblem) command.add(card(new CardView(emblem)));
        }
        out.put("command", command);
        out.put("lost", p.hasLeft() || current.hasLost());
        out.put("counters", counters(p.getCounters()));
        ManaPoolView m = p.getManaPool();
        out.put("mana", Map.of("W", m.getWhite(), "U", m.getBlue(), "B", m.getBlack(),
                "R", m.getRed(), "G", m.getGreen(), "C", m.getColorless()));
        return out;
    }

    private static List<Map<String,Object>> commanders(Game game, Player[] players,
            Map<UUID,PlayerView> byId, Player current, int seatIdx,
            mage.watchers.common.CommanderPlaysCountWatcher playsWatcher) {
        List<Map<String,Object>> out = new ArrayList<>();
        if (current == null) return out;
        Set<UUID> rawIds = current.getCommandersIds();
        if (rawIds == null || rawIds.isEmpty()) return out;
        List<UUID> cmdIds = new ArrayList<>(rawIds.size());
        for (UUID id : rawIds) {
            if (id != null) cmdIds.add(id);
        }
        cmdIds.sort(Comparator.comparing(UUID::toString));
        for (int ord = 0; ord < cmdIds.size(); ord++) {
            UUID cmdId = cmdIds.get(ord);
            int plays = playsWatcher != null ? Math.max(0, playsWatcher.getPlaysCount(cmdId)) : 0;
            int tax = 2 * plays;
            mage.watchers.common.CommanderInfoWatcher infoWatcher = game.getState() != null
                    ? game.getState().getWatcher(mage.watchers.common.CommanderInfoWatcher.class, cmdId)
                    : null;
            Map<UUID,Integer> dmgMap = infoWatcher != null ? infoWatcher.getDamageToPlayer() : null;
            List<Map<String,Object>> damage = new ArrayList<>();
            if (dmgMap != null && !dmgMap.isEmpty()) {
                for (int r = 0; r < players.length; r++) {
                    if (players[r] == null || players[r].getId() == null) continue;
                    Integer val = dmgMap.get(players[r].getId());
                    if (val != null && val > 0) {
                        PlayerView recView = byId.get(players[r].getId());
                        String recName = recView != null && recView.getName() != null ? recView.getName() : "";
                        Map<String,Object> d = new LinkedHashMap<>();
                        d.put("seat", r);
                        d.put("name", recName);
                        d.put("amount", val);
                        damage.add(d);
                    }
                }
            }
            Map<String,Object> entry = new LinkedHashMap<>();
            entry.put("seat", seatIdx);
            entry.put("ordinal", ord);
            entry.put("plays", plays);
            entry.put("tax", tax);
            entry.put("damage", damage);
            out.add(entry);
        }
        return out;
    }

    private static boolean isPrivateSource(Game game, UUID viewer, UUID sourceId) {
        if (sourceId == null) return true;
        Permanent perm = game.getBattlefield().getPermanent(sourceId);
        if (perm != null) return perm.isFaceDown(game);
        Card srcCard = game.getCard(sourceId);
        if (srcCard != null && srcCard.isFaceDown(game)) return true;
        Zone zone = game.getState() != null ? game.getState().getZone(sourceId) : null;
        if (zone == Zone.LIBRARY) return true;
        if (zone == Zone.HAND && (srcCard == null || !viewer.equals(srcCard.getOwnerId()))) return true;
        return false;
    }

    private static List<Map<String,Object>> stack(Game game, GameView v, Player[] players, UUID viewer) {
        List<Map<String,Object>> out = new ArrayList<>();
        Map<UUID,CardView> stackViews = v.getStack();
        if (game.getStack() == null || stackViews == null) return out;
        // Iterate engine stack top-first and augment only visible projected entries.
        for (StackObject obj : game.getStack()) {
            if (obj == null) continue;
            CardView cv = stackViews.get(obj.getId());
            if (cv == null) continue;
            Map<String,Object> entry = card(cv);
            if (Boolean.TRUE.equals(entry.get("down"))) {
                out.add(entry);
                continue;
            }
            boolean isSpell = obj instanceof Spell;
            UUID sourceId = obj.getSourceId();
            boolean privateSource = isPrivateSource(game, viewer, sourceId);
            String source = privateSource ? "" : sourceId.toString();
            var sa = obj.getStackAbility();
            String repeat = "";
            if (!isSpell && !privateSource && sa != null) {
                var permanent = game.getBattlefield().getPermanent(sourceId);
                if (permanent != null) entry.put("name", plain(permanent.getName()) + " · " + source.substring(0,4));
                repeat = source + ":" + sa.getStackMomentSourceZCC() + ":" + Objects.toString(sa.getOriginalId(), "");
            }
            if (!isSpell && sa != null) {
                String rule = plain(sa.getRule()).replace("&mdash;", "—");
                var permanent = privateSource ? null : game.getBattlefield().getPermanent(sourceId);
                if (permanent != null) rule = rule.replace("{this}", plain(permanent.getName()));
                if (!rule.isEmpty()) entry.put("text", rule);
            }
            List<String> targets = new ArrayList<>();
            List<String> targetIds = new ArrayList<>();
            if (sa != null && sa.getAllSelectedTargets() != null) {
                for (var target : sa.getAllSelectedTargets()) {
                    if (target == null || target.getTargets() == null) continue;
                    for (UUID tid : target.getTargets()) {
                        if (tid == null) continue;
                        Player tp = game.getPlayer(tid);
                        if (tp != null) {
                            targets.add(plain(tp.getName()));
                            targetIds.add(tid.toString());
                            continue;
                        }
                        Permanent perm = game.getBattlefield().getPermanent(tid);
                        if (perm != null && !perm.isFaceDown(game)) {
                            var owner = game.getPlayer(perm.getControllerId());
                            String who = owner == null ? "" : plain(owner.getName()) + " · ";
                            targets.add(who + plain(perm.getName()) + " · " + tid.toString().substring(0,4));
                            targetIds.add(tid.toString());
                        }
                    }
                }
            }
            entry.put("id", obj.getId().toString());
            entry.put("source", source);
            entry.put("controller", index(players, obj.getControllerId()));
            entry.put("kind", isSpell ? "spell" : "ability");
            entry.put("repeat", repeat);
            entry.put("targets", targets);
            entry.put("targetIds", targetIds);
            out.add(entry);
        }
        return out;
    }

    public static Map<String,Object> seat(Game game, Player[] players, int me) {
        UUID viewer = players[me].getId();
        GameView v = new GameView(game.getState(), game, viewer, null);
        Map<UUID,PlayerView> byId = new HashMap<>();
        for (PlayerView p : v.getPlayers()) byId.put(p.getPlayerId(), p);
        mage.watchers.common.CommanderPlaysCountWatcher playsWatcher = game.getState() != null
                ? game.getState().getWatcher(mage.watchers.common.CommanderPlaysCountWatcher.class)
                : null;
        List<Map<String,Object>> seats = new ArrayList<>();
        for (int i = 0; i < players.length; i++) {
            UUID id = players[i].getId();
            Player current = game.getPlayer(id);
            Map<String,Object> seatMap = publicSeat(Objects.requireNonNull(byId.get(id)), current);
            seatMap.put("commanders", commanders(game, players, byId, current, i, playsWatcher));
            seats.add(seatMap);
        }
        List<Map<String,Object>> combat = new ArrayList<>();
        for (CombatGroupView g : v.getCombat()) {
            combat.add(Map.of("defender", index(players, g.getDefenderId()),
                    "attackers", cards(g.getAttackers().values()),
                    "blockers", cards(g.getBlockers().values()), "blocked", g.isBlocked()));
        }
        Map<String,Object> result = new LinkedHashMap<>();
        result.put("seats", seats);
        result.put("hand", cards(v.getMyHand().values()));
        result.put("stack", stack(game, v, players, viewer));
        result.put("turn", v.getTurn());
        result.put("active", index(players, v.getActivePlayerId()));
        result.put("priority", index(players, game.getPriorityPlayerId()));
        result.put("phase", v.getStep() != null ? v.getStep().getStepText()
                : Objects.toString(v.getPhase(), "Starting game"));
        result.put("combat", combat);
        return result;
    }
}
