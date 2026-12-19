import java.util.*;
import mage.cards.*;
import mage.cards.basiclands.Swamp;
import mage.cards.decks.*;
import mage.cards.r.RatColony;
import mage.cards.s.SeizanPerverterOfTruth;
import mage.constants.*;
import mage.deck.*;
import mage.game.*;
import mage.game.match.*;
import mage.game.mulligan.LondonMulligan;
import mage.player.ai.ComputerPlayer;
import mage.players.Player;

public final class Setup {
    static boolean tabletop;
    static final boolean starter = Boolean.getBoolean("hearth.starter");

    static boolean cardDbScanned;

    static Card resolveCard(UUID owner, List<mage.cards.ExpansionSet.SetCardInfo> scdSet, String name)
            throws ReflectiveOperationException {
        var info = scdSet.stream().filter(c -> c.getName().equals(name)).findFirst().orElse(null);
        if (info != null) {
            return (Card)info.getCardClass().getConstructor(UUID.class, CardSetInfo.class)
                .newInstance(owner,new CardSetInfo(name,"SCD",info.getCardNumber(),info.getRarity()));
        }
        if (!cardDbScanned) {
            mage.cards.repository.CardScanner.scan();
            cardDbScanned = true;
        }
        var repoInfo = mage.cards.repository.CardRepository.instance.findCard(name);
        if (repoInfo == null) {
            throw new IllegalArgumentException("Missing card in XMage: " + name);
        }
        var card = repoInfo.createCard();
        if (card == null) {
            throw new IllegalArgumentException("Cannot instantiate card: " + name);
        }
        card.setOwnerId(owner);
        return card;
    }

    static Deck starterDeck(UUID owner, int seat) {
        Deck d = new Deck();
        var set = mage.sets.StarterCommanderDecks.getInstance().getSetCardInfo();
        try {
            var names = java.nio.file.Files.readAllLines(java.nio.file.Path.of("decks.txt"));
            for (int i = 0; i < 100; ++i) {
                String name = names.get(100 * seat + i);
                var card = resolveCard(owner, set, name);
                if (i == 0) d.getSideboard().add(card);
                else d.getCards().add(card);
            }
        } catch (ReflectiveOperationException | java.io.IOException ex) {
            throw new IllegalStateException("Cannot build Commander deck",ex);
        }
        return d;
    }

    // Each adapter process owns one match. Use actual cards from the pinned set jars.
    static Deck nightDeck(UUID id) {
        Deck d = new Deck();
        for(int i=0;i<24;i++) d.getCards().add(new Swamp(id,new CardSetInfo("Swamp","M10","238",Rarity.LAND)));
        for(int i=0;i<4;i++) {
            d.getCards().add(new mage.cards.c.ChildOfNight(id,new CardSetInfo("Child of Night","M19","89",Rarity.COMMON)));
            d.getCards().add(new mage.cards.d.DiregrafGhoul(id,new CardSetInfo("Diregraf Ghoul","M19","92",Rarity.UNCOMMON)));
            d.getCards().add(new mage.cards.w.WalkingCorpse(id,new CardSetInfo("Walking Corpse","M19","126",Rarity.COMMON)));
            d.getCards().add(new mage.cards.t.TyphoidRats(id,new CardSetInfo("Typhoid Rats","FRF","89",Rarity.COMMON)));
            d.getCards().add(new mage.cards.v.VampireNighthawk(id,new CardSetInfo("Vampire Nighthawk","E02","23",Rarity.UNCOMMON)));
            d.getCards().add(new mage.cards.v.VampireInterloper(id,new CardSetInfo("Vampire Interloper","E02","22",Rarity.COMMON)));
            d.getCards().add(new mage.cards.s.SengirVampire(id,new CardSetInfo("Sengir Vampire","M12","107",Rarity.UNCOMMON)));
            d.getCards().add(new mage.cards.d.DarkRitual(id,new CardSetInfo("Dark Ritual","MIR","116",Rarity.COMMON)));
            d.getCards().add(new RatColony(id,new CardSetInfo("Rat Colony","DOM","101",Rarity.COMMON)));
        }
        return d;
    }
    public static Player bot(String name) { return new TrainingBot(name); }

