-- Duel Studio guided lesson 6
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(8267140,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(44095762,1,1,LOCATION_SZONE,0,POS_FACEDOWN)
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
guide_check(EVENT_CHAIN_END, function(e,tp,eg,ep,ev,re,r,rp) return Duel.GetLP(0)==7000 and Duel.GetFieldGroupCount(0,0,LOCATION_REMOVED)>=1 end, "你在發動時付了 LP，結算才除外。已付的代價不退，就算發動被無效也一樣。")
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
Debug.ShowHint("DS_GUIDE:第 6/12 課｜區分代價與效果\n現在：點下方手牌的「{{c:8267140}}」，選「發動」。\n為什麼：支付 1000 LP 是發動的代價，不是結算效果；即使後來被無效，也不會退回。")
Debug.ShowHint("DS_FOCUS:A 8267140")
