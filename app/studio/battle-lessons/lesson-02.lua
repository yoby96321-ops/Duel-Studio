-- Duel Studio guided lesson 2: summon procedure and activated monster effect.
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,0)
Debug.SetPlayerInfo(1,8000,0,0)
Debug.AddCard(70095154,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
Debug.AddCard(8240199,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
Debug.AddCard(89631139,0,0,LOCATION_DECK,0,POS_FACEDOWN_DEFENSE)
Debug.AddCard(48305365,1,1,LOCATION_MZONE,2,POS_FACEUP_ATTACK)
Debug.AddCard(38916461,1,1,LOCATION_DECK,0,POS_FACEDOWN_DEFENSE)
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
    if step>=3 then return end
    step=4
    Debug.ShowHint("DS_RETRY:"..reason)
end
listen(EVENT_SPSUMMON_SUCCESS,function(e,tp,eg,ep,ev,re)
    if step==1 and eg:IsExists(function(c) return c:IsControler(0) and c:IsCode(70095154) end,1,nil) then
        step=2
        Debug.ShowHint("DS_GUIDE:第 2 課｜發動怪獸效果\n現在：點下方手牌的「{{c:8240199}}」，選「發動」。\n為什麼：這次是發動怪獸效果，不是怪獸直接上場。賢士先捨棄自己作為代價，再指定我方一隻表側效果怪獸。")
        Debug.ShowHint("DS_FOCUS:A 8240199")
    elseif step==2 and re and re:GetHandler():IsCode(8240199)
        and eg:IsExists(function(c) return c:IsControler(0) and c:IsCode(89631139) end,1,nil) then
        step=3
        Debug.ShowHint("DS_DONE:「{{c:70095154}}」在只有對手有怪獸時可以自己特召，不必按「發動」。剛才「{{c:8240199}}」則是發動效果，將指定的效果怪獸送墓，再從牌組特召沒有自身效果的通常怪獸「{{c:89631139}}」。兩種方式都不占用通常召喚。")
    end
end)
listen(EVENT_SUMMON_SUCCESS,function(e,tp,eg)
    if eg:IsExists(function(c) return c:IsControler(0) end,1,nil) then
        retry("這次用了通常召喚，已無法依照這個盤面完成兩種特召。只重試第 2 課。")
    end
end)
listen(EVENT_MSET,function(e,tp,eg)
    if eg:IsExists(function(c) return c:IsControler(0) end,1,nil) then
        retry("這次把練習用的怪獸蓋放了。只重試第 2 課，先不要蓋放。")
    end
end)
listen(EVENT_PHASE_START+PHASE_END,function()
    if Duel.GetTurnPlayer()==0 then retry("你已結束回合。只重試第 2 課，先照提示完成特召。") end
end)
aux.BeginPuzzle()
Debug.ShowHint("DS_GUIDE:第 2/12 課｜符合條件的特召\n現在：點手牌的「{{c:70095154}}」，選「特殊召喚」。\n為什麼：只有對手場上有怪獸，符合電子龍的上場條件。這不是發動效果，不會建立連鎖，也不占用通常召喚。")
Debug.ShowHint("DS_FOCUS:Q 70095154")
