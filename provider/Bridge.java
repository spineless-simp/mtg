import com.google.gson.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;
import mage.constants.*;
import mage.game.Game;
import mage.game.events.*;
import mage.players.Player;
import mage.players.net.*;
import mage.player.human.HumanPlayer;

/** One process owns one match. Only the supervisor sees the full envelope. */
public final class Bridge {
    static final Gson json = new Gson();
    static final BufferedReader input = new BufferedReader(new InputStreamReader(System.in));
    static final PrintStream wire = System.out;
    static final List<String> history = new ArrayList<>();
    static Player[] players;
    static Game game;
    static int humans, sequence;
    static boolean replay, direct, pace;
    static int botActedTurn = -1;
    static PhaseStep botActedStep;
    static final List<UUID> undoableLands = new ArrayList<>();
    static UUID undoActor;
    static int undoTurn = -1, undoEvents = -1;
    static PhaseStep undoStep;
    static final Set<String> BASIC_LANDS = Set.of("Plains", "Island", "Swamp", "Mountain", "Forest", "Wastes");
    static final ManaType[] SPENDABLE_MANA = {
        ManaType.WHITE, ManaType.BLUE, ManaType.BLACK, ManaType.RED, ManaType.GREEN, ManaType.COLORLESS
    };

    static final class SeatPlayer extends HumanPlayer {
        transient mage.abilities.costs.mana.ManaCost pendingCost;
        transient mage.abilities.Ability pendingSpell;
        transient mage.target.Target pendingTarget;
        transient mage.abilities.Ability pendingTargetAbility;

        SeatPlayer(String name, RangeOfInfluence range, int skill) {
            super(name, range, skill);
        }

        SeatPlayer(SeatPlayer other) {
            super(other);
        }

        @Override
        public SeatPlayer copy() {
            return new SeatPlayer(this);
        }

        @Override
        public boolean playMana(mage.abilities.Ability spell,
                mage.abilities.costs.mana.ManaCost unpaidMana, String prompt, Game g) {
            if (g != Bridge.game) return super.playMana(spell, unpaidMana, prompt, g);
            pendingCost = unpaidMana;
            pendingSpell = spell;
            try {
                return super.playMana(spell, unpaidMana, prompt, g);
            } finally {
                pendingCost = null;
                pendingSpell = null;
            }
        }

        @Override
        public boolean chooseTarget(mage.constants.Outcome outcome, mage.target.Target target,
                mage.abilities.Ability source, Game g) {
            if (g != Bridge.game) return super.chooseTarget(outcome, target, source, g);
            var prevTarget = pendingTarget;
            var prevAbility = pendingTargetAbility;
            pendingTarget = target;
            pendingTargetAbility = source;
            try {
                return super.chooseTarget(outcome, target, source, g);
            } finally {
                pendingTarget = prevTarget;
                pendingTargetAbility = prevAbility;
            }
        }

        @Override
        public boolean choose(mage.constants.Outcome outcome, mage.target.Target target,
                mage.abilities.Ability source, Game g, Map<String, Serializable> options) {
            if (g != Bridge.game) return super.choose(outcome, target, source, g, options);
            var prevTarget = pendingTarget;
            var prevAbility = pendingTargetAbility;
            pendingTarget = target;
            pendingTargetAbility = source;
            try {
                return super.choose(outcome, target, source, g, options);
            } finally {
                pendingTarget = prevTarget;
                pendingTargetAbility = prevAbility;
            }
        }
    }

    // XMage 1.4.63V2's TargetCardInTargetPlayersGraveyard overrides only the
    // 3-arg canTarget, so possibleTargets() can include other players' cards.
    private static void filterTargetCandidates(Player p, List<Answer> list) {
        if (!(p instanceof SeatPlayer sp)
                || !(sp.pendingTarget instanceof mage.target.common.TargetCardInTargetPlayersGraveyard t)
                || sp.pendingTargetAbility == null)
            return;
        list.removeIf(a -> a.value() instanceof UUID id
                && !t.contains(id)
                && !t.canTarget(id, sp.pendingTargetAbility, game));
    }

    // Game-scoped watcher so AI simulations clone counters instead of mutating shared state.
    public static final class DecisionWatcher extends mage.watchers.Watcher {
        int events;
        int draws;

        public DecisionWatcher() {
            super(WatcherScope.GAME);
        }

        public DecisionWatcher(final DecisionWatcher other) {
            super(other);
            this.events = other.events;
            this.draws = other.draws;
        }

        @Override
        public DecisionWatcher copy() {
            return new DecisionWatcher(this);
        }

        @Override
        public void watch(GameEvent event, Game game) {
            if (event == null) return;
            switch (event.getType()) {
                case SPELL_CAST, TRIGGERED_ABILITY, COPIED_STACKOBJECT,
                        LAND_PLAYED -> events++;
                case ACTIVATED_ABILITY -> {
                    if (!isRoutineLandManaEvent(event, game)) events++;
                }
                case DREW_CARD -> draws++;
                default -> {}
            }
        }
    }

