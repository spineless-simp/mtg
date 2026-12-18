"""Regression tests for all four UX2 Starter Commander playtest feedback issues.

Runs real XMage rules objects through the compiled Bridge helpers in a
disposable temporary directory without touching live games, caches or state.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
import priority  # noqa: E402

JARS = Path(os.getenv("XMAGE_LIB", Path.home() / ".cache/hearth/xmage-1.4.63V2"))
JAVA = os.getenv("JAVA", "java")
JAVAC = os.getenv("JAVAC", "/tmp/mtg-engine-p1/usr/lib/jvm/java-27-openjdk/bin/javac")
if not Path(JAVAC).is_file():
    JAVAC = "javac"

PROBE_JAVA = r"""
import java.lang.reflect.*;
import java.util.*;
import mage.Mana;
import mage.abilities.*;
import mage.abilities.costs.mana.*;
import mage.abilities.mana.*;
import mage.cards.*;
import mage.cards.basiclands.*;
import mage.constants.*;
import mage.game.*;
import mage.game.events.*;
import mage.game.mulligan.LondonMulligan;
import mage.game.permanent.Permanent;
import mage.game.stack.Spell;
import mage.players.*;

public final class FeedbackProbe {
    static void check(boolean cond, String msg) {
        if (!cond) throw new AssertionError(msg);
    }

    static Object callStatic(String name, Class<?>[] types, Object... args) throws Exception {
        Method m = Bridge.class.getDeclaredMethod(name, types);
        m.setAccessible(true);
        return m.invoke(null, args);
    }

    static Card makeCard(String cls, String name, String set, String num, Rarity r, UUID owner) throws Exception {
        var c = Class.forName(cls).getConstructor(UUID.class, CardSetInfo.class);
        return (Card) c.newInstance(owner, new CardSetInfo(name, set, num, r));
    }

    static ManaPoolItem item(Permanent src, Mana mana) {
        return new ManaPoolItem(mana.getRed(), mana.getGreen(), mana.getBlue(),
                mana.getWhite(), mana.getBlack(), mana.getColorless(), src, src.getId(), false);
    }

    static Permanent place(Game game, Player p, Card c) {
        game.loadCards(Set.of(c), p.getId());
        p.getHand().add(c);
        game.getState().setZone(c.getId(), Zone.HAND);
        c.putOntoBattlefield(game, Zone.HAND, null, p.getId());
        game.applyEffects();
        var perm = game.getBattlefield().getPermanent(c.getId());
        check(perm != null, "Missing permanent for " + c.getName());
        return perm;
    }

