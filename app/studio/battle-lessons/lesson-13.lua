-- Duel Studio: full guided duel; later workshops use separate practice positions.
Debug.SetAIName("教學陪練")
Debug.ReloadFieldBegin(DUEL_MODE_MR5|DUEL_SIMPLE_AI,5)
Debug.SetPlayerInfo(0,8000,0,1)
Debug.SetPlayerInfo(1,4000,0,1)
local axe=Debug.AddCard(48305365,0,0,LOCATION_HAND,0,POS_FACEUP_ATTACK)
local mirror=Debug.AddCard(44095762,0,0,LOCATION_HAND,1,POS_FACEUP_ATTACK)
local reborn=Debug.AddCard(83764718,0,0,LOCATION_HAND,2,POS_FACEUP_ATTACK)
Debug.AddCard(53129443,0,0,LOCATION_HAND,3,POS_FACEUP_ATTACK)
Debug.AddCard(38916461,0,0,LOCATION_HAND,4,POS_FACEUP_ATTACK)
local magician=Debug.AddCard(46986414,1,1,LOCATION_MZONE,2,POS_FACEUP_ATTACK)
for i=0,11 do
    Debug.AddCard(13039848,0,0,LOCATION_DECK,i,POS_FACEDOWN_DEFENSE)
    Debug.AddCard(24094653,1,1,LOCATION_DECK,i,POS_FACEDOWN_DEFENSE)
end
Debug.ReloadFieldEnd()
local step=0
local function guide(n,message)
    if n<=step then return end
    step=n
    Debug.ShowHint((n<=2 and "DS_LOCK:" or "DS_GUIDE:").."新手對局｜"..message)
    local focus={ [1]="S 48305365", [2]="T 44095762", [3]="E", [4]="A 44095762", [5]="",
        [6]=magician:IsLocation(LOCATION_GRAVE) and "A 83764718" or "A 53129443", [7]="B", [8]="X" }
    Debug.ShowHint("DS_FOCUS:"..(focus[n] or ""))
end
local function watch(code,fn)
    local e=Effect.GlobalEffect()
    e:SetType(EFFECT_TYPE_FIELD|EFFECT_TYPE_CONTINUOUS)
    e:SetCode(code)
    e:SetOperation(fn)
    Duel.RegisterEffect(e,0)
end
-- Guardrails apply only to the learner's first-turn teaching steps.
local function restriction(code,condition,target,value)
    local e=Effect.GlobalEffect()
    e:SetType(EFFECT_TYPE_FIELD)
    e:SetProperty(EFFECT_FLAG_PLAYER_TARGET)
    e:SetCode(code)
    e:SetTargetRange(1,0)
    e:SetCondition(condition)
    if target then e:SetTarget(target) end
    if value then e:SetValue(value) end
    Duel.RegisterEffect(e,0)
end
local function first()
    return Duel.GetTurnCount()==1 and Duel.GetTurnPlayer()==0
