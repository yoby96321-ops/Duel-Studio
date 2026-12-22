using System;
using System.Collections.Generic;
using System.Linq;
using System.IO;
using System.Threading;
using WindBot.Game.AI;
using YGOSharp.OCGWrapper.Enums;

namespace WindBot.Game
{
    // Reorder only executable alternatives. Never evaluate an executor twice:
    // many callbacks enqueue a target or spend an internal once-per-turn flag.
    public sealed class StudioTactics
    {
        sealed class Profile
        {
            public readonly string Name;
            public readonly int[] Key, Probe, Route;
            public Profile(string name, int[] key, int[] probe, params int[] next)
            {
                Name = "AI_" + name;
                Key = key;
                Probe = probe;
                Route = key.Concat(probe).Concat(next).Distinct().ToArray();
            }
        }
        static readonly int[] None = new int[0];
        // Primary interruption points, low-commitment openings, other routes.
        static readonly Profile[] Profiles = {
            new Profile("StudioElfnote",new[]{56651978,85976588,64491754},None,75878039,13597785,59581480,50590801,90880453,58809685),
            new Profile("Albaz",new[]{44362883,62962630,36637374},new[]{75500286,81439173},6498706),
            new Profile("BE2025",new[]{80326401,8240199,17947697},new[]{93437091}),
            new Profile("Labrynth",new[]{92714517,1225009,5380979},new[]{49238328},37629703,74018812),
            new Profile("MalissOCG",new[]{68337209,32061192,69272449},new[]{75500286},96676583),
            new Profile("Ryzeal",new[]{8633261,34022970,35844557},new[]{85106525},7477101),
            new Profile("Exosister",new[]{37343995,77913594},new[]{84211599},16889337),
            new Profile("Yubel",new[]{62318994,93729896,80312545,90829280},new[]{73628505},81034083,98567237),
            new Profile("Apophis",new[]{97522863,69299029,56506740},new[]{49238328,73628505}),
            new Profile("Blackwing",new[]{91351370,22835145,58820853},None,75498415,81105204,49003716,2009101),
            new Profile("CyberDragon",new[]{23893227,37630732},None,70095154,59281922,24094653),
            new Profile("Evilswarm",new[]{85138716,4756629,911883},new[]{32807846},79785958,8814959),
            new Profile("Gravekeeper",new[]{17393207,24317029,93023479},None,47355498,30213599),
            new Profile("Graydle",new[]{2759860,20056760,75361204},None,29834183,93445074,66451379,33057951),
            new Profile("Lightsworn",new[]{94886282,95503687,77558536},new[]{32807846},691925),
            new Profile("Nekroz",new[]{26674724,99185129,95492061,23401839},new[]{32807846,96729612}),
            new Profile("Neko",new[]{31425736,2295440,10966439},None,68810435,4215180,66975205),
            new Profile("SacredBeast",new[]{22734799,59138498,1259915},new[]{7044562},65861210,86132414),
            new Profile("SuperheavySamurai",new[]{82112494,83334932,90361010,34496660},None,56727340),
            new Profile("Zefra",new[]{74580251,32354768,29432356,46372010},new[]{73628505},38943357,81439173)
        };
        Profile own;
        Duel duel;
        readonly HashSet<int> blocked = new HashSet<int>();
        readonly HashSet<int> seen = new HashSet<int>();
        readonly Dictionary<int,int> history = new Dictionary<int,int>();
        int opener, switches, denied, stops;
        bool interrupted, finished, spent;
        ChainInfo held;
        string file;
        public bool Enabled { get { return own != null; } }
        public bool Replanning { get { return interrupted; } }
        public int Stops { get { return stops; } }
        public void Start(string deck, Duel game)
        {
            own = Profiles.FirstOrDefault(p => p.Name == deck);
            duel = game;
            history.Clear();
            opener = switches = denied = stops = 0;
            finished = false;
            NewTurn();
            if (!Enabled) return;
            file = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Tactics", own.Name + ".tsv");
            if(Environment.GetEnvironmentVariable("NPC_BENCH")!="1") Access(false, 0);
        }
        public void NewTurn()
        {
            interrupted = spent = false;
            held = null;
            blocked.Clear();
            seen.Clear();
        }
        static bool Ash(int id) { return id == 14558127 || id == 14558128; }
        static bool Target(int id) { return id == 10045474 || (id >= 97268402 && id <= 97268404); }
        static bool Counter(int id) { return Ash(id) || Target(id); }
        static bool Key(int id) { return Profiles.Any(p => p.Key.Contains(id)); }
        public void Observe(ClientCard card, int player)
        {
            if (!Enabled || card == null) return;
            if (player == 1)
            {
                seen.Add(card.Id);
                if (Counter(card.Id)) spent = true;
            }
        }

