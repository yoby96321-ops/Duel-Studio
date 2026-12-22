-- Duel Studio guided lesson 1
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
local focus=Debug.AddCard(48305365,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(38916461,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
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
guide_check(EVENT_SUMMON_SUCCESS, function(e,tp,eg,ep,ev,re,r,rp) return eg:IsContains(focus) end, "你把等級 4 怪獸通常召喚到場上了。通召與通常覆蓋一般共用每回合一次。")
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
Debug.ShowHint("DS_GUIDE:第 1/12 課｜主要階段 1：通常召喚\n現在：點下方手牌的粉框「{{c:48305365}}」；在選單選「召喚」。\n為什麼：主要階段可以召喚。這張怪獸是等級 4，不用解放怪獸。先攻第一回合不抽牌，也不能進戰階。")
Debug.ShowHint("DS_FOCUS:S 48305365")
