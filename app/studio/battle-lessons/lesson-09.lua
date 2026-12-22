-- Duel Studio guided lesson 9
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(63977008,0,0,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.AddCard(9365703,0,0,LOCATION_MZONE,1,POS_FACEUP_ATTACK)
Debug.AddCard(60800381,0,0,LOCATION_EXTRA,0,POS_FACEDOWN_DEFENSE)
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
guide_check(EVENT_SPSUMMON_SUCCESS, function(e,tp,eg,ep,ev,re,r,rp) return eg:IsExists(Card.IsCode,1,nil,60800381) end, "同步用協調及指定的其他素材，等級加總要對。3 加 2 得到等級 5，不是用兩張同等級怪獸。")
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
Debug.ShowHint("DS_GUIDE:第 9/12 課｜同步先看協調與等級\n現在：點左下方的額外牌組，在選單選「特殊召喚」。\n為什麼：這次要用指定的等級 3 協調「{{c:63977008}}」加上等級 2 非協調，總和 5 才符合目標。")
Debug.ShowHint("DS_FOCUS:Q 60800381")
