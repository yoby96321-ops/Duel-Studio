using System;
using YGOSharp.OCGWrapper.Enums;
using System.Collections.Generic;
using System.Linq;
using WindBot;
using WindBot.Game;
using WindBot.Game.AI;

namespace WindBot.Game.AI.Decks
{
    [Deck("StudioLucky", "AI_Test", "Test")]
    public class StudioLuckyExecutor : DefaultExecutor
    {
        public StudioLuckyExecutor(GameAI ai, Duel duel)
            : base(ai, duel)
        {



            AddExecutor(ExecutorType.SpellSet, DefaultSpellSet);
            AddExecutor(ExecutorType.Repos, DefaultMonsterRepos);

            AddExecutor(ExecutorType.Activate, _CardId.MysticalSpaceTyphoon, DefaultMysticalSpaceTyphoon);
            AddExecutor(ExecutorType.Activate, _CardId.CosmicCyclone, DefaultCosmicCyclone);
            AddExecutor(ExecutorType.Activate, _CardId.GalaxyCyclone, DefaultGalaxyCyclone);
            AddExecutor(ExecutorType.Activate, _CardId.BookOfMoon, DefaultBookOfMoon);
            AddExecutor(ExecutorType.Activate, _CardId.CompulsoryEvacuationDevice, DefaultCompulsoryEvacuationDevice);
            AddExecutor(ExecutorType.Activate, _CardId.CallOfTheHaunted, DefaultCallOfTheHaunted);
            AddExecutor(ExecutorType.Activate, _CardId.Scapegoat, DefaultScapegoat);
            AddExecutor(ExecutorType.Activate, _CardId.MaxxC, DefaultMaxxC);
            AddExecutor(ExecutorType.Activate, _CardId.AshBlossom, () => EnemyChain() && DefaultAshBlossomAndJoyousSpring());
            AddExecutor(ExecutorType.Activate, _CardId.GhostOgreAndSnowRabbit, () => EnemyChain() && DefaultGhostOgreAndSnowRabbit());
            AddExecutor(ExecutorType.Activate, _CardId.GhostBelle, () => EnemyChain() && DefaultGhostBelleAndHauntedMansion());
            AddExecutor(ExecutorType.Activate, _CardId.EffectVeiler, CanNegateEnemyMonster);
            AddExecutor(ExecutorType.Activate, _CardId.CalledByTheGrave, DefaultCalledByTheGrave);
            AddExecutor(ExecutorType.Activate, _CardId.InfiniteImpermanence, CanNegateEnemyMonster);
            AddExecutor(ExecutorType.Activate, _CardId.BreakthroughSkill, CanNegateEnemyMonster);
            AddExecutor(ExecutorType.Activate, _CardId.SolemnJudgment, DefaultSolemnJudgment);
            AddExecutor(ExecutorType.Activate, _CardId.SolemnWarning, DefaultSolemnWarning);
            AddExecutor(ExecutorType.Activate, _CardId.SolemnStrike, DefaultSolemnStrike);
            AddExecutor(ExecutorType.Activate, _CardId.TorrentialTribute, DefaultTorrentialTribute);
            AddExecutor(ExecutorType.Activate, _CardId.HeavyStorm, DefaultHeavyStorm);
            AddExecutor(ExecutorType.Activate, _CardId.HarpiesFeatherDuster, DefaultHarpiesFeatherDusterFirst);
            AddExecutor(ExecutorType.Activate, _CardId.HammerShot, DefaultHammerShot);
            AddExecutor(ExecutorType.Activate, _CardId.DarkHole, DefaultDarkHole);
            AddExecutor(ExecutorType.Activate, _CardId.Raigeki, DefaultRaigeki);
            AddExecutor(ExecutorType.Activate, _CardId.SmashingGround, DefaultSmashingGround);
            AddExecutor(ExecutorType.Activate, _CardId.PotOfDesires, DefaultPotOfDesires);
            AddExecutor(ExecutorType.Activate, _CardId.AllureofDarkness, DefaultAllureofDarkness);
            AddExecutor(ExecutorType.Activate, _CardId.DimensionalBarrier, DefaultDimensionalBarrier);
            AddExecutor(ExecutorType.Activate, _CardId.InterruptedKaijuSlumber, DefaultInterruptedKaijuSlumber);

            AddExecutor(ExecutorType.SpSummon, _CardId.JizukirutheStarDestroyingKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.GadarlatheMysteryDustKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.GamecieltheSeaTurtleKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.RadiantheMultidimensionalKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.KumongoustheStickyStringKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.ThunderKingtheLightningstrikeKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.DogorantheMadFlameKaiju, DefaultKaijuSpsummon);
            AddExecutor(ExecutorType.SpSummon, _CardId.SuperAntiKaijuWarMachineMechaDogoran, DefaultKaijuSpsummon);

            AddExecutor(ExecutorType.SpSummon, _CardId.EvilswarmExcitonKnight, DefaultEvilswarmExcitonKnightSummon);
            AddExecutor(ExecutorType.Activate, _CardId.EvilswarmExcitonKnight, DefaultEvilswarmExcitonKnightEffect);

            AddExecutor(ExecutorType.Summon, _CardId.SandaionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.GabrionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.MichionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.ZaphionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.HailonTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.RaphionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.SadionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.MetaionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.KamionTheTimelord, DefaultTimelordSummon);
            AddExecutor(ExecutorType.Summon, _CardId.LazionTheTimelord, DefaultTimelordSummon);

            AddExecutor(ExecutorType.Summon, _CardId.LeftArmofTheForbiddenOne, JustDontIt);
            AddExecutor(ExecutorType.Summon, _CardId.RightLegofTheForbiddenOne, JustDontIt);
            AddExecutor(ExecutorType.Summon, _CardId.LeftLegofTheForbiddenOne, JustDontIt);
            AddExecutor(ExecutorType.Summon, _CardId.RightArmofTheForbiddenOne, JustDontIt);
            AddExecutor(ExecutorType.Summon, _CardId.ExodiaTheForbiddenOne, JustDontIt);
            AddExecutor(ExecutorType.Activate, 94145021, OpponentsTurn);
            AddExecutor(ExecutorType.Activate, 42141493, OpponentsTurn);
            AddExecutor(ExecutorType.Activate, 87126721, OpponentsTurn);
            AddExecutor(ExecutorType.Activate, 84192580, OpponentsTurn);
            AddExecutor(ExecutorType.Activate, 27204311, CanUseNibiru);
            AddExecutor(ExecutorType.Activate, 27204313, CanUseNibiru);
            AddExecutor(ExecutorType.Activate, 14558128, () => EnemyChain() && DefaultAshBlossomAndJoyousSpring());
            AddExecutor(ExecutorType.Activate, 59438931, () => EnemyChain() && DefaultGhostOgreAndSnowRabbit());
            AddExecutor(ExecutorType.Activate, 73642297, () => EnemyChain() && DefaultGhostBelleAndHauntedMansion());
            AddExecutor(ExecutorType.Activate, 94145022, OpponentsTurn);
            AddExecutor(ExecutorType.Activate, 97268403, CanNegateEnemyMonster);
            AddExecutor(ExecutorType.Activate, 97268404, CanNegateEnemyMonster);
            // Preserve the refusal of card-specific activation and summoning rules.
            AddExecutor(ExecutorType.SpSummon, ImFeelingUnlucky);
            AddExecutor(ExecutorType.Activate, ImFeelingUnlucky);
            AddExecutor(ExecutorType.SummonOrSet, ImFeelingLazy);
        }

