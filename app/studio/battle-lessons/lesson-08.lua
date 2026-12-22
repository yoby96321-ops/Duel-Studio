-- Duel Studio guided lesson 8
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(24094653,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(21844576,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
Debug.AddCard(58932615,0,0,LOCATION_HAND,2,POS_FACEUP_ATTACK)
Debug.AddCard(35809262,0,0,LOCATION_EXTRA,0,POS_FACEDOWN_DEFENSE)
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
guide_check(EVENT_SPSUMMON_SUCCESS, function(e,tp,eg,ep,ev,re,r,rp) return eg:IsExists(Card.IsCode,1,nil,35809262) end, "你完成融合召喚。先看融合怪獸的指定素材，再看用哪張牌或效果把它叫出來。")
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
Debug.ShowHint("DS_GUIDE:第 8/12 課｜選擇融合方式\n現在：點下方手牌的「{{c:24094653}}」，選「發動」。\n為什麼：本題用「融合」從額外牌組召喚；必須先看想召喚的融合怪獸指定哪些素材。")
Debug.ShowHint("DS_FOCUS:A 24094653")
