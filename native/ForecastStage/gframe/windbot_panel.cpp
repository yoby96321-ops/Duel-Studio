#include "windbot_panel.h"
#include "studio_match_opening.h"
#include <IGUIComboBox.h>
#include <IFileSystem.h>
#include <IGUIStaticText.h>
#include <IGUICheckBox.h>
#include "config.h"
#include "data_manager.h"
#include "fmt.h"
#include "deck_manager.h"
#include "game.h"
#include "utils.h"

namespace ygo {

std::wstring WindBotPanel::absolute_deck_path{};
namespace {
HostInfo studioBotRoom{};
bool studioBotRoomKnown=false;
std::wstring StockOCGDeck(const WindBot& bot) {
    if(!studioBotRoomKnown || studioBotRoom.rule != static_cast<unsigned>(DuelAllowedCards::ALLOWED_CARDS_OCG_ONLY)
       || gdeckManager->GetLFListName(studioBotRoom.lflist)!=L"2026.10 OCG")
        return {};
    if(bot.deck.find_first_of(L"\\/:*?\"<>|")!=std::wstring::npos) return {};
    const auto p=Utils::ToPathString(epro::format(L"./WindBot/DecksOCG202610/{}.ydk",bot.deck));
    if(!mainGame->filesystem->existFile(p.c_str())) return {};
    return Utils::ToUnicodeIfNeeded(Utils::GetAbsolutePath(p));
}
bool CheckBotBeforeJoin(const std::wstring& path) {
    if(path.empty() || !studioBotRoomKnown) return true;
    Deck deck;
    const bool rituals=(studioBotRoom.duel_flag_high&(DUEL_EXTRA_DECK_RITUAL>>32))!=0;
    if(!DeckManager::LoadDeckFromFile(Utils::ToPathString(path),deck,true,
                                     rituals ? RITUAL_LOCATION::EXTRA : RITUAL_LOCATION::MAIN)) {
        mainGame->PopupMessage(L"找不到這副人機牌組。");
        return false;
    }
    auto err=DeckManager::CheckDeckSize(deck,studioBotRoom.sizes);
    if(err.type==DeckError::NONE && !studioBotRoom.no_check_deck_content)
        err=DeckManager::CheckDeckContent(deck,gdeckManager->GetLFList(studioBotRoom.lflist),
            static_cast<DuelAllowedCards>(studioBotRoom.rule),studioBotRoom.forbiddentypes,rituals);
    if(err.type==DeckError::NONE) return true;
    std::wstring label=L"未載入人機：牌組不符合這間房的規則。";
    if(err.type==DeckError::LFLIST || err.type==DeckError::CARDCOUNT)
        label=epro::format(L"未載入人機：《{}》張數超過這間房的禁限。",gDataManager->GetName(err.code));
    else if(err.code)
        label=epro::format(L"未載入人機：《{}》不符合這間房的卡池或規則。",gDataManager->GetName(err.code));
    mainGame->PopupMessage(label);
    return false;
}
}
void WindBotPanel::SetRoomDeckRules(const HostInfo& info,bool supported) {
    studioBotRoom=info;
    studioBotRoomKnown=supported;
}

int WindBotPanel::CurrentIndex() {
	int selected = cbBotDeck->getSelected();
	return selected >= 0 ? cbBotDeck->getItemData(selected) : selected;
}

int WindBotPanel::CurrentEngine() {
	int selected = cbBotEngine->getSelected();
	return selected >= 0 ? cbBotEngine->getItemData(selected) : selected;
}

void WindBotPanel::Refresh(int filterMasterRule, int lastIndex) {
	int oldIndex = CurrentIndex();
	int lastBot = oldIndex >= 0 ? oldIndex : lastIndex;
	cbBotDeck->clear();
	cbBotEngine->clear();
	genericEngineIdx = -1;
	int i = 0;
	for (const auto& bot : bots) {
		if(genericEngine == &bot)
			continue;
		if (filterMasterRule == 0 || bot.masterRules.find(filterMasterRule) != bot.masterRules.end()) {
			int newIndex = cbBotDeck->addItem(bot.name.data(), i);
			cbBotEngine->addItem(bot.name.data(), i);
			if(i == lastBot) {
				cbBotDeck->setSelected(newIndex);
				cbBotEngine->setSelected(newIndex);
			}
		}
		++i;
	}
	if(genericEngine) {
		genericEngineIdx = cbBotEngine->addItem(genericEngine->name.data(), i);
	}
	for(auto& file : Utils::FindFiles(EPRO_TEXT("./deck/"), { EPRO_TEXT("ydk") })) {
		file.erase(file.size() - 4);
		cbBotDeck->addItem(Utils::ToUnicodeIfNeeded(file).data(), i);
		i++;
	}
	UpdateEngine();
}

void WindBotPanel::UpdateDescription() {
	int index = CurrentIndex();
	if (index < 0) {
		deckProperties->setText(L"");
		return;
	}
	if (index >= (int)(bots.size() - (genericEngine != nullptr)) || index != CurrentEngine()) {
		deckProperties->setText(L"\u81ea\u8a02\u724c\u7d44\n\u4f7f\u7528\u901a\u7528\u51fa\u724c\u7b56\u7565\uff0c\u4e0d\u4e00\u5b9a\u61c2\u6bcf\u526f\u724c\u7684\u9023\u62db\u3002");
		return;
	}
	auto& bot = bots[index];
	std::wstring params = [&bot] {
		if(bot.difficulty != 0)
			return epro::format(gDataManager->GetSysString(2055), bot.difficulty);
		return std::wstring{ gDataManager->GetSysString(2056) };
	}();
	params.push_back(L'\n');
	if (bot.masterRules.size()) {
		std::wstring mr;
		for (auto rule : bot.masterRules) {
			if (mr.size())
				mr.push_back(L',');
			mr.append(epro::to_wstring(rule));
		}
		params.append(epro::format(gDataManager->GetSysString(2057), mr)).push_back(L'\n');
	}
	deckProperties->setText(params.data());
}

void WindBotPanel::UpdateEngine() {
	int index = CurrentIndex();
	if(index >= static_cast<int>(bots.size() - (genericEngine != nullptr))) {
		if(genericEngineIdx != -1)
			cbBotEngine->setSelected(genericEngineIdx);
		else
			cbBotEngine->setSelected(0);
	} else {
		cbBotEngine->setSelected(cbBotDeck->getSelected());
	}
	UpdateDescription();
}

bool WindBotPanel::LaunchSelected(int port, epro::wstringview pass) {
	UpdateEngine();
	int index = CurrentIndex();
	int engine = CurrentEngine();
	if (index < 0 || engine < 0) return false;
	const wchar_t* overridedeck = nullptr;
	std::wstring tmpdeck{};
	const auto maxsize = (int)(bots.size() - (genericEngine != nullptr));
	if(engine != index || index >= maxsize) {
		if(index >= maxsize) {
			tmpdeck = epro::format(L"{}/{}.ydk", absolute_deck_path, cbBotDeck->getItem(cbBotDeck->getSelected()));
			overridedeck = tmpdeck.data();
		} else {
			overridedeck = bots[index].deckfile.data();
		}
	}
    if(!overridedeck && index==engine && index<maxsize) {
        tmpdeck=bots[index].name.rfind(L"自訓｜",0)==0 ? bots[index].deckfile : StockOCGDeck(bots[index]);
        if(!tmpdeck.empty()) overridedeck=tmpdeck.c_str();
    }
    if(!tmpdeck.empty() && !CheckBotBeforeJoin(tmpdeck)) return true;
	// 1 = scissors, 2 = rock, 3 = paper
	auto res = bots[engine].Launch(port, pass, !chkMute->isChecked(), chkThrowRock->isChecked() * 2, overridedeck);
#if EDOPRO_WINDOWS
    if(res>0) ++studioOpeningBuiltinBots;
#endif
#if EDOPRO_LINUX || EDOPRO_MACOS
	if(res > 0)
		windbotsPids.push_back(res);
#endif
	return res;
}

std::wstring WindBotPanel::GetParameters(int port, epro::wstringview pass) {
	UpdateEngine();
	int index = CurrentIndex();
	int engine = CurrentEngine();
	if(index < 0 || engine < 0) return {};
	const wchar_t* overridedeck = nullptr;
	std::wstring tmpdeck{};
	const auto maxsize = (int)(bots.size() - (genericEngine != nullptr));
	if(engine != index || index >= maxsize) {
		if(index >= maxsize) {
			tmpdeck = epro::format(L"{}/{}.ydk", absolute_deck_path, cbBotDeck->getItem(cbBotDeck->getSelected()));
			overridedeck = tmpdeck.data();
		} else {
			overridedeck = bots[index].deckfile.data();
		}
	}
	// 1 = scissors, 2 = rock, 3 = paper
    if(!overridedeck && index==engine && index<maxsize) {
        tmpdeck=bots[index].name.rfind(L"自訓｜",0)==0 ? bots[index].deckfile : StockOCGDeck(bots[index]);
        if(!tmpdeck.empty()) overridedeck=tmpdeck.c_str();
    }
	return bots[engine].GetLaunchParameters(port, pass, !chkMute->isChecked(), chkThrowRock->isChecked() * 2, overridedeck);
}

}