        // Use the activation snapshot, not the card's current controller/zone.
        // A response by itself is never evidence that a disruption succeeded.
        public void Resolve()
        {
            if (!Enabled) return;
            var chain = duel.CurrentChainInfo;
            for (int i=0; i<chain.Count; ++i)
            {
                var link = chain[i];
                if (!duel.NegatedChainIndexList.Contains(i+1)) continue;
                if (link.ActivatePlayer == 0 && own.Route.Contains(link.ActivateId))
                {
                    blocked.Add(link.ActivateId);
                    interrupted = true;
                    denied++;
                }
                if (link.ActivatePlayer == 1 && i+1<chain.Count && chain[i+1].ActivatePlayer == 0
                    && Counter(chain[i+1].ActivateId) && !duel.NegatedChainIndexList.Contains(i+2))
                    stops++;
            }
        }
        public void Selected(ClientCard card, bool summon)
        {
            if (!Enabled || !own.Route.Contains(card.Id)) return;
            if (opener == 0) opener = card.Id;
            if (interrupted && !blocked.Contains(card.Id))
            {
                ++switches;
                interrupted = false;
            }
        }
        static bool Available(CardExecutor e, MainPhase m)
        {
            IList<ClientCard> cards;
            switch (e.Type)
            {
                case ExecutorType.Activate: cards=m.ActivableCards; break;
                case ExecutorType.Summon:
                case ExecutorType.SummonOrSet: cards=m.SummonableCards; break;
                case ExecutorType.SpSummon: cards=m.SpecialSummonableCards; break;
                case ExecutorType.MonsterSet: cards=m.MonsterSetableCards; break;
                default: return false;
            }
            return cards.Any(c=>c.Id==e.CardId && (c.Location==CardLocation.Hand || c.Location==CardLocation.SpellZone));
        }

        public IEnumerable<CardExecutor> Plan(IList<CardExecutor> rules, MainPhase main)
        {
            if (!Enabled || (opener!=0 && !interrupted)) return rules;
            var options=rules.Where(e=>own.Route.Contains(e.CardId) && Available(e,main)).ToList();
            if (options.Select(e=>e.CardId).Distinct().Count()<2) return rules;
            bool probe = !interrupted && !spent && duel.Fields[1].Hand.Count>0 &&
                         options.Any(e=>own.Key.Contains(e.CardId));
            Func<CardExecutor,int> score = e => {
                if (blocked.Contains(e.CardId)) return -100;
                if (interrupted) return own.Key.Contains(e.CardId) ? 10 : 5;
                // Do not break prerequisites: normal summon and special summon
                // order is left to the specialist unless recovering.
                int bias;
                history.TryGetValue(e.CardId,out bias);
                return (probe && own.Probe.Contains(e.CardId) && e.Type==ExecutorType.Activate ? 2 : 0) + bias;
            };
            var result=rules.ToArray();
            // Keep utility, removal and other non-route slots in their original positions.
            // At opening retain the specialist's order between action types.
            foreach(var group in options.GroupBy(e=>interrupted ? -1 : (int)e.Type))
            {
                var ordered=group.OrderByDescending(score).ToArray();
                int j=0;
                for(int i=0;i<result.Length;++i)
                    if(group.Contains(result[i])) result[i]=ordered[j++];
            }
            return result;
        }
        public IEnumerable<ClientCard> Sets(IList<ClientCard> cards)
        {
            if(!Enabled || own.Name!="AI_Graydle" || cards.Count<2) return cards;
            return cards.OrderByDescending(c=>{
                int bias;
                history.TryGetValue(c.Id,out bias);
                return !own.Route.Contains(c.Id) ? -10 : blocked.Contains(c.Id) ? -6 : bias;
            });
        }

