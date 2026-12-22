
using System;
using System.Collections.Generic;
using System.Linq;
using WindBot.Game;
using WindBot.Game.AI;
using YGOSharp.OCGWrapper.Enums;
namespace WindBot.Game.AI.Decks {
 [Deck("StudioElfnote","AI_StudioElfnote","Normal")]
 public class StudioElfnoteExecutor : DefaultExecutor {
  public const int Regina=56651978, Lucina=13597785, Tinia=59581480, Fortuna=85976588, Power=12375297;
  public const int Welcome=64491754, Rhapsodia=24092792, Aristeia=50590801, Quatrain=58809685, Plea=90880453;
  public const int JunePride=5559570, Strelitzia=42302563;
  private readonly int[] core={Regina,Lucina,Tinia,Fortuna,Power,JunePride,Strelitzia};
  private bool Opposed() { return Duel.CurrentChain.Count>0 && Duel.LastChainPlayer==1; }
  private bool Own() { return Duel.Player==0; }
  private bool CenterEmpty() { return Bot.MonsterZone[2]==null; }
  private bool OwnCardEnabled() { return Card!=null && !Card.IsDisabled(); }
  private bool HasLiveTuner() { return Bot.MonsterZone.Any(c=>c!=null && c.IsFaceup() && c.IsTuner()); }
  private bool SpellcasterSix(ClientCard c) { return c!=null && c.IsFaceup() && !c.IsTuner()
      && c.Level==6 && c.HasRace(CardRace.SpellCaster); }
  private bool SixOnField() { return Bot.MonsterZone.Any(SpellcasterSix); }
  private bool CanRaiseToJune() {
   return OwnCardEnabled() && Card.Location==CardLocation.MonsterZone && SpellcasterSix(Bot.MonsterZone[2]) &&
     (Own() || Opposed()) && Bot.ExtraDeck.Any(c=>c.Id==0 || c.Id==JunePride);
  }
  private int ExtraPreference(int id) {
   if(id==JunePride)return 100;
   if(id==Strelitzia)return 90;
   if(id==84815190 || id==50954680)return 75;
   if(id==96633955 || id==60465049 || id==5041348 || id==82044279 || id==50091196)return 50;
   return 0;
  }
  private bool CoreEffect() {
   if(!OwnCardEnabled())return false;
   // The on-field tuner effect can change a level even without a valid payoff.
   // It is handled separately so we do not turn a legal level-7 line into a dead end.
   if(Card.Id==Power && Card.Location==CardLocation.MonsterZone)return false;
   if(Own())return true;
   return Opposed() || Card.Location==CardLocation.Grave || Card.Location==CardLocation.MonsterZone;
  }
  public StudioElfnoteExecutor(GameAI ai,Duel duel):base(ai,duel) {
   AddExecutor(ExecutorType.Activate,14558127,()=>Opposed() && DefaultAshBlossomAndJoyousSpring());
   AddExecutor(ExecutorType.Activate,23434538,()=>!Own() && DefaultMaxxC());
   AddExecutor(ExecutorType.Activate,10045474,()=>Opposed() && DefaultInfiniteImpermanence());
   AddExecutor(ExecutorType.Activate,97268402,()=>Opposed() && DefaultEffectVeiler());
   AddExecutor(ExecutorType.Activate,Aristeia,()=>Own() || Opposed());
   // The core only offers summons legal for the current board. Take the main
   // Synchro lines before costs that would send the materials away.
   AddExecutor(ExecutorType.Activate,Power,CanRaiseToJune);
   AddExecutor(ExecutorType.SpSummon,JunePride,Own);
   AddExecutor(ExecutorType.SpSummon,Strelitzia,Own);
   AddExecutor(ExecutorType.Summon,Regina,()=>Own() && CenterEmpty());
   AddExecutor(ExecutorType.Summon,Power,()=>Own() && SixOnField());
   foreach(int id in core) AddExecutor(ExecutorType.Activate,id,CoreEffect);
   foreach(int id in new[]{Welcome,Quatrain,Rhapsodia,Plea}) AddExecutor(ExecutorType.Activate,id,()=>Own() || (Opposed() && id==Rhapsodia));
   foreach(int id in new[]{Regina,Lucina,Tinia,Fortuna})
    AddExecutor(ExecutorType.SpSummon,id,()=>Own() && CenterEmpty());
   AddExecutor(ExecutorType.Summon,Tinia,()=>Own());
   AddExecutor(ExecutorType.Summon,Lucina,()=>Own());
   AddExecutor(ExecutorType.Summon,Fortuna,()=>Own());
   foreach(int id in new[]{84815190,50954680,96633955,5041348,60465049,82044279,50091196})
    AddExecutor(ExecutorType.SpSummon,id,()=>Own() &&
       !Bot.MonsterZone.Any(c=>c!=null && c.IsFaceup() && (c.Id==JunePride || c.Id==Strelitzia)));
   AddExecutor(ExecutorType.SpellSet,DefaultSpellSet);
   AddExecutor(ExecutorType.Repos,DefaultMonsterRepos);
  }
  public override int OnSelectPlace(long cardId,int player,CardLocation loc,int available) {
   if(player==0 && loc==CardLocation.MonsterZone && core.Contains((int)cardId) && (available&4)!=0)return 4;
   return base.OnSelectPlace(cardId,player,loc,available);
  }
  private int Priority(ClientCard c, bool summoning) {
   if(c.Id==Power && !HasLiveTuner() &&
      (SixOnField() || (!summoning && Bot.Hand.Any(x=>core.Contains(x.Id) && (x.Level==6 || (x.Level==0 && x.Data!=null && x.Data.Level==6))))) &&
      (summoning || !Bot.Hand.Any(x=>x.Id==Power)))return 30;
   if(c.Id==Regina)return Bot.Hand.Any(x=>x.Id==Regina)?4:12;
   if(c.Id==Tinia)return 10;
   if(c.Id==Lucina)return 9;
   if(c.Id==Fortuna)return 7;
   if(c.Id==Power)return 6;
   return 0;
  }
  public override IList<ClientCard> OnSelectCard(IList<ClientCard> cards,int min,int max,long hint,bool cancelable) {
   if(!AI.HaveSelectedCards() && (hint==HintMsg.AddToHand || hint==HintMsg.SpSummon)) {
    if(hint==HintMsg.SpSummon && min==1) {
     var extra=cards.Where(c=>c.Controller==0 && c.Location==CardLocation.Extra && ExtraPreference(c.Id)>0)
            .OrderByDescending(c=>ExtraPreference(c.Id)).FirstOrDefault();
     if(extra!=null)return new[]{extra};
    }
    bool summoning=hint==HintMsg.SpSummon;
    var ranked=cards.Where(c=>c.Controller==0 && Priority(c,summoning)>0)
        .OrderByDescending(c=>Priority(c,summoning)).ToList();
    if(ranked.Count>=min && ranked.Count>0)return ranked.Take(Math.Min(max,Math.Max(1,min))).ToList();
   }
   if(!AI.HaveSelectedCards() && hint==HintMsg.ToGrave && min==1 && max==1 &&
      cards.Count>1 && cards.All(c=>c.Controller==0 &&
            (c.Location==CardLocation.Hand || c.Location==CardLocation.MonsterZone || c.Location==CardLocation.SpellZone))) {
    // Preserve the only tuner and the central level-6 body when paying a cost.
    var cost=cards.OrderBy(c=>c.Id==Power && !HasLiveTuner()?100:
         c.Location==CardLocation.MonsterZone && SpellcasterSix(c) && c.Sequence==2?90:
         c.Location==CardLocation.MonsterZone?55:
         c.Id==Regina && Bot.Hand.Count(z=>z.Id==Regina)==1?45:
         c.Id==Welcome || c.Id==Plea?40:c.Id==Quatrain?10:20).First();
    return new[]{cost};
   }
   return base.OnSelectCard(cards,min,max,hint,cancelable);
  }
 }
}