        private List<long> HintMsgForEnemy = new List<long>
        {
            HintMsg.Release, HintMsg.Destroy, HintMsg.Remove, HintMsg.ToGrave, HintMsg.ReturnToHand, HintMsg.ToDeck,
            HintMsg.FusionMaterial, HintMsg.SynchroMaterial, HintMsg.XyzMaterial, HintMsg.LinkMaterial
        };

        private List<long> HintMsgForDeck = new List<long>
        {
            HintMsg.SpSummon, HintMsg.ToGrave, HintMsg.Remove, HintMsg.AddToHand, HintMsg.FusionMaterial
        };

        private List<long> HintMsgForSelf = new List<long>
        {
            HintMsg.Equip
        };

        private List<long> HintMsgForMaterial = new List<long>
        {
            HintMsg.FusionMaterial, HintMsg.SynchroMaterial, HintMsg.XyzMaterial, HintMsg.LinkMaterial, HintMsg.Release
        };

        private List<long> HintMsgForMaxSelect = new List<long>
        {
            HintMsg.SpSummon, HintMsg.ToGrave, HintMsg.AddToHand, HintMsg.FusionMaterial, HintMsg.Destroy
        };

        public override IList<ClientCard> OnSelectCard(IList<ClientCard> _cards, int min, int max, long hint, bool cancelable)
        {
            if (Duel.Phase == DuelPhase.BattleStart)
                return null;
            if (AI.HaveSelectedCards())
                return null;

            IList<ClientCard> selected = new List<ClientCard>();
            IList<ClientCard> cards = new List<ClientCard>(_cards);
            if (max > cards.Count)
                max = cards.Count;

            if (HintMsgForEnemy.Contains(hint))
            {
                IList<ClientCard> enemyCards = cards.Where(card => card.Controller == 1).ToList();

                // select enemy's card first
                while (enemyCards.Count > 0 && selected.Count < max)
                {
                    ClientCard card = enemyCards[Rand.Next(enemyCards.Count)];
                    selected.Add(card);
                    enemyCards.Remove(card);
                    cards.Remove(card);
                }
            }

            if (HintMsgForDeck.Contains(hint))
            {
                IList<ClientCard> deckCards = cards.Where(card => card.Location == CardLocation.Deck).ToList();

                // select deck's card first
                while (deckCards.Count > 0 && selected.Count < max)
                {
                    ClientCard card = hint == HintMsg.AddToHand ? BestSearch(deckCards) : deckCards[Rand.Next(deckCards.Count)];
                    selected.Add(card);
                    deckCards.Remove(card);
                    cards.Remove(card);
                }
            }

            if (HintMsgForSelf.Contains(hint))
            {
                IList<ClientCard> botCards = cards.Where(card => card.Controller == 0).ToList();

                // select bot's card first
                while (botCards.Count > 0 && selected.Count < max)
                {
                    ClientCard card = botCards[Rand.Next(botCards.Count)];
                    selected.Add(card);
                    botCards.Remove(card);
                    cards.Remove(card);
                }
            }

            if (HintMsgForMaterial.Contains(hint))
            {
                IList<ClientCard> materials = cards.OrderBy(card => card.Attack).ToList();

                // select low attack first
                while (materials.Count > 0 && selected.Count < min)
                {
                    ClientCard card = materials[0];
                    selected.Add(card);
                    materials.Remove(card);
                    cards.Remove(card);
                }
            }

            // select random cards
            while (selected.Count < min)
            {
                ClientCard card = cards[Rand.Next(cards.Count)];
                selected.Add(card);
                cards.Remove(card);
            }

            if (HintMsgForMaxSelect.Contains(hint))
            {
                // select max cards
                while (selected.Count < max)
                {
                    ClientCard card = cards[Rand.Next(cards.Count)];
                    selected.Add(card);
                    cards.Remove(card);
                }
            }

            return selected;
        }

