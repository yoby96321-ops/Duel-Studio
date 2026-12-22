using System;
using System.Collections.Generic;
using System.Linq;
using System.IO;
using WindBot.Game.AI;
using YGOSharp.OCGWrapper.Enums;

namespace WindBot.Game {
    // Episodic control. A row is a whole turn. The prefix is observed, the suffix
    // contributes its return, never future information from the current duel.
    public sealed class StudioRoutes {
        sealed class Step {
            public string pick, state, block;
            public int value, index;
            public string[] line, hand, field;
        }
        readonly Dictionary<string,List<Step>> model = new Dictionary<string,List<Step>>();
        readonly List<string> path = new List<string>();
        readonly HashSet<ClientCard> fromExtra = new HashSet<ClientCard>();
        Duel duel;
        bool explore, logging, active;
        int turn, target;
        string block="-", preferred, state;
        Random rng;
        public void Load(string file, Duel d, bool learning) {
            duel=d;
            explore=learning;
            int seed;
            rng=int.TryParse(Environment.GetEnvironmentVariable("STUDIO_BOT_SEED"),out seed)?new Random(seed+7987):new Random();
            logging=learning || Environment.GetEnvironmentVariable("STUDIO_ROUTE_LOG")=="1";
            if(explore) return;
            string f=Path.ChangeExtension(file,".routes");
            if(!File.Exists(f))return;
            try {
                foreach(string row in File.ReadLines(f)) {
                    string[] cells=row.Split('\t');
                    if(cells.Length<2 || cells[0]!="R1" || cells.Length>257)continue;
                    var data=cells.Skip(1).Select(x=>x.Split('|')).ToArray();
                    if(data.Any(x=>x.Length!=3 || x[1].Split('/').Length!=5))continue;
                    var line=data.Select(x=>x[0]).ToArray();
                    string b="-";
                    for(int i=0;i<line.Length;i++) {
                        string key=line[i];
                        if(key.StartsWith("B"))b=key;
                        if(key.Length<2 || !"ANPC".Contains(key[0]))continue;
                        int v;
                        if(!int.TryParse(data[i][2],out v) || v < -200 || v>200)continue;
                        string[] env=data[i][1].Split('/');
                        if(!model.ContainsKey(key))model[key]=new List<Step>();
                        model[key].Add(new Step {pick=key,value=v,index=i,line=line,state=data[i][1],
                            hand=env[1].Split(','),field=env[2].Split(','),block=b});
                    }
                }
                Console.WriteLine("ROUTES "+model.Values.Sum(x=>x.Count));
            } catch(IOException) { model.Clear(); }
              catch(UnauthorizedAccessException) { model.Clear(); }
        }
        public void Turn() {
            if(duel==null)return;
            Finish();
            path.Clear(); fromExtra.Clear(); block="-"; target=0; preferred=null;
            turn=duel.Turn;
            active=duel.Player==0 && (logging || model.Count>0);
            if(active && logging) Console.WriteLine("RT "+turn);
        }
        public void Finish() {
            if(active && logging) {
                var f=duel.Fields[0];
                Console.WriteLine("RE {0} {1} {2}", f.GetMonsterCount(),f.Hand.Count,
                    f.MonsterZone.Count(x=>x!=null && fromExtra.Contains(x)));
                Console.WriteLine("FIELD {0} {1}",f.GetMonsterCount(),f.GetSpellCount());
            }
            active=false;
        }
        static string Ids(IEnumerable<ClientCard> cards) {
            return string.Join(",",cards.Where(x=>x!=null && x.Id>0).Select(x=>x.Id).OrderBy(x=>x));
        }
        string State() {
            var f=duel.Fields[0];
            return (turn<=2?turn:3)+"."+((int)duel.Phase)+"/"+Ids(f.Hand)+"/"+Ids(f.MonsterZone)+"/"+
                Math.Min(2,duel.Fields[1].GetMonsterCount())+"/"+Ids(f.Graveyard);
        }
        void Record(string key,string obs,int match=0,string candidates="-") {
            path.Add(key);
            if(logging)Console.WriteLine("RS {0} {1} {2} {3}",key,obs,match,candidates);
        }
        public void Move(ClientCard c,int prev,int owner,int now) {
            if(!active || c==null)return;
            if(prev==64 && owner==0 && now==4)fromExtra.Add(c);
            if(prev==4 && now!=4)fromExtra.Remove(c);
        }
        public void Summoned() {
            if(!active)return;
            foreach(var c in duel.LastSummonedCards)
                if(c!=null && c.Controller==0 && fromExtra.Contains(c)) {
                    Record("X"+c.Id,State()); target=0;
                }
        }
        public void ChainEnd() {
            if(!active)return;
            var links=duel.CurrentChainInfo;
            for(int i=0;i<links.Count;i++) {
                if(links[i].ActivatePlayer!=0 || !duel.NegatedChainIndexList.Contains(i+1))continue;
                int response=0;
                if(i+1<links.Count && links[i+1].ActivatePlayer==1 &&
                    !duel.NegatedChainIndexList.Contains(i+2))response=links[i+1].ActivateId;
                block="B"+links[i].ActivateId+":"+response;
                Record(block,State());
                target=0;
            }
        }
        int match;
        string Choose(string[] options,string obs) {
            match=0;
            if(options.Length==0)return null;
            if(explore)return options[rng.Next(options.Length)];
            string[] env=obs.Split('/');
            var hand=env[1].Split(',');var board=env[2].Split(',');
            double best=double.NegativeInfinity;
            string chosen=null;
            foreach(string key in options) {
                List<Step> list;
                if(!model.TryGetValue(key,out list))continue;
                var ranked=new List<Tuple<int,int>>();
                foreach(var step in list) {
                    if((step.block=="-")!=(block=="-"))continue;
                    if(path.Count==0 && step.index!=0)continue;
                    if(path.Count>0 && step.index==0 && block=="-")continue;
                    int k=0;
                    while(k<step.index && k<path.Count && path[path.Count-1-k]==step.line[step.index-1-k])++k;
                    bool full=k==path.Count && k==step.index;
                    if(!full && k==0 && step.state.Split('/')[2]!=env[2] && block=="-")continue;
                    var old=step.state.Split('/');
                    int sim=(full?50:0)+Math.Min(7,k)*6+(block!="-" && step.block==block?22:0)
                        +(old[0]==env[0]?5:0)+(old[2]==env[2]?9:0)+(old[3]==env[3]?3:0)
                        +4*step.hand.Intersect(hand).Count()+3*step.field.Intersect(board).Count()
                        +(old[4]==env[4]?2:0)+(step.state==obs?20:0);
                    ranked.Add(Tuple.Create(sim,step.value));
                }
                if(ranked.Count==0)continue;
                var neighbours=ranked.OrderByDescending(t=>t.Item1).Take(12).ToList();
                int peak=neighbours[0].Item1;
                double weight=1.0, score=0;
                foreach(var t in neighbours) {
                    double w=Math.Exp((t.Item1-peak)/7.0);
                    weight+=w; score+=w*t.Item2;
                }
                double q=score/weight+0.62*peak;
                if(q>best) { best=q;chosen=key;match=peak; }
            }
            return chosen;
        }
        static string Key(ClientCard c,string a,long desc=-1) {
            return a+c.Id+":"+(int)c.Location+(a=="A"?":"+desc:"");
        }
        string choices;
        public IEnumerable<CardExecutor> Plan(IEnumerable<CardExecutor> rules,MainPhase m) {
            preferred=null;
            if(!active)return rules;
            state=State();
            var keys=m.ActivableCards.Select((c,i)=>Key(c,"A",m.ActivableDescs[i]))
                .Concat(m.SpecialSummonableCards.Select(c=>Key(c,"P")))
                .Concat(m.SummonableCards.Select(c=>Key(c,"N"))).Distinct().ToArray();
            choices=string.Join(",",keys);
            preferred=Choose(keys,state);
            if(preferred==null)return rules;
            // Stable sort: execute callbacks only through the normal ShouldExecute loop.
            int id=int.Parse(preferred.Substring(1,preferred.IndexOf(':')-1));
            return rules.OrderByDescending(e=>(e.CardId==id || e.CardId==-1) && (preferred[0]=='A'?e.Type==ExecutorType.Activate:
                preferred[0]=='P'?e.Type==ExecutorType.SpSummon:e.Type==ExecutorType.SummonOrSet || e.Type==ExecutorType.Summon));
        }
        public bool Preferred(ClientCard card,string a,long desc) {
            return preferred!=null && preferred==Key(card,a,desc);
        }
        public void Chosen(ClientCard card,string a,long desc) {
            if(!active)return;
            string key=Key(card,a,desc);
            target=a=="P" && card.Location==CardLocation.Extra?card.Id:0;
            Record(key,state,key==preferred?match:0,choices);
        }
        public IList<ClientCard> Select(IList<ClientCard> cards,int min,int max,long hint,
                                          IList<ClientCard> original) {
            if(!active || (!explore && model.Count==0) || original==null || original.Count==0 || original.Count<min || original.Count>max ||
               cards.Count<original.Count || cards.Any(c=>c==null || c.Controller!=0 || c.Id<=0))return original;
            bool mat=hint==HintMsg.XyzMaterial || hint==HintMsg.LinkMaterial ||
                hint==HintMsg.FusionMaterial || hint==HintMsg.SynchroMaterial;
            if(!mat && hint!=HintMsg.AddToHand && hint!=HintMsg.SpSummon && hint!=HintMsg.ToGrave)return original;
            int source=mat?target:duel.CurrentChainInfo.LastOrDefault(x=>x.ActivatePlayer==0)?.ActivateId??0;
            var left=cards.ToList(); var result=new List<ClientCard>();
            string prefix="C"+hint+":"+source+":";
            foreach(var fallback in original) {
                var options=left.Select(c=>prefix+c.Id).Distinct().ToArray();
                string obs=State();
                string key=Choose(options,obs);
                var pick=left.FirstOrDefault(c=>prefix+c.Id==key)??(left.Contains(fallback)?fallback:left.First());
                result.Add(pick); left.Remove(pick);
                Record(prefix+pick.Id,obs,match,string.Join(",",options));
            }
            return result;
        }
    }
}