    private static ManaType basicLandColor(String name) {
        return switch (name) {
            case "Plains" -> ManaType.WHITE;
            case "Island" -> ManaType.BLUE;
            case "Swamp" -> ManaType.BLACK;
            case "Mountain" -> ManaType.RED;
            case "Forest" -> ManaType.GREEN;
            case "Wastes" -> ManaType.COLORLESS;
            default -> null;
        };
    }

    private static boolean isRoutineManaAbility(mage.abilities.Ability a,
            mage.game.permanent.Permanent perm, Game g) {
        if (a == null || perm == null || g == null || !perm.isLand(g)) return false;
        if (!(a instanceof mage.abilities.mana.BasicManaAbility bma)) return false;
        if (bma.isPoolDependant()) return false;
        if (bma.getEffects().size() != 1
                || !(bma.getEffects().get(0) instanceof mage.abilities.effects.mana.BasicManaEffect bme))
            return false;
        mage.Mana template = bme.getManaTemplate();
        if (template == null || template instanceof mage.ConditionalMana || template.count() != 1)
            return false;
        return bma.getCosts().size() == 1
                && bma.getCosts().get(0) instanceof mage.abilities.costs.common.TapSourceCost
                && bma.getManaCosts().isEmpty();
    }

    private static boolean isRoutineManaSource(mage.game.permanent.Permanent perm, Game g) {
        if (perm == null || g == null || !perm.isLand(g)) return false;
        var activated = perm.getAbilities(g).getActivatedAbilities(Zone.BATTLEFIELD);
        if (activated.isEmpty()) return false;
        for (var a : activated) {
            if (!isRoutineManaAbility(a, perm, g)) return false;
        }
        return true;
    }

    private static boolean isRoutineLandManaEvent(GameEvent event, Game g) {
        if (g == null || event.getSourceId() == null || event.getTargetId() == null) return false;
        var perm = g.getBattlefield().getPermanent(event.getSourceId());
        if (perm == null || !perm.isLand(g)) return false;
        UUID abilityId = event.getTargetId();
        for (var manaAbility : perm.getAbilities().getActivatedManaAbilities(Zone.BATTLEFIELD)) {
            if (abilityId.equals(manaAbility.getId())) {
                return isRoutineManaAbility(manaAbility, perm, g);
            }
        }
        return false;
    }

    private static ManaType undoableLandColor(UUID controllerId, UUID sourceId) {
        if (game == null || controllerId == null || sourceId == null) return null;
        var perm = game.getBattlefield().getPermanent(sourceId);
        if (perm == null || !controllerId.equals(perm.getControllerId())
                || !perm.isLand(game) || !BASIC_LANDS.contains(perm.getName()))
            return null;
        ManaType color = basicLandColor(perm.getName());
        if (color == null) return null;
        var activated = perm.getAbilities(game).getActivatedAbilities(Zone.BATTLEFIELD);
        if (activated.size() != 1 || !isRoutineManaAbility(activated.get(0), perm, game)) return null;
        var bme = (mage.abilities.effects.mana.BasicManaEffect) activated.get(0).getEffects().get(0);
        return bme.getManaTemplate().get(color) == 1 ? color : null;
    }

    private static void syncUndoWindow(Player p) {
        var watcher = game.getState() != null ? game.getState().getWatcher(DecisionWatcher.class) : null;
        int ev = watcher != null ? watcher.events : 0;
        var step = game.getTurnStepType();
        if (!Objects.equals(undoActor, p.getId()) || undoTurn != game.getTurnNum()
                || undoStep != step || undoEvents != ev) {
            undoableLands.clear();
            undoActor = p.getId();
            undoTurn = game.getTurnNum();
            undoStep = step;
            undoEvents = ev;
        }
    }

    private static boolean canUndoMana(Player p, UUID landId) {
        if (!direct || landId == null || !undoableLands.contains(landId))
            return false;
        ManaType color = undoableLandColor(p.getId(), landId);
        if (color == null) return false;
        var perm = game.getBattlefield().getPermanent(landId);
        if (perm == null || !perm.isTapped())
            return false;
        for (var item : p.getManaPool().getManaItems()) {
            if (landId.equals(item.getSourceId()) && !item.isConditional()
                    && item.get(color) == 1 && item.count() == 1)
                return true;
        }
        return false;
    }

    private static void undoMana(Player p, UUID landId) {
        if (!canUndoMana(p, landId))
            return;
        ManaType color = undoableLandColor(p.getId(), landId);
        var perm = game.getBattlefield().getPermanent(landId);
        var kept = new ArrayList<mage.players.ManaPoolItem>();
        boolean removed = false;
        for (var item : p.getManaPool().getManaItems()) {
            if (!removed && landId.equals(item.getSourceId()) && !item.isConditional()
                    && item.get(color) == 1 && item.count() == 1) {
                removed = true;
                continue;
            }
            kept.add(item);
        }
        if (removed && perm != null) {
            p.getManaPool().restoreMana(kept);
            perm.setTapped(false);
            undoableLands.remove(landId);
        }
    }

