
using System;
using System.Linq;
using WindBot.Game;
using WindBot.Game.AI;
using YGOSharp.OCGWrapper.Enums;
namespace WindBot.Game.AI.Decks {
 [Deck("StudioCyberDragon","AI_CyberDragon","Normal")]
 public sealed class StudioCyberDragonExecutor : CyberDragonExecutor {
  private const int Cyber=70095154, Drei=59281922, Core=23893227, Proto=26439287;
  private const int Nova=58069384, Infinity=10443957;
  public StudioCyberDragonExecutor(GameAI ai,Duel duel):base(ai,duel) {
   // Always let the core enumerate and validate the summon and its materials.
   Executors.Insert(0,new CardExecutor(ExecutorType.SpSummon,Cyber,()=>Own() && Card.Location==CardLocation.Hand && Bot.HasInHand(Drei)));
   Executors.Insert(0,new CardExecutor(ExecutorType.Summon,Drei,()=>Own() && HasCyberBody()));
   Executors.Insert(0,new CardExecutor(ExecutorType.SpSummon,Nova,()=>Own() && !Bot.HasInMonstersZone(Infinity)));
   Executors.Insert(0,new CardExecutor(ExecutorType.SpSummon,Infinity,Own));
   Executors.Insert(0,new CardExecutor(ExecutorType.Activate,Infinity,UseInfinity));
  }
  private bool Own() { return Duel.Player==0; }
  private bool HasCyberBody() {
   return Bot.MonsterZone.Any(c=>c!=null && c.IsFaceup() &&
      (c.Id==Cyber || (!c.IsDisabled() && c.IsCode(Drei,Core,Proto))));
  }
  private bool UseInfinity() {
   if(Card==null || Card.Location!=CardLocation.MonsterZone || Card.IsDisabled())return false;
   if(Duel.CurrentChain.Count>0) // Negate an opposing activation, never our own.
    return Duel.LastChainPlayer==1 && Card.Overlays.Count>0;
   if(!Own())return false;
   var target=Enemy.MonsterZone.Where(c=>c!=null && c.IsFaceup() && c.IsAttack()
             && !c.HasType(CardType.Token) && !c.IsShouldNotBeTarget())
             .OrderByDescending(c=>c.Attack).FirstOrDefault();
   if(target==null)return false;
   AI.SelectCard(target);
   return true;
  }
 }
}