        public override int OnSelectOption(IList<long> options)
        {
            return Rand.Next(options.Count);
        }

        public override CardPosition OnSelectPosition(int cardId, IList<CardPosition> positions)
        {
            YGOSharp.OCGWrapper.NamedCard cardData = YGOSharp.OCGWrapper.NamedCard.Get(cardId);
            if (cardData != null)
            {
                if (cardData.Attack < 0)
                    return CardPosition.FaceUpAttack;
                if (cardData.Attack <= 1000)
                    return CardPosition.FaceUpDefence;
            }
            return 0;
        }

        private static readonly HashSet<int> KeepInHand = new HashSet<int>
        {
            14558127, 23434538, 94145021, 59438930, 73642296, 97268402,
            27204311, 62015408, 38814750, 52038441, 34267821,
            25137581, 42141493, 87126721, 84192580, 60643553
        };
        private static bool IsHandTrap(ClientCard card)
        {
            return KeepInHand.Contains(card.Id) || KeepInHand.Contains(card.Alias);
        }
        private bool EnemyChain()
        {
            ClientCard link = Util.GetLastChainCard();
            return link != null && Duel.LastChainPlayer == 1 && !link.IsDisabled();
        }
        private bool OpponentsTurn()
        {
            return Duel.Player == 1 && Duel.LastChainPlayer != 0 && !Card.IsDisabled();
        }
        private bool CanUseNibiru()
        {
            return OpponentsTurn()
                && Enemy.MonsterZone.Count(c => c != null && !c.IsFacedown())
                  > Bot.MonsterZone.Count(c => c != null && !c.IsFacedown());
        }
        private bool CanNegateEnemyMonster()
        {
            if (!EnemyChain() || Card.IsDisabled()) return false;
            ClientCard link = Util.GetLastChainCard();
            if (link.Controller != 1 || link.Location != CardLocation.MonsterZone || link.IsFacedown() || link.IsShouldNotBeTarget())
                return false;
            if (Card.IsCode(10045474, 78474168) && link.IsShouldNotBeSpellTrapTarget())
                return false;
            AI.SelectCard(link);
            return true;
        }
        private bool ImFeelingUnlucky()
        {
            if (Executors.Any(exec => exec.Type == Type && exec.CardId > 0 && (exec.CardId == Card.Id || exec.CardId == Card.Alias))) return false;
            if (Type == ExecutorType.Activate)
            {
                if (Card.IsDisabled()) return false;
                if (IsHandTrap(Card) && Card.Location == CardLocation.Hand) return false;
                if (Card.IsCode(65681983)) return false; // Crossout needs a specific declaration.
            }
            return DefaultDontChainMyself();
        }