    private static Integer unambiguousManaIndex(Player p, List<Answer> list) {
        if (!Setup.starter || !direct || !(p instanceof SeatPlayer sp)) return null;
        var cost = sp.pendingCost;
        var spell = sp.pendingSpell;
        if (cost == null || spell == null || cost.isPaid() || cost.isPhyrexian()
                || cost.getSourceFilter() != null)
            return null;
        var pool = p.getManaPool();
        if (!pool.isAutoPayment() || !pool.getConditionalMana().isEmpty()) return null;
        var items = pool.getManaItems();
        if (items.isEmpty()) return null;
        Map<ManaType,Integer> available = new EnumMap<>(ManaType.class);
        for (var t : SPENDABLE_MANA) available.put(t, 0);
        int poolTotal = 0;
        for (var item : items) {
            if (item == null || item.isConditional() || item.getFlag()) return null;
            for (var t : SPENDABLE_MANA) {
                int amt = item.get(t);
                if (amt > 0) {
                    if (game.getContinuousEffects().asThoughMana(
                            t, item, spell.getSourceId(), spell, p.getId(), game) != t)
                        return null;
                    available.merge(t, amt, Integer::sum);
                    poolTotal += amt;
                }
            }
            if (item.count() != sumItem(item)) return null;
        }
        if (poolTotal <= 0) return null;
        Map<ManaType,Integer> required = new EnumMap<>(ManaType.class);
        for (var t : SPENDABLE_MANA) required.put(t, 0);
        int[] genericRef = {0};
        if (!collectSimpleCost(cost, required, genericRef)) return null;
        int leftover = 0;
        for (var t : SPENDABLE_MANA) {
            int diff = available.get(t) - required.get(t);
            if (diff < 0) return null;
            leftover += diff;
        }
        if (leftover != genericRef[0]) return null;
        ManaType pick = null;
        for (var t : SPENDABLE_MANA) {
            if (required.get(t) > 0) {
                pick = t;
                break;
            }
        }
        if (pick == null && genericRef[0] > 0) {
            for (var t : SPENDABLE_MANA) {
                if (available.get(t) > 0) {
                    pick = t;
                    break;
                }
            }
        }
        if (pick == null) return null;
        for (int i = 0; i < list.size(); i++) {
            if (list.get(i).value() == pick) return i;
        }
        return null;
    }

    private static int sumItem(mage.players.ManaPoolItem item) {
        int s = 0;
        for (var t : SPENDABLE_MANA) s += item.get(t);
        return s;
    }

    private static boolean collectSimpleCost(mage.abilities.costs.mana.ManaCost cost,
            Map<ManaType,Integer> required, int[] genericRef) {
        if (cost == null || cost.isPaid()) return true;
        if (cost.isPhyrexian() || cost.getSourceFilter() != null) return false;
        if (cost instanceof mage.abilities.costs.mana.ManaCostsImpl<?> group) {
            if (group.containsX()) return false;
            for (var part : group) {
                if (!collectSimpleCost(part, required, genericRef)) return false;
            }
            return true;
        }
        if (cost instanceof mage.abilities.costs.mana.GenericManaCost) {
            var unpaid = cost.getUnpaid();
            if (unpaid == null) return false;
            genericRef[0] += unpaid.manaValue();
            return true;
        }
        if (cost instanceof mage.abilities.costs.mana.ColoredManaCost
                || cost instanceof mage.abilities.costs.mana.ColorlessManaCost) {
            var unpaid = cost.getUnpaid();
            if (unpaid == null) return false;
            var mana = unpaid.getMana();
            if (mana == null || mana.getAny() > 0 || mana.getGeneric() > 0) return false;
            int counted = 0;
            for (var t : SPENDABLE_MANA) {
                int amt = mana.get(t);
                if (amt > 0) {
                    required.merge(t, amt, Integer::sum);
                    counted += amt;
                }
            }
            return counted == unpaid.manaValue();
        }
        return false;
    }

    static Map<String,Object> decision(boolean priority, boolean quiet,
            List<String> kinds, List<String> optionsKey) {
        return decision(priority, quiet, kinds, optionsKey, null, false);
    }

    static Map<String,Object> decision(boolean priority, boolean quiet,
            List<String> kinds, List<String> optionsKey, Integer autoMana,
            boolean canRespond) {
        var watcher = game != null && game.getState() != null
                ? game.getState().getWatcher(DecisionWatcher.class)
                : null;
        Map<String,Object> out = new LinkedHashMap<>();
        out.put("priority", priority);
        out.put("quiet", quiet);
        out.put("kinds", kinds);
        out.put("optionsKey", optionsKey);
        out.put("event", watcher != null ? watcher.events : 0);
        out.put("draws", watcher != null ? watcher.draws : 0);
        if (canRespond) out.put("canRespond", true);
        if (autoMana != null) out.put("autoMana", autoMana);
        return out;
    }

