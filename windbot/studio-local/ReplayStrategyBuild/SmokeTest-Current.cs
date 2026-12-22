using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using WindBot;
using WindBot.Game;
using WindBot.Game.AI;
using YGOSharp.OCGWrapper;
using YGOSharp.OCGWrapper.Enums;
class SmokeTest {
  static ClientCard Card(int id, int owner, CardLocation zone) { return new ClientCard(id, zone, 0, (int)CardPosition.FaceUpAttack, owner); }
  static void Check(bool condition, string label) { if (!condition) throw new Exception(label); Console.WriteLine("PASS " + label); }
  static void Main() {
    var root = Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"..\..\..\..\執行環境"));
    var src = AppDomain.CurrentDomain.BaseDirectory;
    Program.AssetPath = src;
    NamedCardsManager.LoadDatabase(Path.Combine(root, @"expansions\cards.cdb"));
    DecksManager.Init();
    Duel duel = new Duel(); duel.Fields[0].Init(40, 0); duel.Fields[1].Init(40, 0);
    var ai = new GameAI(duel, "default", (msg, flag) => {}, (msg, level) => {}, () => {}, Path.Combine(root,"WindBot"));
    ai.Executor = DecksManager.Instantiate(ai, duel, "StudioLucky");
    Check(ai.Executor.GetType().Name == "StudioLuckyExecutor", "installed SDK discovers custom executor");
    var main = new MainPhase { CanEndPhase = true };
    foreach(var id in new[]{14558127,14558128,23434538,94145021,97268402,59438930,73642296,27204311,42141493})
      main.SummonableCards.Add(Card(id,0,CardLocation.Hand));
    Check(ai.OnSelectIdleCmd(main).Action == MainPhaseAction.MainAction.ToEndPhase, "protected hand traps are held with no starter");
    var starter = Card(89631139,0,CardLocation.Hand);
    starter.ActionIndex[0] = 27;
    main.SummonableCards.Add(starter);
    duel.MainPhase=main; var choice = ai.OnSelectIdleCmd(main);
    Check(choice.Action == MainPhaseAction.MainAction.Summon && choice.Index == 27, "normal summon still works; skip protected cards listed first");
    var madLove = Card(29280200,0,CardLocation.Hand); madLove.ActionIndex[0]=28;
    main.SummonableCards.Add(madLove);
    var upgraded=ai.OnSelectIdleCmd(main);
    Check(upgraded.Action == MainPhaseAction.MainAction.Summon && upgraded.Index==28,"summon-triggered search takes priority over a vanilla summon");
    var search=new List<ClientCard>{Card(89631139,0,CardLocation.Deck),Card(29302858,0,CardLocation.Deck)};
    duel.Fields[0].Hand.Add(madLove);
    var found=ai.Executor.OnSelectCard(search,1,1,HintMsg.AddToHand,false);
    Check(found[0].IsCode(29302858),"search prefers own series and a summon-triggered starter");
    foreach (var id in new[]{14558127,14558128,73642296,59438930,97268402,97268404,10045474}) {
      var card = Card(id,0,CardLocation.Hand);
      var own = Card(89631139,0,CardLocation.MonsterZone);
      var enemy = Card(89631139,1,CardLocation.MonsterZone);
      duel.CurrentChain.Clear(); duel.CurrentChain.Add(own); duel.LastChainPlayer = 0;
      Check(ai.OnSelectChain(new[]{card}, new long[]{0}, false) == -1, id+" declines own chain");
      duel.CurrentChain.Clear(); duel.CurrentChain.Add(enemy); duel.LastChainPlayer = 1;
      Check(ai.OnSelectChain(new[]{card}, new long[]{0}, false) == 0, id+" can respond to enemy chain");
      duel.CurrentChain.Clear(); duel.LastChainPlayer = -1;
      Check(ai.OnSelectChain(new[]{card}, new long[]{0}, false) == -1, id+" does not use interrupt without a chain");
    }
    duel.CurrentChain.Clear(); duel.LastChainPlayer = -1;
    duel.Player = 1;
    var nibiru = Card(27204311,0,CardLocation.Hand);
    duel.Fields[0].MonsterZone[0] = Card(89631139,0,CardLocation.MonsterZone);
    Check(ai.OnSelectChain(new[]{nibiru}, new long[]{0}, false) == -1, "Nibiru does not clear a stronger friendly board");
    duel.Fields[1].MonsterZone[0] = Card(89631139,1,CardLocation.MonsterZone);
    duel.Fields[1].MonsterZone[1] = Card(89631139,1,CardLocation.MonsterZone);
    Check(ai.OnSelectChain(new[]{nibiru}, new long[]{0}, false) == 0, "Nibiru available with more enemy monsters");
    duel.Player = 0;
    Check(ai.OnSelectChain(new[]{Card(23434538,0,CardLocation.Hand)}, new long[]{0}, false) == -1, "Maxx C not used on own turn");
    duel.Player = 1;
    Check(ai.OnSelectChain(new[]{Card(23434538,0,CardLocation.Hand)}, new long[]{0}, false) == 0, "Maxx C still available on opponents turn");
  }
}