end
restriction(EFFECT_CANNOT_SUMMON,first,function(e,c) return step~=1 or c~=axe end)
restriction(EFFECT_CANNOT_MSET,first)
restriction(EFFECT_CANNOT_SSET,first,function(e,c) return step~=2 or c~=mirror end)
restriction(EFFECT_CANNOT_ACTIVATE,first,nil,function() return true end)
watch(EVENT_SUMMON_SUCCESS,function(e,tp,eg)
    if Duel.GetTurnPlayer()==0 and eg:IsContains(axe) then
        guide(2,"先準備防守\n現在：點下方手牌的「{{c:44095762}}」，選「覆蓋」。\n為什麼：陷阱一般要先覆蓋，且不能在覆蓋的那個回合發動。")
    end
end)
watch(EVENT_SSET,function(e,tp,eg)
    if Duel.GetTurnPlayer()==0 and eg:IsContains(mirror) then
        guide(3,"把回合交出去\n現在：點盤面右上的 EP（結束階段）。\n為什麼：先攻第一回合不能進戰階，讓對手行動才能等到這張陷阱的發動時機。")
    end
end)
watch(EVENT_ATTACK_ANNOUNCE,function()
    local attacker=Duel.GetAttacker()
    if attacker and attacker:IsControler(1) and mirror:IsLocation(LOCATION_SZONE) and mirror:IsFacedown() then
        guide(4,"回應攻擊宣告\n現在：看到回應視窗時點「是」，發動剛覆蓋的「{{c:44095762}}」。\n為什麼：這張陷阱要等對手宣告攻擊，會破壞對方所有攻擊表示怪獸。")
    end
end)
watch(EVENT_CHAIN_SOLVED,function(e,tp,eg,ep,ev,re)
    if re and re:GetHandler()==mirror then
        guide(5,"防守成功\n現在：等對手回合結束，暫時不用點任何卡。\n為什麼：陷阱已破壞了攻擊怪獸；接著要等到我方主階，才能發動手牌中的通常魔法。")
    end
end)
watch(EVENT_PHASE_START+PHASE_MAIN1,function()
    if Duel.GetTurnCount()>=3 and Duel.GetTurnPlayer()==0 then
        if magician:IsLocation(LOCATION_GRAVE) then
            guide(6,"我方下一回合的主要階段 1\n現在：點下方手牌中的「{{c:83764718}}」，選「發動」。\n為什麼：這張卡能指定任一方墓地裡可特召的怪獸，再叫到我方場上；不消耗通常召喚。")
        elseif magician:IsControler(1) and magician:IsLocation(LOCATION_MZONE) then
            guide(6,"轉守為攻\n現在：點手牌中的「{{c:53129443}}」，選「發動」。\n為什麼：對方怪獸還在場上，無法以墓地為範圍指定它；黑洞會把雙方場上的怪獸破壞。")
        end
    end
end)
watch(EVENT_SPSUMMON_SUCCESS,function(e,tp,eg)
    if eg:IsContains(magician) and magician:IsControler(0) then
        guide(7,"進入戰鬥階段\n現在：點盤面右上的 BP。\n為什麼：召喚完成仍在主階；要先進戰階，攻擊表示的怪獸才能攻擊。")
    end
end)
watch(EVENT_BATTLE_DAMAGE,function(e,tp,eg,ep)
    if ep==1 and Duel.GetLP(1)<=0 then
        Debug.ShowHint("DS_DONE:對手 LP 降到 0，你完成第一場決鬥了！接著是各種卡片與關鍵字的場上練習。")
    elseif ep==1 and Duel.GetTurnPlayer()==0 then
        guide(8,"戰鬥傷害已結算\n現在：點我方另一隻有粉框、尚未攻擊的怪獸，選「攻擊」。\n為什麼：一次攻擊後若對手還有 LP，就還沒贏；若沒有怪獸可攻擊，點 EP，下一回合再打。")
    end
end)
watch(EVENT_PHASE_START+PHASE_BATTLE_START,function()
    if step>=7 and Duel.GetTurnPlayer()==0 then
        Debug.ShowHint("DS_FOCUS:X")
    end
end)
watch(EVENT_CHAIN_END,function()
    if step==6 and Duel.GetTurnPlayer()==0 and magician:IsLocation(LOCATION_GRAVE) then
        Debug.ShowHint("DS_GUIDE:新手對局｜墓地裡已有對象\n現在：點手牌「{{c:83764718}}」，選「發動」。\n為什麼：對方怪獸已進墓地，現在才是這張魔法能指定的對象。")
        Debug.ShowHint("DS_FOCUS:A 83764718")
    end
end)
guide(1,"準備開始\n現在：點下方手牌的「{{c:48305365}}」，選「召喚」。\n為什麼：先攻首回合不額外抽牌或戰鬥，先在主階建立場面。通常決鬥各 8000 LP，練習把對手設為 4000。")
