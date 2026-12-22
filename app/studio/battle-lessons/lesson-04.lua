-- Duel Studio lesson 4: two real chains, spell speeds and the response window.
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(53129443,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(14558127,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
Debug.AddCard(26202165,1,1,LOCATION_MZONE,0,POS_FACEUP_ATTACK)
Debug.AddCard(38916461,1,1,LOCATION_DECK,0,POS_FACEDOWN_DEFENSE)
Debug.AddCard(48305365,1,1,LOCATION_DECK,1,POS_FACEDOWN_DEFENSE)
Debug.ReloadFieldEnd()
local step=1
local function listen(code,fn)
    local e=Effect.GlobalEffect()
    e:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
    e:SetCode(code)
    e:SetOperation(fn)
    Duel.RegisterEffect(e,0)
end
local function retry(reason)
    if step>=4 then return end
    step=5
    Debug.ShowHint("DS_RETRY:"..reason)
end
listen(EVENT_CHAIN_SOLVED,function(e,tp,eg,ep,ev,re)
    if step==1 and re and re:GetHandler():IsCode(53129443) then
        step=2
        Debug.ShowHint("DS_GUIDE:第 4 課｜黑洞先結算\n現在：先等三眼怪送墓後的新效果，不用點怪獸。\n為什麼：黑洞不取對象。它結算完才處理送墓的觸發效果；三眼怪不是接在黑洞後面的 CL2。")
    end
end)
listen(EVENT_CHAINING,function(e,tp,eg,ep,ev,re)
    if not re then return end
    local c=re:GetHandler()
    if step<=2 and c:IsCode(26202165) and ev==1 then
        step=3
        Debug.ShowHint("DS_GUIDE:第 4 課｜CL1 三眼怪，現在接 CL2\n現在：出現回應視窗時選「是」，並選手牌的「{{c:14558127}}」。\n為什麼：三眼怪要從牌組把怪獸加入手牌，符合灰流麗的回應條件。灰流麗是速度 2，可以在這個時機接在速度 1 的觸發效果之後。")
        Debug.ShowHint("DS_FOCUS:A 14558127")
    elseif step==3 and c:IsCode(14558127) and ev==2 then
        step=4
        Debug.ShowHint("DS_GUIDE:第 4 課｜先結算 CL2，再回到 CL1\n現在：等連鎖結算；不用再點卡。\n為什麼：連鎖依發動先後編號，通常由上一環的另一方先決定要不要接。雙方不再接，就從最後一環往回處理；結算途中不能插入新的發動。")
    end
end)
listen(EVENT_CHAIN_END,function()
    if step==3 then
        retry("你放過了三眼怪這次找牌的回應時機，不能在連鎖結算途中補接灰流麗。只重試本課。")
    elseif step==4 then
        step=6
        Debug.ShowHint("DS_DONE:這次 CL2 灰流麗先結算，讓 CL1 三眼怪的效果無效；不是無效發動，也不是破壞。\n速度 1：通常魔法、一般觸發等，通常不能自由接別人的發動；同時觸發另有組連鎖順序。\n速度 2：如怪獸快速效果、速攻魔法及多數陷阱效果；要符合時機和卡片條件。\n速度 3：反擊陷阱；只有速度 3 能接在速度 3 後面，仍要符合卡片條件。")
    end
end)
listen(EVENT_PHASE_START+PHASE_END,function()
    if Duel.GetTurnPlayer()==0 then retry("你已結束回合。只重試本課，先在主階發動黑洞。") end
end)
aux.BeginPuzzle()
Debug.ShowHint("DS_GUIDE:第 4/12 課｜從黑洞開始\n現在：點下方手牌的「{{c:53129443}}」，選「發動」，不必點怪獸。\n為什麼：黑洞是速度 1 的通常魔法；這次從主階發動，結算會破壞雙方場上所有怪獸。")
Debug.ShowHint("DS_FOCUS:A 53129443")