        public bool Hold(ClientCard card, bool forced)
        {
            if (!Enabled || forced || !Ash(card.Id) || duel.LastChainPlayer!=1 ||
                duel.CurrentChainInfo.Count==0 || duel.Turn>2 || duel.Player!=1) return false;
            var last=duel.CurrentChainInfo.Last();
            if(last.ActivatePlayer!=1 || Key(last.ActivateId)) return false;
            // Pass on only one secondary search per turn. Never pass blindly on
            // a generic starter that may be the opponent's sole route.
            if (held==null && (last.ActivateId==93437091 || last.ActivateId==85106525 || last.ActivateId==96729612)
                && duel.Fields[1].Hand.Count>=3 && !Profiles.Any(p=>p.Probe.Contains(last.ActivateId) && p.Key.Any(seen.Contains)))
                held=last;
            return held==last;
        }

        public IEnumerable<CardExecutor> Responses(IList<CardExecutor> rules, IList<ClientCard> cards, bool forced)
        {
            if(!Enabled || forced || duel.LastChainPlayer!=1 || duel.CurrentChainInfo.Count==0) return rules;
            var last=duel.CurrentChainInfo.Last();
            if(last.ActivatePlayer!=1 || !Key(last.ActivateId) || duel.NegatedChainIndexList.Contains(duel.CurrentChainInfo.Count))
                return rules;
            bool field=last.ActivateLocation==CardLocation.MonsterZone && last.RelatedCard!=null &&
                       last.RelatedCard.Controller==1 && last.RelatedCard.Location==CardLocation.MonsterZone &&
                       !last.RelatedCard.IsDisabled();
            if(last.ActivateLocation==CardLocation.MonsterZone && !field) return rules;
            // Prefer a targeted field negate and keep Ash for off-field effects.
            // Retain all deck-specific target and cost checks, including the generic fallback.
            var preferred=rules.Where(e=>e.Type==ExecutorType.Activate &&
                (Ash(e.CardId) || (field && Target(e.CardId))) && cards.Any(c=>c.Id==e.CardId)).ToList();
            if(preferred.Count==0) return rules;
            return preferred.OrderBy(e=>Ash(e.CardId)?1:0).Concat(rules.Where(e=>!preferred.Contains(e))).ToArray();
        }

        public void Finish(int result)
        {
            if(!Enabled || finished) return;
            finished=true;
            Console.WriteLine("TACTICS END {0} result={1} turn={2} opener={3} denied={4} switches={5} stops={6}",
                own.Name,result,duel.Turn,opener,denied,switches,stops);
            if(Environment.GetEnvironmentVariable("NPC_BENCH")!="1" && opener!=0 && (result==0 || result==1)) Access(true,result);
        }
        // Only completed duels. Separate first/second, use a small bounded bias and
        // shrink toward neutral. Each row is one result, no player identifiers.
        void Access(bool write, int result)
        {
            try {
                using(var gate=new Mutex(false,"Local\\DuelStudioTacticsV1_"+own.Name))
                {
                    try { if(!gate.WaitOne(350)) return; }
                    catch(AbandonedMutexException) { }
                    try {
                        string side=duel.IsFirst?"1":"2";
                        var rows=File.Exists(file)?File.ReadAllLines(file):new string[0];
                        if(write)
                        {
                            Directory.CreateDirectory(Path.GetDirectoryName(file));
                            string tmp=file+".tmp";
                            File.WriteAllLines(tmp, rows.Skip(Math.Max(0,rows.Length-511)).Concat(
                                new[]{side+"\t"+opener+"\t"+result+"\t"+denied+"\t"+switches+"\t"+stops}).ToArray());
                            if(File.Exists(file)) File.Replace(tmp,file,null);
                            else File.Move(tmp,file);
                            return;
                        }
                        var scores=new Dictionary<int,List<int>>();
                        foreach(string row in rows)
                        {
                            var f=row.Split('\t');
                            int id;
                            if(f.Length!=6 || f[0]!=side || !int.TryParse(f[1],out id) || !own.Route.Contains(id)
                               || (f[2]!="0" && f[2]!="1")) continue;
                            if(!scores.ContainsKey(id)) scores[id]=new List<int>();
                            scores[id].Add(f[2]=="0"?1:-1);
                        }
                        foreach(var entry in scores)
                        {
                            int n=entry.Value.Count;
                            if(n>=8) history[entry.Key]=(int)Math.Round(4.0*entry.Value.Sum()/(n+8));
                        }
                    } finally { gate.ReleaseMutex(); }
                }
            } catch(IOException) { }
              catch(UnauthorizedAccessException) { }
              catch(System.Security.SecurityException) { }
        }
    }
}
