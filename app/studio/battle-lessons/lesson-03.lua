-- Duel Studio guided lesson 3
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI|DUEL_ATTACK_FIRST_TURN,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(48305365,0,0,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.AddCard(38916461,1,1,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.ReloadFieldEnd()
local done=false
local retrying=false
local function restart_step(reason)
  if done or retrying then return end
  retrying=true
  Debug.ShowHint("DS_RETRY:"..reason)
end
local function guide_check(code,pred,reply)
  local e=Effect.GlobalEffect()
  e:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
  e:SetCode(code)
  e:SetOperation(function(e,tp,eg,ep,ev,re,r,rp)
    if done or not pred(e,tp,eg,ep,ev,re,r,rp) then return end
    done=true
    Debug.ShowHint("DS_DONE:"..reply)
  end)
  Duel.RegisterEffect(e,0)
end
guide_check(EVENT_ADJUST, function(e,tp,eg,ep,ev,re,r,rp) return Duel.GetCurrentPhase()==PHASE_MAIN2 and Duel.GetLP(1)<8000 end, "你打完戰鬥再進主階 2 了。沒進戰階就不能跳進主階 2；打守備怪獸也不一定會扣對方 LP。")
local battle=Effect.GlobalEffect()
battle:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
battle:SetCode(EVENT_PHASE_START+PHASE_BATTLE_START)
battle:SetOperation(function()
    if Duel.GetTurnPlayer()~=0 or done or retrying then return end
    Debug.ShowHint("DS_GUIDE:第 3 課｜用攻擊表示怪獸宣告攻擊\n現在：點我方怪獸區的粉框「{{c:48305365}}」，選「攻擊」。\n為什麼：對手有怪獸，這裡要選攻擊對象，不能直接打對手。")
    Debug.ShowHint("DS_FOCUS:X")
end)
Duel.RegisterEffect(battle,0)
local next_tip=Effect.GlobalEffect()
next_tip:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
next_tip:SetCode(EVENT_BATTLE_DAMAGE)
next_tip:SetOperation(function(e,tp,eg,ep,ev,re,r,rp)
    if done or not (ep==1) then return end
    next_tip:Reset()
    Debug.ShowHint("DS_GUIDE:第 3 課｜戰鬥後進入主要階段 2\n現在：點盤面右上的粉框 M2。\n為什麼：這次攻擊表示怪獸互打，對手受到攻擊力差額的傷害；進了 M2，這回合不能再回戰階。")
    Debug.ShowHint("DS_FOCUS:M")
end)
Duel.RegisterEffect(next_tip,0)
local function reset_on_phase(phase,reason,needs_reset)
  local effect=Effect.GlobalEffect()
  effect:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
  effect:SetCode(EVENT_PHASE_START+phase)
  effect:SetOperation(function()
    if Duel.GetTurnPlayer()==0 and needs_reset() then restart_step(reason) end
  end)
  Duel.RegisterEffect(effect,0)
end
reset_on_phase(PHASE_MAIN2,"你進了 M2，但還沒攻擊造成傷害。這回合不能回到戰鬥階段，所以重試第 3 題。",function() return Duel.GetLP(1)==8000 end)
reset_on_phase(PHASE_END,"你已結束回合，這回合無法再攻擊或進入 M2。只重試第 3 題。",function() return true end)
aux.BeginPuzzle()
Debug.ShowHint("DS_GUIDE:第 3/12 課｜先進戰鬥階段\n現在：點盤面右上的粉框 BP。\n為什麼：只有在戰鬥階段才能宣告攻擊。這是允許戰鬥的練習盤面；標準先攻首回合沒有 BP。")
Debug.ShowHint("DS_FOCUS:B")
