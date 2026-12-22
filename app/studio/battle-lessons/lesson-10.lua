-- Duel Studio guided lesson 10
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(48305365,0,0,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.AddCard(97590747,0,0,LOCATION_MZONE,1,POS_FACEUP_ATTACK)
Debug.AddCard(84013237,0,0,LOCATION_EXTRA,0,POS_FACEDOWN_DEFENSE)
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
guide_check(EVENT_SPSUMMON_SUCCESS, function(e,tp,eg,ep,ev,re,r,rp) return eg:IsExists(Card.IsCode,1,nil,84013237) end, "你完成超量召喚。兩張等級 4 對應階級 4，不是 8。疊著的素材不是場上的卡。")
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
Debug.ShowHint("DS_GUIDE:第 10/12 課｜超量先看相同等級\n現在：點左下方的額外牌組，在選單選「特殊召喚」。\n為什麼：這張超量要兩隻等級 4 怪獸，兩張疊成階級 4，不是把等級加總成 8。")
Debug.ShowHint("DS_FOCUS:Q 84013237")