    // No tree search or inspection of any library, hidden hand or private choice.
    static final class TrainingBot extends ComputerPlayer {
        boolean respondOnce;
        TrainingBot(String name) { super(name, RangeOfInfluence.ALL); }
        TrainingBot(TrainingBot other) { super(other); respondOnce=other.respondOnce; }
        @Override public TrainingBot copy() { return new TrainingBot(this); }
        @Override public boolean chooseMulligan(Game game) {return false;}
        @Override public boolean playMana(mage.abilities.Ability spell,
                mage.abilities.costs.mana.ManaCost cost,String prompt,Game game){
            if (starter) return super.playMana(spell,cost,prompt,game);
            // The pinned decks have exactly one mana source type. Pick a
            // reproducible payer from public untapped permanents.
            var lands=new ArrayList<>(game.getBattlefield().getAllActivePermanents(getId()));
            lands.sort(Comparator.comparing(mage.MageObject::getId));
            for(var land:lands)if(land.isLand(game)&&!land.isTapped()){
                for(var ability:land.getAbilities().getActivatedManaAbilities(Zone.BATTLEFIELD))
                    if(activateAbility(ability,game))return true;
            }
            return false;
        }
        @Override public boolean priority(Game game) {
            // Solo priority exercise only. Wait for a human spell, then use
            // the ordinary cast and payment paths at this bot's legal priority.
            var top=game.getStack().getFirstOrNull();
            if (respondOnce && top instanceof mage.game.stack.Spell &&
                    game.getPlayer(top.getControllerId()) instanceof mage.player.human.HumanPlayer) {
                for (var a:getPlayable(game,true)) {
                    if (a instanceof mage.abilities.SpellAbility &&
                            game.getCard(a.getSourceId()) instanceof mage.cards.d.DarkRitual) {
                        respondOnce=false;
                        if (activateAbility(a,game)) return true;
                        break;
                    }
                }
            }
            if (game.isActivePlayer(getId()) && game.isMainPhase() && game.getStack().isEmpty()) {
                var actions = getPlayable(game, true);
                for (var a: actions)
                    if (a instanceof mage.abilities.PlayLandAbility && activateAbility(a,game)) {
                        Bridge.botActed(this, game);
                        return true;
                    }
                for (var a: actions)
                    if (a instanceof mage.abilities.SpellAbility && activateAbility(a,game)) {
                        Bridge.botMarkActed(game);
                        return true;
                    }
            }
            if (game.isActivePlayer(getId()) && game.getStack().isEmpty()) {
                var step = game.getTurnStepType();
                if ((step == PhaseStep.PRECOMBAT_MAIN && !Bridge.botAlreadyActed(game))
                        || step == PhaseStep.END_TURN) {
                    Bridge.botActed(this, game);
                }
            }
            pass(game);
            return false;
        }
        @Override public void selectAttackers(Game game, UUID player) {
            UUID defender=game.getOpponents(getId()).stream()
                .min(Comparator.comparingInt(id->game.getPlayer(id).getLife())).orElse(null);
            boolean attacked = false;
            if (defender != null) for(var creature:getAvailableAttackers(defender,game)) {
                declareAttacker(creature.getId(),defender,game,false);
                attacked = true;
            }
            if (attacked) Bridge.botActed(this, game);
        }
        @Override public void selectBlockers(mage.abilities.Ability source,Game game,UUID player) {
            boolean blocked = false;
            for(var group:game.getCombat().getGroups()){
                if (!getId().equals(group.getDefendingPlayerId())) continue;
                for(var blocker:getAvailableBlockers(game)) if(group.canBlock(blocker,game)){
                    declareBlocker(getId(),blocker.getId(),group.getAttackers().get(0),game);
                    blocked = true;
                    break;
                }
            }
            if (blocked) Bridge.botActed(this, game);
        }
    }

