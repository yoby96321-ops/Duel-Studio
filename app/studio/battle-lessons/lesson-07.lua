-- Duel Studio guided lesson 7
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(14087893,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(54693926,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
local focus=Debug.AddCard(55410871,1,1,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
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
guide_check(EVENT_CHAIN_END, function(e,tp,eg,ep,ev,re,r,rp) return focus:IsDisabled() end, "你未指定個別怪獸，就讓對方場上的表側怪獸效果無效。無效不等於破壞；不取對象也不等於能穿透「不受效果影響」。")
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
Debug.ShowHint("DS_GUIDE:第 7/12 課｜不取對象的效果無效\n現在：點下方手牌的「{{c:54693926}}」，選「發動」。\n為什麼：「{{c:55410871}}」不能成為對方效果的對象；這張魔法在發動時不用指定牠，結算才讓對方場上的表側怪獸效果無效。")
Debug.ShowHint("DS_FOCUS:A 54693926")