        private static bool CanStartFromNormal(ClientCard card)
        {
            var text=card.Data==null?null:card.Data.Description;
            if (String.IsNullOrEmpty(text)) return false;
            // Restrict the match to the very clause triggered by the summon.
            var clauses=text.Split(new[]{'\r','\n','.'}, StringSplitOptions.RemoveEmptyEntries);
            return clauses.Any(clause =>
                (clause.IndexOf("If this card is Normal Summoned",StringComparison.OrdinalIgnoreCase)>=0
                 || clause.IndexOf("If this card is Normal or Special Summoned",StringComparison.OrdinalIgnoreCase)>=0
                 || clause.IndexOf("When this card is Normal Summoned",StringComparison.OrdinalIgnoreCase)>=0)
                && (clause.IndexOf("from your Deck",StringComparison.OrdinalIgnoreCase)>=0)
                && (clause.IndexOf("Special Summon",StringComparison.OrdinalIgnoreCase)>=0
                    || clause.IndexOf("add ",StringComparison.OrdinalIgnoreCase)>=0));
        }
        private static bool SharesSeries(ClientCard a,ClientCard b)
        {
            if(a==null || b==null || a.Data==null || b.Data==null) return false;
            ulong ac=(ulong)a.Data.Setcode, bc=(ulong)b.Data.Setcode;
            for(;ac!=0;ac>>=16) {
                var code=ac & 0xfffUL;
                if(code==0) continue;
                for(ulong x=bc;x!=0;x>>=16) if((x & 0xfffUL)==code) return true;
            }
            return false;
        }
        private ClientCard BestSearch(IList<ClientCard> options)
        {
            var known=Bot.MonsterZone.Concat(Bot.SpellZone).Concat(Bot.Hand).Where(c=>c!=null).ToList();
            var chain=Util.GetLastChainCard();
            if(chain!=null && Duel.LastChainPlayer==0) known.Add(chain);
            int best=-1;
            var top=new List<ClientCard>();
            foreach(var card in options) {
                int score=(CanStartFromNormal(card)?2:0)
                    + (known.Any(c=>SharesSeries(c,card))?3:0)
                    + (Bot.Hand.Any(c=>c!=null && c.IsCode(card.Id))?0:1);
                if(score>best) { best=score; top.Clear(); }
                if(score==best) top.Add(card);
            }
            return top[Rand.Next(top.Count)];
        }
        private bool ImFeelingLazy()
        {
            if (Executors.Any(exec => (exec.Type == ExecutorType.SummonOrSet || exec.Type == ExecutorType.Summon || exec.Type == ExecutorType.MonsterSet) && exec.CardId == Card.Id))
                return false;
            if (IsHandTrap(Card)) return false;
            if (Card.Level <= 4 && !CanStartFromNormal(Card) && Duel.MainPhase != null
                && Duel.MainPhase.SummonableCards.Any(c => c!=null && c!=Card && c.Level<=4 && !IsHandTrap(c) && CanStartFromNormal(c)))
                return false;
            return DefaultMonsterSummon();
        }

        private bool JustDontIt()
        {
            return false;
        }
    }
}