    // Practice position. Extract real cards from the shuffled libraries after
    // opening hands; XMage owns all subsequent triggers, combat and results.
    private static void position(Game game) {
        for (Player p : game.getPlayers().values()) {
            p.setLife(5,game,null);
            int lands = 4, rats = 2;
            for (Card card : new ArrayList<>(p.getLibrary().getCards(game))) {
                if (lands>0 && card instanceof Swamp) lands--;
                else if (rats>0 && card instanceof RatColony) rats--;
                else continue;
                if (!card.putOntoBattlefield(game,Zone.LIBRARY,null,p.getId()))
                    throw new IllegalStateException("Could not place scenario permanent");
                if (lands==0 && rats==0) break;
            }
            if(lands!=0 || rats!=0) throw new IllegalStateException("Incomplete scenario");
        }
        game.applyEffects();
    }
    private static final class QuickCommander extends CommanderFreeForAll {
        QuickCommander() {super(MultiplayerAttackOption.MULTIPLE,RangeOfInfluence.ALL,new LondonMulligan(1),40,7);}
        @Override protected void init(UUID startingPlayer) {
            super.init(startingPlayer);
            position(this);
        }
    }
    private static final class QuickConstructed extends FreeForAll {
        QuickConstructed() {super(MultiplayerAttackOption.MULTIPLE,RangeOfInfluence.ALL,new LondonMulligan(1),20,7);}
        @Override protected void init(UUID startingPlayer) {
            super.init(startingPlayer);
            position(this);
        }
    }

    // Practice setup for priority mode: stack opening hands after shuffle,
    // keep starting life at 20, and place 2 Swamps and 1 Rat Colony per seat.
    private static void positionPriority(Game game) {
        for (Player p : game.getPlayers().values()) {
            int lands = 2, rats = 1;
            List<Card> cards = new ArrayList<>(p.getLibrary().getCards(game));
            // Pull from bottom so the stacked 8th-card Swamp on top stays intact.
            for (int i = cards.size() - 1; i >= 0; i--) {
                Card card = cards.get(i);
                if (lands > 0 && card instanceof Swamp) lands--;
                else if (rats > 0 && card instanceof RatColony) rats--;
                else continue;
                if (!card.putOntoBattlefield(game, Zone.LIBRARY, null, p.getId()))
                    throw new IllegalStateException("Could not place scenario permanent");
                if (lands == 0 && rats == 0) break;
            }
            if (lands != 0 || rats != 0) throw new IllegalStateException("Incomplete scenario");
        }
        game.applyEffects();
    }

    private static final class PriorityConstructed extends FreeForAll {
        private boolean stacked;
        PriorityConstructed() {super(MultiplayerAttackOption.MULTIPLE,RangeOfInfluence.ALL,new LondonMulligan(1),20,7);}
        @Override protected void sendStartMessage(Player startingPlayer, Player activePlayer) {
            super.sendStartMessage(startingPlayer, activePlayer);
            if (stacked) return;
            stacked = true;
            // Stacked in reverse so 7-card draw gets these 7 in order and 8th top card is Swamp.
            List<String> want = List.of(
                "Swamp", "Dark Ritual", "Dark Ritual", "Rat Colony",
                "Disfigure", "Surrakar Marauder", "Surrakar Marauder", "Swamp"
            );
            for (Player p : getPlayers().values()) {
                var lib = p.getLibrary();
                List<Card> picked = new ArrayList<>(want.size());
                Set<UUID> used = new HashSet<>();
                for (String name : want) {
                    Card match = null;
                    for (Card card : lib.getCards(this)) {
                        if (!used.contains(card.getId()) && name.equals(card.getName())) {
                            match = card;
                            break;
                        }
                    }
                    if (match == null) throw new IllegalStateException("Missing priority card: " + name);
                    used.add(match.getId());
                    picked.add(match);
                }
                for (Card card : picked) lib.remove(card.getId(), this);
                for (int i = picked.size() - 1; i >= 0; i--) lib.putOnTop(picked.get(i), this);
            }
        }
        @Override protected void init(UUID startingPlayer) {
            super.init(startingPlayer);
            positionPriority(this);
        }
    }

