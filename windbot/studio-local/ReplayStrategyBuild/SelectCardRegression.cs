using System;
using System.IO;
using System.Collections.Generic;
using System.Reflection;
using WindBot.Game;
static class Regression {
 static object a=new object(), b=new object(), c=new object(), ghost=new object();
 static byte[] Run(object[] wire, object[] picked, int min, int max, bool cancel) {
  var f=typeof(GameBehavior).GetMethod("TryWritePlainCardSelection", BindingFlags.NonPublic|BindingFlags.Static).MakeGenericMethod(typeof(object));
  using(var stream=new MemoryStream()) using(var writer=new BinaryWriter(stream)) {
   if (!(bool)f.Invoke(null,new object[]{writer,wire,picked,min,max,cancel})) return null;
   return stream.ToArray();
  }
 }
 static byte[] Old(object[] wire, object[] picked) {
  var compact=new List<object>(Array.FindAll(wire,x=>x!=null)); 
  using(var stream=new MemoryStream()) using(var writer=new BinaryWriter(stream)) {
   writer.Write(0);writer.Write(picked.Length);
   foreach (var wanted in picked) { int index=0; for(int j=0;j<wire.Length;j++) if(compact[j].Equals(wanted)){index=j;break;} writer.Write(index); }
   return stream.ToArray();
  }
 }
 static string Hex(byte[] arr){return arr==null ? "none" : BitConverter.ToString(arr).Replace("-","").ToLowerInvariant();}
 static void Check(string label, byte[] got, string expected) {
   if(Hex(got)!=expected) throw new Exception(label + " got " + Hex(got)); Console.WriteLine(label+" "+Hex(got));
 }
 static void Main(){
  const string two="0000000002000000", one="0000000001000000", zero="00000000", a1="01000000", a2="02000000";
  Check("legacy_duplicate",Old(new[]{a,b},new[]{a,a}),two+zero+zero);
  Check("thunderclap_deck",Run(new[]{a,b},new[]{a,a},2,2,false),two+zero+a1);
  Check("thunderclap_mixed",Run(new[]{a,b},new[]{a,ghost},2,2,false),two+zero+a1);
  Check("legacy_interleaved_misindex",Old(new[]{a,null,b},new[]{b}),one+a1);
  Check("fixed_interleaved",Run(new[]{a,null,b},new[]{b},1,1,false),one+a2);
  try{Old(new[]{a,null,b},new[]{ghost});throw new Exception("old should throw");}catch(ArgumentOutOfRangeException){Console.WriteLine("legacy_unknown_with_gap throws");}
  Check("mandatory_unmapped_fallback",Run(new[]{a,null,b},new[]{a},3,3,false),"0000000003000000"+zero+a2+a1);
  Check("optional_invalid_cancel",Run(new[]{a,b},new[]{ghost},1,2,true),"ffffffff");
  Check("optional_explicit_cancel",Run(new[]{a,b},new object[0],0,2,true),"ffffffff");
  Check("mandatory_empty_legal",Run(new[]{a,b},new object[0],0,1,false),zero+zero);
  Check("valid_preserve_order",Run(new[]{a,b,c},new[]{c,a},1,2,true),two+a2+zero);
  Check("above_max_trim",Run(new[]{a,b,c},new[]{b,c,a},1,2,false),two+a1+a2);
  Check("reject_impossible_bounds",Run(new[]{a},new[]{a},2,2,true),"none");
 }
}