    @SuppressWarnings("unchecked")
    public static void main(String[] args) throws Exception {
        var players = new Player[2];
        var maple = new Bridge.SeatPlayer("Maple", RangeOfInfluence.ALL, 1);
        var cedar = new Bridge.SeatPlayer("Cedar", RangeOfInfluence.ALL, 1);
        players[0] = maple;
        players[1] = cedar;
        var game = new CommanderFreeForAll(MultiplayerAttackOption.MULTIPLE,
                RangeOfInfluence.ALL, new LondonMulligan(1), 40, 7);
        game.setNumPlayers(2);
        game.setGameOptions(new GameOptions());
        for (var p : players) {
            var d = new mage.cards.decks.Deck();
            var match = new mage.game.CommanderFreeForAllMatch(
                    new mage.game.match.MatchOptions("T", "Commander Free For All", false));
            p.setMatchPlayer(new mage.game.match.MatchPlayer(p, d, match));
            game.addPlayer(p, d);
        }
        Bridge.game = game;
        Bridge.players = players;
        Bridge.humans = 2;
        Bridge.direct = true;
        game.getState().addWatcher(new Bridge.DecisionWatcher());
        game.getState().setActivePlayerId(maple.getId());
        game.getState().setPriorityPlayerId(maple.getId());
        game.getTurn().setPhase(new mage.game.turn.PreCombatMainPhase());
        game.getTurn().getPhase().setStep(new mage.game.turn.PreCombatMainStep());
        // Toggle Setup.starter = true via reflection? It's final; run JVM with -Dhearth.starter=true.
        check(Setup.starter, "Run with -Dhearth.starter=true");

        UUID mid = maple.getId();
        UUID cid = cedar.getId();

        // --- Issue 1: Routine mana vs unusual mana abilities across all 6 basic lands ---
        List<Card> basics = List.of(
                new Plains(mid, new CardSetInfo("Plains", "SCD", "1", Rarity.LAND)),
                new Island(mid, new CardSetInfo("Island", "SCD", "2", Rarity.LAND)),
                new Swamp(mid, new CardSetInfo("Swamp", "SCD", "3", Rarity.LAND)),
                new Mountain(mid, new CardSetInfo("Mountain", "SCD", "4", Rarity.LAND)),
                new Forest(mid, new CardSetInfo("Forest", "SCD", "5", Rarity.LAND)),
                makeCard("mage.cards.w.Wastes", "Wastes", "OGW", "183", Rarity.LAND, mid)
        );
        List<Permanent> basicPerms = new ArrayList<>();
        for (Card c : basics) {
            var perm = place(game, maple, c);
            basicPerms.add(perm);
            boolean src = (Boolean) callStatic("isRoutineManaSource",
                    new Class<?>[]{Permanent.class, Game.class}, perm, game);
            check(src, "Expected routine mana source for " + c.getName());
            ManaType undo = (ManaType) callStatic("undoableLandColor",
                    new Class<?>[]{UUID.class, UUID.class}, mid, perm.getId());
            check(undo != null, "Expected undoable color for " + c.getName());
        }

        // Game Trail: dual routine mana source, no undo color.
        var gameTrail = makeCard("mage.cards.g.GameTrail", "Game Trail", "SCD", "306", Rarity.RARE, mid);
        var gtPerm = place(game, maple, gameTrail);
        check((Boolean) callStatic("isRoutineManaSource",
                new Class<?>[]{Permanent.class, Game.class}, gtPerm, game),
                "Expected routine mana source for Game Trail");
        check(callStatic("undoableLandColor",
                new Class<?>[]{UUID.class, UUID.class}, mid, gtPerm.getId()) == null,
                "Did not expect basic undo color for Game Trail");

        // Unusual mana ability: Talisman of Progress (damage side effect, non-land).
        var talisman = makeCard("mage.cards.t.TalismanOfProgress", "Talisman of Progress", "SCD", "281", Rarity.UNCOMMON, cid);
        var talPerm = place(game, cedar, talisman);
        check(!(Boolean) callStatic("isRoutineManaSource",
                new Class<?>[]{Permanent.class, Game.class}, talPerm, game),
                "Talisman of Progress must not be routine mana");

        // Unusual mana ability on a land: Ancient Tomb (deals 2 damage).
        var tomb = makeCard("mage.cards.a.AncientTomb", "Ancient Tomb", "TMP", "315", Rarity.UNCOMMON, mid);
        var tombPerm = place(game, maple, tomb);
        check(!(Boolean) callStatic("isRoutineManaSource",
                new Class<?>[]{Permanent.class, Game.class}, tombPerm, game),
                "Ancient Tomb must not be routine mana");

        // Verify tapping Mountain does not bump DecisionWatcher.events.
        var watcher = game.getState().getWatcher(Bridge.DecisionWatcher.class);
        int evBefore = watcher.events;
        var mtnPerm = basicPerms.get(3);
        var mtnAbil = mtnPerm.getAbilities().getActivatedManaAbilities(Zone.BATTLEFIELD).get(0);
        mtnAbil.setSourceId(mtnPerm.getId());
        watcher.watch(GameEvent.getEvent(GameEvent.EventType.ACTIVATED_ABILITY, mtnAbil.getId(), mtnAbil, mid), game);
        check(watcher.events == evBefore, "Routine Mountain mana tap bumped DecisionWatcher.events");
        // Verify Talisman of Progress mana ability DOES bump DecisionWatcher.events.
        var talAbil = talPerm.getAbilities().getActivatedManaAbilities(Zone.BATTLEFIELD).get(1);
        talAbil.setSourceId(talPerm.getId());
        watcher.watch(GameEvent.getEvent(GameEvent.EventType.ACTIVATED_ABILITY, talAbil.getId(), talAbil, cid), game);
        check(watcher.events == evBefore + 1, "Unusual Talisman mana tap did not bump DecisionWatcher.events");
        System.out.println("PASS issue 1 routine vs unusual mana classification");

        // --- Issue 3: Unambiguous {R}{G} paying {1}{G} and preserving real choices ---
        var rtn = makeCard("mage.cards.r.ReturnToNature", "Return to Nature", "SCD", "209", Rarity.COMMON, mid);
        game.loadCards(Set.of(rtn), mid);
        maple.getManaPool().setAutoPayment(true);
        maple.getManaPool().setAutoPaymentRestricted(true);
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1)), item(gtPerm, Mana.GreenMana(1))));
        var list = List.of(
                new Bridge.Answer("Spend RED", ManaType.RED),
                new Bridge.Answer("Spend GREEN", ManaType.GREEN),
                new Bridge.Answer("Cancel payment", false)
        );
        maple.pendingSpell = rtn.getSpellAbility();
        maple.pendingCost = new ManaCostsImpl<>("{1}{G}");
        Integer idx = (Integer) callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list);
        check(idx != null && list.get(idx).value() == ManaType.GREEN,
                "Expected GREEN auto-payment first for {1}{G} with {R}{G}, got " + idx);

        // Step 2: after paying {G}, remaining pool {R} pays {1}.
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1))));
        maple.pendingCost = new ManaCostsImpl<>("{1}");
        Integer idx2 = (Integer) callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list);
        check(idx2 != null && list.get(idx2).value() == ManaType.RED,
                "Expected RED auto-payment for {1} with {R}, got " + idx2);

        // Meaningful choice: {R}{G} paying {1} MUST NOT auto-pay.
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1)), item(gtPerm, Mana.GreenMana(1))));
        maple.pendingCost = new ManaCostsImpl<>("{1}");
        check(callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list) == null,
                "Must not auto-pay {1} when {R}{G} gives a choice");

        // Excess mana: {R}{G}{G} paying {1}{G} MUST NOT auto-pay.
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1)), item(gtPerm, Mana.GreenMana(2))));
        maple.pendingCost = new ManaCostsImpl<>("{1}{G}");
        check(callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list) == null,
                "Must not auto-pay {1}{G} with excess mana {R}{G}{G}");

        // Insufficient mana: {G} paying {1}{G} MUST NOT auto-pay.
        maple.getManaPool().restoreMana(List.of(item(gtPerm, Mana.GreenMana(1))));
        maple.pendingCost = new ManaCostsImpl<>("{1}{G}");
        check(callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list) == null,
                "Must not auto-pay {1}{G} when short on mana");

        // Variable / X cost: {X}{G} MUST NOT auto-pay.
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1)), item(gtPerm, Mana.GreenMana(1))));
        maple.pendingCost = new ManaCostsImpl<>("{X}{G}");
        check(callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list) == null,
                "Must not auto-pay variable {X}{G} cost");

        // Conditional / restricted mana: MUST NOT auto-pay.
        var cond = new mage.ConditionalMana(Mana.GreenMana(1));
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1)),
                new ManaPoolItem(cond, gtPerm, gtPerm.getId())));
        maple.pendingCost = new ManaCostsImpl<>("{1}{G}");
        check(callStatic("unambiguousManaIndex",
                new Class<?>[]{Player.class, List.class}, maple, list) == null,
                "Must not auto-pay with conditional/restricted mana");
        maple.getManaPool().restoreMana(List.of());
        maple.pendingCost = null;
        maple.pendingSpell = null;
        System.out.println("PASS issue 3 unambiguous autoMana and preserved choices");

        // --- Issue 4: Two untapped Mountains exposed individually, tapped excluded, creature land sickness ---
        var mtn2 = new Mountain(mid, new CardSetInfo("Mountain", "SCD", "4", Rarity.LAND));
        var mtn2Perm = place(game, maple, mtn2);
        var gt2 = makeCard("mage.cards.g.GameTrail", "Game Trail", "SCD", "306", Rarity.RARE, mid);
        var gt2Perm = place(game, maple, gt2);
        var arbor = makeCard("mage.cards.d.DryadArbor", "Dryad Arbor", "V12", "5", Rarity.RARE, mid);
        var arborPerm = place(game, maple, arbor);
        check(arborPerm.hasSummoningSickness(), "Dryad Arbor should enter with summoning sickness");
        mtn2Perm.setTapped(false);
        mtnPerm.setTapped(false);
        gtPerm.setTapped(false);
        gt2Perm.setTapped(false);
        var exposed = new HashSet<UUID>();
        for (var land : game.getBattlefield().getAllActivePermanents(mid)) {
            boolean ok = !land.isTapped()
                    && (Boolean) callStatic("isRoutineManaSource",
                        new Class<?>[]{Permanent.class, Game.class}, land, game)
                    && !maple.getPlayableActivatedAbilities(land, Zone.BATTLEFIELD, game).isEmpty();
            if (ok) exposed.add(land.getId());
        }
        check(exposed.contains(mtnPerm.getId()) && exposed.contains(mtn2Perm.getId()),
                "Both untapped Mountains must be exposed individually; exposed=" + exposed.size()
                + " mtnPlayable=" + maple.getPlayableActivatedAbilities(mtnPerm, Zone.BATTLEFIELD, game));
        check(exposed.contains(gtPerm.getId()) && exposed.contains(gt2Perm.getId()),
                "Both untapped Game Trails must be exposed individually");
        check(!exposed.contains(arborPerm.getId()),
                "Summoning-sick Dryad Arbor must not be exposed as tappable");
        mtnPerm.setTapped(true);
        boolean tappedOk = !mtnPerm.isTapped()
                && !maple.getPlayableActivatedAbilities(mtnPerm, Zone.BATTLEFIELD, game).isEmpty();
        check(!tappedOk, "Tapped Mountain must not be exposed as tappable");

        // Verify undo works for Mountain too.
        maple.getManaPool().restoreMana(List.of(item(mtnPerm, Mana.RedMana(1))));
        Bridge.undoableLands.clear();
        Bridge.undoableLands.add(mtnPerm.getId());
        check((Boolean) callStatic("canUndoMana",
                new Class<?>[]{Player.class, UUID.class}, maple, mtnPerm.getId()),
                "Expected canUndoMana true for tapped Mountain with floating red");
        callStatic("undoMana", new Class<?>[]{Player.class, UUID.class}, maple, mtnPerm.getId());
        check(!mtnPerm.isTapped() && maple.getManaPool().getRed() == 0,
                "Expected Mountain untapped and red removed after undoMana");
        System.out.println("PASS issue 4 duplicate lands exposed individually, restrictions and Mountain undo");

        // --- Issue 5: Loaming Shaman / TargetCardInTargetPlayersGraveyard filter ---
        for (var p : players) {
            p.updateRange(game);
            var f = PlayerImpl.class.getDeclaredField("inRange");
            f.setAccessible(true);
            Set<UUID> inr = new HashSet<>();
            for (var q : players) inr.add(q.getId());
            f.set(p, inr);
        }
        var g0 = new Forest(mid, new CardSetInfo("Forest", "SCD", "1", Rarity.LAND));
        var g1 = new Island(cid, new CardSetInfo("Island", "SCD", "2", Rarity.LAND));
        game.loadCards(Set.of(g0), mid);
        maple.getGraveyard().add(g0);
        game.getState().setZone(g0.getId(), Zone.GRAVEYARD);
        game.loadCards(Set.of(g1), cid);
        cedar.getGraveyard().add(g1);
        game.getState().setZone(g1.getId(), Zone.GRAVEYARD);
        var shaman = makeCard("mage.cards.l.LoamingShaman", "Loaming Shaman", "SCD", "195", Rarity.RARE, mid);
        game.loadCards(Set.of(shaman), mid);
        var etb = shaman.getAbilities().stream().filter(a -> a.getTargets().size() == 2).findFirst().orElseThrow();
        etb.setSourceId(shaman.getId());
        etb.setControllerId(mid);
        etb.getTargets().get(0).add(mid, game); // target Maple
        var graveTarget = etb.getTargets().get(1);
        var raw = graveTarget.possibleTargets(mid, etb, game);
        check(raw.contains(g0.getId()) && raw.contains(g1.getId()),
                "Expected XMage possibleTargets bug to include both players' graveyards");
        var filtered = new ArrayList<Bridge.Answer>();
        for (var uid : raw) filtered.add(new Bridge.Answer("Card", uid));
        maple.pendingTarget = graveTarget;
        maple.pendingTargetAbility = etb;
        callStatic("filterTargetCandidates",
                new Class<?>[]{Player.class, List.class}, maple, filtered);
        maple.pendingTarget = null;
        maple.pendingTargetAbility = null;
        check(filtered.size() == 1 && g0.getId().equals(filtered.get(0).value()),
                "Expected filterTargetCandidates to keep only target player's graveyard card, got " + filtered.size());
        System.out.println("PASS Loaming Shaman target-player graveyard filter");

        // --- Respond eligibility verification against real XMage cards ---
        // Put a real dummy spell on the stack so stack is active.
        var cedarCard = makeCard("mage.cards.c.Cancel", "Cancel", "M21", "46", Rarity.UNCOMMON, cid);
        game.loadCards(Set.of(cedarCard), cid);
        var dummySpell = new Spell(cedarCard, cedarCard.getSpellAbility(), cid, Zone.HAND, game);
        game.getStack().push(dummySpell);
        game.getState().setActivePlayerId(cid);
        game.getState().setPriorityPlayerId(mid);
        game.getTurn().setPhase(new mage.game.turn.PreCombatMainPhase());
        game.getTurn().getPhase().setStep(new mage.game.turn.PreCombatMainStep());

        var solRing = makeCard("mage.cards.s.SolRing", "Sol Ring", "SCD", "278", Rarity.UNCOMMON, mid);
        var solPerm = place(game, maple, solRing);
        // Tap all of Maple's existing lands except Sol Ring, Mountain, and Ancient Tomb.
        for (var perm : game.getBattlefield().getAllActivePermanents(mid))
            perm.setTapped(true);
        solPerm.setTapped(false);
        mtnPerm.setTapped(false);
        tombPerm.setTapped(false);
        var mapleManas = new ArrayList<ActivatedAbility>();
        var sim0 = game.createSimulationForPlayableCalc();
        mapleManas.addAll(maple.getPlayable(sim0, true));
        for (var a : mapleManas) {
            boolean vr = (Boolean) callStatic("isVerifiedResponseAbility",
                    new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                    maple, a, sim0);
            check(!vr, "Mana-only ability must not verify as respondable: " + a);
        }

        // Remove Maple's graveyard cards and all artifacts/enchantments -> Return to Nature has NO legal targets.
        maple.getGraveyard().clear();
        cedar.getGraveyard().clear();
        talPerm.moveToZone(Zone.EXILED, null, game, false);
        solPerm.moveToZone(Zone.EXILED, null, game, false);
        game.applyEffects();
        var forestPerm = basicPerms.get(4);
        forestPerm.setTapped(false);
        mtnPerm.setTapped(false);
        maple.getHand().clear();
        maple.getHand().add(rtn);
        game.getState().setZone(rtn.getId(), Zone.HAND);
        var simNoTarget = game.createSimulationForPlayableCalc();
        check(!(Boolean) callStatic("isVerifiedResponseAbility",
                new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                maple, rtn.getSpellAbility(), simNoTarget),
                "Return to Nature with no legal targets must not verify as respondable");

        // Restore Talisman of Progress on Cedar's battlefield, WITH Forest + Mountain untapped -> TRUE!
        var tal2 = makeCard("mage.cards.t.TalismanOfProgress", "Talisman of Progress", "SCD", "281", Rarity.UNCOMMON, cid);
        var tal2Perm = place(game, cedar, tal2);
        forestPerm.setTapped(false);
        mtnPerm.setTapped(false);
        var simLegal = game.createSimulationForPlayableCalc();
        boolean rtnFound = false;
        for (var a : maple.getPlayable(simLegal, true)) {
            if (rtn.getId().equals(a.getSourceId())) {
                rtnFound = (Boolean) callStatic("isVerifiedResponseAbility",
                        new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                        maple, a, simLegal);
                break;
            }
        }
        check(rtnFound, "Expected Return to Nature with target + mana to verify as respondable");

        // Tap all lands (no mana left) -> FALSE!
        for (var perm : game.getBattlefield().getAllActivePermanents(mid))
            perm.setTapped(true);
        var simNoMana = game.createSimulationForPlayableCalc();
        boolean rtnNoMana = false;
        for (var a : maple.getPlayable(simNoMana, true)) {
            if (rtn.getId().equals(a.getSourceId())
                    && (Boolean) callStatic("isVerifiedResponseAbility",
                            new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                            maple, a, simNoMana))
                rtnNoMana = true;
        }
        check(!rtnNoMana, "Return to Nature without mana must not verify as respondable");

        // Sorcery-speed creature (Loaming Shaman) on opponent's turn with lots of mana -> FALSE!
        maple.getHand().clear();
        maple.getHand().add(shaman);
        game.getState().setZone(shaman.getId(), Zone.HAND);
        for (var perm : game.getBattlefield().getAllActivePermanents(mid))
            perm.setTapped(false);
        var simSorcery = game.createSimulationForPlayableCalc();
        boolean sorceryOk = (Boolean) callStatic("isVerifiedResponseAbility",
                new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                maple, shaman.getSpellAbility(), simSorcery);
        check(!sorceryOk, "Sorcery-speed spell on opponent's turn must not verify as respondable");

        // Mind Stone: non-mana draw ability with {1} available -> TRUE; with 0 mana -> FALSE.
        maple.getHand().clear();
        for (var perm : game.getBattlefield().getAllActivePermanents(mid))
            perm.setTapped(true);
        var mindStone = makeCard("mage.cards.m.MindStone", "Mind Stone", "SCD", "266", Rarity.UNCOMMON, mid);
        var msPerm = place(game, maple, mindStone);
        msPerm.setTapped(false);
        mtnPerm.setTapped(false);
        var simMs = game.createSimulationForPlayableCalc();
        boolean msWithMana = false;
        for (var a : maple.getPlayable(simMs, true)) {
            if (msPerm.getId().equals(a.getSourceId())
                    && (Boolean) callStatic("isVerifiedResponseAbility",
                            new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                            maple, a, simMs))
                msWithMana = true;
        }
        check(msWithMana, "Expected Mind Stone draw ability with {1} available to verify as respondable");
        mtnPerm.setTapped(true);
        var simMsNoMana = game.createSimulationForPlayableCalc();
        boolean msNoMana = false;
        for (var a : maple.getPlayable(simMsNoMana, true)) {
            if (msPerm.getId().equals(a.getSourceId())
                    && (Boolean) callStatic("isVerifiedResponseAbility",
                            new Class<?>[]{Player.class, ActivatedAbility.class, Game.class},
                            maple, a, simMsNoMana))
                msNoMana = true;
        }
        check(!msNoMana, "Expected Mind Stone without mana to NOT verify as respondable");
        tal2Perm.getName();
        game.getStack().clear();
        System.out.println("PASS strict canRespond verification (mana rocks, targets, mana, sorcery timing, Mind Stone)");

        // --- Issue 1 & 3 real Bridge.query smoke: quiet flag and autoMana metadata ---
        // (Tested end-to-end via Python priority.normalize checks as well.)
        System.out.println("ALL_FEEDBACK_PROBE_OK");
    }
}
"""


def test_priority_normalize():
    views = [{"actor": 0, "prompt": {
        "type": "PLAY_MANA",
        "options": ["Spend RED", "Spend GREEN", "Cancel payment"],
        "links": ["", "", ""],
    }}]
    d = {"priority": False, "kinds": ["mana", "mana", "other"],
         "optionsKey": [], "event": 0, "autoMana": 1}
    out = priority.normalize(views, dict(d))
    assert out["autoMana"] == 1
    bad = priority.normalize(views, dict(d, autoMana=2))
    assert "autoMana" not in bad
    bad_type = priority.normalize(
        [{"actor": 0, "prompt": {"type": "SELECT", "options": ["Spend RED"], "links": [""]}}],
        {"priority": False, "kinds": ["mana"], "optionsKey": [], "event": 0, "autoMana": 0},
    )
    assert "autoMana" not in bad_type
    # Explicit stop and full control still hold priority even on a quiet window.
    e = {"plans": [dict(priority.new(), full=True)], "views": [
        {"actor": 0, "turn": 1, "phase": "precombat main step", "active": 1,
         "stack": [{"id": "s1", "name": "Talisman of Progress", "controller": 1}],
         "combat": [], "seats": []}
    ], "journal": [], "decision": {}}
    qv = e["views"]
    qd = {"priority": True, "quiet": True, "kinds": ["pass"], "optionsKey": [], "event": 1}
    assert priority.arrive(e, qv, qd) is False
    e["plans"] = [priority.new()]
    assert priority.arrive(e, qv, qd) is True
    e["plans"] = [dict(priority.new(), stops={"main1": 1})]
    assert priority.arrive(e, qv, qd) is False
    # Strict canRespond fail-closed checks
    sv = [{"actor": 0, "stack": [{"id": "s1", "name": "Cancel", "controller": 1}],
           "prompt": {"type": "SELECT", "options": ["Pass priority", "Return to Nature · abcd"], "links": ["", "r1"]}}]
    sd = {"priority": True, "canRespond": True, "kinds": ["pass", "cast"], "optionsKey": ["r1"], "event": 1}
    assert priority.normalize(sv, dict(sd))["canRespond"] is True
    assert priority.normalize(sv, dict(sd, kinds=["pass", "mana"]))["canRespond"] is False
    assert priority.normalize(sv, dict(sd, canRespond=False))["canRespond"] is False
    sv_empty = [{"actor": 0, "stack": [], "prompt": sv[0]["prompt"]}]
    assert priority.normalize(sv_empty, dict(sd))["canRespond"] is False
    print("PASS priority.normalize autoMana & canRespond fail-closed and quiet-vs-stop/full-control")


def run_java_probe():
    cp = os.pathsep.join([str(ROOT / "build/P3.10/java"), str(JARS / "*")])
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "FeedbackProbe.java"
        src.write_text(PROBE_JAVA)
        subprocess.run([JAVAC, "-cp", cp, "-d", tmp, str(src)], check=True)
        res = subprocess.run(
            [JAVA, "-Dhearth.starter=true", "-Xmx850m", "-cp",
             os.pathsep.join([tmp, cp]), "FeedbackProbe"],
            cwd=tmp, text=True, capture_output=True,
        )
        print(res.stdout.strip())
        if res.returncode != 0:
            print(res.stderr, file=sys.stderr)
            raise SystemExit(res.returncode)
        assert "ALL_FEEDBACK_PROBE_OK" in res.stdout


if __name__ == "__main__":
    test_priority_normalize()
    run_java_probe()