    static Deck priorityDeck(UUID id) {
        Deck d = new Deck();
        for (int i = 0; i < 24; i++) {
            d.getCards().add(new Swamp(id, new CardSetInfo("Swamp", "M10", "238", Rarity.LAND)));
            d.getCards().add(new RatColony(id, new CardSetInfo("Rat Colony", "DOM", "101", Rarity.COMMON)));
        }
        for (int i = 0; i < 4; i++) {
            d.getCards().add(new mage.cards.d.DarkRitual(id, new CardSetInfo("Dark Ritual", "MIR", "116", Rarity.COMMON)));
            d.getCards().add(new mage.cards.d.Disfigure(id, new CardSetInfo("Disfigure", "ZEN", "87", Rarity.COMMON)));
            d.getCards().add(new mage.cards.s.SurrakarMarauder(id, new CardSetInfo("Surrakar Marauder", "ZEN", "113", Rarity.COMMON)));
        }
        return d;
    }

    static Deck deck(UUID owner, boolean commander) {
        Deck d = new Deck();
        for (int n=0;n<(commander ? 99:60);n++) {
            d.getCards().add(n < (commander ? 40:24) ?
                new Swamp(owner, new CardSetInfo("Swamp","M10","238",Rarity.LAND)) :
                new RatColony(owner,new CardSetInfo("Rat Colony","DOM","101",Rarity.COMMON)));
        }
        if (commander) d.getSideboard().add(new SeizanPerverterOfTruth(owner,
            new CardSetInfo("Seizan, Perverter of Truth","CHK","143",Rarity.RARE)));
        return d;
    }

    public static Game create(Player[] players, String format, boolean quick) {
        if (players.length<2 || players.length>4) throw new IllegalArgumentException("Expected 2-4 seats");
        boolean priority=format.equals("priority");
        if (priority && players[1] instanceof TrainingBot bot) bot.respondOnce=true;
        tabletop=format.equals("tabletop");
        if(tabletop || priority) quick=false;
        boolean edh = switch(format) {
            case "commander" -> true;
            case "constructed","tabletop","priority" -> false;
            default -> throw new IllegalArgumentException("Unsupported format");
        };
        MatchOptions opts = new MatchOptions("Hearth", edh?"Commander Free For All":"Free For All",false);
        var match = edh ? new CommanderFreeForAllMatch(opts) : new FreeForAllMatch(opts);
        Game g;
        if (edh) {
            var game = quick ? new QuickCommander() : new CommanderFreeForAll(MultiplayerAttackOption.MULTIPLE,RangeOfInfluence.ALL,new LondonMulligan(1),40,7);
            game.setNumPlayers(players.length);
            g=game;
        } else {
            var game = priority ? new PriorityConstructed() : quick ? new QuickConstructed() : new FreeForAll(MultiplayerAttackOption.MULTIPLE,RangeOfInfluence.ALL,new LondonMulligan(1),20,7);
            game.setNumPlayers(players.length);
            g=game;
        }
        g.setGameOptions(new GameOptions());
        var decks=new LinkedHashMap<UUID,Deck>();
        for(Player p:players)decks.put(p.getId(),starter && edh ? starterDeck(p.getId(),decks.size()) : priority?priorityDeck(p.getId()):tabletop?nightDeck(p.getId()):deck(p.getId(),edh));
        for (Player p: players) {
            Deck d=decks.get(p.getId());
            DeckValidator validator = edh ? new Commander() : new Legacy();
            if (!validator.validate(d)) throw new IllegalArgumentException(validator.getErrorsListInfo());
            p.setMatchPlayer(new MatchPlayer(p,d,match));
            g.loadCards(d.getCards(),p.getId());
            g.loadCards(d.getSideboard(),p.getId());
            g.addPlayer(p,d);
        }
        if (quick || priority || (tabletop && players[1] instanceof TrainingBot)) g.setStartingPlayerId(players[0].getId());
        return g;
    }

    public static void main(String[] args) {
        Player[] bots = new Player[3];
        for (int i=0;i<3;i++) bots[i]=bot("Seat"+i);
        Game g=create(bots,args[0],args.length>1);
        g.start(null);
        System.out.println("turn="+g.getTurnNum()+" result="+g.getWinner());
        System.exit(g.getWinner().contains("Seat") ? 0:1);
    }
}
