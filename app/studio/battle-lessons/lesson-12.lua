-- Duel Studio guided lesson 12
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI|DUEL_ATTACK_FIRST_TURN,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.SetPlayerInfo(1,1500,0,0)
Debug.AddCard(48305365,0,0,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.ReloadFieldEnd()
local done=false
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
guide_check(EVENT_BATTLE_DAMAGE, function(e,tp,eg,ep,ev,re,r,rp) return ep==1 and Duel.GetLP(1)<=0 end, "你用直接攻擊把對手 LP 降到 0。恭喜完成教學，可以回主頁開打。")
local battle=Effect.GlobalEffect()
battle:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
battle:SetCode(EVENT_PHASE_START+PHASE_BATTLE_START)
battle:SetOperation(function()
    if Duel.GetTurnPlayer()==0 and not done then
        Debug.ShowHint("DS_GUIDE:第 12 課｜直接攻擊\n現在：點我方怪獸區的粉框「{{c:48305365}}」，選「攻擊」。\n為什麼：對手沒有怪獸，這張卡的攻擊力會直接扣對手 LP；LP 降到 0 就勝利。")
        Debug.ShowHint("DS_FOCUS:X")
    end
end)
Duel.RegisterEffect(battle,0)
local retry=Effect.GlobalEffect()
retry:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
retry:SetCode(EVENT_PHASE_START+PHASE_END)
retry:SetOperation(function()
    if not done and Duel.GetTurnPlayer()==0 then
        done=true
        Debug.ShowHint("DS_RETRY:你已結束回合，這個練習盤面需要重來。只重試本課，不會回到開頭。")
    end
end)
Duel.RegisterEffect(retry,0)
aux.BeginPuzzle()
Debug.ShowHint("DS_GUIDE:第 12/12 課｜從主階進戰鬥\n現在：點盤面右上的粉框 BP。\n為什麼：只有在戰鬥階段才能宣告攻擊；對手沒有怪獸，這次可以直接攻擊。")
Debug.ShowHint("DS_FOCUS:B")
