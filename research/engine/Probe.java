import mage.game.*;
import mage.game.mulligan.LondonMulligan;
import mage.player.ai.ComputerPlayer;
import mage.cards.decks.Deck;
import mage.cards.basiclands.Forest;
import mage.cards.CardSetInfo;
import mage.constants.*;
import java.util.*;
import java.net.*;
import java.io.*;
public class Probe extends ComputerPlayer {
    static Set<UUID> hands = new HashSet<>();
    void reconnect(Game game, mage.view.GameView before) {
        try (var server = new ServerSocket(0,1,InetAddress.getLoopbackAddress())) {
            for(int attempt=0;attempt<2;attempt++) {
                try(var client = new Socket(server.getInetAddress(),server.getLocalPort());
                    var peer = server.accept()) {
                    peer.setSoTimeout(1000);
                    var now = new mage.view.GameView(game.getState(),game,getId(),null);
                    if(!now.getMyHand().keySet().equals(before.getMyHand().keySet())) throw new AssertionError();
                    new DataOutputStream(peer.getOutputStream()).writeUTF("keep? "+now.getMyHand().size());
                    if(!new DataInputStream(client.getInputStream()).readUTF().equals("keep? 7")) throw new AssertionError();
                    if(attempt==0) client.shutdownOutput();
                    else client.getOutputStream().write(1);
                    if(peer.getInputStream().read()!=(attempt==0?-1:1)) throw new AssertionError();
                }
            }
            System.out.println("pending keep reissued after EOF");
        } catch(IOException ex) { throw new AssertionError(ex); }
    }
    Probe(String name) { super(name, RangeOfInfluence.ALL); }
    public boolean chooseMulligan(Game game) {
        if (getHand().size()!=7 || !Collections.disjoint(hands, getHand())) throw new AssertionError();
        var view = new mage.view.GameView(game.getState(),game,getId(),null);
        if (!view.getMyHand().keySet().equals(getHand()) || !view.getOpponentHands().isEmpty()) throw new AssertionError();
        if (hands.isEmpty()) reconnect(game,view);
        hands.addAll(getHand());
        System.out.println(getName()+" private hand size "+getHand().size()+" keep");
        return false;
    }
    public static void main(String[] args) {
        var match = new FreeForAllMatch(new mage.game.match.MatchOptions("probe","Free For All", false));
        var g = new FreeForAll(MultiplayerAttackOption.MULTIPLE, RangeOfInfluence.ALL,new LondonMulligan(1),20,7);
        g.setNumPlayers(3);
        g.setGameOptions(new GameOptions());
        for (int i=0;i<3;i++) {
            var p = new Probe("Seat"+i);
            var d = new Deck();
            for(int n=0;n<15+3*i;n++) d.getCards().add(new Forest(p.getId(),new CardSetInfo("Forest","M10","246",Rarity.LAND)));
            p.setMatchPlayer(new mage.game.match.MatchPlayer(p,d,match));
            g.loadCards(d.getCards(),p.getId());
            g.addPlayer(p,d);
            System.out.println("lib="+p.getLibrary().size());
        }
        g.start(null);
        System.out.println("winner="+g.getWinner());
        if (hands.size()!=21 || !g.getWinner().contains("Seat2")) throw new AssertionError();
        System.exit(0);
    }
}