    // Strict verification for the center-screen Respond flow: never prompt a
    // player unless a non-mana, non-land spell or ability is genuinely legal
    // right now (including timing, mana availability, and required targets).
    private static boolean isVerifiedResponseAbility(Player p,
            mage.abilities.ActivatedAbility a, Game sim) {
        if (p == null || a == null || a.getSourceId() == null || sim == null)
            return false;
        if (a instanceof mage.abilities.PlayLandAbility || a.isManaActivatedAbility())
            return false;
        var copy = a.copy();
        if (copy == null) return false;
        copy.setControllerId(p.getId());
        if (copy instanceof mage.abilities.SpellAbility sa) {
            if (sa.getSpellAbilityType() == SpellAbilityType.TRANSFORMED_RIGHT)
                return false;
            if (!sa.spellCanBeActivatedNow(p.getId(), sim).contains(mage.MageIdentifier.Default))
                return false;
        }
        if (!copy.canActivate(p.getId(), sim).canActivate())
            return false;
        // Guard against XMage's getPlayable double-counting a permanent's own
        // mana ability to pay for its own {T} or Sacrifice activated ability.
        if (!(copy instanceof mage.abilities.SpellAbility)
                && !copy.getManaCostsToPay().isEmpty()) {
            boolean selfTap = false, selfSac = false;
            for (var cost : copy.getCosts()) {
                if (cost instanceof mage.abilities.costs.common.TapSourceCost)
                    selfTap = true;
                else if (cost instanceof mage.abilities.costs.common.SacrificeSourceCost)
                    selfSac = true;
            }
            if (selfTap || selfSac) {
                Game paySim = sim.copy();
                var srcPerm = paySim.getBattlefield().getPermanent(copy.getSourceId());
                if (srcPerm != null) {
                    if (selfSac)
                        paySim.getBattlefield().removePermanent(srcPerm.getId());
                    else
                        srcPerm.setTapped(true);
                    paySim.applyEffects();
                }
                var needed = copy.getManaCostsToPay().getMana();
                var avail = paySim.getPlayer(p.getId()).getManaAvailable(paySim);
                if (needed != null && avail != null && !avail.enough(needed))
                    return false;
            }
        }
        // Double-check required targets exist right now in the simulation.
        var modes = copy.getModes();
        if (modes != null && modes.size() > 1) {
            boolean anyMode = false;
            for (var m : modes.values()) {
                boolean modeOk = true;
                for (var target : m.getTargets()) {
                    if (target != null && !target.isNotTarget() && target.getMinNumberOfTargets() > 0
                            && !target.canChoose(p.getId(), copy, sim)) {
                        modeOk = false;
                        break;
                    }
                }
                if (modeOk) {
                    anyMode = true;
                    break;
                }
            }
            if (!anyMode) return false;
        } else {
            for (var target : copy.getTargets()) {
                if (target != null && !target.isNotTarget() && target.getMinNumberOfTargets() > 0) {
                    if (!target.canChoose(p.getId(), copy, sim))
                        return false;
                }
            }
        }
        return true;
    }
    // Supervisor-only commitment to hidden zones. Do not put this in a seat view.
    static String hiddenDigest() {
        try {
            var hash = java.security.MessageDigest.getInstance("SHA-256");
            for (var seat : players) {
                var player = game.getPlayer(seat.getId());
                var hidden = List.of(player.getLibrary().getCardList(),
                        player.getHand().stream().sorted().toList());
                hash.update(json.toJson(hidden).getBytes(java.nio.charset.StandardCharsets.UTF_8));
            }
            return HexFormat.of().formatHex(hash.digest());
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }
    static boolean botAlreadyActed(Game g) {
        return g != null && g.getTurnNum() == botActedTurn && g.getTurnStepType() == botActedStep;
    }

    static void botMarkActed(Game g) {
        if (g == game && g != null) {
            botActedTurn = g.getTurnNum();
            botActedStep = g.getTurnStepType();
        }
    }

    static void botActed(Player bot, Game g) {
        if (!pace || humans >= players.length || game == null || g != game || g.isSimulation())
            return;
        int actor = seat(bot.getId());
        if (actor < humans || actor >= players.length)
            return;
        botMarkActed(g);
        sequence++;
        emit(actor, Map.of(), "", decision(false, false, List.of(), List.of()));
        try {
            var command = JsonParser.parseString(input.readLine()).getAsJsonObject();
            if (command.get("sequence").getAsInt() != sequence)
                throw new IOException("stale");
        } catch (Throwable failure) {
            System.exit(3);
        }
    }
    static void log(String message) {
        history.add(clean(message));
        if (history.size()>40) history.remove(0);
    }
    static String clean(String s) {
        return Objects.toString(s,"").replaceAll("<[^>]*>"," ").replace("&nbsp;"," ")
            .replace("&amp;","&").replaceAll("\\s+"," ").trim();
    }
    static String label(UUID id) {
        var player=game.getPlayer(id);
        if(player!=null)return player.getName();
        var object=game.getObject(id);
        if(object==null)object=game.getCard(id);
        if(object instanceof mage.game.permanent.Permanent perm && perm.isFaceDown(game)) return "Face-down card";
        return object==null?"Object":object.getName();
    }
    static int seat(UUID id) {
        for(int i=0;i<players.length;i++)if(players[i].getId().equals(id))return i;
        return -1;
    }
    static void emit(int actor, Map<String,Object> prompt, String result, Map<String,Object> decisionMeta) {
        emit(actor, prompt, result, decisionMeta, Map.of());
    }
    static void emit(int actor, Map<String,Object> prompt, String result, Map<String,Object> decisionMeta,
            Map<String,Object> promptMeta) {
        List<Map<String,Object>> views=new ArrayList<>();
        for(int i=0;i<humans;i++){
            var v=Project.seat(game,players,i);
            v.put("actor",actor);
            v.put("sequence",sequence);
            v.put("history",history);
            v.put("result",result);
            if(actor==i)v.put("prompt",prompt);
            views.add(v);
        }
        var blocks=new LinkedHashMap<String,List<String>>();
        if(actor>=0 && "Select blockers".equals(prompt.get("message"))){
            var defender=players[actor].getId();
            for(var blocker:game.getPlayer(defender).getAvailableBlockers(game)){
                var legal=new ArrayList<String>();
                for(var group:game.getCombat().getGroups())
                    if(defender.equals(group.getDefendingPlayerId()) && group.canBlock(blocker,game))
                        for(var attacker:group.getAttackers())legal.add(attacker.toString());
                blocks.put(blocker.getId().toString(),legal);
            }
        }
        if (replay) {
            Map<String,Object> envelope=new LinkedHashMap<>();
            envelope.put("hidden",hiddenDigest());
            envelope.put("views",views);
            envelope.put("blocks",blocks);
            envelope.put("seatLinks",Arrays.stream(players).map(p->p.getId().toString()).toList());
            envelope.put("decision",decisionMeta);
            if(promptMeta!=null && !promptMeta.isEmpty())envelope.put("promptMeta",promptMeta);
            wire.println(json.toJson(envelope));
        } else {
            wire.println(json.toJson(views));
        }
    }
    record Answer(String text,Object value,boolean untap) {
        Answer(String text,Object value) { this(text,value,false); }
    }
    static boolean add(List<Answer> list,UUID id) {
        if(id==null || list.stream().anyMatch(a->id.equals(a.value())))return false;
        list.add(new Answer(label(id)+"  · "+id.toString().substring(0,4),id));
        return true;
    }
    static void query(PlayerQueryEvent e) {
        if(e.getQueryType()==PlayerQueryEvent.QueryType.PERSONAL_MESSAGE)return;
        int actor=seat(e.getPlayerId());
        if(actor<0||actor>=humans)return;
        Player p=game.getPlayer(e.getPlayerId());
        var opts=e.getOptions()==null?Map.<String,Serializable>of():e.getOptions();
        List<Answer> list=new ArrayList<>();
        List<String> kinds=new ArrayList<>();
        List<String> optionsKey=new ArrayList<>();
        boolean isPriority=false;
        boolean quiet=false;
        boolean canRespond=false;
        Integer autoMana=null;
        String msg=clean(e.getMessage());
        switch(e.getQueryType()){
            case ASK -> {
                list.add(new Answer(clean(opts.getOrDefault("UI.left.btn.text","Yes").toString()),true));
                list.add(new Answer(clean(opts.getOrDefault("UI.right.btn.text","No").toString()),false));
            }
            case SELECT -> {
                boolean attack=msg.toLowerCase().contains("select attackers");
                boolean block=msg.toLowerCase().contains("select blockers");
                list.add(new Answer(attack||block?"Done":"Pass priority",true));
                kinds.add(attack||block?"other":"pass");
                if(attack||block){
                    if(opts.get(attack?"possibleAttackers":"possibleBlockers") instanceof Collection<?> ids)
                        for(Object id:ids)if(id instanceof UUID u && add(list,u))kinds.add("other");
                    // XMage accepts a declared creature again to withdraw it.
                    if(block && direct)for(var perm:game.getBattlefield().getAllActivePermanents(p.getId()))
                        if(perm.getBlocking()>0 && add(list,perm.getId()))kinds.add("other");
                    if(attack)for(var perm:game.getBattlefield().getAllActivePermanents(p.getId()))
                        if(perm.isAttacking() && add(list,perm.getId()))kinds.add("other");
                }else{
                    var turn=game.getTurn();
                    var step=turn!=null?turn.getStep():null;
                    // Only noncombat SELECT during genuine current priority can be quiet.
                    isPriority=step!=null
                            && step.getStepPart()==mage.game.turn.Step.StepPart.PRIORITY
                            && p.getId().equals(game.getPriorityPlayerId());
                    boolean uncertain=false;
                    boolean hasNonMana=false;
                    boolean hasVerifiedResponse=false;
                    boolean stackActive=!game.getStack().isEmpty();
                    Game respSim=stackActive?game.createSimulationForPlayableCalc():null;
                    var playable=p.getPlayable(game,true);
                    if(playable==null){
                        uncertain=true;
                    }else{
                        Map<UUID,Integer> sourceIdx=new HashMap<>();
                        Set<UUID> seenManaSource=new HashSet<>();
                        Set<String> seenKeys=new HashSet<>();
                        for(var a:playable){
                            if(a==null || a.getSourceId()==null){
                                uncertain=true;
                                continue;
                            }
                            UUID srcId=a.getSourceId();
                            var srcPerm=game.getBattlefield().getPermanent(srcId);
                            boolean routineMana=a.isManaActivatedAbility() && isRoutineManaAbility(a,srcPerm,game);
                            String kind;
                            if(a instanceof mage.abilities.PlayLandAbility) kind="land";
                            else if(a instanceof mage.abilities.SpellAbility) kind="cast";
                            else if(a.isManaActivatedAbility()) kind="mana";
                            else kind="ability";
                            if(!routineMana){
                                hasNonMana=true;
                                if(!"mana".equals(kind)){
                                    String key=srcId+":"+Objects.toString(a.getOriginalId(),"");
                                    if(seenKeys.add(key))optionsKey.add(key);
                                    if(stackActive && !hasVerifiedResponse
                                            && isVerifiedResponseAbility(p,a,respSim))
                                        hasVerifiedResponse=true;
                                }
                            }
                            if("mana".equals(kind) && !seenManaSource.add(srcId) && !isRoutineManaSource(srcPerm,game)){
                                uncertain=true;
                            }
                            Integer idx=sourceIdx.get(srcId);
                            if(idx==null){
                                if(add(list,srcId)){
                                    sourceIdx.put(srcId,kinds.size());
                                    kinds.add(kind);
                                }
                            }else{
                                // Multiple playable abilities on one source require disambiguation
                                // unless all of them are routine land mana abilities.
                                if(!"mana".equals(kind) || !"mana".equals(kinds.get(idx))) uncertain=true;
                                if("mana".equals(kinds.get(idx)) && !"mana".equals(kind))kinds.set(idx,kind);
                            }
                        }
                    }
                    // XMage groups identical mana sources for shortcuts. Expose each legal routine land copy.
                    if(direct && isPriority)for(var land:game.getBattlefield().getAllActivePermanents(p.getId()))
                        if(!land.isTapped() && isRoutineManaSource(land,game)
                           && !p.getPlayableActivatedAbilities(land,Zone.BATTLEFIELD,game).isEmpty())
                            if(add(list,land.getId()))kinds.add("mana");
                    if(direct && isPriority){
                        syncUndoWindow(p);
                        undoableLands.removeIf(id -> !canUndoMana(p, id));
                        for(var id : undoableLands){
                            var land = game.getBattlefield().getPermanent(id);
                            if(land != null && land.isTapped()){
                                list.add(new Answer("Untap "+label(id)+"  · "+id.toString().substring(0,4),
                                        id,true));
                                kinds.add("untap");
                            }
                        }
                    }
                    quiet=isPriority && !uncertain && !hasNonMana;
                    canRespond=isPriority && stackActive && hasVerifiedResponse;
                }
            }
            case PLAY_MANA, PLAY_X_MANA -> {
                // Current lists produce only black mana and have no variable costs.
                // Use floating mana for the chosen spell without a second decision.
                if(!Setup.starter && direct && e.getQueryType()==PlayerQueryEvent.QueryType.PLAY_MANA &&
                        p.getManaPool().get(ManaType.BLACK)>0) {
                    Thread.ofPlatform().daemon().start(()->p.setResponseManaType(p.getId(),ManaType.BLACK));
                    return;
                }
                for(var perm:game.getBattlefield().getAllActivePermanents(p.getId()))
                    if((Setup.starter ? !perm.getAbilities().getAvailableActivatedManaAbilities(
                            Zone.BATTLEFIELD,p.getId(),game).isEmpty()
                            : !perm.isTapped() && perm.isLand(game)) && add(list,perm.getId()))kinds.add("mana");
                for(var t:ManaType.values())if(t!=ManaType.GENERIC&&p.getManaPool().get(t)>0){
                    list.add(new Answer("Spend "+t,t));
                    kinds.add("mana");
                }
                list.add(new Answer("Cancel payment",false));
                kinds.add("other");
                if(e.getQueryType()==PlayerQueryEvent.QueryType.PLAY_MANA)
                    autoMana=unambiguousManaIndex(p,list);
            }
            case PICK_TARGET -> {
                if(e.getTargets()!=null)for(UUID id:e.getTargets())add(list,id);
                if(opts.get("possibleTargets") instanceof Collection<?> ids)
                    for(Object id:ids)if(id instanceof UUID u)add(list,u);
                if(e.getCards()!=null&&list.isEmpty())for(UUID id:e.getCards())add(list,id);
                if(e.getPerms()!=null)for(var perm:e.getPerms())add(list,perm.getId());
                filterTargetCandidates(p,list);
                if(!e.isRequired()){
                    // Disfigure is our only targeted spell. Its single mandatory
                    // target cannot be skipped, so declining here cancels casting.
                    var top=game.getStack().getFirstOrNull();
                    boolean cancelCast=top instanceof mage.game.stack.Spell &&
                            p.getId().equals(top.getControllerId()) &&
                            game.getCard(top.getSourceId()) instanceof mage.cards.d.Disfigure;
                    list.add(new Answer(cancelCast?"Cancel":"Done / cancel",false));
                }
            }
            case CHOOSE_ABILITY, PICK_ABILITY -> {
                for(var a:e.getAbilities()){
                    var source=game.getBattlefield().getPermanent(a.getSourceId());
                    String rule=clean(a.getRule()).replace("&mdash;","—");
                    if(source!=null && !source.isFaceDown(game)){
                        String name=source.getName();
                        rule=name+" · "+source.getId().toString().substring(0,4)+"   "+
                                rule.replace("{this}",name);
                    }
                    list.add(new Answer(rule,a.getId()));
                }
                if(e.getQueryType()==PlayerQueryEvent.QueryType.CHOOSE_ABILITY)list.add(new Answer("Cancel",false));
            }
            case CHOOSE_MODE -> e.getModes().forEach((id,s)->list.add(new Answer(clean(s),id)));
            case CHOOSE_CHOICE -> {
                var choice=e.getChoice();
                msg=clean(choice.getMessage()+" "+Objects.toString(choice.getSubMessage(),""));
                if(choice.isKeyChoice())choice.getKeyChoices().forEach((k,v)->list.add(new Answer(clean(v),k)));
                else for(String s:choice.getChoices())list.add(new Answer(clean(s),s));
                if(!choice.isRequired())list.add(new Answer("Cancel",""));
            }
            case AMOUNT -> {
                for(int n=e.getMin();n<=Math.min(e.getMax(),999);n++)list.add(new Answer(String.valueOf(n),n));
            }
            case CHOOSE_PILE -> {
                list.add(new Answer("First: "+e.getPile1().stream().map(c->c.getName()).toList(),true));
                list.add(new Answer("Second: "+e.getPile2().stream().map(c->c.getName()).toList(),false));
            }
            case MULTI_AMOUNT -> {
                amounts(e,0,new ArrayList<>(),list,0);
                if(Boolean.TRUE.equals(opts.get("canCancel")))list.add(new Answer("Cancel",false));
            }
            default -> throw new IllegalStateException("Unsupported "+e.getQueryType());
        }
        if(list.isEmpty())throw new IllegalStateException("No actions for "+e.getQueryType());
        while(kinds.size()<list.size())kinds.add("other");
        var prompt=new LinkedHashMap<String,Object>();
        prompt.put("type",e.getQueryType().name());
        prompt.put("message",msg);
        prompt.put("options",list.stream().map(Answer::text).toList());
        prompt.put("links",list.stream().map(a->a.value() instanceof UUID id?id.toString():"").toList());
        sequence++;
        final boolean trackTap = isPriority;
        var promptMeta = buildPromptMeta(e, p, msg, list, isPriority);
        emit(actor,prompt,"",decision(isPriority,quiet,kinds,optionsKey,autoMana,canRespond),promptMeta);
        // XMage opens its answer monitor only after the event callback returns.
        Thread.ofPlatform().daemon().start(()->{
            try{
                var command=JsonParser.parseString(input.readLine()).getAsJsonObject();
                if(command.get("sequence").getAsInt()!=sequence)throw new IOException("stale");
                int index=command.get("index").getAsInt();
                if(index==-1){game.concede(p.getId());return;}
                var chosen=list.get(index);
                Object value=chosen.value();
                if(chosen.untap() && value instanceof UUID id){
                    undoMana(p,id);
                    p.setResponseString("untap");
                }
                else if(value instanceof UUID id){
                    if(trackTap && undoableLandColor(p.getId(),id)!=null){
                        var perm=game.getBattlefield().getPermanent(id);
                        if(perm!=null && !perm.isTapped()){
                            syncUndoWindow(p);
                            undoableLands.add(id);
                        }
                    }
                    p.setResponseUUID(id);
                }
                else if(value instanceof Boolean b)p.setResponseBoolean(b);
                else if(value instanceof String s)p.setResponseString(s);
                else if(value instanceof Integer n)p.setResponseInteger(n);
                else if(value instanceof ManaType m)p.setResponseManaType(p.getId(),m);
            }catch(Throwable failure){System.exit(3);}
        });
    }
    static Map<String,Object> buildPromptMeta(PlayerQueryEvent e, Player p, String msg,
            List<Answer> list, boolean isPriority) {
        var meta = new LinkedHashMap<String,Object>();
        String low = msg == null ? "" : msg.toLowerCase();
        String step = switch (e.getQueryType()) {
            case ASK -> low.contains("ulligan") ? "mulligan" : "ask";
            case SELECT -> low.contains("select attackers") ? "attack"
                    : low.contains("select blockers") ? "block"
                    : isPriority ? "priority" : "select";
            case PLAY_MANA, PLAY_X_MANA -> "pay_mana";
            case PICK_TARGET -> "pick_target";
            case CHOOSE_ABILITY, PICK_ABILITY -> "choose_ability";
            case CHOOSE_MODE -> "choose_mode";
            case CHOOSE_CHOICE -> "choose_choice";
            case AMOUNT, MULTI_AMOUNT -> "choose_amount";
            case CHOOSE_PILE -> "choose_pile";
            default -> "other";
        };
        meta.put("step", step);
        UUID srcId = null;
        String srcName = "";
        if (p instanceof SeatPlayer sp) {
            if ((e.getQueryType() == PlayerQueryEvent.QueryType.PLAY_MANA
                    || e.getQueryType() == PlayerQueryEvent.QueryType.PLAY_X_MANA)
                    && sp.pendingSpell != null) {
                srcId = sp.pendingSpell.getSourceId();
                if (sp.pendingCost != null && sp.pendingCost.getUnpaid() != null) {
                    meta.put("unpaidMana", clean(sp.pendingCost.getUnpaid().getText()));
                }
            } else if (e.getQueryType() == PlayerQueryEvent.QueryType.PICK_TARGET) {
                if (sp.pendingTargetAbility != null) srcId = sp.pendingTargetAbility.getSourceId();
                if (sp.pendingTarget != null) {
                    meta.put("targetMin", sp.pendingTarget.getMinNumberOfTargets());
                    meta.put("targetMax", sp.pendingTarget.getMaxNumberOfTargets());
                }
                meta.put("targetRequired", e.isRequired());
            }
        }
        if (srcId == null && (e.getQueryType() == PlayerQueryEvent.QueryType.CHOOSE_ABILITY
                || e.getQueryType() == PlayerQueryEvent.QueryType.PICK_ABILITY)
                && e.getAbilities() != null && !e.getAbilities().isEmpty()) {
            srcId = e.getAbilities().get(0).getSourceId();
        }
        if (srcId == null && !game.getStack().isEmpty()
                && (e.getQueryType() == PlayerQueryEvent.QueryType.PICK_TARGET
                    || e.getQueryType() == PlayerQueryEvent.QueryType.CHOOSE_MODE)) {
            var top = game.getStack().getFirstOrNull();
            if (top != null) srcId = top.getSourceId();
        }
        if (srcId != null) {
            var perm = game.getBattlefield().getPermanent(srcId);
            boolean hiddenFaceDown = perm != null && perm.isFaceDown(game);
            if (!hiddenFaceDown) {
                srcName = label(srcId);
                if (!"Object".equals(srcName) && !"Face-down card".equals(srcName)) {
                    meta.put("sourceId", srcId.toString());
                    meta.put("sourceName", srcName);
                }
            }
        }
        boolean canCancel = list.stream().anyMatch(a ->
                "Cancel".equals(a.text()) || "Cancel payment".equals(a.text())
                || "Done / cancel".equals(a.text()));
        meta.put("canCancel", canCancel);
        return meta;
    }
    static void amounts(PlayerQueryEvent e,int i,List<Integer> values,List<Answer> out,int total){
        if(out.size()>500)throw new IllegalStateException("Assignment too large");
        if(i==e.getMessages().size()){
            if(total>=e.getMin()&&total<=e.getMax()){
                var labels=new ArrayList<String>();
                for(int j=0;j<i;j++)labels.add(clean(e.getMessages().get(j).message)+" "+values.get(j));
                out.add(new Answer(String.join(", ",labels),String.join(" ",values.stream().map(String::valueOf).toList())));
            }
            return;
        }
        var m=e.getMessages().get(i);
        for(int n=m.min;n<=Math.min(m.max,e.getMax()-total);n++){
            values.add(n);amounts(e,i+1,values,out,total+n);values.removeLast();
        }
    }
    static void configure(Player p){
        var user=UserData.getDefaultUserDataView();
        var stops=new UserSkipPrioritySteps();
        for(var side:List.of(stops.getYourTurn(),stops.getOpponentTurn())){
            side.setMain1(true);side.setMain2(true);side.setUpkeep(true);side.setDraw(true);
            side.setBeforeCombat(true);side.setEndOfCombat(true);side.setEndOfTurn(true);
        }
        stops.setStopOnStackNewObjects(true);
        user.setUserSkipPrioritySteps(stops);user.setPassPriorityActivation(false);
        user.setPassPriorityCast(false);user.setAutoOrderTrigger(false);user.setAutoTargetLevel(0);
        user.setManaPoolAutomatic(Setup.starter);p.setUserData(user);
        p.getManaPool().setAutoPayment(Setup.starter);
    }
    public static void main(String[] args) throws Exception{
        System.setOut(System.err);
        pace=Arrays.asList(args).subList(Math.min(3,args.length),args.length).contains("pace");
        direct=Arrays.asList(args).subList(Math.min(3,args.length),args.length).contains("direct");
        replay=args.length>3&&args[3].equals("replay");
        if(replay)mage.util.RandomUtil.setSeed(Long.parseLong(java.nio.file.Files.readString(java.nio.file.Path.of("shuffle.seed")).trim()));
        humans=Integer.parseInt(args[0]);
        int seats = humans == 1 ? 3 : humans;
        for (String arg : args) if (arg.startsWith("seats=")) seats=Integer.parseInt(arg.substring(6));
        if (seats < 2 || seats > 4 || humans < 1 || humans > seats)
            throw new IllegalArgumentException("Invalid seat count");
        players = new Player[seats];
        for(int i=0;i<players.length;i++){
            String name=List.of("Maple","Cedar","Birch","Pine").get(i);
            players[i]=i<humans?new SeatPlayer(name,RangeOfInfluence.ALL,1):Setup.bot(name);
            if(i<humans)configure(players[i]);
        }
        game=Setup.create(players,args[1],args[2].equals("quick"));
        game.getState().addWatcher(new DecisionWatcher());
        game.addPlayerQueryEventListener(Bridge::query);
        // XMage informPlayers emits table INFO. Private informPlayer messages
        // arrive separately as PERSONAL_MESSAGE queries and are never logged.
        game.addTableEventListener(e->{
            if(e.getEventType()==TableEvent.EventType.INFO&&e.getPlayerId()==null&&e.getMessage()!=null)
                {
                    String event=clean(e.getMessage());
                    log(event);
                }
        });
        game.start(null);
        sequence++;
        emit(-1,Map.of(),game.getWinner(),decision(false,false,List.of(),List.of()));
        System.exit(0);
    }
}
