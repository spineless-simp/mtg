import java.util.*;
import mage.cards.*;
import mage.cards.basiclands.*;
import mage.cards.decks.Deck;
import mage.cards.r.RograkhSonOfRohgahh;
import mage.cards.k.KedissEmberclawFamiliar;
import mage.cards.b.BlackLotus;
import mage.cards.l.LightningBolt;
import mage.constants.*;
import mage.game.*;
import mage.game.events.*;
import mage.game.mulligan.LondonMulligan;
import mage.game.permanent.*;
import mage.player.ai.ComputerPlayer;
import mage.watchers.common.*;

public class CommanderAudit extends CommanderFreeForAll {
    CommanderAudit(){
        super(MultiplayerAttackOption.MULTIPLE, RangeOfInfluence.ALL, new LondonMulligan(1),40,7);
        setNumPlayers(3);
        setGameOptions(new GameOptions());
    }
    static CardSetInfo info(String n,String set,String num,Rarity r){ return new CardSetInfo(n,set,num,r); }
    static Card first(UUID id){ return new RograkhSonOfRohgahh(id,info("Rograkh, Son of Rohgahh","CMR","197",Rarity.UNCOMMON)); }
    static Card second(UUID id){ return new KedissEmberclawFamiliar(id,info("Kediss, Emberclaw Familiar","CMR","188",Rarity.UNCOMMON)); }
    static Deck deck(UUID owner,int lands,Card... extras){
        var d=new Deck();
        d.getSideboard().add(first(owner));
        d.getSideboard().add(second(owner));
        for(int i=0;i<lands;i++) d.getCards().add(new Mountain(owner,info("Mountain","M10","242",Rarity.LAND)));
        Collections.addAll(d.getCards(),extras);
        return d;
    }
    static void validate(Deck d,String label,boolean expected){
        var validator=new mage.deck.Commander();
        if(validator.validate(d)!=expected) throw new AssertionError(label+" "+validator.getErrorsListInfo());
        System.out.println("PASS "+label+" accepted="+expected);
    }
    static void decks(){
        var id=UUID.randomUUID();
        validate(deck(id,98),"partners + 98 basics",true);
        validate(deck(id,97),"too few",false);
        validate(deck(id,99),"too many",false);
        validate(deck(id,97,new Forest(id,info("Forest","M10","246",Rarity.LAND))),"off-color basic",false);
        var bolt=info("Lightning Bolt","M10","146",Rarity.COMMON);
        validate(deck(id,96,new LightningBolt(id,bolt),new LightningBolt(id,bolt)),"duplicate spell",false);
        validate(deck(id,97,new BlackLotus(id,info("Black Lotus","LEA","232",Rarity.RARE))),"banned Black Lotus",false);
    }
    void castEvent(Card c,Zone zone){
        var event=new GameEvent(GameEvent.EventType.SPELL_CAST,c.getId(),c.getSpellAbility(),c.getOwnerId());
        event.setZone(zone);
        getState().getWatcher(CommanderPlaysCountWatcher.class).watch(event,this);
    }
    int tax(Card c){
        var ability=c.getSpellAbility().copy();
        int base=ability.getManaCostsToPay().manaValue();
        c.commanderCost(this,null,ability);
        return ability.getManaCostsToPay().manaValue()-base;
    }
    static int decisions;
    static boolean returnToCommand;
    void scenario(){
        var match=new CommanderFreeForAllMatch(new mage.game.match.MatchOptions("audit","Commander Free For All",false));
        var players=new ArrayList<ComputerPlayer>();
        for(int i=0;i<3;i++){
            var p=new ComputerPlayer("Seat"+i,RangeOfInfluence.ALL){
                int mulligans;
                @Override public boolean chooseMulligan(Game g){return mulligans++==0;}
                @Override public boolean chooseUse(Outcome out, String question, mage.abilities.Ability source, Game game) {
                    if(question.toLowerCase(Locale.ROOT).contains("command zone")){
                        decisions++;
                        return returnToCommand;
                    }
                    return super.chooseUse(out,question,source,game);
                }
            };
            var d=deck(p.getId(),98);
            p.setMatchPlayer(new mage.game.match.MatchPlayer(p,d,match));
            loadCards(d.getCards(),p.getId());
            loadCards(d.getSideboard(),p.getId());
            addPlayer(p,d);
            players.add(p);
        }
        var a=players.get(0);var b=players.get(1);var c=players.get(2);
        init(null);
        getState().setActivePlayerId(a.getId());
        getState().setPriorityPlayerId(a.getId());
        for(var player:players){
            assert player.getLife()==40 && player.getHand().size()==7;
            assert player.getCommandersIds().size()==2;
            for(var id:player.getCommandersIds())assert getState().getZone(id)==Zone.COMMAND;
        }
        System.out.println("PASS three-seat opening, 40 life, seven cards after free mulligan, two partners per command zone");
        var iter=a.getCommandersIds().iterator();
        var f=getCard(iter.next());var s=getCard(iter.next());
        for(var card:List.of(f,s)){
            assert card.putOntoBattlefield(this, Zone.COMMAND, null, a.getId());
        }
        returnToCommand=true;
        getPermanent(s.getId()).moveToZone(Zone.HAND,null,this,false);
        assert decisions==1 && getState().getZone(s.getId())==Zone.COMMAND;
        assert s.putOntoBattlefield(this, Zone.COMMAND, null, a.getId());
        returnToCommand=false;
        getPermanent(s.getId()).moveToZone(Zone.HAND,null,this,false);
        assert decisions==2 && getState().getZone(s.getId())==Zone.HAND;
        assert s.putOntoBattlefield(this, Zone.HAND, null, a.getId());
        System.out.println("PASS accepted and declined hand replacement");
        assert tax(f)==0 && tax(s)==0;
        castEvent(f,Zone.COMMAND);
        assert tax(f)==2 && tax(s)==0;
        castEvent(f,Zone.COMMAND);castEvent(s,Zone.HAND);
        assert tax(f)==4 && tax(s)==0;
        castEvent(s,Zone.COMMAND);
        assert tax(f)==4 && tax(s)==2;
        System.out.println("PASS independent 0/2/4 taxes and hand cast excluded");
        var left=getState().getWatcher(CommanderInfoWatcher.class,f.getId()).getDamageToPlayer();
        var right=getState().getWatcher(CommanderInfoWatcher.class,s.getId()).getDamageToPlayer();
        assert b.damage(20,f.getId(),null,this,true,true)==20;
        assert b.damage(7,s.getId(),null,this,true,true)==7;
        assert b.damage(9,f.getId(),null,this,false,true)==9;
        assert c.damage(3,f.getId(),null,this,true,true)==3;
        assert left.equals(Map.of(b.getId(),20,c.getId(),3)) && right.equals(Map.of(b.getId(),7));
        System.out.println("PASS per-partner and per-opponent combat damage, noncombat excluded");
        checkStateBasedActions();
        assert !b.hasLost();
        assert getPermanent(f.getId()).changeControllerId(c.getId(), this, null);
        assert getPermanent(f.getId()).getControllerId().equals(c.getId());
        assert b.damage(1,f.getId(),null,this,true,true)==1;
        assert left.get(b.getId())==21;
        checkStateBasedActions();
        assert b.hasLost() && !a.hasLost() && !c.hasLost();
        System.out.println("PASS controller change and 21 damage eliminates only target");
    }
    public static void main(String[] args){
        decks();
        new CommanderAudit().scenario();
    }
}
