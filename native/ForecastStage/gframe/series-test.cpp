#include "studio_match_opening.h"
#include <sstream>
#include <nlohmann/json.hpp>
#include <irrlicht.h>
#include "client_updater.h"
#include "game_config.h"
#include "repo_manager.h"
#include "image_downloader.h"
#include "config.h"
#include "game.h"
#include "studio_season_entry.h"
#include "client_card.h"
#include "studio_room_return.h"
#include "server_lobby.h"
#include "sound_manager.h"
#include "image_manager.h"
#include "data_manager.h"
#include "deck_manager.h"
#include "Base64.h"
#include "dllinterface.h"
#include "replay.h"
#include "materials.h"
#include "duelclient.h"
#include "netserver.h"
#include "replay_mode.h"
#include "studio_match_axes.h"
#include "studio_replay_presentation.h"
#include "studio_live_duel.h"
#include "studio_replay_explanation.h"
#include "studio_glossary.h"
#include "studio_beginner_data.h"
#include "core_utils.h"
#include "single_mode.h"
#include "CGUICustomCheckBox/CGUICustomCheckBox.h"
#include "CGUICustomTable/CGUICustomTable.h"
#include "CGUICustomTabControl/CGUICustomTabControl.h"
#include "CGUISkinSystem/CGUISkinSystem.h"
#include "CGUICustomContextMenu/CGUICustomContextMenu.h"
#include "CGUICustomContextMenu/CGUICustomMenu.h"
#include "CGUICustomText/CGUICustomText.h"
#include "CGUIFileSelectListBox/CGUIFileSelectListBox.h"
#include "CProgressBar/CProgressBar.h"
#include "ResizeablePanel/ResizeablePanel.h"
#include "CGUITTFont/CGUITTFont.h"
#include "CGUIImageButton/CGUIImageButton.h"
#include "logging.h"
#include "utils_gui.h"
#include "custom_skin_enum.h"
#include "joystick_wrapper.h"
#include "CGUIWindowedTabControl/CGUIWindowedTabControl.h"
#include "file_stream.h"
#include "porting.h"
#include "fmt.h"
#if EDOPRO_WINDOWS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#if EDOPRO_ANDROID || EDOPRO_IOS
#include "CGUICustomComboBox/CGUICustomComboBox.h"
#define EnableMaterial2D(enable) driver->enableMaterial2D(enable)
#define DispatchQueue() porting::dispatchQueuedMessages()
#else
#define EnableMaterial2D(enable) ((void)0)
#define DispatchQueue() ((void)0)
#endif

#if IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9
#define ClearZBuffer(driver) do {driver->clearBuffers(irr::video::ECBF_DEPTH);} while(0)
#else
#define ClearZBuffer(driver) do {driver->clearZBuffer();} while(0)
#endif

constexpr int CARD_IMG_WRAPPER_H_PADDING = 10;
constexpr int CARD_IMG_WRAPPER_V_PADDING = 9;
constexpr int CARD_IMG_WRAPPER_WIDTH = CARD_IMG_WIDTH + CARD_IMG_WRAPPER_H_PADDING * 2;
constexpr int CARD_IMG_WRAPPER_HEIGHT = CARD_IMG_HEIGHT + CARD_IMG_WRAPPER_V_PADDING * 2;
constexpr float CARD_IMG_WRAPPER_ASPECT_RATIO = ((float)CARD_IMG_WRAPPER_WIDTH) / ((float)CARD_IMG_WRAPPER_HEIGHT);

uint16_t PRO_VERSION = 0x1354;

namespace {
#if EDOPRO_WINDOWS
// A regular 1 ms sleep can round to ~16 ms on Windows. Use a per-thread
// high-resolution waitable timer when a >60 FPS cap is selected instead.
class FrameWaitTimer {
	HANDLE timer = nullptr;
	bool tried = false;
public:
	~FrameWaitTimer() { if(timer) CloseHandle(timer); }
	bool WaitOneMillisecond() {
		if(!tried) {
			tried = true;
			constexpr DWORD high_resolution = 0x00000002;
			timer = CreateWaitableTimerExW(nullptr, nullptr, high_resolution, TIMER_MODIFY_STATE | SYNCHRONIZE);
		}
		if(!timer)
			return false;
		LARGE_INTEGER due{};
		due.QuadPart = -10000;
		return SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)
			&& WaitForSingleObject(timer, 50) == WAIT_OBJECT_0;
	}
};
#endif
template<typename T>
inline T AlignElementWithParent(T elem) {
	elem->setAlignment(irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE);
	return elem;
}
}

namespace ygo {
bool studioLabView=false;
// Protected by gMutex. 1 = playing first game of series, 2 = launch sequel.
int studioSeries = 0;
bool LoadStudioGame(const epro::path_string& path);
static std::vector<epro::path_string> pendingGames;
static bool StartNextStudioGame() {
    studioSeries=0;
    if(pendingGames.empty()) return false;
    const auto path=pendingGames.front();
    pendingGames.erase(pendingGames.begin());
    if(!LoadStudioGame(path)){
        pendingGames.clear();
        return false;
    }
    if(!pendingGames.empty()) studioSeries=1;
    return true;
}

#include "studio_guide_summary.h"
// The UI stays native. The existing data-science code runs on demand without a second window.
#if EDOPRO_WINDOWS
namespace {
constexpr int StudioOpen=191200,StudioBack=191201,StudioScan=191202,StudioTrain=191203,StudioCsv=191204,StudioPredict=191205,
	StudioTimelineOpen=191206,StudioTimelineBack=191207,StudioTimelinePrev=191208,StudioTimelineNext=191209,StudioTimelineList=191210;
constexpr int StudioTournament=191211,StudioTournamentAuto=191212,StudioTournamentPlay=191213,StudioTournamentCache=191214,StudioFocusedDeck=191234,StudioFocusedReplay=191235;
constexpr int StudioEnter=191215,StudioShowDecks=191216,StudioShowReplays=191217,StudioEventList=191218,
	StudioDeckList=191219,StudioMatchList=191220,StudioCopyDeck=191221,StudioSpectate=191230,StudioWatchPrev=191231,StudioWatchNext=191232,StudioWatchPlay=191233;
constexpr int StudioSchoolOpen=191236,StudioSchoolBack=191237,StudioSchoolRead=191238,StudioSchoolTrain=191239,
    StudioSchoolExport=191240,StudioSchoolPredict=191241;
constexpr int StudioBeginner=191244,StudioBeginnerBack=191245,StudioBeginnerNext=191246,StudioBeginnerReset=191247,
    StudioBeginnerChoice=191248,StudioBeginnerPractice=191251;
constexpr int StudioGuideNext=191255,StudioGuideGlossary=191256,StudioGuideGlossaryBack=191257,StudioGuideTerms=191258;
constexpr int StudioGuideLessons=12,StudioGuideFullDuel=13;
int studioGuideStage=0,studioGuideQueued=0;
bool studioGuideRetry=false;
irr::u32 studioGuideAdvanceStart=0;
StudioGuideSummary studioGuideSummary;
irr::core::recti studioGuideSummaryRect;
bool studioGuideDone=false,studioGuideEnded=false,studioGuideLockEnd=false;
std::wstring studioGuideInstructions,studioGuideFeedback;
int studioGuideBanner=0; // 1 opening premise, 2 turn phases, 3 current tutorial instruction
constexpr int StudioGuideFadeMs=200;
int studioGuideBannerLevel=0;
bool studioGuideBannerOut=false;
irr::u32 studioGuideBannerTick=0;
void studioResetGuideBannerFade() {
    studioGuideSummary={};
    studioGuideBannerLevel=0;
    studioGuideBannerOut=false;
    studioGuideBannerTick=0;
}
bool studioGuideOpeningIntro=false;
wchar_t studioGuideFocus=0;
uint32_t studioGuideFocusCard=0;

irr::gui::IGUIButton *studioGuideNext=nullptr, *studioGuideGlossary=nullptr;
irr::gui::IGUIWindow* studioGuideGlossaryWindow=nullptr;
irr::gui::IGUIListBox* studioGuideTerms=nullptr;
irr::gui::IGUIStaticText* studioGuideDefinition=nullptr;

irr::gui::IGUIWindow* beginnerWindow=nullptr;
irr::gui::IGUIStaticText *beginnerProgress=nullptr,*beginnerTitle=nullptr,*beginnerLesson=nullptr,
    *beginnerScenario=nullptr,*beginnerFeedback=nullptr;
irr::gui::IGUIButton *beginnerChoices[3]{}, *beginnerNext=nullptr,*beginnerPractice=nullptr;
int beginnerStep=0;
bool beginnerSolved=false,beginnerFromIntro=false;
constexpr unsigned seasonColors[]={0xff9170f4,0xff28c9e3,0xfff5c657,0xffef7891,0xff45d2a2,0xff77aaff,0xff536177};
#include "studio_season.h"
struct MeterView {
    unsigned generation=0,start=0,last=0;
    int prior=-1;
    unsigned stamp=0;
    StudioBuilds builds{};
    StudioForecast forecast{};
    double displayed=500;
    bool construction=false, neutral=true, active=false;
    std::array<std::wstring,2> names;
};
MeterView meterView;

// Labels belong to one replay, including its actual post-side composition.
static void applyEventDeckNames(MeterView& view) {
    auto& replay=ReplayMode::cur_replay;
    const auto* saved=replay.GetStudioOpeningDecks();
    if(!saved) return;
    const auto path=replay.GetReplayName();
    if(path.find(EPRO_TEXT("./studio/Simulated/"))!=0) return;
    try {
        FileStream f{path+EPRO_TEXT(".labels.json"),FileStream::in};
        if(f.fail()) return;
        nlohmann::json labels;
        f>>labels;
        std::array<std::wstring,2> names;
        for(unsigned i=0;i<2;++i) {
            const auto& item=labels.at(i);
            const auto& deck=(*saved)[i];
            auto main=deck.main_deck;
            auto extra=deck.extra_deck;
            std::sort(main.begin(),main.end());
            std::sort(extra.begin(),extra.end());
            if(item.at("main")!=main || item.at("extra")!=extra) return;
            names[i]=BufferIO::DecodeUTF8(item.at("label").get<std::string>());
            if(names[i].empty() || names[i].size()>80 || names[i].find_first_of(L"\r\n")!=std::wstring::npos) return;
        }
        view.names=std::move(names);
    } catch(const std::exception&) {
        // A missing or outdated descriptor falls back to native card recognition.
    }
}

void loadReplayMeter(MeterView& view) {
    auto& replay=ReplayMode::cur_replay;
    view.stamp=replay.pheader.base.timestamp;
    const auto* saved=replay.GetStudioOpeningDecks();
    if(!saved) return;
    std::array<StudioSeriesAnalysis,2> profiles;
    std::array<StudioSeriesDeck,2> decks;
    for(unsigned i=0;i<2;++i) {
        const auto& deck=(*saved)[i];
        StudioOpeningDeck ids{deck.main_deck,deck.extra_deck,{}};
        view.builds[i]=studioIdentify(ids[0]);
        auto& series=decks[i];
        for(unsigned z=0;z<2;++z) for(const auto id:ids[z]) {
            const auto* card=gDataManager->GetCardData(id);
            if(card) series[z].push_back({id,card->alias?card->alias:id,card->setcodes});
        }
        profiles[i]=StudioAnalyzeSeries(series,ids);
        auto& name=view.names[i];
        for(const auto& axis:profiles[i].axes) if(axis.independent) {
            auto label=gDataManager->GetSetName(axis.tag);
            if(label.empty()) continue;
            if(!name.empty()) { name+=L"等"; break; }
            name=std::wstring(label);
        }
    }
    const auto& stored=replay.StudioStoredOpening();
    if(stored) {
        view.prior=stored->value;
        view.names=stored->axes;
    } else view.prior=StudioFamilyPrior(profiles[0],profiles[1],int(replay.pheader.base.timestamp/86400));
    if(view.prior<0) {
        view.prior=StudioConstructionPrior(decks[0],profiles[0],decks[1],profiles[1]);
        view.construction=view.prior>=0;
    }
}



irr::gui::IGUIWindow* studioSchoolWindow=nullptr;
irr::gui::IGUIStaticText* studioSchoolReport=nullptr;
irr::gui::IGUIEditBox* studioSchoolFeatures[4]{};
bool studioSchoolPending=false;
bool studioSchoolAction(int action) { return action>=StudioSchoolRead && action<=StudioSchoolPredict; }
struct StudioExportEntry { std::wstring zone, count, code, name; };
struct StudioDeckRecord {
	std::wstring display;
	std::vector<std::wstring> cards;
	std::vector<StudioExportEntry> exportCards;
};
struct StudioMatchRecord { std::wstring display, file; };
struct StudioEventRecord {
	std::wstring day, title, source;
	std::vector<StudioDeckRecord> decks;
	std::vector<StudioMatchRecord> matches;
	std::wstring spectator,eventKey,replayStatus;
};
std::vector<StudioEventRecord> studioEventRows;
irr::gui::IGUIListBox *studioEvents=nullptr, *studioDeckList=nullptr, *studioCardList=nullptr, *studioMatchList=nullptr;
irr::gui::IGUIButton *studioNav=nullptr, *studioEnter=nullptr, *studioDecks=nullptr,
	*studioReplays=nullptr, *studioPlay=nullptr, *studioCopy=nullptr;
irr::gui::IGUIStaticText *studioHeading=nullptr, *studioHint=nullptr, *studioStatus=nullptr;
int studioTournamentView=0, studioSelectedEvent=-1;
int studioPendingPage=0;
std::wstring studioFocusKey;
irr::gui::IGUIButton *studioWatchButton=nullptr,*studioWatchPrev=nullptr,*studioWatchNext=nullptr,*studioWatchPlay=nullptr;
irr::gui::IGUIStaticText *studioWatchTop=nullptr,*studioWatchBottom=nullptr,*studioWatchTime=nullptr;
irr::gui::IGUIImage* studioWatchImage=nullptr;
irr::video::IVideoDriver* studioWatchDriver=nullptr;
struct WatchFrame {std::wstring image,time,mode,lpA,lpB,a,b; unsigned long long stamp=0;};
std::vector<WatchFrame> studioWatchRows;
size_t studioWatchIndex=0;
unsigned long long studioWatchNextTick=0;
std::wstring studioWatchStatus;
void selectStudioWatchFrame() {
	const bool have=studioWatchIndex<studioWatchRows.size();
	studioWatchImage->setImage(nullptr);
	studioWatchPrev->setEnabled(have && studioWatchIndex>0);
	studioWatchNext->setEnabled(have && studioWatchIndex+1<studioWatchRows.size());
	studioWatchPlay->setEnabled(have && studioWatchIndex+1<studioWatchRows.size() &&
		studioWatchRows[studioWatchIndex].mode!=L"sparse" && studioWatchRows[studioWatchIndex+1].mode!=L"sparse");
	studioWatchPlay->setText(studioWatchNextTick ? L"暫停" : L"播放");
	if(!have) {
		studioWatchTop->setText(L"");
		studioWatchBottom->setText(L"");
		studioWatchTime->setText(L"");
		return;
	}
	const auto& r=studioWatchRows[studioWatchIndex];
	const auto lp=[](const auto& s) { return s==L"?" ? std::wstring(L"LP 未辨識") : (L"LP "+s); };
	studioWatchTop->setText((r.b+L"   "+lp(r.lpB)).c_str());
	studioWatchBottom->setText((r.a+L"   "+lp(r.lpA)).c_str());
	auto indicator=r.mode==L"sparse" ? L"｜不連續的已觀察盤面" : r.mode==L"gap" ? L"｜鏡頭未顯示可驗證盤面" : L"｜只據公開畫面";
	studioWatchTime->setText((r.time+indicator+L"   "+std::to_wstring(studioWatchIndex+1)+L"/"+std::to_wstring(studioWatchRows.size())).c_str());
	const auto path=Utils::ToPathString(L"replay/Spectator/frames/"+r.image);
	if(auto* img=studioWatchDriver->getTexture(path.c_str())) studioWatchImage->setImage(img);
}
unsigned long long studioWatchDelay() {
	if(studioWatchIndex+1>=studioWatchRows.size()) return 0;
	const auto& a=studioWatchRows[studioWatchIndex];
	const auto& b=studioWatchRows[studioWatchIndex+1];
	if(a.mode==L"sparse" || b.mode==L"sparse" || b.stamp<a.stamp) return 0;
	return std::clamp(b.stamp-a.stamp,250ULL,2800ULL);
}
struct Observation {
    int seconds=0;
    std::array<int,2> life{},banner{};
    // -1 unobserved, 0 occupied but unknown, positive verified card.
    std::array<int,20> slots{};
};
struct Broadcast {
    std::vector<Observation> frames;
    std::array<std::wstring,2> players;
    std::array<int,2> mains{},extras{};
    int index=-1,prior=500;
    bool singleStep=false,paused=false,reverse=false,hasPrior=false;
    unsigned speed=1;
    ULONGLONG next=0;
    std::wstring title,notice;
    StudioMomentum momentum;
    void load(const nlohmann::json& j) {
        title=BufferIO::DecodeUTF8(j.at("title").get<std::string>());
        std::array<StudioSeriesDeck,2> lists;
        std::array<StudioSeriesAnalysis,2> profiles;
        for(unsigned i=0;i<2;++i){
            players[i]=BufferIO::DecodeUTF8(j.at("players").at(i).get<std::string>());
            StudioOpeningDeck ids{};
            for(unsigned z=0;z<2;++z){
                for(auto& c:j.at("decks").at(i).at(z)){
                    const auto id=c.get<uint32_t>();
                    if(ids[z].size()>=size_t(z?15:60))throw std::runtime_error("deck");
                    ids[z].push_back(id);
                    const auto* card=gDataManager->GetCardData(id);
                    if(card)lists[i][z].push_back({id,card->alias?card->alias:id,card->setcodes});
                }
            }
            mains[i]=int(ids[0].size());extras[i]=int(ids[1].size());
            profiles[i]=StudioAnalyzeSeries(lists[i],ids);
        }
        if(mains[0]>=40 && mains[1]>=40 && profiles[0].complete && profiles[1].complete){
            const int p=StudioConstructionPrior(lists[0],profiles[0],lists[1],profiles[1]);
            if(p>=0){prior=p;hasPrior=true;}
        }
        for(const auto& row:j.at("frames")){
            Observation r;
            r.seconds=row.at(0).get<int>();
            r.life=row.at(1).get<std::array<int,2>>();
            r.banner=row.at(2).get<std::array<int,2>>();
            r.slots=row.at(3).get<std::array<int,20>>();
            if(r.seconds<0 || r.seconds>864000 || frames.size()>=20000)throw std::runtime_error("time");
            for(auto& n:r.life)if(n<0 || n>99999)n=-1;
            for(auto& n:r.banner)if(n<=0 || !gDataManager->GetCardData(n))n=0;
            for(auto& n:r.slots)if(n>0 && !gDataManager->GetCardData(n))n=0;
            frames.push_back(r);
        }
        if(frames.empty())throw std::runtime_error("frames");
    }
};
Broadcast castGame;
irr::gui::IGUIStaticText *castPanel=nullptr,*castClock=nullptr;
irr::gui::IGUIButton *castPause=nullptr,*castRate=nullptr;

void readStudioWatch() {
	studioWatchRows.clear();
	studioWatchIndex=0;
	studioWatchNextTick=0;
	studioWatchStatus=L"尚無可驗證的盤面。程式會在背景再檢查，不用手動同步。";
	HANDLE f=CreateFileW(studioLabView ? L"replay\\Spectator\\lab.tsv" : L"replay\\Spectator\\ycs-houston-2025.tsv",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
						 nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
	std::wstring source;
	if(f!=INVALID_HANDLE_VALUE) {
		LARGE_INTEGER size{};
		if(GetFileSizeEx(f,&size) && size.QuadPart>0 && size.QuadPart<=2000000) {
			std::vector<char> buf(static_cast<size_t>(size.QuadPart));
			DWORD got=0;
			if(ReadFile(f,buf.data(),static_cast<DWORD>(buf.size()),&got,nullptr) && got) {
				const auto count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf.data(),got,nullptr,0);
				if(count>0) {
					source.resize(count);
					MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf.data(),got,&source[0],count);
				}
			}
		}
		CloseHandle(f);
	}
	size_t from=0;
	while(from<source.size()) {
		const auto end=source.find(L'\n',from);
		auto line=source.substr(from,end==std::wstring::npos ? end : end-from);
		if(!line.empty() && line.back()==L'\r') line.pop_back();
		if(!from) studioWatchStatus=line;
		else {
			std::vector<std::wstring> cells;
			for(size_t p=0;;) {
				const auto tab=line.find(L'\t',p);
				cells.push_back(line.substr(p,tab==std::wstring::npos ? tab : tab-p));
				if(tab==std::wstring::npos) break;
				p=tab+1;
			}
			if(cells.size()==8 && cells[0].size()==32 && cells[0].compare(0,4,L"dsr-")==0 &&
				cells[0].compare(28,4,L".jpg")==0 &&
				cells[0].substr(4,24).find_first_not_of(L"0123456789abcdef")==std::wstring::npos &&
				!cells[1].empty() && cells[1].size()<=10 && cells[1].find_first_not_of(L"0123456789")==std::wstring::npos)
				studioWatchRows.push_back({cells[0],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7],std::stoull(cells[1])});
		}
		if(end==std::wstring::npos) break;
		from=end+1;
	}
	selectStudioWatchFrame();
}
bool studioTournamentReturn=false;
StudioEventRecord* studioCurrentEvent() {
	if(studioSelectedEvent<0 || static_cast<size_t>(studioSelectedEvent)>=studioEventRows.size()) return nullptr;
	return &studioEventRows[studioSelectedEvent];
}
void studioFillCards() {
	studioCardList->clear();
	studioCopy->setEnabled(false);
	const auto* e=studioCurrentEvent();
	const auto n=studioDeckList->getSelected();
	if(!e || n<0 || static_cast<size_t>(n)>=e->decks.size()) return;
	const auto& record=e->decks[n];
	const auto& cards=record.cards;
	studioCopy->setEnabled(!record.exportCards.empty());
	if(cards.empty()) studioCardList->addItem(L"來源尚未提供可讀取的完整牌表。");
	for(const auto& s:cards) studioCardList->addItem(s.c_str());
}
void setStudioTournamentView(int view) {
	studioTournamentView=view;
	studioStatus->setVisible(view==0);
	studioEvents->setVisible(view==0);
	studioEnter->setVisible(view==0);
	studioHeading->setVisible(view!=0);
	studioHint->setVisible(view!=0);
	studioDecks->setVisible(view==1);
	studioReplays->setVisible(view==1);
	studioWatchButton->setVisible(false);
	studioWatchPrev->setVisible(view==4);
	studioWatchNext->setVisible(view==4);
	studioWatchPlay->setVisible(view==4);
	studioWatchTop->setVisible(view==4);
	studioWatchBottom->setVisible(view==4);
	studioWatchTime->setVisible(view==4);
	studioWatchImage->setVisible(view==4);
	if(view!=4) studioWatchNextTick=0;
	studioDeckList->setVisible(view==2);
	studioCopy->setVisible(view==2);
	studioCardList->setVisible(view==2);
	studioMatchList->setVisible(view==3);
	studioPlay->setVisible(view==3);
	studioNav->setText(view==0 ? L"回到主選單" : view==1 ? L"回賽事清單" : L"回賽事詳情");
	const auto* e=studioCurrentEvent();
	if(view==0 || !e) return;
	const std::wstring title=e->day+L"｜"+e->title+L"\n來源："+e->source;
	studioHeading->setText(title.c_str());
	if(view==1) {
		const auto count=L"公開構築 "+std::to_wstring(e->decks.size())+L" 副｜可觀戰 .yrp "+std::to_wstring(e->matches.size())+L" 場";
		studioHint->setText(count.c_str());
	}
	if(view==2) {
		studioHint->setText(e->decks.empty() ? L"這場賽事沒有已公開的構築。" :
			L"顯示已核對的冠軍戰雙方牌表，可選取並複製。");
		studioDeckList->clear();
		for(const auto& d:e->decks) studioDeckList->addItem(d.display.c_str());
		if(!e->decks.empty()) studioDeckList->setSelected(0);
		studioFillCards();
	}
	if(view==3) {
		studioHint->setText(e->matches.empty() ?
			(e->replayStatus.empty() ? L"正在找同一場官方影片，並檢查可播放回放…" : e->replayStatus.c_str()) :
			L"選擇一份可觀戰的 .yrp。");
		studioMatchList->clear();
		for(const auto& m:e->matches) studioMatchList->addItem(m.file.c_str());
		if(!e->matches.empty()) studioMatchList->setSelected(0);
		studioPlay->setEnabled(!e->matches.empty());
	}
}
void setStudioTournamentData(const std::wstring& raw) {
	if(raw.empty()) {
		studioStatus->setText(L"賽事資料讀取失敗，請重新同步。");
		return;
	}
	std::wstring oldTitle, oldDay;
	if(const auto* e=studioCurrentEvent()) { oldTitle=e->title; oldDay=e->day; }
	const int saved=studioTournamentView;
	size_t from=0;
	std::vector<StudioEventRecord> rows;
	while(from<raw.size()) {
		const auto stop=raw.find(L'\n',from);
		auto line=raw.substr(from,stop==std::wstring::npos ? stop : stop-from);
		if(!line.empty() && line.back()==L'\r') line.pop_back();
		if(from==0) studioStatus->setText(line.c_str());
		else if(line.find(L'\t')==std::wstring::npos && rows.empty()) {
			const auto status=std::wstring(studioStatus->getText())+L"\n"+line;
			studioStatus->setText(status.c_str());
		}
		else {
			std::vector<std::wstring> cols;
			size_t p=0;
			for(;;) {
				const auto tab=line.find(L'\t',p);
				cols.push_back(line.substr(p,tab==std::wstring::npos ? tab : tab-p));
				if(tab==std::wstring::npos) break;
				p=tab+1;
			}
			if((cols.size()==4 || cols.size()==5) && cols[0]==L"E")
				rows.push_back({cols[1],cols[2],cols[3],{},{},{},cols.size()==5 ? cols[4] : L"",{} });
			else if(!rows.empty()) {
				auto& e=rows.back();
				if(cols.size()==2 && cols[0]==L"S") e.spectator=cols[1];
				if(cols.size()==2 && cols[0]==L"T") e.replayStatus=cols[1];
				if(cols.size()==5 && cols[0]==L"D") e.decks.push_back({cols[1]+L"｜"+cols[2]+L"  "+cols[3],{},{}});
				if(cols.size()==2 && cols[0]==L"C" && !e.decks.empty()) e.decks.back().cards.push_back(cols[1]);
				if(cols.size()==5 && cols[0]==L"X" && !e.decks.empty())
					e.decks.back().exportCards.push_back({cols[1],cols[2],cols[3],cols[4]});
				if(cols.size()==3 && cols[0]==L"R" && cols[2].size()>4 &&
					cols[2].substr(cols[2].size()-4)==L".yrp" && cols[2].find_first_of(L"\\/:*?\"<>|")==std::wstring::npos)
					e.matches.push_back({cols[1],cols[2]});
			}
		}
		if(stop==std::wstring::npos) break;
		from=stop+1;
	}
	if(rows.empty() && !studioEventRows.empty() && raw.rfind(L"符合條件賽事 ",0)!=0) return;
	studioSelectedEvent=-1;
	studioEventRows=std::move(rows);
	studioEvents->clear();
	for(const auto& e:studioEventRows) {
		auto shown=e.day+L"｜"+e.title+L"  ["+std::to_wstring(e.decks.size())+L" 構築 / "+std::to_wstring(e.matches.size())+L" 回放]";
		if(e.title==oldTitle && e.day==oldDay) studioSelectedEvent=static_cast<int>(studioEvents->getItemCount());
		studioEvents->addItem(shown.c_str());
	}
	if(studioSelectedEvent>=0) studioEvents->setSelected(studioSelectedEvent);
	studioEnter->setEnabled(!studioEventRows.empty());
	setStudioTournamentView(studioSelectedEvent>=0 ? saved : 0);
}

unsigned long long nextStudioTournamentCheck=0;
int studioWorkerAction=0;
}

void Game::InitStudioTimeline() {
	env->addButton(Scale(360,325,460,350),wReplay,StudioTimelineOpen,L"回放分析");
	studioTimeline=env->addWindow(Scale(178,100,846,530),false,L"回放逐手分析");
	studioTimeline->getCloseButton()->setVisible(false);
	studioTimeline->setVisible(false);
	studioTimelineHeader=env->addStaticText(L"",Scale(14,34,653,62),false,false,studioTimeline);
	studioSteps=env->addListBox(Scale(14,67,300,361),studioTimeline,StudioTimelineList,true);
	studioSteps->setItemHeight(Scale(19));
	studioDetail=env->addStaticText(L"",Scale(316,68,647,230),false,true,studioTimeline);
	env->addButton(Scale(314,331,418,361),studioTimeline,StudioTimelinePrev,L"上一手");
	env->addButton(Scale(428,331,526,361),studioTimeline,StudioTimelineNext,L"下一手");
	env->addButton(Scale(534,373,650,407),studioTimeline,StudioTimelineBack,L"返回回放庫");
}
void Game::SelectStudioStep(int index) {
	if(index<0 || static_cast<size_t>(index)>=studioStepText.size()) return;
	studioSteps->setSelected(index);
	studioDetail->setText(studioStepText[index].c_str());
	studioShownScore=studioStepScores[index];
}
void Game::DrawStudioTimeline() {
	if(!studioTimeline || !studioTimeline->isVisible() || studioShownScore<0) return;
	auto p=studioTimeline->getAbsolutePosition().UpperLeftCorner;
	const int left=p.X+Scale(316), right=p.X+Scale(644);
	const int middle=left+(right-left)*studioShownScore/1000;
	const int top=p.Y+Scale(266), bottom=top+Scale(11);
	driver->draw2DRectangle(0xffc1a5f0,{left,top,right,bottom});
	if(middle>left)
		driver->draw2DRectangle(0xffefc888,{left,top,middle,bottom});
	driver->draw2DLine({(left+right)/2,top},{(left+right)/2,bottom},0xfff7f1ff);
}
bool Game::StudioTimelineSelection(int id) {
	if(id!=StudioTimelineList) return false;
	SelectStudioStep(studioSteps->getSelected());
	return true;
}
void Game::FinishStudioTimeline(std::wstring text) {
	studioStepText.clear();
	studioStepScores.clear();
	studioSteps->clear();
	studioShownScore=-1;
	if(text.rfind(L"TIMELINE\t",0)!=0) {
		studioTimelineHeader->setText(L"這份回放無法分析");
		studioDetail->setText(text.empty() ? L"沒有分析結果。" : text.c_str());
		return;
	}
	std::wistringstream stream(text);
	std::wstring line;
	std::getline(stream,line);
	studioTimelineHeader->setText(line.substr(9).c_str());
	while(std::getline(stream,line)) {
		const auto a=line.find(L'\t');
		if(a==std::wstring::npos) continue;
		const auto b=line.find(L'\t',a+1);
		if(b==std::wstring::npos) continue;
		try {
			const int score=std::clamp(std::stoi(line.substr(0,a)),-1,1000);
			studioSteps->addItem(line.substr(a+1,b-a-1).c_str());
			studioStepText.push_back(line.substr(b+1));
			studioStepScores.push_back(score);
		} catch(const std::exception&) {}
	}
	if(studioStepText.empty()) studioDetail->setText(L"這份回放沒有可顯示的事件。");
	else SelectStudioStep(0);
}


namespace {
void DrawStudioGlossary(irr::IrrlichtDevice* device,irr::gui::IGUIEnvironment* env,
                        irr::video::IVideoDriver* driver,irr::gui::IGUIStaticText* text,irr::gui::IGUIListBox* log) {
	static const StudioTerm* previous=nullptr;
	static unsigned long long since=0;
	const auto pos=device->getCursorControl()->getPosition();
	const auto* under=env->getRootGUIElement()->getElementFromPoint(pos);
	const wchar_t* line=nullptr;
	irr::s32 caret=-1;
	auto* skin=env->getSkin();
	auto* font=skin?skin->getFont():nullptr;
	if(font && under==text) {
		line=static_cast<irr::gui::CGUICustomText*>(text)->getTextAtPoint(pos,caret);
	} else if(font && under==log) {
		const auto row=log->getItemAt(pos.X,pos.Y);
		const auto x=pos.X-log->getAbsolutePosition().UpperLeftCorner.X-7;
		if(row>=0 && row<static_cast<irr::s32>(log->getItemCount()) && x>=0) {
			line=log->getListItem(row);
			if(line && x<static_cast<irr::s32>(font->getDimension(line).Width))
				caret=font->getCharacterFromPos(line,x+1);
		}
	}
	const auto* term=line && caret>=0 ? StudioTermAt(line,caret) : nullptr;
	const auto now=GetTickCount64();
	if(term!=previous) {
		previous=term;
		since=now;
	}
	if(!term || now-since<330 || !font) return;
	using irr::core::recti;
	const auto size=driver->getScreenSize();
	const int screenW=size.Width, screenH=size.Height;
	const int lineH=std::max(15,static_cast<int>(font->getDimension(L"A").Height)+4);
	const int edge=std::max(6,lineH/2);
	const int maxWidth=std::min(screenW-2*edge,lineH*23);
	if(maxWidth<80) return;
	std::wstring title(term->term);
	std::vector<std::wstring> rows;
	std::wstring row;
	for(wchar_t wc:term->help) {
		row.push_back(wc);
		if(row.size()>1 && int(font->getDimension(row.c_str()).Width)>maxWidth-2*edge) {
			row.pop_back();
			rows.push_back(row);
			row.assign(1,wc);
		}
	}
	if(!row.empty()) rows.push_back(row);
	int w=static_cast<int>(font->getDimension(title.c_str()).Width);
	for(const auto& t:rows) w=std::max(w,static_cast<int>(font->getDimension(t.c_str()).Width));
	w+=2*edge;
	const int h=lineH*(1+static_cast<int>(rows.size()))+2*edge;
	if(w>=screenW || h>=screenH) return;
	const int left=std::clamp(pos.X+14,0,screenW-w);
	const int top=std::clamp(pos.Y+20+h>screenH?pos.Y-h-10:pos.Y+20,0,screenH-h);
	driver->draw2DRectangle(0xff74618e,recti(left,top,left+w,top+h));
	driver->draw2DRectangle(0xff181523,recti(left+1,top+1,left+w-1,top+h-1));
	int y=top+edge;
	font->draw(title.c_str(),recti(left+edge,y,left+w-edge,y+lineH),0xffefd889);
	y+=lineH;
	for(const auto& t:rows) {
		font->draw(t.c_str(),recti(left+edge,y,left+w-edge,y+lineH),0xffffffff);
		y+=lineH;
	}
}
}

static void updateStudioBeginner() {
    constexpr int total=static_cast<int>(sizeof(studioBeginnerLessons)/sizeof(studioBeginnerLessons[0]));
    const bool done=beginnerStep>=total;
    beginnerProgress->setText((done ? std::wstring(L"新手路線已完成") :
        epro::format(L"基本規則與練習　{} / {}",beginnerStep+1,total)).c_str());
    beginnerPractice->setVisible(done);
    beginnerNext->setVisible(!done);
    beginnerNext->setEnabled(false);
    for(auto* button:beginnerChoices) button->setVisible(!done);
    beginnerFeedback->setOverrideColor(irr::video::SColor(0xffa9c2ea));
    if(done) {
        beginnerTitle->setText(L"你已經會打一場基礎決鬥了");
        beginnerLesson->setText(L"記住三件事：先確認目前階段、看清楚卡片的發動條件、連鎖最後加入的效果先處理。");
        beginnerScenario->setText(L"下一步：到「區域網路與電腦對戰」建立本機房間，加入人機。開一場慢慢看，在卡片資訊讀效果，再試著做出自己的第一個回合。");
        beginnerFeedback->setText(L"下次忘記時，可以從主頁重新進入，或按下「重新練習」。");
        return;
    }
    const auto& lesson=studioBeginnerLessons[beginnerStep];
    beginnerTitle->setText(lesson.title);
    beginnerLesson->setText(lesson.lesson);
    beginnerScenario->setText(lesson.scenario);
    beginnerFeedback->setText(beginnerSolved ? lesson.why : L"選一個你要採取的動作。答錯可以重試。");
    for(int i=0;i<3;++i) {
        beginnerChoices[i]->setText(epro::format(L"{}　{}",i+1,lesson.options[i]).c_str());
        beginnerChoices[i]->setEnabled(!beginnerSolved);
    }
    beginnerNext->setEnabled(beginnerSolved);
}

void Game::OpenStudioBeginner(bool fromIntro) {
    beginnerFromIntro=fromIntro;
    studioIntro=0;
    studioFade=0;
    StartStudioDuelGuide(StudioGuideFullDuel);
}
void Game::StartStudioDuelGuide(int lesson) {
    if(lesson<1 || lesson>StudioGuideFullDuel) return;
    studioGuideStage=lesson;
    studioGuideQueued=0;
    studioGuideRetry=false;
    studioGuideEnded=false;
    studioGuideDone=false;
    studioGuideLockEnd=false;
    studioGuideFeedback.clear();
    studioGuideInstructions=L"正在佈置練習場…";
    studioGuideBanner=0;
    studioResetGuideBannerFade();
    studioGuideOpeningIntro=lesson==StudioGuideFullDuel;
    studioGuideFocus=0;
    studioGuideFocusCard=0;
    wMainMenu->setVisible(false);
    SingleMode::DuelOptions opt;
    opt.studioTraining=true;
    opt.duelFlags=DUEL_MODE_MR5|DUEL_SIMPLE_AI;
    if(lesson==3 || lesson==12) opt.duelFlags|=DUEL_ATTACK_FIRST_TURN;
    opt.scriptName=epro::format("studio/battle-lessons/lesson-{:02}.lua",lesson);
    SingleMode::singleSignal.SetNoWait(false);
    if(!SingleMode::StartPlay(std::move(opt))) {
        studioGuideStage=0;
        wMainMenu->setVisible(true);
    }
}
static std::wstring studioLocalCardNames(std::wstring text) {
    size_t p=0;
    while((p=text.find(L"{{c:",p))!=std::wstring::npos) {
        const auto end=text.find(L"}}",p+4);
        if(end==std::wstring::npos) break;
        const auto raw=text.substr(p+4,end-p-4);
        if(!raw.empty() && raw.size()<=10 && raw.find_first_not_of(L"0123456789")==std::wstring::npos) {
            const auto n=std::stoull(raw);
            if(n<=UINT32_MAX && gDataManager->GetCardData(static_cast<uint32_t>(n))) {
                const auto name=std::wstring(gDataManager->GetName(static_cast<uint32_t>(n)));
                text.replace(p,end+2-p,name);
                p+=name.size();
                continue;
            }
        }
        p=end+2;
    }
    return text;
}
bool Game::StudioDuelGuideHint(const std::wstring& line) {
    if(!studioGuideStage) return false;
    if(line.rfind(L"DS_FOCUS:",0)==0) {
        std::wistringstream in(line.substr(9));
        studioGuideFocus=0;
        studioGuideFocusCard=0;
        in>>studioGuideFocus>>studioGuideFocusCard;
        return true;
    }
    const bool lock=line.rfind(L"DS_LOCK:",0)==0;
    if(lock || line.rfind(L"DS_GUIDE:",0)==0) {
        studioGuideDone=false;
        studioGuideLockEnd=lock;
        studioGuideInstructions=studioLocalCardNames(line.substr(lock ? 8 : 9));
        studioGuideFeedback.clear();
        studioGuideFocus=0;
        studioGuideFocusCard=0;
        studioGuideBanner=studioGuideOpeningIntro ? 1 : 0;
        studioResetGuideBannerFade();
        studioGuideOpeningIntro=false;
        return true;
    }
    if(line.rfind(L"DS_RETRY:",0)==0) {
        if(studioGuideDone || studioGuideRetry) return true;
        studioGuideRetry=true;
        studioGuideFeedback=studioLocalCardNames(line.substr(9));
        studioGuideFocus=0;
        studioGuideFocusCard=0;
        studioGuideBanner=3;
        studioGuideAdvanceStart=device->getTimer()->getRealTime();
        studioResetGuideBannerFade();
        return true;
    }
    if(line.rfind(L"DS_DONE:",0)==0) {
        if(studioGuideDone) return true;
        studioGuideDone=true;
        studioGuideAdvanceStart=device->getTimer()->getRealTime();
        studioGuideFeedback=studioLocalCardNames(line.substr(8));
        studioGuideFocus=0;
        studioGuideFocusCard=0;
        studioGuideBanner=3;
        studioResetGuideBannerFade();
        return true;
    }
    return false;
}
bool Game::StudioDuelGuideRunning() const {
    return studioGuideStage!=0 && dInfo.isSingleMode;
}
bool Game::StudioDuelGuideNeedsTap() const {
    return studioGuideBanner!=0;
}
bool Game::StudioDuelGuideTap(const irr::SEvent& event) {
    if(!dInfo.isSingleMode || !studioGuideStage || !studioGuideBanner) return false;
    if(event.EventType==irr::EET_MOUSE_INPUT_EVENT || event.EventType==irr::EET_KEY_INPUT_EVENT) {
        std::lock_guard<epro::mutex> lock(gMutex);
        if(!studioGuideBanner) return true;
        const bool click=event.EventType==irr::EET_MOUSE_INPUT_EVENT && event.MouseInput.Event==irr::EMIE_LMOUSE_LEFT_UP;
        const bool key=event.EventType==irr::EET_KEY_INPUT_EVENT && !event.KeyInput.PressedDown &&
            (event.KeyInput.Key==irr::KEY_RETURN || event.KeyInput.Key==irr::KEY_SPACE);
        if(studioGuideDone && !studioGuideRetry && studioGuideBanner==3) {
            if(event.EventType==irr::EET_MOUSE_INPUT_EVENT &&
               (click || event.MouseInput.Event==irr::EMIE_LMOUSE_PRESSED_DOWN)) {
                const irr::core::vector2di mouse(event.MouseInput.X,event.MouseInput.Y);
                const auto pos=Resize(mouse.X,mouse.Y,true);
                bool blank=pos.X>=300 && pos.X<1024 && pos.Y>=0 && pos.Y<640 &&
                    !studioGuideSummaryRect.isPointInside(mouse) &&
                    env->getRootGUIElement()->getElementFromPoint(mouse)==env->getRootGUIElement();
                if(blank) {
                    const auto location=dField.hovered_location;
                    const auto controller=dField.hovered_controler;
                    const auto sequence=dField.hovered_sequence;
                    dField.GetHoverField(mouse);
                    const auto loc=dField.hovered_location;
                    blank=loc==0 || ((loc==LOCATION_MZONE || loc==LOCATION_SZONE) &&
                        !dField.GetCard(dField.hovered_controler,loc,dField.hovered_sequence));
                    dField.hovered_location=location;
                    dField.hovered_controler=controller;
                    dField.hovered_sequence=sequence;
                }
                studioGuideSummary.click(click,blank);
            }
        } else if(!studioGuideRetry && (click || key) && !studioGuideBannerOut) studioGuideBannerOut=true;
        return true;
    }
    return event.EventType==irr::EET_GUI_EVENT;
}
void Game::DrawStudioDuelGuide() {
    if(!dInfo.isSingleMode || !dInfo.isInDuel || !studioGuideStage) return;
    using irr::core::recti;
    using irr::core::vector2di;
    using irr::video::SColor;
    const auto size=driver->getScreenSize();
    const int w=size.Width,h=size.Height;
    if(w<240 || h<180) return;
    auto* font=guiFont;
    if(studioGuideBanner==3 && (studioGuideRetry ?
        device->getTimer()->getRealTime()-studioGuideAdvanceStart>=2400u :
        studioGuideDone && studioGuideSummary.advance(device->getTimer()->getRealTime()))) {
        studioGuideQueued=studioGuideRetry ? studioGuideStage :
            (studioGuideStage==StudioGuideFullDuel ? 2 : (studioGuideStage<StudioGuideLessons ? studioGuideStage+1 : 0));
        studioGuideBanner=0;
        SingleMode::singleSignal.SetNoWait(true);
        SingleMode::StopPlay(false);
        return;
    }
    if(studioGuideBanner && font) {
        const auto now=device->getTimer()->getRealTime();
        const auto elapsed=studioGuideBannerTick ? std::min(50u,now-studioGuideBannerTick) : 0u;
        studioGuideBannerTick=now;
        if(studioGuideBannerOut) {
            studioGuideBannerLevel=std::max(0,studioGuideBannerLevel-static_cast<int>(elapsed));
            if(studioGuideBannerLevel==0) {
                if(studioGuideBanner<3) ++studioGuideBanner;
                else {
                    studioGuideBanner=0;
                    actionSignal.Set();
                }
                studioResetGuideBannerFade();
                return;
            }
        } else {
            studioGuideBannerLevel=std::min(StudioGuideFadeMs,studioGuideBannerLevel+static_cast<int>(elapsed));
        }
        const float f=studioGuideBannerLevel/static_cast<float>(StudioGuideFadeMs);
        const float opacity=f*f*(3.0f-2.0f*f);
        auto fade=[&](irr::u32 rgba) {
            SColor c(rgba);
            c.setAlpha(static_cast<unsigned>(c.getAlpha()*opacity));
            return c;
        };
        std::wstring heading,body;
        if(studioGuideBanner==1) {
            heading=L"從零開始｜遊戲王是什麼？";
            body=L"這是一款兩人對戰的卡牌遊戲。輪流用怪獸攻防、用魔法改變局勢、用陷阱回應對手。一般雙方各有 8000 生命值（LP），讓對手的 LP 降到 0 就獲勝。";
        } else if(studioGuideBanner==2) {
            heading=L"一個回合怎麼打？";
            body=L"抽牌 → 準備 → 主要階段 1 → 戰鬥 → 主要階段 2 → 結束。主階召喚、蓋牌；戰階攻擊。不進戰階就沒有主階 2。先攻的第一回合不額外抽牌，也不能進戰階。";
        } else if(studioGuideRetry) {
            heading=L"重試本題";
            body=studioGuideFeedback;
        } else if(studioGuideDone) {
            heading=L"完成這一步";
            body=studioGuideFeedback;
        } else {
            const auto split=studioGuideInstructions.find(L'\n');
            heading=studioGuideInstructions.substr(0,split);
            if(split!=std::wstring::npos) body=studioGuideInstructions.substr(split+1);
        }
        std::vector<std::wstring> lines;
        std::wstring row;
        const int x0=w/10,x1=w-x0;
        const int safeWidth=x1-x0-Scale(56);
        for(const wchar_t c:body) {
            if(c==L'\n') {
                lines.push_back(std::exchange(row,{}));
                continue;
            }
            row.push_back(c);
            if(row.size()>1 && int(font->getDimension(row.c_str()).Width)>safeWidth) {
                row.pop_back();
                lines.push_back(std::exchange(row,std::wstring(1,c)));
            }
        }
        if(!row.empty()) lines.push_back(std::move(row));
        const int rowH=std::max(Scale(19),int(font->getDimension(L"任務").Height)+Scale(5));
        const int barH=rowH*(static_cast<int>(lines.size())+2)+Scale(26);
        const int y0=(h-barH)/2;
        if(studioGuideDone && !studioGuideRetry && studioGuideBanner==3) {
            studioGuideSummaryRect={x0,y0,x1,y0+barH};
            studioGuideSummary.show(now);
        }
        driver->draw2DRectangle(fade(0x6910192c),{0,0,w,h});
        driver->draw2DRectangle(fade(0xbc0b1020),{x0,y0,x1,y0+barH});
        driver->draw2DRectangle(fade(0xffdeba6d),{x0,y0,x1,y0+Scale(2)});
        driver->draw2DRectangle(fade(0xafd6b979),{x0,y0+barH-Scale(2),x1,y0+barH});
        int y=y0+Scale(10);
        font->draw(heading.c_str(),recti(x0,y,x1,y+rowH),fade(0xffffd98b),true,true);
        y+=rowH;
        for(const auto& line:lines) {
            font->draw(line.c_str(),recti(x0,y,x1,y+rowH),fade(0xfffbf8ff),true,true);
            y+=rowH;
        }
        const auto footer=studioGuideDone && !studioGuideRetry ?
            std::to_wstring(studioGuideSummary.seconds(now)) +
                (studioGuideStage==StudioGuideLessons ? L" 秒後結束教學，也可點盤面空白處繼續" :
                L" 秒後自動進入下一章，也可點盤面空白處繼續") :
            std::wstring(studioGuideRetry ? L"即將從本題重來" : L"按一下繼續");
        font->draw(footer.c_str(),recti(x0,y,x1,y+rowH+Scale(8)),fade(0xffc8d4f4),true,true);
        return;
    }
    if(font && !studioGuideGlossaryWindow->isVisible()) {
        const auto raw=studioGuideDone ? studioGuideFeedback : studioGuideInstructions;
        const auto lineBreak=raw.find(L'\n');
        auto title=studioGuideDone ? std::wstring(L"已完成｜可前往下一課") : raw.substr(0,lineBreak);
        if(const auto mark=title.rfind(L'｜'); mark!=std::wstring::npos && !studioGuideDone) title=title.substr(mark+1);
        auto body=studioGuideDone ? raw : (lineBreak==std::wstring::npos ? std::wstring{} : raw.substr(lineBreak+1));
        // Reflect the engine's currently actionable input, not the original instruction for this lesson.
        if(!studioGuideDone && studioGuideFocus) {
            const auto message=dInfo.curMsg;
            const auto lesson=studioGuideStage;
            const auto choose=message==MSG_SELECT_CARD || message==MSG_SELECT_UNSELECT_CARD ||
                message==MSG_SELECT_SUM || message==MSG_SELECT_TRIBUTE;
            if((message==MSG_SELECT_PLACE || message==MSG_SELECT_DISFIELD) && dField.selectable_field) {
                if(lesson==11)
                    body=L"現在：點盤面中間的粉框額外怪獸格。\n為什麼：從額外牌組連結召喚到額外怪獸格，或連結箭頭指向的我方主怪獸格；本題用前者。";
                else if(studioGuideFocus==L'T')
                    body=L"現在：點我方魔法陷阱區的一個粉框空格。\n為什麼：蓋牌要放在空的魔陷格，不能放進怪獸區。";
                else
                    body=L"現在：點我方怪獸區的一個粉框空格。\n為什麼：粉框是引擎判定這次可以放怪獸的位置；沒亮的格子不能選。";
            } else if(wPosSelect->isVisible()) {
                body=L"現在：點顯示直立卡面的「表側攻擊表示」。\n為什麼：攻擊表示怪獸才可以宣告攻擊；表側代表卡片身分公開。";
            } else if(wQuery->isVisible() && (message==MSG_SELECT_CHAIN || message==MSG_SELECT_EFFECTYN)) {
                if(lesson==4)
                    body=L"現在：在回應視窗點「是」。\n為什麼：三眼怪的找牌效果是 CL1；灰流麗的卡片條件符合，這一刻才能作為 CL2。";
                else if(lesson==StudioGuideFullDuel && studioGuideFocusCard==44095762)
                    body=L"現在：在回應視窗點「是」，接受發動陷阱。\n為什麼：對手剛宣告攻擊，符合這張陷阱的條件。";
            } else if(message==MSG_SELECT_CHAIN && lesson==4) {
                body=L"現在：選手牌中粉框的「灰流麗」發動。\n為什麼：它是速度 2 的快速效果。搭成 CL2 後，若沒人再接，它會先於 CL1 結算。";
            } else if(choose) {
                const bool inList=wCardSelect->isVisible();
                const auto listEnd=inList && btnSelectOK->isVisible() && dField.select_ready;
                if(listEnd) {
                    body=L"現在：點卡片選擇視窗的確認鍵。\n為什麼：已選足這次要求的卡片，確認後才交給引擎處理。";
                } else if(lesson==2 && studioGuideFocusCard==8240199) {
                    body=inList ? L"現在：點牌組清單中的粉框「青眼白龍」。\n為什麼：青眼白龍沒有自己的效果，但它符合賢士的牌組特召範圍。"
                                 : L"現在：點我方場上粉框的「電子龍」。\n為什麼：賢士要指定一隻表側效果怪獸；選它是取對象，效果結算時才送墓。";
                } else if(lesson==3 && studioGuideFocus==L'X') {
                    body=L"現在：點對方怪獸區的粉框怪獸。\n為什麼：本題用攻擊表示怪獸互打，攻擊力較高的一方會讓對手受到差額傷害。";
                } else if(lesson==5 && studioGuideFocusCard==5758500) {
                    body=L"現在：在對方墓地清單點唯一的粉框怪獸。\n為什麼：這次發動時先指定墓地的怪獸，結算才把它表側除外。";
                } else if(lesson==6) {
                    body=L"現在：點對手魔法陷阱區的粉框蓋牌。\n為什麼：1000 LP 已付；現在選作用對象，結算會除外它，不是破壞。";
                } else if(lesson==8) {
                    const bool pickingFusion=std::any_of(dField.selectable_cards.begin(),dField.selectable_cards.end(),
                        [](const ClientCard* c) { return c && c->code==35809262; });
                    body=pickingFusion ?
                        L"現在：在額外牌組清單點粉框的融合怪獸。\n為什麼：素材要符合這張融合怪獸寫的卡名，不能隨便拿兩張怪獸。"
                        : L"現在：依粉框逐張點手牌中的融合素材。\n為什麼：這些是融合怪獸指定的素材；選足了才會融合召喚。";
                } else if(lesson==9) {
                    body=L"現在：按粉框選我方場上素材，先選協調，再選另外一隻。\n為什麼：3＋2＝5，而且這張同步怪獸指定用垃圾同步者作協調。";
                } else if(lesson==10) {
                    body=L"現在：逐張點我方場上兩隻粉框等級 4 怪獸。\n為什麼：兩隻相同等級的怪獸會疊在階級 4 怪獸下方，成為超量素材。";
                } else if(lesson==11) {
                    body=L"現在：點我方場上唯一的粉框通常怪獸。\n為什麼：這張 LINK-1 的素材指定一隻通常怪獸，不看等級加總。";
                } else if(lesson==StudioGuideFullDuel && studioGuideFocusCard==83764718) {
                    body=L"現在：在對方墓地清單點粉框的「黑魔導」。\n為什麼：死者蘇生能指定任一方墓地的可特召怪獸，特召到我方場上。";
                }
            } else if(wCardSelect->isVisible() && studioGuideFocus==L'Q' && lesson>=9 && lesson<=11) {
                body=L"現在：在額外牌組清單點粉框怪獸。\n為什麼：這張額外怪獸的條件符合目前盤面的素材。";
            }
        }
        const int right=w-std::max(Scale(16),w/34);
        const int width=std::min(right-Scale(16),std::max(w*43/100,Scale(285)));
        const int left=right-width;
        const int y=std::max(Scale(54),h*9/100);
        const int pad=Scale(13);
        const int space=std::max(1,width-pad*2-Scale(4));
        std::vector<std::wstring> lines;
        std::wstring row;
        for(size_t i=0;i<body.size();++i) {
            const wchar_t c=body[i];
            if(c==L'\r') continue;
            if(c==L'\n') {
                lines.push_back(std::move(row));
                row.clear();
                continue;
            }
            std::wstring part(1,c);
            if(c>=0xd800 && c<=0xdbff && i+1<body.size() && body[i+1]>=0xdc00 && body[i+1]<=0xdfff)
                part+=body[++i];
            if(!row.empty() && int(font->getDimension((row+part).c_str()).Width)>space) {
                lines.push_back(std::move(row));
                row.clear();
            }
            row+=part;
        }
        if(!row.empty()) lines.push_back(std::move(row));
        const int step=std::max(Scale(15),int(font->getDimension(L"任務").Height)+Scale(3));
        const int bottom=y+step*(1+static_cast<int>(lines.size()))+Scale(15);
        driver->draw2DRectangle(SColor(0xba0a1020),{left,y,right,bottom});
        driver->draw2DRectangle(SColor(studioGuideDone ? 0xff92debe : 0xffedc579),{left,y,left+Scale(3),bottom});
        driver->draw2DRectangle(SColor(0x71e1cc97),{left,bottom-1,right,bottom});
        int yy=y+Scale(6);
        const auto heading=L"任務｜"+title;
        font->draw(heading.c_str(),recti(left+pad,yy,right-pad,yy+step),
            SColor(studioGuideDone ? 0xffacedd7 : 0xffffdb96),false,true);
        yy+=step;
        for(const auto& line:lines) {
            font->draw(line.c_str(),recti(left+pad,yy,right-pad,yy+step),SColor(0xfffaf7ff),false,true);
            yy+=step;
        }
    }
    if(studioGuideDone || !studioGuideFocus || studioGuideGlossaryWindow->isVisible()) return;
    const float phase=device->getTimer()->getRealTime()/1000.0f;
    const float pulse=0.5f+0.5f*std::sin(phase*3.0f);
    const SColor gold(255,255,44,190);
    const SColor glow(84,255,92,216);
    const SColor contrast(255,19,3,25);
    const SColor brightEdge(255,255,247,255);
    const auto clip=recti(0,0,w,h);
    auto outline=[&](recti box,bool pointer) {
        box.clipAgainst(clip);
        if(box.getWidth()<6 || box.getHeight()<6) return;
        const auto a=box.UpperLeftCorner,b=box.LowerRightCorner;
        const int width=std::max(5,int(Scale(5)));
        const int px=int(box.getWidth()*0.055f*pulse),py=int(box.getHeight()*0.055f*pulse);
        for(int i=0;i<width+3;++i) {
            const auto color=i<1 ? brightEdge : (i<width+1 ? gold : (i==width+1 || i==width+2 ? contrast : glow));
            driver->draw2DRectangleOutline({a.X-i-px,a.Y-i-py,b.X+i+px,b.Y+i+py},color);
        }
        if(pointer && a.Y>Scale(22)) {
            const int x=(a.X+b.X)/2,dy=Scale(4)+int(Scale(3)*pulse)-py;
            for(int i=-1;i<=1;++i) {
                driver->draw2DLine({x-Scale(9),a.Y-Scale(19)+dy+i},{x,a.Y-Scale(10)+dy+i},gold);
                driver->draw2DLine({x,a.Y-Scale(10)+dy+i},{x+Scale(9),a.Y-Scale(19)+dy+i},gold);
            }
        }
    };
    auto button=[&](const irr::gui::IGUIElement* ui) {
        if(!ui || !ui->isVisible() || !ui->isEnabled()) return false;
        outline(ui->getAbsolutePosition(),true);
        return true;
    };
    auto* collision=smgr->getSceneCollisionManager();
    auto project=[&](const auto& world) { return collision->getScreenCoordinatesFrom3DPosition(world); };
    if((dInfo.curMsg==MSG_SELECT_PLACE || dInfo.curMsg==MSG_SELECT_DISFIELD) && dField.selectable_field) {
        auto zone=[&](const auto& quad) {
            constexpr int order[]={0,1,3,2,0};
            vector2di center(0,0);
            for(int i=0;i<4;++i) center+=project(quad[i].Pos);
            center.X/=4;
            center.Y/=4;
            auto expand=[&](vector2di point) {
                return vector2di(point.X+int((point.X-center.X)*0.12f*pulse),
                                 point.Y+int((point.Y-center.Y)*0.12f*pulse));
            };
            for(int i=0;i<4;++i) {
                const auto a=expand(project(quad[order[i]].Pos)),b=expand(project(quad[order[i+1]].Pos));
                for(int j=-2;j<=2;++j) {
                    const auto col=std::abs(j)==2 ? contrast : (j==0 ? brightEdge : gold);
                    driver->draw2DLine({a.X+j,a.Y},{b.X+j,b.Y},col);
                    driver->draw2DLine({a.X,a.Y+j},{b.X,b.Y+j},col);
                }
            }
        };
        for(unsigned side=0;side<2;++side) {
            for(unsigned i=0;i<7;++i) if(dField.selectable_field&(1u<<(side*16+i))) zone(matManager.vFieldMzone[side][i]);
            for(unsigned i=0;i<8;++i) if(dField.selectable_field&(1u<<(side*16+8+i))) zone(matManager.getSzone()[side][i]);
        }
        return;
    }
    const auto focus=studioGuideFocus;
    if(wPosSelect->isVisible() && button(btnPSAU)) return;
    if(wQuery->isVisible() && (focus==L'A' || focus==L'T') && button(btnYes)) return;
    if(wCardSelect->isVisible()) {
        if(dField.select_ready && button(btnSelectOK)) return;
        bool matched=false;
        const unsigned start=scrCardList->getPos()/10;
        for(unsigned i=0;i<5 && start+i<dField.selectable_cards.size();++i)
            if(const auto* c=dField.selectable_cards[start+i]; c && c->code==studioGuideFocusCard)
                matched|=button(btnCardSelect[i]);
        if(!matched) for(unsigned i=0;i<5 && start+i<dField.selectable_cards.size();++i) button(btnCardSelect[i]);
        return;
    }
    if(wCmdMenu->isVisible()) {
        if(focus==L'S' && button(btnSummon)) return;
        if(focus==L'T' && button(btnSSet)) return;
        if(focus==L'A' && button(btnActivate)) return;
        if(focus==L'X' && button(btnAttack)) return;
        if(focus==L'Q' && button(btnSPSummon)) return;
    }
    if((focus==L'E' && button(btnEP)) || (focus==L'B' && button(btnBP)) || (focus==L'M' && button(btnM2))) return;
    auto cardBox=[&](const ClientCard* c) {
        if(c->location==LOCATION_HAND && c->hand_collision.isValid()) {
            outline(c->hand_collision,true);
            return;
        }
        const auto a=project(c->curPos);
        const auto b=project(irr::core::vector3df(c->curPos.X+.29f,c->curPos.Y+.42f,c->curPos.Z));
        const int dx=std::max(Scale(11),std::abs(a.X-b.X));
        const int dy=std::max(Scale(14),std::abs(a.Y-b.Y));
        outline({a.X-dx,a.Y-dy,a.X+dx,a.Y+dy},true);
    };
    const auto message=dInfo.curMsg;
    if(message==MSG_SELECT_CARD || message==MSG_SELECT_UNSELECT_CARD ||
       message==MSG_SELECT_SUM || message==MSG_SELECT_TRIBUTE) {
        bool marked=false;
        for(const auto* c:dField.selectable_cards) {
            if(c && c->is_selectable && !c->is_selected &&
               ((c->location & LOCATION_ONFIELD) || c->location==LOCATION_HAND)) {
                cardBox(c);
                marked=true;
            }
        }
        if(marked) return;
    }
    if(focus==L'Q' && !dField.extra[0].empty()) {
        cardBox(dField.extra[0].back());
        return;
    }
    if(focus==L'X') {
        if(dInfo.curMsg==MSG_SELECT_CARD) {
            bool marked=false;
            for(auto* c:dField.selectable_cards) {
                if(c && c->controler==1 && c->location==LOCATION_MZONE) {
                    cardBox(c);
                    marked=true;
                }
            }
            if(marked) return;
        }
        for(auto* c:dField.mzone[0]) if(c && (c->cmdFlag & COMMAND_ATTACK)) cardBox(c);
        return;
    }
    if(studioGuideFocusCard) {
        for(auto* c:dField.hand[0]) if(c && c->code==studioGuideFocusCard) cardBox(c);
        for(auto* c:dField.szone[0]) if(c && c->code==studioGuideFocusCard) cardBox(c);
        for(auto* c:dField.mzone[0]) if(c && c->code==studioGuideFocusCard) cardBox(c);
    }
}
void Game::EndStudioDuelGuide(bool loaded) {
    studioGuideBanner=0;
    studioResetGuideBannerFade();
    studioGuideGlossaryWindow->setVisible(false);
    studioGuideEnded=true;
    if(loaded && !studioGuideQueued && studioGuideDone) {
        if(studioGuideStage==StudioGuideFullDuel) studioGuideQueued=2;
        else if(studioGuideStage<StudioGuideLessons) studioGuideQueued=studioGuideStage+1;
    }
    if(studioGuideQueued) return;
    // Auto-win on the final direct attack may end the engine immediately.
    const bool completed=studioGuideStage==StudioGuideLessons && studioGuideDone;
    studioGuideStage=0;
    wMainMenu->setVisible(true);
    studioIntro=beginnerFromIntro ? 1 : 0;
    studioFade=0;
    if(!loaded) PopupMessage(L"無法載入教學盤面，請檢查教學檔案。");
    else if(completed) PopupMessage(L"已完成新手教學！你可以到「區域網路與電腦對戰」開一場練習。");
}
bool Game::StudioDuelGuideAction(int id) {
    if(id==BUTTON_EP && studioGuideStage && !studioGuideEnded && studioGuideLockEnd) return true;
    if(id==StudioGuideNext && studioGuideStage) {
        if(studioGuideDone) {
            studioGuideQueued=studioGuideStage==StudioGuideFullDuel ? 2 : (studioGuideStage<StudioGuideLessons ? studioGuideStage+1 : 0);
            SingleMode::singleSignal.SetNoWait(true);
            SingleMode::StopPlay(false);
        }
        return true;
    }
    if(id==StudioGuideGlossary && studioGuideStage) {
        studioGuideGlossaryWindow->setVisible(true);
        env->setFocus(studioGuideGlossaryWindow);
        return true;
    }
    if(id==StudioGuideGlossaryBack && studioGuideGlossaryWindow->isVisible()) {
        studioGuideGlossaryWindow->setVisible(false);
        return true;
    }
    if(id==StudioGuideTerms && studioGuideGlossaryWindow->isVisible()) {
        const auto idx=studioGuideTerms->getSelected();
        if(idx<0 || static_cast<size_t>(idx)>=sizeof(StudioTerms)/sizeof(StudioTerms[0])) return true;
        const auto& t=StudioTerms[idx];
        std::wstring text=t.term.data();
        text+=L"\n\n";
        text+=t.help;
        const auto term=t.term;
        const wchar_t* example=nullptr;
        if(term.find(L"對象")!=term.npos) example=L"例：月之書發動時先選怪獸；冥王結界波處理對手全場表側怪獸，不先指定某張。";
        else if(term.find(L"除外")!=term.npos) example=L"例：靈魂解放會表側除外選中的墓地卡；強欲而貪欲之壺以裏側除外牌組頂端的卡作代價。";
        else if(term.find(L"代價")!=term.npos || term.find(L"支付")!=term.npos || term.find(L"無效")!=term.npos) example=L"例：宇宙旋風先付 1000 LP。就算發動被無效，這 1000 LP 也不會退。";
        else if(term.find(L"連鎖")!=term.npos || term==L"手坑") example=L"例：對手發動三眼怪找牌是連鎖 1；灰流麗回應是連鎖 2，會先處理灰流麗。";
        if(example) { text+=L"\n\n";text+=example; }
        studioGuideDefinition->setText(text.c_str());
        return true;
    }
    return false;
}

void Game::InitStudioReview(int menuWidth, int menuOffset) {
    env->addButton(Scale(10,30+menuOffset,menuWidth-10,60+menuOffset),wMainMenu,SeasonOpen,L"賽季分析");
    seasonWindow=env->addWindow(Scale(82,65,942,575),false,L"賽季分析  ｜  OCG 本季上位牌組與下季預測");
    seasonWindow->getCloseButton()->setVisible(false);
    seasonWindow->setVisible(false);
    const wchar_t* scenarios[]={L"保守",L"基準",L"樂觀"};
    for(int k=0;k<3;++k)
        env->addButton(Scale(22+115*k,460,127+115*k,494),seasonWindow,SeasonScenario+k,scenarios[k]);
    env->addButton(Scale(680,460,837,494),seasonWindow,SeasonBack,L"回主選單");
    studioGuideGlossaryWindow=env->addWindow(Scale(186,123,836,515),false,L"新手教學｜關鍵字");
    studioGuideGlossaryWindow->getCloseButton()->setVisible(false);
    studioGuideGlossaryWindow->setVisible(false);
    env->addButton(Scale(508,32,626,62),studioGuideGlossaryWindow,StudioGuideGlossaryBack,L"返回盤面");
    studioGuideTerms=env->addListBox(Scale(20,72,231,360),studioGuideGlossaryWindow,StudioGuideTerms,true);
    studioGuideTerms->setItemHeight(Scale(23));
    for(const auto& t:StudioTerms) studioGuideTerms->addItem(std::wstring(t.term).c_str());
    studioGuideDefinition=env->addStaticText(L"選一個詞查看解釋，例如「手坑」、「不取對象」或「除外」。",
        Scale(251,82,627,351),false,true,studioGuideGlossaryWindow);
    studioGuideDefinition->setOverrideColor(irr::video::SColor(0xfff2ecff));
    beginnerWindow=env->addWindow(Scale(101,44,923,596),false,L"新手教學");
    beginnerWindow->getCloseButton()->setVisible(false);
    beginnerWindow->setVisible(false);
    auto beginnerLabel=[&](const wchar_t* label,int x,int y,int w,int h,unsigned color) {
        auto* e=env->addStaticText(label,Scale(x,y,x+w,y+h),false,true,beginnerWindow);
        e->setOverrideColor(irr::video::SColor(color));
        return e;
    };
    beginnerProgress=beginnerLabel(L"",26,39,610,26,0xffbba5fb);
    env->addButton(Scale(676,30,798,61),beginnerWindow,StudioBeginnerBack,L"返回");
    beginnerTitle=beginnerLabel(L"",26,81,768,30,0xffffe0a2);
    beginnerLesson=beginnerLabel(L"",26,117,768,73,0xfff1f3ff);
    beginnerLabel(L"你的回合｜選擇下一步",26,196,768,24,0xff9edefc);
    beginnerScenario=beginnerLabel(L"",26,228,768,73,0xfff1f3ff);
    for(int i=0;i<3;++i)
        beginnerChoices[i]=env->addButton(Scale(26,301+i*39,795,332+i*39),beginnerWindow,StudioBeginnerChoice+i,L"");
    beginnerFeedback=beginnerLabel(L"",26,422,768,64,0xffa9c2ea);
    env->addButton(Scale(26,501,159,534),beginnerWindow,StudioBeginnerReset,L"重新練習");
    beginnerNext=env->addButton(Scale(645,501,795,534),beginnerWindow,StudioBeginnerNext,L"下一步");
    beginnerPractice=env->addButton(Scale(595,501,795,534),beginnerWindow,StudioBeginnerPractice,L"去開一場人機對局");
    beginnerPractice->setVisible(false);
    studioSchoolWindow=env->addWindow(Scale(102,76,922,579),false,L"資料科學｜官方 TCG 上位牌組");
    studioSchoolWindow->getCloseButton()->setVisible(false);
    studioSchoolWindow->setVisible(false);
    auto schoolLabel=[&](const wchar_t* s,int x,int y,int w,int h) {
        auto* l=env->addStaticText(s,Scale(x,y,x+w,y+h),false,true,studioSchoolWindow);
        l->setOverrideColor(irr::video::SColor(255,255,255,255));
        return l;
    };
    auto schoolButton=[&](int id,const wchar_t* s,int x,int y,int w) {
        return env->addButton(Scale(x,y,x+w,y+32),studioSchoolWindow,id,s);
    };
    schoolLabel(L"資料來源：KONAMI 官方 TCG 前 32 牌表。僅以牌組張數特徵推估是否進前 4，不是對戰勝率。",20,40,770,46);
    schoolButton(StudioSchoolRead,L"收集與清理",20,93,170);
    schoolButton(StudioSchoolTrain,L"統計與模型驗證",204,93,170);
    schoolButton(StudioSchoolExport,L"匯出 CSV",388,93,140);
    schoolButton(StudioSchoolBack,L"回主選單",648,93,150);
    studioSchoolReport=schoolLabel(L"正在載入分析…",24,145,770,206);
    const wchar_t* fields[]={L"主牌張數",L"怪獸張數",L"魔法張數",L"額外張數"};
    const wchar_t* values[]={L"40",L"24",L"12",L"15"};
    for(int i=0;i<4;++i) {
        const int x=24+i*140;
        schoolLabel(fields[i],x,363,120,25);
        studioSchoolFeatures[i]=env->addEditBox(values[i],Scale(x,390,x+100,416),true,studioSchoolWindow);
    }
    schoolButton(StudioSchoolPredict,L"預測晉級前 4 機率",598,385,200);
    schoolLabel(L"訓練用較早賽事，保留最新一整場測試。模型未優於基準時，數字只供課堂示範。",24,439,770,43);
	studioReview=env->addWindow(Scale(102,76,922,579),false,L"賽事分析");
	studioReview->getCloseButton()->setVisible(false);
	studioReview->setVisible(false);
	auto label=[&](const wchar_t* s, int x, int y, int w, int h) {
		return env->addStaticText(s,Scale(x,y,x+w,y+h),false,true,studioReview);
	};
	auto button=[&](int id, const wchar_t* s, int x, int y, int w) {
		return env->addButton(Scale(x,y,x+w,y+32),studioReview,id,s);
	};
	auto list=[&](int id,int x,int y,int w,int h) {
		auto* box=env->addListBox(Scale(x,y,x+w,y+h),studioReview,id,true);
		box->setItemHeight(Scale(23));
		return box;
	};
	studioNav=button(StudioBack,L"回到主選單",658,35,140);
	studioCopy=button(StudioCopyDeck,L"複製牌組",506,35,140);
	studioReport=label(L"正在載入賽事…",20,47,624,62);
	studioHeading=label(L"",20,78,778,48);
	studioHint=label(L"",20,126,778,60);
	studioEvents=list(StudioEventList,20,133,778,303);
	studioEnter=button(StudioEnter,L"查看選取賽事",646,452,152);
	studioDecks=button(StudioShowDecks,L"雙方牌組構築",20,192,242);
	studioReplays=button(StudioShowReplays,L"比賽回放",282,192,242);
	studioWatchButton=button(StudioSpectate,L"",544,192,254);
	studioWatchButton->setVisible(false);
	studioWatchPrev=button(StudioWatchPrev,L"上一格",20,452,115);
	studioWatchPlay=button(StudioWatchPlay,L"播放",147,452,115);
	studioWatchNext=button(StudioWatchNext,L"下一格",274,452,115);
	studioWatchDriver=driver;
	studioWatchImage=env->addImage(Scale(20,161,798,416),studioReview);
	studioWatchImage->setScaleImage(true);
	studioWatchTop=label(L"",474,134,324,25);
	studioWatchBottom=label(L"",20,418,320,26);
	studioWatchTime=label(L"",338,420,460,24);
	studioDeckList=list(StudioDeckList,20,185,267,294);
	studioCardList=list(-1,302,185,496,294);
	studioMatchList=list(StudioMatchList,20,182,778,252);
	studioPlay=button(StudioTournamentPlay,L"播放回放",646,452,152);
	studioStatus=studioReport;
	setStudioTournamentView(0);
}
bool Game::StudioReviewAction(int id) {
if(studioLabView && id>=191260 && id<=191265){
        auto& bc=castGame;
        if(id==191265){
            studioLabView=false;castPanel->setVisible(false);castClock->setVisible(false);showcard=showcardcode=0;
            dField.Clear();dInfo=DuelInfo{};meterView=MeterView{};
            ResetStudioReplayFeed();ClearCardInfo();
            wCardImg->setVisible(false);wInfos->setVisible(false);mTopMenu->setVisible(true);
            lstLog->clear();logParam.clear();
            wReplay->setVisible(true);env->setFocus(wReplay);
            bc=Broadcast{};return true;
        }
        if(id==191264){
            bc.speed=bc.speed==1?2:1;
            castRate->setText(bc.speed==1?L"速度 1×":L"速度 2×");return true;
        }
        if(id==191260){
            if(bc.paused && bc.index+1>=int(bc.frames.size())){
                bc.index=-1;showcard=0;dField.Clear();ClearCardInfo();ResetStudioReplayFeed();
                for(int s=0;s<2;s++){
                    dField.Initial(s,bc.mains[s^int(bc.reverse)],bc.extras[s^int(bc.reverse)]);
                    dInfo.strLP[s]=L"？";dInfo.lp[s]=0;
                }
                meterView.start=meterView.last=device->getTimer()->getRealTime();
                meterView.displayed=meterView.prior;
                bc.next=GetTickCount64()+2750;
            } else if(bc.paused)bc.next=GetTickCount64()+350;
            bc.paused=!bc.paused;
        }else{
            const bool wasPaused=bc.paused;
            if(id==191263){
                bc.reverse=!bc.reverse;
                dField.Clear();
                dInfo.selfnames.swap(dInfo.opponames);
                for(int s=0;s<2;s++)dField.Initial(s,bc.mains[s^int(bc.reverse)],bc.extras[s^int(bc.reverse)]);
                meterView.prior=1000-meterView.prior;
                meterView.displayed=1000-meterView.displayed;
                bc.index=std::max(-1,bc.index-1);
            }else{
                if(id==191261)bc.index=std::max(-1,bc.index-2);
                if(id==191262 && bc.index+1>=int(bc.frames.size()))return true;
            }
            bc.paused=false;bc.next=0;
            bc.singleStep=id!=191263 || wasPaused;
        }
        castPause->setText(bc.paused?L"繼續":L"暫停");return true;
    }

    if(id==191250 || id==191251) {
        const bool train=id==191251;
        wchar_t local[MAX_PATH]{};
        if(!GetEnvironmentVariableW(L"LOCALAPPDATA",local,MAX_PATH)) return true;
        const std::wstring py=std::wstring(local)+L"\\Programs\\Python\\Python311\\pythonw.exe";
        std::wstring cmd=L"\""+py+L"\" -B studio\\studio_lab.py";
        if(!train)cmd+=L" watch-"+std::to_wstring(GetCurrentProcessId());
        if(train){
            const auto& d=deckBuilder.GetCurrentDeck();
            if(d.main.size()<40 || d.main.size()>60 || d.extra.size()>15 || d.side.size()>15) {
                PopupMessage(L"訓練需要主牌 40～60 張，額外和備牌各至多 15 張。");return true;
            }
            auto token=std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
            const auto path=Utils::ToPathString(L"./studio/job-"+token+L".ydk");
            FileStream file{path,FileStream::out};
            if(file.fail()){PopupMessage(L"無法建立訓練牌表。");return true;}
            std::wstring label=ebDeckname->getText();
            if(label.empty() && cbDBDecks->getSelected()>=0) label=cbDBDecks->getItem(cbDBDecks->getSelected());
            file<<"#"<<BufferIO::EncodeUTF8(label)<<"\n#main\n";
            for(auto c:d.main)file<<c->getRealCode()<<"\n";
            file<<"#extra\n";
            for(auto c:d.extra)file<<c->getRealCode()<<"\n";
            file<<"!side\n";
            for(auto c:d.side)file<<c->getRealCode()<<"\n";
            cmd+=L" "+token;
        }
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(py.c_str(),&cmd[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))
            PopupMessage(L"無法啟動決鬥研習室，請檢查 Python 3.11。");
        else {CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
        return true;
    }
    if(id==SeasonOpen) {
        HideElement(wMainMenu);
        SetCentered(seasonWindow);
        ShowElement(seasonWindow);
        return true;
    }
    if(id==SeasonBack) {
        HideElement(seasonWindow);
        ShowElement(wMainMenu);
        return true;
    }
    if(id>=SeasonScenario && id<SeasonScenario+3) {
        seasonScenario=id-SeasonScenario;
        return true;
    }
	if(StudioDuelGuideAction(id)) return true;
	if(id==StudioTimelineOpen && wReplay->isVisible()) {
		const int sel=lstReplayList->getSelected();
		if(sel<0 || lstReplayList->isDirectory(sel)) {
			PopupMessage(L"\u8acb\u5148\u9078\u64c7\u4e00\u500b .yrpX \u56de\u653e\u6a94\u3002");
			return true;
		}
		const auto* selected=lstReplayList->getListItem(sel,true);
		if(!selected || !*selected) {
			PopupMessage(L"\u627e\u4e0d\u5230\u9078\u5b9a\u7684\u56de\u653e\u6a94\uff0c\u8acb\u91cd\u65b0\u9078\u53d6\u3002");
			return true;
		}
		std::wstring path(selected);
		if(path.size()<5 || _wcsicmp(path.c_str()+path.size()-5,L".yrpX")!=0 || path.find(L'"')!=std::wstring::npos) {
			PopupMessage(L"\u9010\u624b\u5206\u6790\u53ea\u652f\u63f4 .yrpX \u56de\u653e\u3002");
			return true;
		}
		if(!btnLoadReplay->isEnabled()) {
			PopupMessage(L"\u9019\u500b\u56de\u653e\u6a94\u76ee\u524d\u7121\u6cd5\u64ad\u653e\u3002");
			return true;
		}
		irr::SEvent load{};
		load.EventType=irr::EET_GUI_EVENT;
		load.GUIEvent.Caller=btnLoadReplay;
		load.GUIEvent.EventType=irr::gui::EGET_BUTTON_CLICKED;
		menuHandler.OnEvent(load);
		return true;
	}
	if(studioTimeline && studioTimeline->isVisible()) {
		if(id==StudioTimelineBack) {
			HideElement(studioTimeline);
			ShowElement(wReplay);
			return true;
		}
		if(id==StudioTimelinePrev || id==StudioTimelineNext) {
			const int next=studioSteps->getSelected()+(id==StudioTimelinePrev ? -1 : 1);
			SelectStudioStep(next);
			return true;
		}
	}
	if(id==BUTTON_REPLAY_MODE) {
		studioTournamentReturn=false;
		lstReplayList->setWorkingPath(L"./replay",true);
		return false;
	}
	if(id==BUTTON_CANCEL_REPLAY && studioTournamentReturn) {
		studioTournamentReturn=false;
		HideElement(wReplay);
		ShowElement(studioReview);
		setStudioTournamentView(3);
		return true;
	}
    if(id==StudioBeginner) {
        OpenStudioBeginner(false);
        return true;
    }
    if(beginnerWindow && beginnerWindow->isVisible()) {
        if(id==StudioBeginnerBack || id==StudioBeginnerPractice) {
            beginnerWindow->setVisible(false);
            wMainMenu->setVisible(true);
            if(id==StudioBeginnerPractice) {
                studioIntro=0;
                studioFade=0;
                irr::SEvent next{};
                next.EventType=irr::EET_GUI_EVENT;
                next.GUIEvent.Caller=btnLanMode;
                next.GUIEvent.EventType=irr::gui::EGET_BUTTON_CLICKED;
                menuHandler.OnEvent(next);
            } else {
                studioIntro=beginnerFromIntro ? 1 : 0;
                studioFade=0;
                env->setFocus(wMainMenu);
            }
            return true;
        }
        if(id==StudioBeginnerReset) {
            beginnerStep=0;
            beginnerSolved=false;
            updateStudioBeginner();
            return true;
        }
        if(id==StudioBeginnerNext) {
            if(beginnerSolved) {
                ++beginnerStep;
                beginnerSolved=false;
                updateStudioBeginner();
            }
            return true;
        }
        if(id>=StudioBeginnerChoice && id<StudioBeginnerChoice+3 && !beginnerSolved) {
            const auto& lesson=studioBeginnerLessons[beginnerStep];
            beginnerSolved=id-StudioBeginnerChoice==lesson.correct;
            if(beginnerSolved) {
                updateStudioBeginner();
                beginnerFeedback->setOverrideColor(irr::video::SColor(0xff75e3ac));
                env->setFocus(beginnerNext);
            } else {
                beginnerFeedback->setText(epro::format(L"再試一次：{}",lesson.hint).c_str());
                beginnerFeedback->setOverrideColor(irr::video::SColor(0xffffc2a1));
            }
            return true;
        }
    }
	if(id==StudioSchoolOpen) {
        HideElement(wMainMenu);
        ShowElement(studioSchoolWindow);
        if(studioWorker) {
            studioSchoolPending=true;
            studioSchoolReport->setText(L"正在等候背景程式結束，接著會自動載入資料。");
        } else StartStudioReview(StudioSchoolTrain);
        return true;
    }
    if(studioSchoolWindow && studioSchoolWindow->isVisible()) {
        if(id==StudioSchoolBack) {
            studioSchoolPending=false;
            HideElement(studioSchoolWindow);
            ShowElement(wMainMenu);
            return true;
        }
        if(studioSchoolAction(id)) {
            if(!studioWorker) StartStudioReview(id);
            return true;
        }
    }
    if(id==StudioOpen) {
		HideElement(wMainMenu);
		ShowElement(studioReview);
		studioSelectedEvent=-1;
		setStudioTournamentView(0);
		if(!studioWorker) {
			// Short cache grace period avoids repeated network work while opening adjacent pages.
			const auto now=GetTickCount64();
			StartStudioReview(nextStudioTournamentCheck>now+3480000ULL ? StudioTournamentCache : StudioTournament);
		} else if(studioWorkerAction==StudioTournamentAuto) studioWorkerAction=StudioTournament;
		return true;
	}
	if(!studioReview || !studioReview->isVisible()) return false;
	if(id==StudioBack) {
        if(studioLabView){
            studioLabView=false;studioWatchNextTick=0;
            HideElement(studioReview);ShowElement(wReplay);
            return true;
        }
		studioPendingPage=0;
		if(studioTournamentView>0) {
			setStudioTournamentView(studioTournamentView==1 ? 0 : 1);
			return true;
		}
		HideElement(studioReview);
		ShowElement(wMainMenu);
		return true;
	}
	if(id==StudioTournament) {
		if(studioWorker && studioWorkerAction==StudioTournamentAuto) {
			studioWorkerAction=StudioTournament;
			studioReport->setText(L"正在同步外部賽事…");
		} else if(!studioWorker) StartStudioReview(id);
		return true;
	}
	if((id==StudioEnter || id==StudioEventList) && studioTournamentView==0) {
		const int n=studioEvents->getSelected();
		if(n<0 || static_cast<size_t>(n)>=studioEventRows.size())
			PopupMessage(L"請先選擇一筆賽事。");
		else {
			studioSelectedEvent=n;
			setStudioTournamentView(1);
		}
		return true;
	}
	if(id==StudioSpectate && studioTournamentView==1) {
		setStudioTournamentView(4);
		readStudioWatch();
		studioHint->setText(studioWatchStatus.c_str());
		return true;
	}
	if(studioTournamentView==4 && (id==StudioWatchPrev || id==StudioWatchNext || id==StudioWatchPlay)) {
		if(id==StudioWatchPlay) {
			const auto delay=studioWatchDelay();
			studioWatchNextTick=(!studioWatchNextTick && delay) ? GetTickCount64()+delay : 0;
		} else {
			studioWatchNextTick=0;
			if(id==StudioWatchPrev && studioWatchIndex) --studioWatchIndex;
			else if(id==StudioWatchNext && studioWatchIndex+1<studioWatchRows.size()) ++studioWatchIndex;
		}
		selectStudioWatchFrame();
		return true;
	}
	if(id==StudioCopyDeck && studioTournamentView==2) {
		const auto* e=studioCurrentEvent();
		const auto n=studioDeckList->getSelected();
		if(!e || n<0 || static_cast<size_t>(n)>=e->decks.size()) return true;
		const auto& record=e->decks[n];
		struct { cardlist_type main, extra, side; } deck;
		size_t missing=0;
		for(const auto& card:record.exportCards) {
			auto* zone=card.zone==L"main" ? &deck.main : card.zone==L"extra" ? &deck.extra :
				card.zone==L"side" ? &deck.side : nullptr;
			uint32_t code=0;
			if(!card.code.empty() && card.code.size()<=9 &&
				card.code.find_first_not_of(L"0123456789")==std::wstring::npos)
				code=static_cast<uint32_t>(std::stoul(card.code));
			if(!zone || card.count.size()!=1 || card.count[0]<L'1' || card.count[0]>L'3' || !code) {
				const auto message=L"無法完整複製：「"+card.name+L"」沒有可識別的卡片代碼。未複製缺卡的牌組。";
				PopupMessage(message.c_str());
				return true;
			}
			const auto copies=card.count[0]-L'0';
			if(!gDataManager->GetCardData(code)) missing+=copies;
			zone->insert(zone->end(),copies,code);
		}
		if(record.cards.size()!=record.exportCards.size()+3 ||
			deck.main.size()<40 || deck.main.size()>60 || deck.extra.size()>15 || deck.side.size()>15) {
			PopupMessage(L"牌組資料不完整，未複製。請重新同步賽事與構築。");
			return true;
		}
		const auto encode=[](const cardlist_type& cards) {
			return base64_encode(reinterpret_cast<const uint8_t*>(cards.data()),cards.size()*sizeof(uint32_t));
		};
		const auto encoded=epro::format(L"ydke://{}!{}!{}!",encode(deck.main),encode(deck.extra),encode(deck.side));
		if(Utils::OSOperator) {
			Utils::OSOperator->copyToClipboard(encoded.c_str());
			const auto* clipboard=Utils::OSOperator->getTextFromClipboard();
			if(clipboard && encoded==clipboard) {
				auto status=L"已複製牌組。主牌 "+std::to_wstring(deck.main.size())+L"／額外 "+
					std::to_wstring(deck.extra.size())+L"／備牌 "+std::to_wstring(deck.side.size())+
					L"。";
				if(missing) status+=L" 本機卡庫尚缺 "+std::to_wstring(missing)+L" 張，匯入本機可能缺卡；剪貼簿保留完整牌表。";
				else status+=L" 到牌組編輯器的「卡組複製」選匯入。";
				PopupMessage(status.c_str());
				return true;
			}
		}
		PopupMessage(L"無法寫入剪貼簿，請再按一次。");
		return true;
	}
	if(id==StudioDeckList && studioTournamentView==2) {
		studioFillCards();
		return true;
	}
	if((id==StudioShowDecks || id==StudioShowReplays) && studioTournamentView==1) {
		if(id==StudioShowReplays) {
			if(auto* e=studioCurrentEvent()) {
				auto& matches=e->matches;
				matches.erase(std::remove_if(matches.begin(),matches.end(),[&](const auto& m) {
					Replay replay;
					const auto path=Utils::ToPathString(L"./replay/Tournament/"+m.file);
					return !coreloaded || !replay.OpenReplay(path) || !replay.IsOldReplayMode() || !replay.CanBePlayedInOldMode();
				}),matches.end());
			}
		}
		const bool decks=id==StudioShowDecks;
		setStudioTournamentView(decks ? 2 : 3);
		if(decks) studioHint->setText(L"正在載入本賽事的公開構築…");
		else if(!studioCurrentEvent() || studioCurrentEvent()->matches.empty())
			studioHint->setText(L"正在依賽事標題尋找同場官方影片…");
		const int next=decks ? StudioFocusedDeck : StudioFocusedReplay;
		if(studioWorker) studioPendingPage=next;
		else StartStudioReview(next);
		return true;
	}
	if((id==StudioTournamentPlay || id==StudioMatchList) && studioTournamentView==3) {
		const auto* e=studioCurrentEvent();
		const int sel=studioMatchList->getSelected();
		if(!e || sel<0 || static_cast<size_t>(sel)>=e->matches.size()) return true;
		const auto file=e->matches[sel].file;
		if(file.size()<5 || file.substr(file.size()-4)!=L".yrp" || !coreloaded) {
			PopupMessage(L"這不是目前可播放的 .yrp。");
			return true;
		}
		lstReplayList->setWorkingPath(L"./replay/Tournament",true);
		lstReplayList->setSelected(file.c_str());
		if(lstReplayList->getSelected()<0) {
			PopupMessage(L"找不到這個回放檔，請重新同步。");
			return true;
		}
		ebRepStartTurn->setText(L"1");
		chkYrp->setChecked(false);
		irr::SEvent load{};
		load.EventType=irr::EET_GUI_EVENT;
		load.GUIEvent.Caller=btnLoadReplay;
		load.GUIEvent.EventType=irr::gui::EGET_BUTTON_CLICKED;
		studioReview->setVisible(false);
		studioTournamentReturn=true;
		menuHandler.OnEvent(load);
		if(device->getEventReceiver()!=&dField) {
			studioTournamentReturn=false;
			studioReview->setVisible(true);
			PopupMessage(L"這個賽事回放無法載入。");
		}
		return true;
	}
	return false;
}
void Game::StartStudioReview(int action) {
	if(studioWorker) return;
	const bool timeline=action==StudioTimelineOpen;
    const bool school=studioSchoolAction(action);
	const bool focused=action==StudioFocusedDeck || action==StudioFocusedReplay;
	const bool tournament=focused || action==StudioTournament || action==StudioTournamentAuto || action==StudioTournamentCache;
	if(!timeline && !tournament) return;
	if(focused) {
		const auto* e=studioCurrentEvent();
		if(!e || e->eventKey.size()!=24 || e->eventKey.find_first_not_of(L"0123456789abcdef")!=std::wstring::npos) {
			studioHint->setText(L"還在載入賽事來源，請返回賽事詳情後再進入。");
			return;
		}
		studioFocusKey=e->eventKey;
	}
	const bool quiet=action==StudioTournamentAuto;
	if(tournament && !focused && action!=StudioTournamentCache) nextStudioTournamentCheck=GetTickCount64()+3600000ULL;
	auto* output=school ? studioSchoolReport : timeline ? studioDetail : focused ? studioHint : studioReport;
	const wchar_t* mode=timeline ? L"timeline" : (action==StudioTrain || action==StudioSchoolTrain) ? L"train" :
        (action==StudioCsv || action==StudioSchoolExport) ? L"csv" :
        (action==StudioPredict || action==StudioSchoolPredict) ? L"predict" : L"scan";
	wchar_t appdata[MAX_PATH]{}, temp[MAX_PATH]{}, result[MAX_PATH]{};
	if(!GetEnvironmentVariableW(L"LOCALAPPDATA",appdata,MAX_PATH)
	   || !GetTempPathW(MAX_PATH,temp) || !GetTempFileNameW(temp,L"dus",0,result)) {
		if(!quiet) output->setText(L"無法建立分析結果檔。");
		return;
	}
	const std::wstring python=std::wstring(appdata)+L"\\Programs\\Python\\Python311\\pythonw.exe";
	const wchar_t* script=school ? L"studio\\tournament_school.py" : tournament ? L"studio\\tournament_analysis.py" : L"studio\\studio_analysis.py";
	std::wstring cmd=L"\""+python+L"\" -B \""+script+L"\" \""+result+L"\"";
	if(!tournament) cmd+=std::wstring(L" ")+mode;
	else if(action==StudioTournamentCache) cmd+=L" cached";
	else if(focused) cmd+=(action==StudioFocusedDeck ? L" deck " : L" replay ")+studioFocusKey;
	if(timeline) cmd+=L" \""+studioReplayPath+L"\"";
	if(action==StudioPredict || action==StudioSchoolPredict) {
		for(int i=0;i<4;++i) {
			try {
				const std::wstring input=(school ? studioSchoolFeatures[i] : studioFeatures[i])->getText();
				size_t length=0;
				const int n=std::stoi(input,&length);
				if(length!=input.size() || (i<3 ? (n<0 || n>500) : (n<-50000 || n>50000)))
					throw std::invalid_argument("features");
				cmd+=L" "+std::to_wstring(n);
			} catch(const std::exception&) {
				DeleteFileW(result);
				if(!quiet) output->setText(L"請填寫四個整數。前 3 欄須為 0～500，LP 差須為 ±50,000 以內。");
				return;
			}
		}
	}
	STARTUPINFOW start{};
	start.cb=sizeof(start);
	PROCESS_INFORMATION pi{};
	if(!CreateProcessW(python.c_str(),&cmd[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
	                  nullptr,nullptr,&start,&pi)) {
		DeleteFileW(result);
		if(!quiet) output->setText(L"無法啟動本機分析模組。請確認 Python 3.11 尚在安裝位置。");
		return;
	}
	CloseHandle(pi.hThread);
	studioWorker=pi.hProcess;
	studioWorkerTimeline=timeline;
	studioWorkerAction=action;
	studioResultPath=result;
	if(!quiet && !focused) output->setText(school ? L"正在處理官方牌表與模型…" : tournament ? L"正在載入賽事…" : L"正在處理本機回放…");
}
void Game::PollStudioReview() {
    static int check=0;
    static ULONGLONG since=0;
    static bool opening=false;
    static bool cl[2]={false,false};
    static int last=-1;
    if(check==0){
        studioIntro=0;studioFade=0;wMainMenu->setVisible(false);wReplay->setVisible(true);
        auto q=L"studio\\play-"+std::to_wstring(GetCurrentProcessId())+L".flag";
        if(!CopyFileW(L"studio\\series-test.json",q.c_str(),TRUE))std::_Exit(82);
        check++;since=GetTickCount64();
    } else if(GetTickCount64()-since>100000)std::_Exit(83);
    else if(dInfo.isInDuel && !dInfo.selfnames.empty()){
        int index=dInfo.selfnames[0].find(L"G2")!=std::wstring::npos;
        auto snap=[&](const wchar_t* file){
            auto* img=driver->createScreenShot();
            if(img){driver->writeImageToFile(img,file);img->drop();}
        };
        int mark=index*100+int(dInfo.turn)*10+int(dField.chains.size());
        if(mark!=last){
            auto* fp=std::fopen("studio/series-test.log","a");
            if(fp){std::fprintf(fp,"%d %d %d %d\n",mark,studioSeries,int(meterView.active),int(showcard));std::fclose(fp);}
            last=mark;
        }
        if(!opening && GetTickCount64()-since>1350){
            snap(L"studio/deck-start.png");opening=true;
        }
        if(dField.chains.size()>=2 && !cl[index]){
            snap(index?L"studio/deck-2.png":L"studio/deck-1.png");cl[index]=true;
        }
        if(index && dInfo.turn==2 && wMessage->isVisible()) std::_Exit(cl[0]&&cl[1]&&meterView.active?0:85);
    }

static ULONGLONG labNext=0;
    if(studioSeries==2){
        studioSeries=0;
        if(wReplay && wReplay->isVisible() && !dInfo.isInDuel && !StartNextStudioGame())
            PopupMessage(L"下一局推演檔無法讀取，請回到賽事回放重新選擇。");
        return;
    }
    const auto clock=GetTickCount64();
    auto& bc=castGame;
    if(wReplay && wReplay->isVisible() && !dInfo.isInDuel && !studioLabView && clock>=labNext){
        labNext=clock+350;
        const auto signal=L"studio\\play-"+std::to_wstring(GetCurrentProcessId())+L".flag";
        if(GetFileAttributesW(signal.c_str())!=INVALID_FILE_ATTRIBUTES){
            try{
                nlohmann::json j;
                { FileStream f{Utils::ToPathString(signal),FileStream::in};f>>j; }
                if(j.contains("games") || j.contains("houstonGame")){
                    pendingGames.clear();
                    DeleteFileW(signal.c_str());
                    if(j.contains("games")){
                        const auto& games=j.at("games");
                        if(!games.is_array() || games.empty() || games.size()>3) throw std::invalid_argument("games");
                        for(const auto& entry : games){
                            const auto id=entry.get<std::string>();
                            if(id.size()!=64 || id.find_first_not_of("0123456789abcdef")!=std::string::npos)
                                throw std::invalid_argument("id");
                            pendingGames.emplace_back(Utils::ToPathString("./studio/Simulated/"+id+".yrpX"));
                        }
                    }else{
                        const int mode=j.at("houstonGame").get<int>();
                        if(mode==0 || mode==1) pendingGames.emplace_back(EPRO_TEXT("./studio/Simulated/Houston-G1.yrpX"));
                        if(mode==0 || mode==2) pendingGames.emplace_back(EPRO_TEXT("./studio/Simulated/Houston-G2.yrpX"));
                    }
                    if(!StartNextStudioGame()) PopupMessage(L"推演檔無法讀取，請重新選擇賽事。");
                    return;
                }
                bc=Broadcast{};bc.load(j);
            }catch(...){DeleteFileW(signal.c_str());PopupMessage(L"無法讀取賽事紀錄，請重新選擇比賽。");return;}
            DeleteFileW(signal.c_str());
            studioLabView=true;
            wReplay->setVisible(false);
            mTopMenu->setVisible(false);
            ClearCardInfo();ResetStudioReplayFeed();dField.Clear();
            dInfo=DuelInfo{};
            dInfo.isInDuel=dInfo.isStarted=dInfo.isReplay=dInfo.isFirst=dInfo.isTeam1=true;
            dInfo.team1=dInfo.team2=1;
            dInfo.selfnames={bc.players[0]};dInfo.opponames={bc.players[1]};
            dInfo.duel_params=DUEL_MODE_MR5;dInfo.duel_field=GetMasterRule(dInfo.duel_params);
            matManager.SetActiveVertices(false,true);
            dInfo.startlp=8000;dInfo.time_player=2;
            for(int i=0;i<2;++i){
                dInfo.strLP[i]=L"？";dInfo.lp[i]=0;
                dField.Initial(i,bc.mains[i],bc.extras[i]);
            }
            showcard=showcardcode=0;
            wCardImg->setVisible(true);wInfos->setVisible(true);
            castPanel->setVisible(true);castClock->setVisible(true);
            castPause->setText(L"暫停");castRate->setText(L"速度 1×");
            castClock->setText(L"轉播重建｜未知卡以卡背顯示");
            meterView=MeterView{};
            meterView.prior=bc.prior;meterView.displayed=bc.prior;
            meterView.neutral=!bc.hasPrior;meterView.construction=bc.hasPrior;
            meterView.start=meterView.last=device->getTimer()->getRealTime();
            meterView.active=true;
            studioLiveEstimate=bc.prior;bc.next=clock+2750;
            studioLiveStatus->setToolTipText(L"由公開構築和可見格位、已知 LP 粗估。無法判定的手牌、出牌效果及先後攻不計分。");
            std::lock_guard<epro::mutex> lock(studioFeedMutex);
            studioFeedPending.emplace_back(bc.title,0);
            studioFeedPending.emplace_back(L"公開畫面重建，時間跳過未辨識片段。卡名揭示不代表效果已發動。",0);
        }
    }
    if(studioLabView && !bc.paused && clock>=bc.next){
        if(bc.index+1>=int(bc.frames.size())){
            showcard=0;bc.paused=true;castPause->setText(L"重播");
            castClock->setText(L"片段結束  ｜  未推定賽果");
        }else{
            const auto& r=bc.frames[++bc.index];
            const auto tc=epro::format(L"{:02}:{:02}:{:02}",r.seconds/3600,(r.seconds/60)%60,r.seconds%60);
            auto text=epro::format(L"轉播 {}   {}/{}",tc,bc.index+1,bc.frames.size());
            castClock->setText(text.c_str());
            showcard=0;unsigned hold=850;
            for(int i=0;i<2;++i){
                const int seat=i^int(bc.reverse);
                const int lp=r.life[i];
                dInfo.lp[seat]=std::max(0,lp);
                dInfo.strLP[seat]=lp<0?L"？":std::to_wstring(lp);
                if(r.banner[i]>0){
                    const int code=r.banner[i];
                    ShowCardInfo(code);showcardcode=code;showcard=5;showcarddif=0;
                    auto line=epro::format(L"{} {}揭示「{}」",tc,seat?L"上方":L"下方",gDataManager->GetName(code));
                    std::lock_guard<epro::mutex> lock(studioFeedMutex);
                    studioFeedPending.emplace_back(line,code);hold=2200;
                }
            }
            int entered=0;
            for(int k=0;k<20;++k){
                const int seat=int(k<10)^int(bc.reverse),loc=(k<5||k>=15)?LOCATION_SZONE:LOCATION_MZONE;
                const int col=k<10?4-k%5:k%5;
                auto* old=dField.GetCard(seat,loc,col);
                const int id=r.slots[k];
                if(old && id>=0 && int(old->code)==id)continue;
                if(old)delete dField.RemoveCard(seat,loc,col);
                if(id<0)continue;
                auto* c=new ClientCard{};
                c->owner=seat;c->position=id?POS_FACEUP_ATTACK:POS_FACEDOWN_DEFENSE;
                dField.AddCard(c,seat,loc,col);
                if(id)c->SetCode(id);
                c->UpdateDrawCoordinates(true);
                c->curPos.Y+=seat?1.2f:-1.2f;c->curPos.Z+=0.75f;
                c->mTransform.setTranslation(c->curPos);
                dField.MoveCard(c,bc.speed==1?23:13);++entered;
            }
            if(entered && hold<1250)hold=1250;
            bc.next=clock+std::max(550u,hold/bc.speed);
            if(bc.singleStep){bc.paused=true;bc.singleStep=false;castPause->setText(L"繼續");}
        }
    }
    if(studioGuideEnded && studioGuideQueued && !dInfo.isSingleMode) {
        const int next=std::exchange(studioGuideQueued,0);
        StartStudioDuelGuide(next);
    }

	if(studioWatchNextTick && GetTickCount64()>=studioWatchNextTick) {
		if(studioWatchIndex+1<studioWatchRows.size()) ++studioWatchIndex;
		const auto wait=studioWatchDelay();
		studioWatchNextTick=wait ? GetTickCount64()+wait : 0;
		selectStudioWatchFrame();
	}
	if(!studioWorker || WaitForSingleObject(studioWorker,0)!=WAIT_OBJECT_0) return;
	CloseHandle(studioWorker);
	studioWorker=nullptr;
	auto f=CreateFileW(studioResultPath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
	std::wstring text;
	if(f!=INVALID_HANDLE_VALUE) {
		LARGE_INTEGER length{};
		if(GetFileSizeEx(f,&length) && length.QuadPart>0 && length.QuadPart<=5000000) {
			std::vector<char> buf(static_cast<size_t>(length.QuadPart));
			DWORD n=0;
			if(ReadFile(f,buf.data(),static_cast<DWORD>(buf.size()),&n,nullptr) && n) {
				const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf.data(),n,nullptr,0);
				if(count>0) {
					text.resize(count);
					MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf.data(),n,&text[0],count);
				}
			}
		}
		CloseHandle(f);
	}
	const auto resultPath=std::exchange(studioResultPath,std::wstring{});
	DeleteFileW(resultPath.c_str());
	const auto finished=std::exchange(studioWorkerAction,0);
	if(studioSchoolAction(finished)) {
        studioSchoolReport->setText(text.empty() ? L"資料科學模組未傳回結果。" : text.c_str());
        studioSchoolPending=false;
        return;
    }
    if(studioSchoolPending && studioSchoolWindow && studioSchoolWindow->isVisible()) {
        studioSchoolPending=false;
        StartStudioReview(StudioSchoolTrain);
    }
    if(finished==StudioTournamentAuto && (studioLabView || !studioReview || !studioReview->isVisible())) return;
	if(finished==StudioTournament || finished==StudioTournamentAuto || finished==StudioTournamentCache ||
		finished==StudioFocusedDeck || finished==StudioFocusedReplay) {
		setStudioTournamentData(text);
		const int pending=std::exchange(studioPendingPage,0);
		if(studioReview->isVisible() &&
			((pending==StudioFocusedDeck && studioTournamentView==2) ||
			 (pending==StudioFocusedReplay && studioTournamentView==3))) StartStudioReview(pending);
		return;
	}

	if(studioWorkerTimeline) {
		studioWorkerTimeline=false;
		FinishStudioTimeline(std::move(text));
		return;
	}
	studioReport->setText(text.empty() ? L"分析沒有傳回結果，請重新掃描。" : text.c_str());
}
#endif

#if EDOPRO_ANDROID || EDOPRO_IOS
#define AddComboBox(env, ...) irr::gui::CGUICustomComboBox::addCustomComboBox(env, __VA_ARGS__)
#else
#define AddComboBox(env, ...) env->addComboBox(__VA_ARGS__)
#endif

static inline epro::path_string NoSkinLabel() {
	return Utils::ToPathString(gDataManager->GetSysString(2065));
}

Game::~Game() {
#if EDOPRO_WINDOWS
	// A running worker can still finish independently; never terminate it here.
	if(studioWorker)
		CloseHandle(studioWorker);
#endif
	if(studioTitleFont)
		studioTitleFont->drop();
	if(guiFont)
		guiFont->drop();
	if(textFont)
		textFont->drop();
	if(numFont)
		numFont->drop();
	if(adFont)
		adFont->drop();
	if(lpcFont)
		lpcFont->drop();
	if(filesystem)
		filesystem->drop();
	if(skinSystem)
		delete skinSystem;
}

void Game::Initialize() {
	dpi_scale = gGameConfig->dpi_scale;
	duel_param = gGameConfig->lastDuelParam;
	if(!device)
		device = GUIUtils::CreateDevice(gGameConfig);
#if !EDOPRO_ANDROID && !EDOPRO_IOS
	device->enableDragDrop(true, [](irr::core::vector2di pos, bool isFile) ->bool {
		if(isFile) {
			if(mainGame->dInfo.isInDuel || mainGame->dInfo.isInLobby || mainGame->is_siding
			   || mainGame->wRoomListPlaceholder->isVisible() || mainGame->wLanWindow->isVisible()
			   || mainGame->wCreateHost->isVisible() || mainGame->wHostPrepare->isVisible())
				return false;
			else
				return true;
		} else {
			auto elem = mainGame->env->getRootGUIElement()->getElementFromPoint(pos);
			if(elem && elem != mainGame->env->getRootGUIElement()) {
				if(elem->hasType(irr::gui::EGUIET_EDIT_BOX) && elem->isEnabled())
					return true;
				return false;
			}
			irr::core::vector2di convpos = mainGame->Resize(pos.X, pos.Y, true);
			auto x = convpos.X;
			auto y = convpos.Y;
			if(mainGame->is_building && !mainGame->is_siding) {
				if(x >= 314 && x <= 794) {
					if((y >= 164 && y <= 435) || (y >= 466 && y <= 530) || (y >= 564 && y <= 628))
						return true;
				}
			}
		}
		return false;
	});
#endif
#if IRRLICHT_VERSION_MAJOR == 1 && IRRLICHT_VERSION_MINOR == 9
	device->toggleTouchEventMouseTranslation(true, 15 * dpi_scale);
#endif
	filesystem = device->getFileSystem();
	filesystem->grab();
	skinSystem = new CGUISkinSystem(epro::format(EPRO_TEXT("{}/skin"), Utils::GetWorkingDirectory()).data(), device.get());
	if(!skinSystem)
		throw std::runtime_error("Couldn't create skin system");
	linePatternGL = 0x0f0f;
	menuHandler.prev_sel = -1;
	driver = device->getVideoDriver();
	imageManager.SetDevice(device.get());
	imageManager.Initial();
	RefreshAiDecks();
	if(!discord.Initialize())
		gGameConfig->discordIntegration = false;
	if(gGameConfig->discordIntegration)
		discord.UpdatePresence(DiscordWrapper::INITIALIZE);
	PopulateResourcesDirectories();
	env = device->getGUIEnvironment();
	env->getRootGUIElement()->setRelativePosition({ {}, {(irr::s32)(1024 * dpi_scale), (irr::s32)(640 * dpi_scale) } });
	auto textfont = gGameConfig->textfont;
	textfont.size = Scale(textfont.size);
	auto fallbackFonts = gGameConfig->fallbackFonts;
	for(auto& font : fallbackFonts)
		font.size = Scale(font.size);
	auto guiFallbackFonts = fallbackFonts;
#if EDOPRO_WINDOWS
	wchar_t windowsFolder[MAX_PATH]{};
	const auto folderLength=GetWindowsDirectoryW(windowsFolder,MAX_PATH);
	if(folderLength && folderLength<MAX_PATH) {
		auto traditionalFont=Utils::ToPathString(std::wstring(windowsFolder,folderLength)+L"\\Fonts\\msjh.ttc");
		if(filesystem->existFile(traditionalFont.c_str()))
			guiFallbackFonts.push_back({std::move(traditionalFont),textfont.size});
	}
#endif
	guiFont = irr::gui::CGUITTFont::createTTFont(env, textfont, guiFallbackFonts);
	if(!guiFont && guiFallbackFonts.size()!=fallbackFonts.size()) {
		guiFallbackFonts=fallbackFonts;
		guiFont=irr::gui::CGUITTFont::createTTFont(env,textfont,guiFallbackFonts);
	}
	if(!guiFont)
		throw std::runtime_error("Failed to load text font");
#if EDOPRO_WINDOWS
#endif
	textFont = guiFont;
	textFont->grab();
	GameConfig::TextFont numfont{ gGameConfig->numfont, (uint8_t)Scale(16) };
	numFont = irr::gui::CGUITTFont::createTTFont(env, numfont, fallbackFonts);
	numfont.size = Scale(12);
	adFont = irr::gui::CGUITTFont::createTTFont(env, numfont, fallbackFonts);
	numfont.size = Scale(48);
	lpcFont = irr::gui::CGUITTFont::createTTFont(env, numfont, fallbackFonts);
	if(!numFont || !adFont || !lpcFont)
		throw std::runtime_error("Failed to load numbers font");
	if(!ApplySkin(gGameConfig->skin, false, true)) {
		gGameConfig->skin = NoSkinLabel();
		ApplySkin(gGameConfig->skin, false, true);
	}
	smgr = device->getSceneManager();
	wCommitsLog = env->addWindow(Scale(0, 0, 500 + 10, 400 + 35 + 35), false, gDataManager->GetSysString(1209).data());
	defaultStrings.emplace_back(wCommitsLog, 1209);
	wCommitsLog->setVisible(false);
	wCommitsLog->getCloseButton()->setEnabled(false);
	wCommitsLog->getCloseButton()->setVisible(false);
	stCommitLog = irr::gui::CGUICustomText::addCustomText(L"", false, env, wCommitsLog, -1, Scale(5, 30, 505, 430));
	stCommitLog->setWordWrap(true);
	((irr::gui::CGUICustomText*)stCommitLog)->enableScrollBar();
	btnCommitLogExit = env->addButton(Scale(215, 435, 285, 460), wCommitsLog, BUTTON_REPO_CHANGELOG_EXIT, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnCommitLogExit, 1211);
	chkCommitLogExpand = env->addCheckBox(false, Scale(295, 435, 500, 460), wCommitsLog, BUTTON_REPO_CHANGELOG_EXPAND, gDataManager->GetSysString(1447).data());
	defaultStrings.emplace_back(chkCommitLogExpand, 1447);
	mTopMenu = irr::gui::CGUICustomMenu::addCustomMenu(env);
	mRepositoriesInfo = mTopMenu->getSubMenu(mTopMenu->addItem(gDataManager->GetSysString(2045).data(), 1, true, true));
	mAbout = mTopMenu->getSubMenu(mTopMenu->addItem(gDataManager->GetSysString(1970).data(), 2, true, true));
	wAbout = env->addWindow(Scale(0, 0, 450, 700), false, L"", mAbout);
	wAbout->getCloseButton()->setVisible(false);
	wAbout->setDraggable(false);
	wAbout->setDrawTitlebar(false);
	wAbout->setDrawBackground(false);
	stAbout = irr::gui::CGUICustomText::addCustomText(L"Project Ignis: EDOPro\n"
											L"The bleeding-edge automatic duel simulator\n"
											L"\n"
											L"Copyright (C) 2020-2025 Edoardo Lolletti (edo9300) and others\n"
											L"Card scripts and supporting resources by Project Ignis.\n"
											L"https://github.com/edo9300/edopro\n"
											L"https://github.com/edo9300/ygopro-core\n"
											L"https://github.com/ProjectIgnis/CardScripts\n"
											L"https://github.com/ProjectIgnis/BabelCDB\n"
											L"https://github.com/ProjectIgnis/windbot\n"
											L"Software components licensed under the GNU AGPLv3 or later. See LICENSE for more details.\n"
											L"Supporting resources and app icon are distributed under separate licenses in their subfolders.\n"
											L"\n"
											L"Project Ignis:\n"
											L"ahtelel, Cybercatman, Dragon3989, DyXel, edo9300, EerieCode,"
											L"Finn, Gideon, Hatter, Icematoro, Larry126, Naim, pyrQ, Sanct,"
											L"senpaizuri, Steeldarkeagel, TheRazgriz, WolfOfWolves, Yamato, YoshiDuels\n"
											L"\n"
											L"Default background and icon: LogicalNonsense\n"
											L"Default fields: Icematoro\n"
											L"\n"
											L"Forked from Fluorohydride's YGOPro, maintainer mercury233.\n"
											L"Yu-Gi-Oh! is a trademark of Shueisha and Konami.\n"
											L"This project is not affiliated with or endorsed by Shueisha or Konami.", false, env, wAbout, -1, Scale(10, 10, 440, 690));
	((irr::gui::CGUICustomText*)stAbout)->enableScrollBar();
	((irr::gui::CGUICustomText*)stAbout)->setWordWrap(true);
	((irr::gui::CGUICustomContextMenu*)mAbout)->addItem(wAbout, -1);
	wAbout->setRelativePosition(irr::core::recti(0, 0, std::min(Scale(450), stAbout->getTextWidth() + Scale(20)), std::min(stAbout->getTextHeight() + Scale(20), Scale(700))));
	mVersion = mTopMenu->getSubMenu(mTopMenu->addItem(gDataManager->GetSysString(2040).data(), 3, true, true));
	wVersion = env->addWindow(Scale(0, 0, 300, 135), false, L"", mVersion);
	wVersion->getCloseButton()->setVisible(false);
	wVersion->setDraggable(false);
	wVersion->setDrawTitlebar(false);
	wVersion->setDrawBackground(false);
	stVersion = env->addStaticText(EDOPRO_VERSION_STRING, Scale(10, 10, 290, 35), false, false, wVersion);
	int titleWidth = stVersion->getTextWidth();
	stVersion->setRelativePosition(irr::core::recti(Scale(10), Scale(10), titleWidth + Scale(10), Scale(35)));
	stCoreVersion = env->addStaticText(L"", Scale(10, 40, 500, 65), false, false, wVersion);
	stExpectedCoreVersion = env->addStaticText(
		GetLocalizedExpectedCore().data(),
		Scale(10, 70, 290, 95), false, true, wVersion);
	stCompatVersion = env->addStaticText(
		GetLocalizedCompatVersion().data(),
		Scale(10, 100, 290, 125), false, true, wVersion);
	((irr::gui::CGUICustomContextMenu*)mVersion)->addItem(wVersion, -1);
	//main menu
	int mainMenuWidth = std::max(280, static_cast<int>(titleWidth / dpi_scale + 15));
	mainMenuLeftX = 510 - mainMenuWidth / 2;
	mainMenuRightX = 510 + mainMenuWidth / 2;
	wMainMenu = env->addWindow(Scale(mainMenuLeftX, 175, mainMenuRightX, 462), false, EDOPRO_VERSION_STRING);
	wMainMenu->getCloseButton()->setVisible(false);
	//wMainMenu->setVisible(!is_from_discord);
#define OFFSET(x1, y1, x2, y2) Scale(10, 30 + offset, mainMenuWidth - 10, 60 + offset)
	int offset = 0;
	btnOnlineMode = env->addButton(OFFSET(10, 30, 270, 60), wMainMenu, BUTTON_ONLINE_MULTIPLAYER, gDataManager->GetSysString(2042).data());
	defaultStrings.emplace_back(btnOnlineMode, 2042);
	offset += 35;
	btnLanMode = env->addButton(OFFSET(10, 30, 270, 60), wMainMenu, BUTTON_LAN_MODE, gDataManager->GetSysString(1200).data());
	defaultStrings.emplace_back(btnLanMode, 1200);
	offset += 35;
	btnSingleMode = env->addButton(OFFSET(10, 65, 270, 95), wMainMenu, BUTTON_SINGLE_MODE, gDataManager->GetSysString(1201).data());
	defaultStrings.emplace_back(btnSingleMode, 1201);
	btnSingleMode->setVisible(false);
#if EDOPRO_WINDOWS
	env->addButton(OFFSET(10, 65, 270, 95), wMainMenu, StudioBeginner, L"新手教學");
	offset += 35;
#endif
	btnReplayMode = env->addButton(OFFSET(10, 100, 270, 130), wMainMenu, BUTTON_REPLAY_MODE, gDataManager->GetSysString(1202).data());
	defaultStrings.emplace_back(btnReplayMode, 1202);
	offset += 35;
	btnDeckEdit = env->addButton(OFFSET(10, 135, 270, 165), wMainMenu, BUTTON_DECK_EDIT, gDataManager->GetSysString(1204).data());
	defaultStrings.emplace_back(btnDeckEdit, 1204);
	offset += 35;
#if EDOPRO_WINDOWS
	InitStudioReview(mainMenuWidth,offset);
	offset += 35;
#endif
	btnModeExit = env->addButton(OFFSET(10, 170, 270, 200), wMainMenu, BUTTON_MODE_EXIT, gDataManager->GetSysString(1210).data());
	defaultStrings.emplace_back(btnModeExit, 1210);
#undef OFFSET
	//lan mode
	wLanWindow = env->addWindow(Scale(220, 100, 800, 520), false, gDataManager->GetSysString(1200).data());
	defaultStrings.emplace_back(wLanWindow, 1200);
	wLanWindow->getCloseButton()->setVisible(false);
	wLanWindow->setVisible(false);
	irr::gui::IGUIElement* tmpptr = env->addStaticText(gDataManager->GetSysString(1220).data(), Scale(10, 30, 220, 50), false, false, wLanWindow);
	defaultStrings.emplace_back(tmpptr, 1220);
	ebNickName = env->addEditBox(gGameConfig->nickname.data(), Scale(110, 25, 450, 50), true, wLanWindow, EDITBOX_NICKNAME);
	ebNickName->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_CENTER);
	lstHostList = env->addListBox(Scale(10, 60, 570, 320), wLanWindow, LISTBOX_LAN_HOST, true);
	lstHostList->setItemHeight(Scale(18));
	btnLanRefresh = env->addButton(Scale(240, 325, 340, 350), wLanWindow, BUTTON_LAN_REFRESH, gDataManager->GetSysString(1217).data());
	defaultStrings.emplace_back(btnLanRefresh, 1217);
	tmpptr = env->addStaticText(gDataManager->GetSysString(1221).data(), Scale(10, 360, 220, 380), false, false, wLanWindow);
	defaultStrings.emplace_back(tmpptr, 1221);
	ebJoinHost = env->addEditBox(gGameConfig->lasthost.data(), Scale(110, 355, 350, 380), true, wLanWindow);
	ebJoinHost->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	ebJoinPort = env->addEditBox(gGameConfig->lastport.data(), Scale(360, 355, 420, 380), true, wLanWindow, EDITBOX_PORT_BOX);
	ebJoinPort->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	tmpptr = env->addStaticText(gDataManager->GetSysString(1222).data(), Scale(10, 390, 220, 410), false, false, wLanWindow);
	defaultStrings.emplace_back(tmpptr, 1222);
	ebJoinPass = env->addEditBox(gGameConfig->roompass.data(), Scale(110, 385, 420, 410), true, wLanWindow);
	ebJoinPass->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnJoinHost = env->addButton(Scale(460, 355, 570, 380), wLanWindow, BUTTON_JOIN_HOST, gDataManager->GetSysString(1223).data());
	defaultStrings.emplace_back(btnJoinHost, 1223);
	btnJoinCancel = env->addButton(Scale(460, 385, 570, 410), wLanWindow, BUTTON_JOIN_CANCEL, gDataManager->GetSysString(1212).data());
	defaultStrings.emplace_back(btnJoinCancel, 1212);
	btnCreateHost = env->addButton(Scale(460, 25, 570, 50), wLanWindow, BUTTON_CREATE_HOST, gDataManager->GetSysString(1224).data());
	defaultStrings.emplace_back(btnCreateHost, 1224);

	PopulateGameHostWindows();
	PopulateAIBotWindow();

	//img
	wCardImg = env->addStaticText(L"", Scale(1, 1, 1 + CARD_IMG_WRAPPER_WIDTH, 1 + CARD_IMG_WRAPPER_HEIGHT), true, false, 0, -1, true);
	wCardImg->setBackgroundColor(skin::CARDINFO_IMAGE_BACKGROUND_VAL);
	wCardImg->setVisible(false);
	imgCard = AlignElementWithParent(env->addImage(Scale(10, 9, 10 + CARD_IMG_WIDTH, 9 + CARD_IMG_HEIGHT), wCardImg));
	imgCard->setImage(imageManager.tCover[0]);
	imgCard->setScaleImage(true);
	imgCard->setUseAlphaChannel(true);
	//phase
	wPhase = env->addStaticText(L"", Scale(480, 310, 855, 330));
	wPhase->setVisible(false);
	btnDP = AlignElementWithParent(env->addButton(Scale(0, 0, 50, 20), wPhase, -1, L"\xff24\xff30"));
	btnDP->setEnabled(false);
	btnDP->setPressed(true);
	btnDP->setVisible(false);
	btnSP = AlignElementWithParent(env->addButton(Scale(0, 0, 50, 20), wPhase, -1, L"\xff33\xff30"));
	btnSP->setEnabled(false);
	btnSP->setPressed(true);
	btnSP->setVisible(false);
	btnM1 = AlignElementWithParent(env->addButton(Scale(160, 0, 210, 20), wPhase, -1, L"\xff2d\xff11"));
	btnM1->setEnabled(false);
	btnM1->setPressed(true);
	btnM1->setVisible(false);
	btnBP = AlignElementWithParent(env->addButton(Scale(160, 0, 210, 20), wPhase, BUTTON_BP, L"\xff22\xff30"));
	btnBP->setVisible(false);
	btnM2 = AlignElementWithParent(env->addButton(Scale(160, 0, 210, 20), wPhase, BUTTON_M2, L"\xff2d\xff12"));
	btnM2->setVisible(false);
	btnEP = AlignElementWithParent(env->addButton(Scale(320, 0, 370, 20), wPhase, BUTTON_EP, L"\xff25\xff30"));
	btnEP->setVisible(false);

	PopulateTabSettingsWindow();
	PopulateSettingsWindow();

	wBtnSettings = env->addWindow(Scale(0, 610, 30, 640));
	wBtnSettings->getCloseButton()->setVisible(false);
	wBtnSettings->setDraggable(false);
	wBtnSettings->setDrawTitlebar(false);
	wBtnSettings->setDrawBackground(false);
	auto dimBtnSettings = Scale(0, 0, 30, 30);
	btnSettings = irr::gui::CGUIImageButton::addImageButton(env, dimBtnSettings, wBtnSettings, BUTTON_SHOW_SETTINGS);
	btnSettings->setDrawBorder(false);
	btnSettings->setImageSize(dimBtnSettings.getSize());
	btnSettings->setImage(imageManager.tSettings);
	//
	wHand = env->addWindow(Scale(500, 450, 825, 605), false, L"");
	wHand->getCloseButton()->setVisible(false);
	wHand->setDraggable(false);
	wHand->setDrawTitlebar(false);
	wHand->setVisible(false);
	for(int i = 0; i < 3; ++i) {
		auto dim = Scale(10 + 105 * i, 10, 105 + 105 * i, 144);
		btnHand[i] = irr::gui::CGUIImageButton::addImageButton(env, dim, wHand, BUTTON_HAND1 + i);
		btnHand[i]->setImageSize(dim.getSize());
		btnHand[i]->setImage(imageManager.tHand[i]);
	}
	//
	wFTSelect = env->addWindow(Scale(550, 240, 780, 340), false, L"");
	wFTSelect->getCloseButton()->setVisible(false);
	wFTSelect->setVisible(false);
	btnFirst = env->addButton(Scale(10, 30, 220, 55), wFTSelect, BUTTON_FIRST, gDataManager->GetSysString(100).data());
	defaultStrings.emplace_back(btnFirst, 100);
	btnSecond = env->addButton(Scale(10, 60, 220, 85), wFTSelect, BUTTON_SECOND, gDataManager->GetSysString(101).data());
	defaultStrings.emplace_back(btnSecond, 101);
	//message (310)
	wMessage = env->addWindow(Scale(490, 200, 840, 340), false, gDataManager->GetSysString(1216).data());
	defaultStrings.emplace_back(wMessage, 1216);
	wMessage->getCloseButton()->setVisible(false);
	wMessage->setVisible(false);
	stMessage = irr::gui::CGUICustomText::addCustomText(L"", false, env, wMessage, -1, Scale(10, 20, 350, 100));
	stMessage->setWordWrap(true);
	stMessage->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_CENTER);
	btnMsgOK = env->addButton(Scale(130, 105, 220, 130), wMessage, BUTTON_MSG_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnMsgOK, 1211);
	//auto fade message (310)
	wACMessage = env->addWindow(Scale(490, 240, 840, 300), false, L"");
	wACMessage->getCloseButton()->setVisible(false);
	wACMessage->setVisible(false);
	wACMessage->setDrawBackground(false);
	wACMessage->setDraggable(false);
	stACMessage = irr::gui::CGUICustomText::addCustomText(L"", true, env, wACMessage, -1, Scale(0, 0, 350, 60), true);
	stACMessage->setWordWrap(true);
	stACMessage->setBackgroundColor(skin::DUELFIELD_ANNOUNCE_TEXT_BACKGROUND_COLOR_VAL);
	auto tmp_color = skin::DUELFIELD_ANNOUNCE_TEXT_COLOR_VAL;
	if(tmp_color != 0)
		stACMessage->setOverrideColor(tmp_color);
	stACMessage->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	//yes/no (310)
	wQuery = env->addWindow(Scale(490, 200, 840, 340), false, gDataManager->GetSysString(560).data());
	defaultStrings.emplace_back(wQuery, 560);
	wQuery->getCloseButton()->setVisible(false);
	wQuery->setVisible(false);
	stQMessage = irr::gui::CGUICustomText::addCustomText(L"", false, env, wQuery, -1, Scale(10, 20, 350, 100));
	stQMessage->setWordWrap(true);
	stQMessage->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_CENTER);
	btnYes = env->addButton(Scale(100, 105, 150, 130), wQuery, BUTTON_YES, gDataManager->GetSysString(1213).data());
	defaultStrings.emplace_back(btnYes, 1213);
	btnNo = env->addButton(Scale(200, 105, 250, 130), wQuery, BUTTON_NO, gDataManager->GetSysString(1214).data());
	defaultStrings.emplace_back(btnNo, 1214);
	//options (310)
	wOptions = env->addWindow(Scale(490, 200, 840, 340), false, L"");
	wOptions->getCloseButton()->setVisible(false);
	wOptions->setVisible(false);
	stOptions = irr::gui::CGUICustomText::addCustomText(L"", false, env, wOptions, -1, Scale(20, 20, 350, 100));
	stOptions->setWordWrap(true);
	stOptions->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_CENTER);
	btnOptionOK = env->addButton(Scale(130, 105, 220, 130), wOptions, BUTTON_OPTION_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnOptionOK, 1211);
	btnOptionp = env->addButton(Scale(20, 105, 60, 130), wOptions, BUTTON_OPTION_PREV, gDataManager->GetSysString(1432).data());
	defaultStrings.emplace_back(btnOptionp, 1432);
	btnOptionn = env->addButton(Scale(290, 105, 330, 130), wOptions, BUTTON_OPTION_NEXT, gDataManager->GetSysString(1433).data());
	defaultStrings.emplace_back(btnOptionn, 1433);
	for(int i = 0; i < 5; ++i) {
		btnOption[i] = env->addButton(Scale(10, 30 + 40 * i, 340, 60 + 40 * i), wOptions, BUTTON_OPTION_0 + i, L"");
	}
	scrOption = env->addScrollBar(false, Scale(350, 30, 365, 220), wOptions, SCROLL_OPTION_SELECT);
	scrOption->setLargeStep(1);
	scrOption->setSmallStep(1);
	scrOption->setMin(0);
	//pos select
	wPosSelect = env->addWindow(Scale(340, 200, 935, 410), false, gDataManager->GetSysString(561).data());
	defaultStrings.emplace_back(wPosSelect, 561);
	wPosSelect->getCloseButton()->setVisible(false);
	wPosSelect->setVisible(false);
	irr::core::dimension2di imgsize = { Scale<irr::s32>(CARD_IMG_WIDTH * 0.5f), Scale<irr::s32>(CARD_IMG_HEIGHT * 0.5f) };
	btnPSAU = irr::gui::CGUIImageButton::addImageButton(env, Scale(10, 45, 150, 185), wPosSelect, BUTTON_POS_AU);
	btnPSAU->setImageSize(imgsize);
	btnPSAD = irr::gui::CGUIImageButton::addImageButton(env, Scale(155, 45, 295, 185), wPosSelect, BUTTON_POS_AD);
	btnPSAD->setImageSize(imgsize);
	btnPSAD->setImage(imageManager.tCover[0]);
	btnPSDU = irr::gui::CGUIImageButton::addImageButton(env, Scale(300, 45, 440, 185), wPosSelect, BUTTON_POS_DU);
	btnPSDU->setImageSize(imgsize);
	btnPSDU->setImageRotation(270);
	btnPSDD = irr::gui::CGUIImageButton::addImageButton(env, Scale(445, 45, 585, 185), wPosSelect, BUTTON_POS_DD);
	btnPSDD->setImageSize(imgsize);
	btnPSDD->setImageRotation(270);
	btnPSDD->setImage(imageManager.tCover[0]);
	//card select
	imgsize = { Scale<irr::s32>(CARD_IMG_WIDTH * 0.6f), Scale<irr::s32>(CARD_IMG_HEIGHT * 0.6f) };
	wCardSelect = env->addWindow(Scale(320, 100, 1000, 400), false, L"");
	wCardSelect->getCloseButton()->setVisible(false);
	wCardSelect->setVisible(false);
	for(int i = 0; i < 5; ++i) {
		stCardPos[i] = env->addStaticText(L"", Scale(30 + 125 * i, 30, 150 + 125 * i, 50), true, false, wCardSelect, -1, true);
		stCardPos[i]->setBackgroundColor(0xffffffff);
		stCardPos[i]->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		btnCardSelect[i] = irr::gui::CGUIImageButton::addImageButton(env, Scale(30 + 125 * i, 55, 150 + 125 * i, 225), wCardSelect, BUTTON_CARD_0 + i);
		btnCardSelect[i]->setImageSize(imgsize);
	}
	scrCardList = env->addScrollBar(true, Scale(30, 235, 650, 255), wCardSelect, SCROLL_CARD_SELECT);
	scrCardList->setLargeStep(scrCardList->getMax());
	btnSelectOK = env->addButton(Scale(300, 265, 380, 290), wCardSelect, BUTTON_CARD_SEL_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnSelectOK, 1211);
	//card display
	wCardDisplay = env->addWindow(Scale(320, 100, 1000, 400), false, L"");
	wCardDisplay->getCloseButton()->setVisible(false);
	wCardDisplay->setVisible(false);
	for(int i = 0; i < 5; ++i) {
		stDisplayPos[i] = env->addStaticText(L"", Scale(30 + 125 * i, 30, 150 + 125 * i, 50), true, false, wCardDisplay, -1, true);
		stDisplayPos[i]->setBackgroundColor(0xffffffff);
		stDisplayPos[i]->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		btnCardDisplay[i] = irr::gui::CGUIImageButton::addImageButton(env, Scale(30 + 125 * i, 55, 150 + 125 * i, 225), wCardDisplay, BUTTON_DISPLAY_0 + i);
		btnCardDisplay[i]->setImageSize(imgsize);
	}
	scrDisplayList = env->addScrollBar(true, Scale(30, 235, 650, 255), wCardDisplay, SCROLL_CARD_DISPLAY);
	btnDisplayOK = env->addButton(Scale(300, 265, 380, 290), wCardDisplay, BUTTON_CARD_DISP_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnDisplayOK, 1211);
	//announce number
	wANNumber = env->addWindow(Scale(550, 200, 780, 295), false, L"");
	wANNumber->getCloseButton()->setVisible(false);
	wANNumber->setVisible(false);
	cbANNumber =  AddComboBox(env, Scale(40, 30, 190, 50), wANNumber, -1);
	cbANNumber->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnANNumberOK = env->addButton(Scale(80, 60, 150, 85), wANNumber, BUTTON_ANNUMBER_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnANNumberOK, 1211);
	//announce card
	wANCard = env->addWindow(Scale(430, 170, 840, 370), false, L"");
	wANCard->getCloseButton()->setVisible(false);
	wANCard->setVisible(false);
	ebANCard = env->addEditBox(L"", Scale(20, 25, 390, 45), true, wANCard, EDITBOX_ANCARD);
	ebANCard->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	lstANCard = env->addListBox(Scale(20, 50, 390, 160), wANCard, LISTBOX_ANCARD, true);
	btnANCardOK = env->addButton(Scale(60, 165, 350, 190), wANCard, BUTTON_ANCARD_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnANCardOK, 1211);
	//announce attribute
	wANAttribute = env->addWindow(Scale(500, 200, 830, 285), false, gDataManager->GetSysString(562).data());
	defaultStrings.emplace_back(wANAttribute, 562);
	wANAttribute->getCloseButton()->setVisible(false);
	wANAttribute->setVisible(false);
	for(int i = 0; i < 7; ++i) {
		chkAttribute[i] = env->addCheckBox(false, Scale(10 + (i % 4) * 80, 25 + (i / 4) * 25, 90 + (i % 4) * 80, 50 + (i / 4) * 25),
										   wANAttribute, CHECK_ATTRIBUTE, gDataManager->GetSysString(1010 + i).data());
		defaultStrings.emplace_back(chkAttribute[i], 1010 + i);
	}
	//announce race
	wANRace = env->addWindow(Scale(480, 200, 850, 410), false, gDataManager->GetSysString(563).data());
	defaultStrings.emplace_back(wANRace, 563);
	wANRace->getCloseButton()->setVisible(false);
	wANRace->setVisible(false);
	{
		auto tmpPanel = irr::gui::Panel::addPanel(env, wANRace, -1, wANRace->getClientRect(), true, false);
		auto crPanel = tmpPanel->getSubpanel();
		for(int i = 0; i < static_cast<int>(sizeofarr(chkRace)); ++i) {
			auto string = gDataManager->GetRaceStringIndex(i);
			chkRace[i] = env->addCheckBox(false, Scale(10 + (i % 3) * 120, (i / 3) * 25, 150 + (i % 3) * 120, 25 + (i / 3) * 25),
										  crPanel, CHECK_RACE, gDataManager->GetSysString(string).data());
			defaultStrings.emplace_back(chkRace[i], string);
		}
	}
	//selection hint
	stHintMsg = env->addStaticText(L"", Scale(500, 60, 820, 90), true, false, 0, -1, false);
	stHintMsg->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
	tmp_color = skin::DUELFIELD_TOOLTIP_TEXT_COLOR_VAL;
	if(tmp_color != 0)
		stHintMsg->setOverrideColor(tmp_color);
	stHintMsg->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stHintMsg->setVisible(false);
	//cmd menu
	wCmdMenu = env->addWindow(Scale(10, 10, 110, 179), false, L"");
	wCmdMenu->setDrawTitlebar(false);
	wCmdMenu->setVisible(false);
	wCmdMenu->getCloseButton()->setVisible(false);
	btnActivate = env->addButton(Scale(1, 1, 99, 21), wCmdMenu, BUTTON_CMD_ACTIVATE, gDataManager->GetSysString(1150).data());
	defaultStrings.emplace_back(btnActivate, 1150);
	btnSummon = env->addButton(Scale(1, 22, 99, 42), wCmdMenu, BUTTON_CMD_SUMMON, gDataManager->GetSysString(1151).data());
	defaultStrings.emplace_back(btnSummon, 1151);
	btnSPSummon = env->addButton(Scale(1, 43, 99, 63), wCmdMenu, BUTTON_CMD_SPSUMMON, gDataManager->GetSysString(1152).data());
	defaultStrings.emplace_back(btnSPSummon, 1152);
	btnMSet = env->addButton(Scale(1, 64, 99, 84), wCmdMenu, BUTTON_CMD_MSET, gDataManager->GetSysString(1153).data());
	defaultStrings.emplace_back(btnMSet, 1153);
	btnSSet = env->addButton(Scale(1, 85, 99, 105), wCmdMenu, BUTTON_CMD_SSET, gDataManager->GetSysString(1153).data());
	defaultStrings.emplace_back(btnSSet, 1153);
	btnRepos = env->addButton(Scale(1, 106, 99, 126), wCmdMenu, BUTTON_CMD_REPOS, gDataManager->GetSysString(1154).data());
	defaultStrings.emplace_back(btnRepos, 1154);
	btnAttack = env->addButton(Scale(1, 127, 99, 147), wCmdMenu, BUTTON_CMD_ATTACK, gDataManager->GetSysString(1157).data());
	defaultStrings.emplace_back(btnAttack, 1157);
	btnShowList = env->addButton(Scale(1, 148, 99, 168), wCmdMenu, BUTTON_CMD_SHOWLIST, gDataManager->GetSysString(1158).data());
	defaultStrings.emplace_back(btnShowList, 1158);
	btnOperation = env->addButton(Scale(1, 169, 99, 189), wCmdMenu, BUTTON_CMD_ACTIVATE, gDataManager->GetSysString(1161).data());
	defaultStrings.emplace_back(btnOperation, 1161);
	btnReset = env->addButton(Scale(1, 190, 99, 210), wCmdMenu, BUTTON_CMD_RESET, gDataManager->GetSysString(1162).data());
	defaultStrings.emplace_back(btnReset, 1162);
	//deck edit
	wDeckEdit = AlignElementWithParent(env->addStaticText(L"", Scale(309, 8, 605, 130), true, false, 0, -1, true));
	wDeckEdit->setVisible(false);
	stBanlist = env->addStaticText(gDataManager->GetSysString(1300).data(), Scale(10, 9, 100, 29), false, false, wDeckEdit);
	defaultStrings.emplace_back(stBanlist, 1300);
	cbDBLFList = AlignElementWithParent(AddComboBox(env, Scale(80, 5, 220, 30), wDeckEdit, COMBOBOX_DBLFLIST));
	cbDBLFList->setMaxSelectionRows(10);
	auto* deckRuleCheck = AlignElementWithParent(env->addButton(Scale(225, 5, 290, 30), wDeckEdit, 31093, L"\u6aa2\u67e5\u724c\u7d44"));
	deckRuleCheck->setToolTipText(L"依所選禁限卡表，檢查目前編輯中的牌組");
	stDeck = env->addStaticText(gDataManager->GetSysString(1301).data(), Scale(10, 39, 100, 59), false, false, wDeckEdit);
	defaultStrings.emplace_back(stDeck, 1301);
	cbDBDecks = AlignElementWithParent(AddComboBox(env, Scale(80, 35, 220, 60), wDeckEdit, COMBOBOX_DBDECKS));
	cbDBDecks->setMaxSelectionRows(15);

	btnSaveDeck = AlignElementWithParent(env->addButton(Scale(225, 35, 290, 60), wDeckEdit, BUTTON_SAVE_DECK, gDataManager->GetSysString(1302).data()));
	defaultStrings.emplace_back(btnSaveDeck, 1302);
	btnRenameDeck = AlignElementWithParent(env->addButton(Scale(5, 65, 75, 90), wDeckEdit, BUTTON_RENAME_DECK, gDataManager->GetSysString(1362).data()));
	defaultStrings.emplace_back(btnRenameDeck, 1362);
	ebDeckname = AlignElementWithParent(env->addEditBox(L"", Scale(80, 65, 220, 90), true, wDeckEdit, EDITBOX_DECK_NAME));
	ebDeckname->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnSaveDeckAs = AlignElementWithParent(env->addButton(Scale(225, 65, 290, 90), wDeckEdit, BUTTON_SAVE_DECK_AS, gDataManager->GetSysString(1303).data()));
	defaultStrings.emplace_back(btnSaveDeckAs, 1303);
	AlignElementWithParent(env->addButton(Scale(209,95,290,120),wDeckEdit,191251,L"訓練機器人"));
	btnShuffleDeck = AlignElementWithParent(env->addButton(Scale(5, 95, 53, 120), wDeckEdit, BUTTON_SHUFFLE_DECK, gDataManager->GetSysString(1307).data()));
	defaultStrings.emplace_back(btnShuffleDeck, 1307);
	btnSortDeck = AlignElementWithParent(env->addButton(Scale(56, 95, 104, 120), wDeckEdit, BUTTON_SORT_DECK, gDataManager->GetSysString(1305).data()));
	defaultStrings.emplace_back(btnSortDeck, 1305);
	btnClearDeck = AlignElementWithParent(env->addButton(Scale(107, 95, 155, 120), wDeckEdit, BUTTON_CLEAR_DECK, gDataManager->GetSysString(1304).data()));
	defaultStrings.emplace_back(btnClearDeck, 1304);
	btnDeleteDeck = AlignElementWithParent(env->addButton(Scale(158, 95, 206, 120), wDeckEdit, BUTTON_DELETE_DECK, gDataManager->GetSysString(1308).data()));
	defaultStrings.emplace_back(btnDeleteDeck, 1308);
	btnSideOK = AlignElementWithParent(env->addButton(Scale(510, 40, 820, 80), nullptr, BUTTON_SIDE_OK, gDataManager->GetSysString(1334).data()));
	defaultStrings.emplace_back(btnSideOK, 1334);
	btnSideOK->setVisible(false);
	btnSideShuffle = AlignElementWithParent(env->addButton(Scale(310, 100, 370, 130), nullptr, BUTTON_SHUFFLE_DECK, gDataManager->GetSysString(1307).data()));
	defaultStrings.emplace_back(btnSideShuffle, 1307);
	btnSideShuffle->setVisible(false);
	btnSideSort = AlignElementWithParent(env->addButton(Scale(375, 100, 435, 130), nullptr, BUTTON_SORT_DECK, gDataManager->GetSysString(1305).data()));
	defaultStrings.emplace_back(btnSideSort, 1305);
	btnSideSort->setVisible(false);
	btnSideReload = AlignElementWithParent(env->addButton(Scale(440, 100, 500, 130), nullptr, BUTTON_SIDE_RELOAD, gDataManager->GetSysString(1309).data()));
	defaultStrings.emplace_back(btnSideReload, 1309);
	btnSideReload->setVisible(false);
	btnHandTest = AlignElementWithParent(env->addButton(Scale(205, 90, 295, 130), nullptr, BUTTON_HAND_TEST, gDataManager->GetSysString(1297).data()));
	defaultStrings.emplace_back(btnHandTest, 1297);
	btnHandTest->setVisible(false);

	btnHandTestSettings = AlignElementWithParent(env->addButton(Scale(205, 140, 295, 180), 0, BUTTON_HAND_TEST_SETTINGS, L""));
	btnHandTestSettings->setVisible(false);

	stHandTestSettings = AlignElementWithParent(irr::gui::CGUICustomText::addCustomText(gDataManager->GetSysString(1375).data(), false, env, btnHandTestSettings, -1, Scale(0, 0, 90, 40)));
	stHandTestSettings->setWordWrap(true);
	stHandTestSettings->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	defaultStrings.emplace_back(stHandTestSettings, 1375);

	wHandTest = env->addWindow(Scale(mainMenuLeftX, 200, mainMenuRightX, 450), false, gDataManager->GetSysString(1297).data());
	wHandTest->getCloseButton()->setVisible(false);
	wHandTest->setVisible(false);
	defaultStrings.emplace_back(wHandTest, 1297);
	offset = 0;
	auto nextHandTestRow = [&offset,this](int leftRail, int rightRail, bool increment = true) {
		if(increment) offset += 35;
		return Scale(leftRail, offset, rightRail, offset + 25);
	};
	chkHandTestNoOpponent = env->addCheckBox(false, nextHandTestRow(10, mainMenuWidth - 10), wHandTest, -1, gDataManager->GetSysString(2081).data());
	defaultStrings.emplace_back(chkHandTestNoOpponent, 2081);
	chkHandTestNoShuffle = env->addCheckBox(false, nextHandTestRow(10, mainMenuWidth - 10), wHandTest, -1, gDataManager->GetSysString(1230).data());
	defaultStrings.emplace_back(chkHandTestNoShuffle, 1230);
	tmpptr = env->addStaticText(gDataManager->GetSysString(1232).data(), nextHandTestRow(10, 90), false, false, wHandTest);
	defaultStrings.emplace_back(tmpptr, 1232);
	ebHandTestStartHand = env->addEditBox(L"5", nextHandTestRow(95, 175, false), true, wHandTest, EDITBOX_NUMERIC);
	ebHandTestStartHand->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	tmpptr = env->addStaticText(gDataManager->GetSysString(1236).data(), nextHandTestRow(10, 90), false, false, wHandTest);
	defaultStrings.emplace_back(tmpptr, 1236);
	cbHandTestDuelRule = AddComboBox(env, nextHandTestRow(95, mainMenuWidth - 10, false), wHandTest);
	ReloadCBDuelRule(cbHandTestDuelRule);
	cbHandTestDuelRule->setSelected(4);
	chkHandTestSaveReplay = env->addCheckBox(gGameConfig->saveHandTest, nextHandTestRow(10, mainMenuWidth - 10), wHandTest, CHECKBOX_SAVE_HAND_TEST_REPLAY, gDataManager->GetSysString(2077).data());
	defaultStrings.emplace_back(chkHandTestSaveReplay, 2077);
	tmpptr = env->addButton(nextHandTestRow(10, mainMenuWidth / 2 - 5), wHandTest, BUTTON_HAND_TEST_CANCEL, gDataManager->GetSysString(1210).data()); // cancel
	defaultStrings.emplace_back(tmpptr, 1210);
	tmpptr = env->addButton(nextHandTestRow(mainMenuWidth / 2 + 5, mainMenuWidth - 10, false), wHandTest, BUTTON_HAND_TEST_START, gDataManager->GetSysString(1215).data()); // start
	defaultStrings.emplace_back(tmpptr, 1215);
	//

	btnYdkeManage = AlignElementWithParent(env->addButton(Scale(205, 190, 295, 230), 0, BUTTON_DECK_YDKE_MANAGE, gDataManager->GetSysString(2083).data()));
	defaultStrings.emplace_back(btnYdkeManage, 2083);
	btnYdkeManage->setVisible(false);
	btnYdkeManage->setEnabled(true);
	auto* seriesDeckPicker = AlignElementWithParent(env->addButton(Scale(205, 236, 295, 260), nullptr, 31091, L"找同系列牌組"));
	seriesDeckPicker->setVisible(false);
	seriesDeckPicker->setEnabled(false);

	wYdkeManage = env->addWindow(Scale(mainMenuLeftX, 200, mainMenuRightX, 450), false, gDataManager->GetSysString(2084).data());
	defaultStrings.emplace_back(wYdkeManage, 2084);
	wYdkeManage->getCloseButton()->setVisible(false);
	wYdkeManage->setVisible(false);
	offset = 30;
	auto nextYdkeManageRow = [&offset, &mainMenuWidth, this](bool increment = true) {
		if(increment) offset += 55;
		return Scale(10, offset, mainMenuWidth - 10, offset + 40);
	};
	tmpptr = env->addButton(nextYdkeManageRow(false), wYdkeManage, BUTTON_IMPORT_YDKE, gDataManager->GetSysString(2085).data());
	defaultStrings.emplace_back(tmpptr, 2085);
	tmpptr = env->addButton(nextYdkeManageRow(), wYdkeManage, BUTTON_EXPORT_YDKE, gDataManager->GetSysString(2086).data());
	defaultStrings.emplace_back(tmpptr, 2086);
	tmpptr = env->addButton(nextYdkeManageRow(), wYdkeManage, BUTTON_EXPORT_DECK_PLAINTEXT, gDataManager->GetSysString(2087).data());
	defaultStrings.emplace_back(tmpptr, 2087);
	tmpptr = env->addButton(nextYdkeManageRow(), wYdkeManage, BUTTON_CLOSE_YDKE_WINDOW, gDataManager->GetSysString(1210).data());
	defaultStrings.emplace_back(tmpptr, 1210);
	//
	scrFilter = AlignElementWithParent(env->addScrollBar(false, Scale(999, 161, 1019, 629), 0, SCROLL_FILTER));
	scrFilter->setLargeStep(DECK_SEARCH_SCROLL_STEP);
	scrFilter->setSmallStep(DECK_SEARCH_SCROLL_STEP);
	scrFilter->setVisible(false);
	//sort type
	wSort = AlignElementWithParent(env->addStaticText(L"", Scale(930, 132, 1020, 156), true, false, 0, -1, true));
	cbSortType = AlignElementWithParent(AddComboBox(env, Scale(10, 2, 85, 22), wSort, COMBOBOX_SORTTYPE));
	cbSortType->setMaxSelectionRows(10);
	ReloadCBSortType();
	wSort->setVisible(false);
	//filters
	wFilter = AlignElementWithParent(env->addStaticText(L"", Scale(610, 8, 1020, 130), true, false, 0, -1, true));
	wFilter->setVisible(false);
	stCategory = env->addStaticText(gDataManager->GetSysString(1311).data(), Scale(10, 5, 70, 25), false, false, wFilter);
	defaultStrings.emplace_back(stCategory, 1311);
	cbCardType = AlignElementWithParent(AddComboBox(env, Scale(60, 3, 120, 23), wFilter, COMBOBOX_MAINTYPE));
	ReloadCBCardType();
	cbCardType2 = AlignElementWithParent(AddComboBox(env, Scale(130, 3, 190, 23), wFilter, COMBOBOX_SECONDTYPE));
	cbCardType2->setMaxSelectionRows(20);
	cbCardType2->addItem(gDataManager->GetSysString(1310).data(), 0);
	chkAnime = AlignElementWithParent(env->addCheckBox(gGameConfig->chkAnime, Scale(10, 96, 120, 118), wFilter, CHECKBOX_SHOW_ANIME, gDataManager->GetSysString(1999).data()));
	defaultStrings.emplace_back(chkAnime, 1999);
	stLimit = env->addStaticText(gDataManager->GetSysString(1315).data(), Scale(205, 5, 280, 25), false, false, wFilter);
	defaultStrings.emplace_back(stLimit, 1315);
	cbLimit = AlignElementWithParent(AddComboBox(env, Scale(260, 3, 390, 23), wFilter, COMBOBOX_OTHER_FILT));
	cbLimit->setMaxSelectionRows(10);
	ReloadCBLimit();
	stAttribute = env->addStaticText(gDataManager->GetSysString(1319).data(), Scale(10, 28, 70, 48), false, false, wFilter);
	defaultStrings.emplace_back(stAttribute, 1319);
	cbAttribute = AlignElementWithParent(AddComboBox(env, Scale(60, 26, 190, 46), wFilter, COMBOBOX_OTHER_FILT));
	cbAttribute->setMaxSelectionRows(10);
	ReloadCBAttribute();
	stRace = env->addStaticText(gDataManager->GetSysString(1321).data(), Scale(10, 51, 70, 71), false, false, wFilter);
	defaultStrings.emplace_back(stRace, 1321);
	cbRace = AlignElementWithParent(AddComboBox(env, Scale(60, 49, 190, 69), wFilter, COMBOBOX_OTHER_FILT));
	cbRace->setMaxSelectionRows(10);
	ReloadCBRace();
	stAttack = env->addStaticText(gDataManager->GetSysString(1322).data(), Scale(205, 28, 280, 48), false, false, wFilter);
	defaultStrings.emplace_back(stAttack, 1322);
	ebAttack = AlignElementWithParent(env->addEditBox(L"", Scale(260, 26, 340, 46), true, wFilter, EDITBOX_ATTACK));
	ebAttack->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stDefense = env->addStaticText(gDataManager->GetSysString(1323).data(), Scale(205, 51, 280, 71), false, false, wFilter);
	defaultStrings.emplace_back(stDefense, 1323);
	ebDefense = AlignElementWithParent(env->addEditBox(L"", Scale(260, 49, 340, 69), true, wFilter, EDITBOX_DEFENSE));
	ebDefense->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stStar = env->addStaticText(gDataManager->GetSysString(1324).data(), Scale(10, 74, 80, 94), false, false, wFilter);
	defaultStrings.emplace_back(stStar, 1324);
	ebStar = AlignElementWithParent(env->addEditBox(L"", Scale(60, 72, 100, 92), true, wFilter, EDITBOX_STAR));
	ebStar->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stScale = env->addStaticText(gDataManager->GetSysString(1336).data(), Scale(110, 74, 150, 94), false, false, wFilter);
	defaultStrings.emplace_back(stScale, 1336);
	ebScale = AlignElementWithParent(env->addEditBox(L"", Scale(150, 72, 190, 92), true, wFilter, EDITBOX_SCALE));
	ebScale->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stSearch = env->addStaticText(gDataManager->GetSysString(1325).data(), Scale(205, 74, 280, 94), false, false, wFilter);
	defaultStrings.emplace_back(stSearch, 1325);
	ebCardName = AlignElementWithParent(env->addEditBox(L"", Scale(260, 72, 390, 92), true, wFilter, EDITBOX_KEYWORD));
	ebCardName->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnEffectFilter = AlignElementWithParent(env->addButton(Scale(345, 28, 390, 69), wFilter, BUTTON_EFFECT_FILTER, gDataManager->GetSysString(1326).data()));
	defaultStrings.emplace_back(btnEffectFilter, 1326);
	btnStartFilter = AlignElementWithParent(env->addButton(Scale(327, 96, 390, 118), wFilter, BUTTON_START_FILTER, gDataManager->GetSysString(1327).data()));
	defaultStrings.emplace_back(btnStartFilter, 1327);
	btnClearFilter = AlignElementWithParent(env->addButton(Scale(264, 96, 322, 118), wFilter, BUTTON_CLEAR_FILTER, gDataManager->GetSysString(1304).data()));
	defaultStrings.emplace_back(btnClearFilter, 1304);
	btnSeriesDecks = AlignElementWithParent(env->addButton(Scale(194, 96, 258, 118), wFilter, 31092, L"同系列"));
	btnSeriesDecks->setVisible(false);
	btnSeriesDecks->setEnabled(false);
	wCategories = env->addWindow(Scale(450, 60, 1000, 270), false, L"");
	wCategories->getCloseButton()->setVisible(false);
	wCategories->setDrawTitlebar(false);
	wCategories->setDraggable(false);
	wCategories->setVisible(false);
	btnCategoryOK = env->addButton(Scale(200, 175, 300, 200), wCategories, BUTTON_CATEGORY_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnCategoryOK, 1211);
	for(int i = 0; i < 32; ++i) {
		chkCategory[i] = env->addCheckBox(false, Scale(10 + (i % 4) * 130, 10 + (i / 4) * 20, 140 + (i % 4) * 130, 30 + (i / 4) * 20), wCategories, -1, gDataManager->GetSysString(1100 + i).data());
		defaultStrings.emplace_back(chkCategory[i], 1100 + i);
	}
	btnMarksFilter = AlignElementWithParent(env->addButton(Scale(126, 96, 188, 118), wFilter, BUTTON_MARKS_FILTER, gDataManager->GetSysString(1374).data()));
	defaultStrings.emplace_back(btnMarksFilter, 1374);
	wLinkMarks = env->addWindow(Scale(700, 30, 820, 150), false, L"");
	wLinkMarks->getCloseButton()->setVisible(false);
	wLinkMarks->setDrawTitlebar(false);
	wLinkMarks->setDraggable(false);
	wLinkMarks->setVisible(false);
	btnMarksOK = env->addButton(Scale(45, 45, 75, 75), wLinkMarks, BUTTON_MARKERS_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnMarksOK, 1211);
	btnMark[0] = env->addButton(Scale(10, 10, 40, 40), wLinkMarks, -1, L"\u2196");
	btnMark[1] = env->addButton(Scale(45, 10, 75, 40), wLinkMarks, -1, L"\u2191");
	btnMark[2] = env->addButton(Scale(80, 10, 110, 40), wLinkMarks, -1, L"\u2197");
	btnMark[3] = env->addButton(Scale(10, 45, 40, 75), wLinkMarks, -1, L"\u2190");
	btnMark[4] = env->addButton(Scale(80, 45, 110, 75), wLinkMarks, -1, L"\u2192");
	btnMark[5] = env->addButton(Scale(10, 80, 40, 110), wLinkMarks, -1, L"\u2199");
	btnMark[6] = env->addButton(Scale(45, 80, 75, 110), wLinkMarks, -1, L"\u2193");
	btnMark[7] = env->addButton(Scale(80, 80, 110, 110), wLinkMarks, -1, L"\u2198");
	for(int i=0;i<8;i++)
		btnMark[i]->setIsPushButton(true);
	//replay window
	wReplay = env->addWindow(Scale(220, 100, 800, 520), false, gDataManager->GetSysString(1202).data());
	defaultStrings.emplace_back(wReplay, 1202);
	wReplay->getCloseButton()->setVisible(false);
	wReplay->setVisible(false);
	lstReplayList = irr::gui::CGUIFileSelectListBox::addFileSelectListBox(env, wReplay, LISTBOX_REPLAY_LIST, Scale(10, 30, 350, 400), true, true, false);
	lstReplayList->setWorkingPath(L"./replay", true);
	lstReplayList->addFilteredExtensions({L"yrp", L"yrpx"});
	lstReplayList->setItemHeight(Scale(18));
	btnLoadReplay = env->addButton(Scale(470, 355, 570, 380), wReplay, BUTTON_LOAD_REPLAY, gDataManager->GetSysString(1348).data());
	defaultStrings.emplace_back(btnLoadReplay, 1348);
	btnLoadReplay->setEnabled(false);
	btnDeleteReplay = env->addButton(Scale(360, 355, 460, 380), wReplay, BUTTON_DELETE_REPLAY, gDataManager->GetSysString(1361).data());
	defaultStrings.emplace_back(btnDeleteReplay, 1361);
	btnDeleteReplay->setEnabled(false);
	btnRenameReplay = env->addButton(Scale(360, 385, 460, 410), wReplay, BUTTON_RENAME_REPLAY, gDataManager->GetSysString(1362).data());
	defaultStrings.emplace_back(btnRenameReplay, 1362);
	btnRenameReplay->setEnabled(false);
	btnReplayCancel = env->addButton(Scale(470, 385, 570, 410), wReplay, BUTTON_CANCEL_REPLAY, gDataManager->GetSysString(1347).data());
	defaultStrings.emplace_back(btnReplayCancel, 1347);
 	tmpptr = env->addStaticText(gDataManager->GetSysString(1349).data(), Scale(360, 30, 570, 50), false, true, wReplay);
	defaultStrings.emplace_back(tmpptr, 1349);
	stReplayInfo = irr::gui::CGUICustomText::addCustomText(L"", false, env, wReplay, -1, Scale(360, 60, 570, 242));
	stReplayInfo->setWordWrap(true);
	btnExportDeck = env->addButton(Scale(470, 325, 570, 350), wReplay, BUTTON_EXPORT_DECK, gDataManager->GetSysString(1358).data());
	defaultStrings.emplace_back(btnExportDeck, 1358);
	btnExportDeck->setEnabled(false);
	btnShareReplay = env->addButton(Scale(360, 325, 460, 350), wReplay, BUTTON_SHARE_REPLAY, gDataManager->GetSysString(1378).data());
	defaultStrings.emplace_back(btnShareReplay, 1378);
	btnShareReplay->setEnabled(false);
#if !EDOPRO_ANDROID
	btnShareReplay->setVisible(false);
#endif
	chkYrp = env->addCheckBox(false, Scale(360, 250, 560, 270), wReplay, -1, gDataManager->GetSysString(1356).data());
	defaultStrings.emplace_back(chkYrp, 1356);
 	tmpptr = env->addStaticText(gDataManager->GetSysString(1353).data(), Scale(360, 275, 570, 295), false, true, wReplay);
	defaultStrings.emplace_back(tmpptr, 1353);
	ebRepStartTurn = env->addEditBox(L"", Scale(360, 300, 460, 320), true, wReplay, -1);
	env->addButton(Scale(470,299,570,322),wReplay,191250,L"賽事回放");
	ebRepStartTurn->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	//single play window
	wSinglePlay = env->addWindow(Scale(220, 100, 800, 520), false, gDataManager->GetSysString(1201).data());
	defaultStrings.emplace_back(wSinglePlay, 1201);
	wSinglePlay->getCloseButton()->setVisible(false);
	wSinglePlay->setVisible(false);
	lstSinglePlayList = irr::gui::CGUIFileSelectListBox::addFileSelectListBox(env, wSinglePlay, LISTBOX_SINGLEPLAY_LIST, Scale(10, 30, 350, 400), true, true, false);
	lstSinglePlayList->setItemHeight(Scale(18));
	lstSinglePlayList->setWorkingPath(L"./puzzles", true);
	lstSinglePlayList->addFilteredExtensions({L"lua"});
	btnLoadSinglePlay = env->addButton(Scale(470, 355, 570, 380), wSinglePlay, BUTTON_LOAD_SINGLEPLAY, gDataManager->GetSysString(1357).data());
	defaultStrings.emplace_back(btnLoadSinglePlay, 1357);
	btnLoadSinglePlay->setEnabled(false);
	btnOpenSinglePlay = env->addButton(Scale(470, 325, 570, 350), wSinglePlay, BUTTON_OPEN_SINGLEPLAY, gDataManager->GetSysString(1377).data());
	defaultStrings.emplace_back(btnOpenSinglePlay, 1377);
	btnOpenSinglePlay->setEnabled(false);
	btnShareSinglePlay = env->addButton(Scale(360, 325, 460, 350), wSinglePlay, BUTTON_SHARE_SINGLEPLAY, gDataManager->GetSysString(1378).data());
	defaultStrings.emplace_back(btnShareSinglePlay, 1378);
	btnShareSinglePlay->setEnabled(false);
#if !EDOPRO_ANDROID
	btnShareSinglePlay->setVisible(false);
#endif
	btnDeleteSinglePlay = env->addButton(Scale(360, 355, 460, 380), wSinglePlay, BUTTON_DELETE_SINGLEPLAY, gDataManager->GetSysString(1361).data());
	defaultStrings.emplace_back(btnDeleteSinglePlay, 1361);
	btnDeleteSinglePlay->setEnabled(false);
	btnRenameSinglePlay = env->addButton(Scale(360, 385, 460, 410), wSinglePlay, BUTTON_RENAME_SINGLEPLAY, gDataManager->GetSysString(1362).data());
	defaultStrings.emplace_back(btnRenameSinglePlay, 1362);
	btnRenameSinglePlay->setEnabled(false);
	btnSinglePlayCancel = env->addButton(Scale(470, 385, 570, 410), wSinglePlay, BUTTON_CANCEL_SINGLEPLAY, gDataManager->GetSysString(1210).data());
	defaultStrings.emplace_back(btnSinglePlayCancel, 1210);
 	tmpptr = env->addStaticText(gDataManager->GetSysString(1352).data(), Scale(360, 30, 570, 50), false, true, wSinglePlay);
	defaultStrings.emplace_back(tmpptr, 1352);
	stSinglePlayInfo = irr::gui::CGUICustomText::addCustomText(L"", false, env, wSinglePlay, -1, Scale(350, 60, 570, 320));
	((irr::gui::CGUICustomText*)stSinglePlayInfo)->enableScrollBar();
	stSinglePlayInfo->setWordWrap(true);
	//replay save
	wFileSave = env->addWindow(Scale(510, 200, 820, 320), false, gDataManager->GetSysString(1340).data());
	defaultStrings.emplace_back(wFileSave, 1340);
	wFileSave->getCloseButton()->setVisible(false);
	wFileSave->setVisible(false);
	stFileSaveHint = env->addStaticText(gDataManager->GetSysString(1342).data(), Scale(20, 25, 290, 45), false, false, wFileSave);
	ebFileSaveName =  env->addEditBox(L"", Scale(20, 50, 290, 70), true, wFileSave, EDITBOX_FILE_NAME);
	ebFileSaveName->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnFileSaveYes = env->addButton(Scale(70, 80, 140, 105), wFileSave, BUTTON_FILE_SAVE, gDataManager->GetSysString(1341).data());
	defaultStrings.emplace_back(btnFileSaveYes, 1341);
	btnFileSaveNo = env->addButton(Scale(170, 80, 240, 105), wFileSave, BUTTON_FILE_CANCEL, gDataManager->GetSysString(1212).data());
	defaultStrings.emplace_back(btnFileSaveNo, 1212);
	//replay control
	castPanel=AlignElementWithParent(env->addStaticText(L"",Scale(205,97,299,273),true,false,0,-1,true));
    castPanel->setVisible(false);
    auto castButton=[&](int n,const wchar_t* label){
        return AlignElementWithParent(env->addButton(Scale(4,5+n*28,90,30+n*28),castPanel,191260+n,label));
    };
    castPause=castButton(0,L"暫停");castButton(1,L"上一格");castButton(2,L"下一格");
    castButton(3,L"切換視角");castRate=castButton(4,L"速度 1×");castButton(5,L"離開");
    castClock=AlignElementWithParent(env->addStaticText(L"",Scale(332,54,612,76),false,false,0,-1,true));
    castClock->setBackgroundColor(irr::video::SColor(218,9,16,34));
    castClock->setOverrideColor(irr::video::SColor(255,245,250,255));
    castClock->setTextAlignment(irr::gui::EGUIA_CENTER,irr::gui::EGUIA_CENTER);
    castClock->setVisible(false);
    wReplayControl = AlignElementWithParent(env->addStaticText(L"", Scale(205, 143, 295, 273), true, false, 0, -1, true));
	wReplayControl->setVisible(false);
	btnReplayStart = AlignElementWithParent(env->addButton(Scale(5, 5, 85, 25), wReplayControl, BUTTON_REPLAY_START, gDataManager->GetSysString(1343).data()));
	defaultStrings.emplace_back(btnReplayStart, 1343);
	btnReplayPause = AlignElementWithParent(env->addButton(Scale(5, 5, 85, 25), wReplayControl, BUTTON_REPLAY_PAUSE, gDataManager->GetSysString(1344).data()));
	defaultStrings.emplace_back(btnReplayPause, 1344);
	btnReplayStep = AlignElementWithParent(env->addButton(Scale(5, 55, 85, 75), wReplayControl, BUTTON_REPLAY_STEP, gDataManager->GetSysString(1345).data()));
	defaultStrings.emplace_back(btnReplayStep, 1345);
	btnReplayUndo = AlignElementWithParent(env->addButton(Scale(5, 80, 85, 100), wReplayControl, BUTTON_REPLAY_UNDO, gDataManager->GetSysString(1360).data()));
	defaultStrings.emplace_back(btnReplayUndo, 1360);
	btnReplaySwap = AlignElementWithParent(env->addButton(Scale(5, 30, 85, 50), wReplayControl, BUTTON_REPLAY_SWAP, gDataManager->GetSysString(1346).data()));
	defaultStrings.emplace_back(btnReplaySwap, 1346);
	btnReplayExit = AlignElementWithParent(env->addButton(Scale(5, 105, 85, 125), wReplayControl, BUTTON_REPLAY_EXIT, gDataManager->GetSysString(1347).data()));
	defaultStrings.emplace_back(btnReplayExit, 1347);
	//chat
	wChat = AlignElementWithParent(env->addWindow(Scale(305, 615, 1020, 640), false, L""));
	wChat->getCloseButton()->setVisible(false);
	wChat->setDraggable(false);
	wChat->setDrawTitlebar(false);
	wChat->setVisible(false);
	ebChatInput = env->addEditBox(L"", Scale(3, 2, 710, 22), true, wChat, EDITBOX_CHAT);
	ebChatInput->setAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT);
	//swap
	btnSpectatorSwap = AlignElementWithParent(env->addButton(Scale(205, 100, 295, 135), 0, BUTTON_REPLAY_SWAP, gDataManager->GetSysString(1346).data()));
	defaultStrings.emplace_back(btnSpectatorSwap, 1346);
	btnSpectatorSwap->setVisible(false);
	//chain buttons
	btnChainIgnore = AlignElementWithParent(env->addButton(Scale(205, 100, 295, 135), 0, BUTTON_CHAIN_IGNORE, gDataManager->GetSysString(1292).data()));
	defaultStrings.emplace_back(btnChainIgnore, 1292);
	btnChainAlways = AlignElementWithParent(env->addButton(Scale(205, 140, 295, 175), 0, BUTTON_CHAIN_ALWAYS, gDataManager->GetSysString(1293).data()));
	defaultStrings.emplace_back(btnChainAlways, 1293);
	btnChainWhenAvail = AlignElementWithParent(env->addButton(Scale(205, 180, 295, 215), 0, BUTTON_CHAIN_WHENAVAIL, gDataManager->GetSysString(1294).data()));
	defaultStrings.emplace_back(btnChainWhenAvail, 1294);
	btnChainIgnore->setIsPushButton(true);
	btnChainAlways->setIsPushButton(true);
	btnChainWhenAvail->setIsPushButton(true);
	btnChainIgnore->setVisible(false);
	btnChainAlways->setVisible(false);
	btnChainWhenAvail->setVisible(false);
	//shuffle
	btnShuffle = AlignElementWithParent(env->addButton(Scale(0, 0, 50, 20), wPhase, BUTTON_CMD_SHUFFLE, gDataManager->GetSysString(1307).data()));
	defaultStrings.emplace_back(btnShuffle, 1307);
	btnShuffle->setVisible(false);
	//cancel or finish
	btnCancelOrFinish = AlignElementWithParent(env->addButton(Scale(205, 230, 295, 265), 0, BUTTON_CANCEL_OR_FINISH, gDataManager->GetSysString(1295).data()));
	defaultStrings.emplace_back(btnCancelOrFinish, 1295);
	btnCancelOrFinish->setVisible(false);
	//leave/surrender/exit
	btnLeaveGame = AlignElementWithParent(env->addButton(Scale(205, 5, 295, 80), 0, BUTTON_LEAVE_GAME, L""));
	btnLeaveGame->setVisible(false);
	//restart single
	btnRestartSingle = AlignElementWithParent(env->addButton(Scale(205, 50, 295, 90), 0, BUTTON_RESTART_SINGLE, gDataManager->GetSysString(1366).data()));
	defaultStrings.emplace_back(btnRestartSingle, 1366);
	btnRestartSingle->setVisible(false);
	//tip
	stTip = env->addStaticText(L"", Scale(0, 0, 150, 150), false, true, 0, -1, true);
	stTip->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
	tmp_color = skin::DUELFIELD_TOOLTIP_TEXT_COLOR_VAL;
	if(tmp_color != 0)
		stTip->setOverrideColor(tmp_color);
	stTip->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stTip->setVisible(false);
	//tip for cards in select / display list
	stCardListTip = env->addStaticText(L"", Scale(0, 0, 150, 150), false, true, wCardSelect, TEXT_CARD_LIST_TIP, true);
	stCardListTip->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
	if(tmp_color != 0)
		stCardListTip->setOverrideColor(tmp_color);
	stCardListTip->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stCardListTip->setVisible(false);
	device->setEventReceiver(&menuHandler);
	if(!gSoundManager->IsUsable()) {
		tabSettings.DisableAudio();
		gSettings.DisableAudio();
	}

	//server lobby
	wRoomListPlaceholder = env->addStaticText(L"", Scale(1, 1, 1024 - 1, 640), false, false, 0, -1, false);
	//wRoomListPlaceholder->setAlignment(EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT);
	wRoomListPlaceholder->setVisible(false);

	auto roomlistcolor = skin::ROOMLIST_TEXTS_COLOR_VAL;

	//server choice dropdownlist
	irr::gui::IGUIStaticText* statictext = env->addStaticText(gDataManager->GetSysString(2041).data(), Scale(10, 30, 110, 50), false, false, wRoomListPlaceholder, -1, false); // 2041 = Server:
	defaultStrings.emplace_back(statictext, 2041);
	statictext->setOverrideColor(roomlistcolor);
	serverChoice = AddComboBox(env, Scale(90, 25, 385, 50), wRoomListPlaceholder, SERVER_CHOICE);

	//online nickname
	statictext = env->addStaticText(gDataManager->GetSysString(1220).data(), Scale(10, 60, 110, 80), false, false, wRoomListPlaceholder, -1, false); // 1220 = Nickname:
	defaultStrings.emplace_back(statictext, 1220);
	statictext->setOverrideColor(roomlistcolor);
	ebNickNameOnline = env->addEditBox(gGameConfig->nickname.data(), Scale(90, 55, 275, 80), true, wRoomListPlaceholder, EDITBOX_NICKNAME);

	//top right host online game button
	btnCreateHost2 = env->addButton(Scale(904, 25, 1014, 50), wRoomListPlaceholder, BUTTON_CREATE_HOST2, gDataManager->GetSysString(1224).data());
	defaultStrings.emplace_back(btnCreateHost2, 1224);
	btnCreateHost2->setAlignment(irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	//filter dropdowns
	cbFilterRule = AddComboBox(env, Scale(392, 25, 532, 50), wRoomListPlaceholder, CB_FILTER_ALLOWED_CARDS);
	//cbFilterMatchMode = AddComboBox(env, Scale(392, 55, 532, 80), wRoomListPlaceholder, CB_FILTER_MATCH_MODE);
	cbFilterBanlist = AddComboBox(env, Scale(392, 85, 532, 110), wRoomListPlaceholder, CB_FILTER_BANLIST);
	cbFilterRule->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	//cbFilterMatchMode->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	cbFilterBanlist->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	RefreshLFLists();
	ReloadCBFilterRule();

	/*cbFilterMatchMode->addItem(epro::format(L"[{}]", gDataManager->GetSysString(1227)).data());
	cbFilterMatchMode->addItem(gDataManager->GetSysString(1244).data());
	cbFilterMatchMode->addItem(gDataManager->GetSysString(1245).data());
	cbFilterMatchMode->addItem(gDataManager->GetSysString(1246).data());*/
	//Scale(392, 55, 532, 80)
	ebOnlineTeam1 = env->addEditBox(L"0", Scale(140 + (392 - 140), 55, 170 + (392 - 140), 80), true, wRoomListPlaceholder, EDITBOX_TEAM_COUNT);
	ebOnlineTeam1->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	ebOnlineTeam1->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	stVersus = env->addStaticText(gDataManager->GetSysString(1380).data(), Scale(175 + (392 - 140), 55, 195 + (392 - 140), 80), true, false, wRoomListPlaceholder);
	defaultStrings.emplace_back(stVersus, 1380);
	stVersus->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	stVersus->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	stVersus->setOverrideColor(roomlistcolor);
	ebOnlineTeam2 = env->addEditBox(L"0", Scale(200 + (392 - 140), 55, 230 + (392 - 140), 80), true, wRoomListPlaceholder, EDITBOX_TEAM_COUNT);
	ebOnlineTeam2->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	ebOnlineTeam2->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	stBestof = env->addStaticText(gDataManager->GetSysString(1381).data(), Scale(235 + (392 - 140), 55, 280 + (392 - 140), 80), true, false, wRoomListPlaceholder);
	defaultStrings.emplace_back(stBestof, 1381);
	stBestof->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_CENTER);
	stBestof->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	stBestof->setOverrideColor(roomlistcolor);
	ebOnlineBestOf = env->addEditBox(L"0", Scale(285 + (392 - 140), 55, 315 + (392 - 140), 80), true, wRoomListPlaceholder, EDITBOX_NUMERIC);
	ebOnlineBestOf->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	ebOnlineBestOf->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	btnFilterRelayMode = env->addButton(Scale(325 + (392 - 140), 55, 370 + (392 - 140), 80), wRoomListPlaceholder, BUTTON_FILTER_RELAY, gDataManager->GetSysString(1247).data());
	defaultStrings.emplace_back(btnFilterRelayMode, 1247);
	btnFilterRelayMode->setIsPushButton(true);
	btnFilterRelayMode->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	//filter rooms textbox
	ebRoomNameText = env->addStaticText(gDataManager->GetSysString(2021).data(), Scale(572, 30, 682, 50), false, false, wRoomListPlaceholder); //2021 = Filter:
	defaultStrings.emplace_back(ebRoomNameText, 2021);
	ebRoomNameText->setOverrideColor(roomlistcolor);
	ebRoomName = env->addEditBox(L"", Scale(642, 25, 782, 50), true, wRoomListPlaceholder, EDIT_ONLINE_ROOM_NAME); //filter textbox
	ebRoomName->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	ebRoomNameText->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);
	ebRoomName->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	//show locked rooms checkbox
	chkShowPassword = irr::gui::CGUICustomCheckBox::addCustomCheckBox(false, env, Scale(642, 55, 1024, 80), wRoomListPlaceholder, CHECK_SHOW_LOCKED_ROOMS, gDataManager->GetSysString(1994).data());
	defaultStrings.emplace_back(chkShowPassword, 1994);
	((irr::gui::CGUICustomCheckBox*)chkShowPassword)->setColor(roomlistcolor);
	chkShowPassword->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	//show active rooms checkbox
	chkShowActiveRooms = irr::gui::CGUICustomCheckBox::addCustomCheckBox(false, env, Scale(642, 85, 1024, 110), wRoomListPlaceholder, CHECK_SHOW_ACTIVE_ROOMS, gDataManager->GetSysString(1985).data());
	defaultStrings.emplace_back(chkShowActiveRooms, 1985);
	((irr::gui::CGUICustomCheckBox*)chkShowActiveRooms)->setColor(roomlistcolor);
	chkShowActiveRooms->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_UPPERLEFT);

	//show all rooms in a table
	roomListTable = irr::gui::CGUICustomTable::addCustomTable(env, Resize(1, 118, 1022, 550), wRoomListPlaceholder, TABLE_ROOMLIST, true);
	roomListTable->setResizableColumns(true);
	//roomListTable->setAlignment(EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT);
	roomListTable->addColumn(L" ");//lock
	roomListTable->addColumn(gDataManager->GetSysString(1225).data());//Allowed Cards:
	roomListTable->addColumn(gDataManager->GetSysString(1227).data());//Duel Mode:
	roomListTable->addColumn(gDataManager->GetSysString(1236).data());//master rule
	roomListTable->addColumn(gDataManager->GetSysString(1226).data());//Forbidden List:
	roomListTable->addColumn(gDataManager->GetSysString(2030).data());//Players:
	roomListTable->addColumn(gDataManager->GetSysString(2024).data());//Notes:
	roomListTable->addColumn(gDataManager->GetSysString(1988).data());//Status
	roomListTable->setColumnWidth(0, Scale(30));  // lock
	roomListTable->setColumnWidth(1, Scale(110)); // Allowed Cards:
	roomListTable->setColumnWidth(2, Scale(150)); // Duel Mode:
	roomListTable->setColumnWidth(3, Scale(50));  // Master Rule
	roomListTable->setColumnWidth(4, Scale(130)); // Forbidden List:
	roomListTable->setColumnWidth(5, Scale(115)); // Players:
	roomListTable->setColumnWidth(6, Scale(355)); // Notes:
	roomListTable->setColumnWidth(7, Scale(60));  // Status
	roomListTable->setColumnOrdering(0, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(1, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(2, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(3, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(4, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(5, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(6, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);
	roomListTable->setColumnOrdering(7, irr::gui::EGCO_FLIP_ASCENDING_DESCENDING);

	//refresh button center bottom
	btnLanRefresh2 = env->addButton(Scale(462, 640 - 10 - 25 - 25 - 5, 562, 640 - 10 - 25 - 5), wRoomListPlaceholder, BUTTON_LAN_REFRESH2, gDataManager->GetSysString(1217).data());
	defaultStrings.emplace_back(btnLanRefresh2, 1217);
	btnLanRefresh2->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT);

	//server room password
	wRoomPassword = env->addWindow(Scale(357, 200, 667, 320), false, L"");
	wRoomPassword->getCloseButton()->setVisible(false);
	wRoomPassword->setVisible(false);
	wRoomPassword->setAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
 	tmpptr = env->addStaticText(gDataManager->GetSysString(2038).data(), Scale(20, 25, 290, 45), false, false, wRoomPassword);
	defaultStrings.emplace_back(tmpptr, 2038);
	ebRPName = env->addEditBox(L"", Scale(20, 50, 290, 70), true, wRoomPassword, -1);
	ebRPName->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
	btnRPYes = env->addButton(Scale(70, 80, 140, 105), wRoomPassword, BUTTON_ROOMPASSWORD_OK, gDataManager->GetSysString(1211).data());
	defaultStrings.emplace_back(btnRPYes, 1211);
	btnRPNo = env->addButton(Scale(170, 80, 240, 105), wRoomPassword, BUTTON_ROOMPASSWORD_CANCEL, gDataManager->GetSysString(1212).data());
	defaultStrings.emplace_back(btnRPNo, 1212);

	//join cancel buttons
	btnJoinHost2 = env->addButton(Scale(1024 - 10 - 110, 640 - 20 - 25 - 25 - 5, 1024 - 10, 640 - 20 - 25 - 5), wRoomListPlaceholder, BUTTON_JOIN_HOST2, gDataManager->GetSysString(1223).data());
	defaultStrings.emplace_back(btnJoinHost2, 1223);
	btnJoinCancel2 = env->addButton(Scale(1024 - 10 - 110, 640 - 20 - 25, 1024 - 10, 640 - 20), wRoomListPlaceholder, BUTTON_JOIN_CANCEL2, gDataManager->GetSysString(1212).data());
	defaultStrings.emplace_back(btnJoinCancel2, 1212);
	btnJoinHost2->setAlignment(irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT);
	btnJoinCancel2->setAlignment(irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT);


	//load server(s)
	LoadServers();
	fpsCounter = env->addStaticText(L"", Scale(950, 620, 1024, 640), false, false);
	fpsCounter->setOverrideColor(skin::FPS_TEXT_COLOR_VAL);
	fpsCounter->setVisible(gGameConfig->showFPS);
	fpsCounter->setTextRestrainedInside(false);
#if EDOPRO_ANDROID || EDOPRO_IOS
	fpsCounter->setTextAlignment(irr::gui::EGUIA_LOWERRIGHT, irr::gui::EGUIA_LOWERRIGHT);
#else
	fpsCounter->setTextAlignment(irr::gui::EGUIA_UPPERLEFT, irr::gui::EGUIA_LOWERRIGHT);
#endif
	//update window
	updateWindow = env->addWindow(Scale(490, 200, 840, 340), true, L"");
	updateWindow->getCloseButton()->setVisible(false);
	updateWindow->setVisible(false);
	updateWindow->setDrawTitlebar(false);
	updateProgressText = env->addStaticText(L"", Scale(5, 5, 345, 90), false, true, updateWindow);
	updateProgressTop = new IProgressBar(env, Scale(5, 60, 335, 85), -1, updateWindow);
	updateProgressTop->addBorder(1);
	updateProgressTop->setProgress(0);
	updateProgressTop->setVisible(false);
	updateProgressTop->drop();
	updateSubprogressText = env->addStaticText(L"", Scale(5, 90, 345, 110), false, true, updateWindow);
	updateProgressBottom = new IProgressBar(env, Scale(5, 115, 335, 130), -1, updateWindow);
	updateProgressBottom->addBorder(1);
	updateProgressBottom->setProgress(0);
	updateProgressBottom->drop();

	Utils::CreateResourceFolders();

	LoadGithubRepositories();
	if(LoadCore()) {
		(void)0;
	}
#ifdef YGOPRO_BUILD_DLL
	else {
		stMessage->setText(gDataManager->GetSysString(1430).data());
		PopupElement(wMessage);
	}
#endif
	btnSingleMode->setEnabled(coreloaded);
	btnCreateHost->setEnabled(coreloaded);
	btnHandTest->setEnabled(coreloaded);
	btnHandTestSettings->setEnabled(coreloaded);
	stHandTestSettings->setEnabled(coreloaded);
	RefreshUICoreVersion();
	ApplySkin(EPRO_TEXT(""), true);
	auto selectedLocale = gSettings.cbCurrentLocale->getSelected();
	if(selectedLocale != 0)
		ApplyLocale(selectedLocale, true);

	env->getRootGUIElement()->bringToFront(wBtnSettings);
	env->getRootGUIElement()->bringToFront(mTopMenu);
	env->setFocus(wMainMenu);
	static bool introShown=false;
	studioArt=driver->getTexture(EPRO_TEXT("studio/cover.jpg"));
	studioAura=driver->getTexture(EPRO_TEXT("studio/aura.png"));
	if(studioArt) {
		device->setWindowCaption(L"\u6c7a\u9b25\u7814\u7fd2\u5ba4 | EDOPro");
		if(!introShown) {
			introShown=true;
			studioIntro=1;
			auto title=textfont;
			title.size=static_cast<uint8_t>(Scale(47));
			auto titleFallback=guiFallbackFonts;
			for(auto& f : titleFallback)
				f.size=title.size;
			studioTitleFont=irr::gui::CGUITTFont::createTTFont(env,title,titleFallback);
		}
	}
}

bool Game::LoadCore() {
	coreloaded = true;
#ifdef YGOPRO_BUILD_DLL
	coreJustLoaded = false;
	ocgcore = LoadOCGcore(Utils::GetWorkingDirectory());
	if(ocgcore){
		corename = L"./";
	} else {
		const auto path = epro::format(EPRO_TEXT("{}/expansions/"), Utils::GetWorkingDirectory());
		ocgcore = LoadOCGcore(path);
		if(ocgcore)
			corename = L"./expansions/";
	}
	coreloaded = ocgcore != nullptr;
	if(gRepoManager->IsReadOnly())
		LoadCoreFromRepos();
#endif
	return coreloaded;
}

#ifdef YGOPRO_BUILD_DLL
void Game::LoadCoreFromRepos() {
	if(cores_to_load.empty() || gRepoManager->GetUpdatingReposNumber() > 0)
		return;
	for(auto& path : cores_to_load) {
		void* ncore = ChangeOCGcore(Utils::GetWorkingDirectory() + path, ocgcore);
		if(!ncore)
			continue;
		corename = Utils::ToUnicodeIfNeeded(path);
		coreJustLoaded = true;
		ocgcore = ncore;
		if(!coreloaded) {
			coreloaded = true;
			btnSingleMode->setEnabled(true);
			btnCreateHost->setEnabled(true);
			btnHandTest->setEnabled(true);
			btnHandTestSettings->setEnabled(true);
			stHandTestSettings->setEnabled(true);
		}
		break;
	}
	cores_to_load.clear();
}
#endif

static constexpr std::pair<epro::wstringview, irr::video::E_DRIVER_TYPE> supported_graphic_drivers[]{
	{ L"Default"sv, irr::video::EDT_COUNT},
#if !EDOPRO_ANDROID && !EDOPRO_IOS
	{ L"OpenGL"sv, irr::video::EDT_OPENGL },
#endif
#if EDOPRO_WINDOWS
	{ L"Direct3D 9"sv, irr::video::EDT_DIRECT3D9},
#if (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
	{ L"Direct3D 9on12"sv, irr::video::EDT_DIRECT3D9_ON_12},
#endif
#endif
#if !EDOPRO_MACOS && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
	{ L"OpenGL ES 1"sv, irr::video::EDT_OGLES1 },
	{ L"OpenGL ES 2"sv, irr::video::EDT_OGLES2 },
#endif
};

void Game::PopulateGameHostWindows() {
	//create host
	wtcCreateHost = irr::gui::CGUIWindowedTabControl::addCGUIWindowedTabControl(env, Scale(320, 100, 700, 530), gDataManager->GetSysString(1224).data(), TAB_CONTROL_CREATE_HOST);

	wCreateHost = wtcCreateHost->getWindow();
	defaultStrings.emplace_back(wCreateHost, 1224);
	wCreateHost->getCloseButton()->setVisible(false);
	wCreateHost->setVisible(false);

	{
		auto tDuelSettings = wtcCreateHost->addTab(gDataManager->GetSysString(2089).data());
		defaultStrings.emplace_back(tDuelSettings, 2089);

		env->addStaticText(L"\u6bd4\u8cfd\u898f\u5247", Scale(20, 10, 123, 30), false, false, tDuelSettings);
		cbHostLFList = AddComboBox(env, Scale(128, 5, 366, 30), tDuelSettings, COMBOBOX_HOST_LFLIST);
		env->addStaticText(L"\u5927\u5e2b\u898f\u5247 2020\uff5c1 \u5c0d 1\uff5c\u4e09\u6230\u5169\u52dd\uff5c\u555f\u7528\u724c\u7d44\u6aa2\u67e5", Scale(20, 44, 366, 65), false, true, tDuelSettings);
		cbRule = AddComboBox(env, Scale(140, 35, 300, 60), tDuelSettings);
		ReloadCBRule();
		cbRule->setSelected(gGameConfig->lastallowedcards);
		env->addStaticText(L"\u4e3b\u724c\u7d44 40\u201360 \u5f35\uff0c\u984d\u5916\u8207\u526f\u724c\u7d44\u5206\u5225 0\u201315 \u5f35", Scale(20, 68, 366, 93), false, true, tDuelSettings);
#define WStr(i) epro::to_wstring<int>(i).data()
		ebTeam1 = env->addEditBox(WStr(gGameConfig->team1count), Scale(140, 65, 170, 90), true, tDuelSettings, EDITBOX_TEAM_COUNT);
		ebTeam1->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		auto vsstring = env->addStaticText(gDataManager->GetSysString(1380).data(), Scale(175, 65, 195, 90), false, false, tDuelSettings);
		defaultStrings.emplace_back(vsstring, 1380);
		vsstring->setVisible(false);
		ebTeam2 = env->addEditBox(WStr(gGameConfig->team2count), Scale(200, 65, 230, 90), true, tDuelSettings, EDITBOX_TEAM_COUNT);
		ebTeam2->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		vsstring = env->addStaticText(gDataManager->GetSysString(1381).data(), Scale(235, 65, 280, 90), false, false, tDuelSettings);
		defaultStrings.emplace_back(vsstring, 1381);
		vsstring->setVisible(false);
		ebBestOf = env->addEditBox(WStr(gGameConfig->bestOf), Scale(285, 65, 315, 90), true, tDuelSettings, EDITBOX_NUMERIC);
		ebBestOf->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		btnRelayMode = env->addButton(Scale(325, 65, 370, 90), tDuelSettings, -1, gDataManager->GetSysString(1247).data());
		defaultStrings.emplace_back(btnRelayMode, 1247);
		btnRelayMode->setIsPushButton(true);
		btnRelayMode->setPressed(gGameConfig->relayDuel);
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1237).data(), Scale(20, 100, 320, 120), false, false, tDuelSettings), 1237);
		ebTimeLimit = env->addEditBox(WStr(gGameConfig->timeLimit), Scale(140, 95, 220, 120), true, tDuelSettings, EDITBOX_NUMERIC);
		ebTimeLimit->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		cbDuelRule = AddComboBox(env, Scale(140, 125, 300, 150), tDuelSettings, COMBOBOX_DUEL_RULE);
		cbRule->setVisible(false);
		cbDuelRule->setVisible(false);
		ebTeam1->setVisible(false);
		ebTeam2->setVisible(false);
		ebBestOf->setVisible(false);
		btnRelayMode->setVisible(false);

		chkNoShuffleDeck = env->addCheckBox(gGameConfig->noShuffleDeck, Scale(20, 160, 170, 180), tDuelSettings, DONT_SHUFFLE_DECK, gDataManager->GetSysString(1230).data());
		defaultStrings.emplace_back(chkNoShuffleDeck, 1230);
		menuHandler.MakeElementSynchronized(chkNoShuffleDeck);

		chkTcgRulings = env->addCheckBox(duel_param & DUEL_TCG_SEGOC_NONPUBLIC, Scale(180, 160, 360, 180), tDuelSettings, TCG_SEGOC_NONPUBLIC, gDataManager->GetSysString(1239).data());
		defaultStrings.emplace_back(chkTcgRulings, 1239);

		chkNoCheckDeckContent = env->addCheckBox(gGameConfig->noCheckDeckContent, Scale(20, 190, 360, 210), tDuelSettings, DONT_CHECK_DECK_CONTENT, gDataManager->GetSysString(1229).data());
		defaultStrings.emplace_back(chkNoCheckDeckContent, 1229);
		menuHandler.MakeElementSynchronized(chkNoCheckDeckContent);

		chkNoCheckDeckSize = env->addCheckBox(gGameConfig->noCheckDeckSize, Scale(20, 220, 360, 240), tDuelSettings, DONT_CHECK_DECK_SIZE, gDataManager->GetSysString(12113).data());
		defaultStrings.emplace_back(chkNoCheckDeckSize, 12113);
		menuHandler.MakeElementSynchronized(chkNoCheckDeckSize);

		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1231).data(), Scale(20, 250, 320, 270), false, false, tDuelSettings), 1231);
		ebStartLP = env->addEditBox(WStr(gGameConfig->startLP), Scale(140, 245, 220, 270), true, tDuelSettings, EDITBOX_NUMERIC);
		ebStartLP->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1232).data(), Scale(20, 280, 320, 300), false, false, tDuelSettings), 1232);
		ebStartHand = env->addEditBox(WStr(gGameConfig->startHand), Scale(140, 275, 220, 300), true, tDuelSettings, EDITBOX_NUMERIC);
		ebStartHand->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1233).data(), Scale(20, 310, 320, 330), false, false, tDuelSettings), 1233);
		ebDrawCount = env->addEditBox(WStr(gGameConfig->drawCount), Scale(140, 305, 220, 330), true, tDuelSettings, EDITBOX_NUMERIC);
		ebDrawCount->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1234).data(), Scale(10, 340, 220, 360), false, false, tDuelSettings), 1234);
		ebServerName = env->addEditBox(gGameConfig->gamename.data(), Scale(110, 335, 250, 360), true, tDuelSettings);
		ebServerName->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		btnRuleCards = env->addButton(Scale(260, 335, 370, 360), tDuelSettings, BUTTON_RULE_CARDS, gDataManager->GetSysString(1625).data());
		defaultStrings.emplace_back(btnRuleCards, 1625);
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1235).data(), Scale(10, 370, 220, 390), false, false, tDuelSettings), 1235);
		ebServerPass = env->addEditBox(L"", Scale(110, 365, 250, 390), true, tDuelSettings);
		ebServerPass->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		btnHostConfirm = env->addButton(Scale(260, 365, 370, 390), tDuelSettings, BUTTON_HOST_CONFIRM, gDataManager->GetSysString(1211).data());
		defaultStrings.emplace_back(btnHostConfirm, 1211);
		btnHostCancel = env->addButton(Scale(260, 395, 370, 420), tDuelSettings, BUTTON_HOST_CANCEL, gDataManager->GetSysString(1212).data());
		defaultStrings.emplace_back(btnHostCancel, 1212);
		stHostPort = env->addStaticText(gDataManager->GetSysString(1238).data(), Scale(10, 400, 220, 420), false, false, tDuelSettings);
		defaultStrings.emplace_back(stHostPort, 1238);
		ebHostPort = env->addEditBox(gGameConfig->serverport.data(), Scale(110, 395, 250, 420), true, tDuelSettings, EDITBOX_PORT_BOX);
		ebHostPort->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		stHostNotes = env->addStaticText(gDataManager->GetSysString(2024).data(), Scale(10, 400, 220, 420), false, false, tDuelSettings);
		defaultStrings.emplace_back(stHostNotes, 2024);
		stHostNotes->setVisible(false);
		ebHostNotes = env->addEditBox(L"", Scale(110, 395, 250, 420), true, tDuelSettings);
		ebHostNotes->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		ebHostNotes->setVisible(false);

		wRules = env->addWindow(Scale(630, 100, 1000, 310), false, L"");
		wRules->getCloseButton()->setVisible(false);
		wRules->setDrawTitlebar(false);
		wRules->setDraggable(true);
		wRules->setVisible(false);
		btnRulesOK = env->addButton(Scale(135, 175, 235, 200), wRules, BUTTON_RULE_OK, gDataManager->GetSysString(1211).data());
		defaultStrings.emplace_back(btnRulesOK, 1211);
		for(int i = 0, str = 1132; i < static_cast<int>(sizeofarr(chkRules)); ++str) {
			chkRules[i] = env->addCheckBox(false, Scale(10 + (i % 2) * 150, 10 + (i / 2) * 20, 200 + (i % 2) * 120, 30 + (i / 2) * 20), wRules, CHECKBOX_EXTRA_RULE, gDataManager->GetSysString(str).data());
			defaultStrings.emplace_back(chkRules[i], str);
			++i;
		}
		extra_rules = gGameConfig->lastExtraRules;
		UpdateExtraRules(true);
	}

	{
		irr::s32 cur_y = 15;
		constexpr auto y_incr = 30;
		auto GetNextRect = [&cur_y, y_incr, this] {
			auto cur = cur_y;
			cur_y += y_incr;
			return Scale<irr::s32>(20, cur, 360, cur + 25);
		};
		auto GetCurrentRectWithXOffset = [&cur_y, this](irr::s32 x1, irr::s32 x2) {
			return Scale<irr::s32>(x1, cur_y, x2, cur_y + 25);
		};

		auto tDeckSettings = env->addStaticText(L"", Scale(0,0,370,400), false, false, wCreateHost);
		tDeckSettings->setVisible(false);

		chkNoShuffleDeckSecondary = env->addCheckBox(gGameConfig->noShuffleDeck, GetNextRect(), tDeckSettings, DONT_SHUFFLE_DECK, gDataManager->GetSysString(1230).data());
		defaultStrings.emplace_back(chkNoShuffleDeckSecondary, 1230);
		menuHandler.MakeElementSynchronized(chkNoShuffleDeckSecondary);

		chkNoCheckDeckContentSecondary = env->addCheckBox(gGameConfig->noCheckDeckContent, GetNextRect(), tDeckSettings, DONT_CHECK_DECK_CONTENT, gDataManager->GetSysString(1229).data());
		defaultStrings.emplace_back(chkNoCheckDeckContentSecondary, 1229);
		menuHandler.MakeElementSynchronized(chkNoCheckDeckContentSecondary);

		chkNoCheckDeckSizeSecondary = env->addCheckBox(gGameConfig->noCheckDeckSize, GetNextRect(), tDeckSettings, DONT_CHECK_DECK_SIZE, gDataManager->GetSysString(12113).data());
		defaultStrings.emplace_back(chkNoCheckDeckSizeSecondary, 12113);
		menuHandler.MakeElementSynchronized(chkNoCheckDeckSizeSecondary);

#define ADD_DECK_SIZE_CHECKBOXES(deck) do { \
		eb##deck##Min = env->addEditBox(WStr(gGameConfig->min##deck##DeckSize), GetCurrentRectWithXOffset(310, 360), true, tDeckSettings, EDITBOX_NUMERIC); \
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(12106 + idx).data(), GetCurrentRectWithXOffset(20, 300), false, false, tDeckSettings), 12106 + idx); \
		eb##deck##Min->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER); \
		cur_y += y_incr; \
		++idx; \
		eb##deck##Max = env->addEditBox(WStr(gGameConfig->max##deck##DeckSize), GetCurrentRectWithXOffset(310, 360), true, tDeckSettings, EDITBOX_NUMERIC); \
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(12106 + idx).data(), GetCurrentRectWithXOffset(20, 300), false, false, tDeckSettings), 12106 + idx); \
		eb##deck##Max->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER); \
		cur_y += y_incr; \
		++idx; \
	} while(0)
		{
			int idx = 0;
			ADD_DECK_SIZE_CHECKBOXES(Main);
			ADD_DECK_SIZE_CHECKBOXES(Extra);
			ADD_DECK_SIZE_CHECKBOXES(Side);
#undef ADD_DECK_SIZE_CHECKBOXES
		}
	}

	{
		forbiddentypes = gGameConfig->lastDuelForbidden;
		auto tCustomRules = env->addStaticText(L"", Scale(0,0,370,400), false, false, wCreateHost);
		tCustomRules->setVisible(false);

		//crRect.LowerRightCorner.Y -= 45; //ok button
		auto tmpPanel = irr::gui::Panel::addPanel(env, tCustomRules, -1, { {}, tCustomRules->getAbsolutePosition().getSize() }, true, false);
		auto crPanel = tmpPanel->getSubpanel();

		int spacingL = 0;
		auto rectsize = [&spacingL, this]() {
			auto ret = Scale(10, spacingL * 20, 680, 20 + spacingL * 20);
			spacingL++;
			return ret;
		};

		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1629).data(), rectsize(), false, false, crPanel), 1629);

		for(auto i = 0u; i < sizeofarr(chkCustomRules); ++i) {
			bool set = false;
			if(i == 19)
				set = duel_param & DUEL_USE_TRAPS_IN_NEW_CHAIN;
			else if(i == 20)
				set = duel_param & DUEL_6_STEP_BATLLE_STEP;
			else if(i == 21)
				set = duel_param & DUEL_TRIGGER_WHEN_PRIVATE_KNOWLEDGE;
			else if(i > 21)
				set = duel_param & 0x100ULL << (i - 3);
			else
				set = duel_param & 0x100ULL << i;
			chkCustomRules[i] = env->addCheckBox(set, rectsize(), crPanel, CHECKBOX_OBSOLETE + i, gDataManager->GetSysString(1631 + i).data());
			defaultStrings.emplace_back(chkCustomRules[i], 1631 + i);
		}
		defaultStrings.emplace_back(env->addStaticText(gDataManager->GetSysString(1628).data(), rectsize(), false, false, crPanel), 1628);
		static constexpr uint32_t limits[]{ TYPE_FUSION, TYPE_SYNCHRO, TYPE_XYZ, TYPE_PENDULUM, TYPE_LINK };
#define TYPECHK(id,stringid)\
	chkTypeLimit[id] = env->addCheckBox(forbiddentypes & limits[id], rectsize(), crPanel, -1, epro::sprintf(gDataManager->GetSysString(1627), gDataManager->GetSysString(stringid)).data());
		TYPECHK(0, 1056);
		TYPECHK(1, 1063);
		TYPECHK(2, 1073);
		TYPECHK(3, 1074);
		TYPECHK(4, 1076);
#undef TYPECHK

		UpdateDuelParam();
		wtcCreateHost->ShowFirstTabOnly();
		chkNoShuffleDeck->setVisible(false);
		chkTcgRulings->setVisible(false);
		chkNoCheckDeckContent->setVisible(false);
		chkNoCheckDeckSize->setVisible(false);
		btnRuleCards->setVisible(false);
		ebStartLP->setEnabled(false);
		ebStartHand->setEnabled(false);
		ebDrawCount->setEnabled(false);
	}

	//host(single)
	wHostPrepare = env->addWindow(Scale(270, 120, 750, 440), false, gDataManager->GetSysString(1250).data());
	defaultStrings.emplace_back(wHostPrepare, 1250);
	wHostPrepare->getCloseButton()->setVisible(false);
	wHostPrepare->setVisible(false);
	wHostPrepareR = env->addWindow(Scale(750, 120, 950, 440), false, gDataManager->GetSysString(1625).data());
	defaultStrings.emplace_back(wHostPrepareR, 1625);
	wHostPrepareR->getCloseButton()->setVisible(false);
	wHostPrepareR->setVisible(false);
	wHostPrepareL = env->addWindow(Scale(70, 120, 270, 440), false, gDataManager->GetSysString(1628).data());
	defaultStrings.emplace_back(wHostPrepareL, 1628);
	wHostPrepareL->getCloseButton()->setVisible(false);
	wHostPrepareL->setVisible(false);
	auto wHostPrepareRrect = wHostPrepareR->getClientRect();
	wHostPrepareRrect.UpperLeftCorner.X += Scale(10);
	wHostPrepareRrect.LowerRightCorner.X -= Scale(10);
	stHostPrepRuleR = irr::gui::CGUICustomText::addCustomText(L"", false, env, wHostPrepareR, -1, wHostPrepareRrect);
	((irr::gui::CGUICustomText*)stHostPrepRuleR)->enableScrollBar();
	stHostPrepRuleR->setWordWrap(true);
	stHostPrepRuleL = irr::gui::CGUICustomText::addCustomText(L"", false, env, wHostPrepareL, -1, wHostPrepareRrect);
	((irr::gui::CGUICustomText*)stHostPrepRuleL)->enableScrollBar();
	stHostPrepRuleL->setWordWrap(true);
	btnHostPrepDuelist = env->addButton(Scale(10, 30, 110, 55), wHostPrepare, BUTTON_HP_DUELIST, gDataManager->GetSysString(1251).data());
	defaultStrings.emplace_back(btnHostPrepDuelist, 1251);
	btnHostPrepWindBot = env->addButton(Scale(170, 30, 270, 55), wHostPrepare, BUTTON_HP_AI_TOGGLE, gDataManager->GetSysString(2050).data());
	defaultStrings.emplace_back(btnHostPrepWindBot, 2050);
	for(int i = 0; i < 6; ++i) {
		btnHostPrepKick[i] = env->addButton(Scale(10, 65 + i * 25, 30, 85 + i * 25), wHostPrepare, BUTTON_HP_KICK, L"X");
		stHostPrepDuelist[i] = env->addStaticText(L"", Scale(40, 65 + i * 25, 240, 85 + i * 25), true, false, wHostPrepare);
		chkHostPrepReady[i] = env->addCheckBox(false, Scale(250, 65 + i * 25, 270, 85 + i * 25), wHostPrepare, CHECKBOX_HP_READY, L"");
		chkHostPrepReady[i]->setEnabled(false);
	}
	btnHostPrepOB = env->addButton(Scale(10, 180, 110, 205), wHostPrepare, BUTTON_HP_OBSERVER, gDataManager->GetSysString(1252).data());
	defaultStrings.emplace_back(btnHostPrepOB, 1252);
	stHostPrepOB = env->addStaticText(epro::format(L"{} 0", gDataManager->GetSysString(1253)).data(), Scale(10, 210, 270, 230), false, false, wHostPrepare);
	defaultStrings.emplace_back(stHostPrepOB, 1253);
	stHostPrepRule = irr::gui::CGUICustomText::addCustomText(L"", false, env, wHostPrepare, -1, Scale(280, 30, 460, 270));
	stHostPrepRule->setWordWrap(true);
	stDeckSelect = env->addStaticText(gDataManager->GetSysString(1254).data(), Scale(10, 235, 110, 255), false, false, wHostPrepare);
	defaultStrings.emplace_back(stDeckSelect, 1254);
	cbDeckSelect = AddComboBox(env, Scale(120, 230, 270, 255), wHostPrepare);
	cbDeckSelect->setMaxSelectionRows(10);
	btnHostPrepReady = env->addButton(Scale(170, 180, 270, 205), wHostPrepare, BUTTON_HP_READY, gDataManager->GetSysString(1218).data());
	defaultStrings.emplace_back(btnHostPrepReady, 1218);
	btnHostPrepNotReady = env->addButton(Scale(170, 180, 270, 205), wHostPrepare, BUTTON_HP_NOTREADY, gDataManager->GetSysString(1219).data());
	defaultStrings.emplace_back(btnHostPrepNotReady, 1219);
	btnHostPrepNotReady->setVisible(false);
	btnHostPrepStart = env->addButton(Scale(230, 280, 340, 305), wHostPrepare, BUTTON_HP_START, gDataManager->GetSysString(1215).data());
	defaultStrings.emplace_back(btnHostPrepStart, 1215);
#if EDOPRO_WINDOWS
    chkStudioOpeningPublic=env->addCheckBox(false,Scale(10,280,225,305),wHostPrepare,-1,L"雙方同意使用登錄公開牌表");
    chkStudioOpeningPublic->setToolTipText(L"只供台灣標準 OCG 三戰兩勝，開打前預測整場。須兩份上傳牌表都與已登錄的公開牌表完全相符。");
    chkStudioOpeningPublic->setVisible(false);
#endif
	btnHostPrepCancel = env->addButton(Scale(350, 280, 460, 305), wHostPrepare, BUTTON_HP_CANCEL, gDataManager->GetSysString(1210).data());
	defaultStrings.emplace_back(btnHostPrepCancel, 1210);
}

void Game::PopulateAIBotWindow() {
#if !EDOPRO_ANDROID && !EDOPRO_IOS
	static constexpr bool showWindbotArgs = true;
#else
	static constexpr bool showWindbotArgs = false;
#endif
	gBot.window = env->addWindow(Scale(750, 120, 960, showWindbotArgs ? 430 : 400), false, gDataManager->GetSysString(2051).data());
	defaultStrings.emplace_back(gBot.window, 2051);
	gBot.window->getCloseButton()->setVisible(false);
	gBot.window->setVisible(false);
	gBot.deckProperties = env->addStaticText(L"", Scale(10, 25, 200, 100), true, true, gBot.window);
	gBot.chkThrowRock = env->addCheckBox(gGameConfig->botThrowRock, Scale(10, 105, 200, 130), gBot.window, -1, gDataManager->GetSysString(2052).data());
	defaultStrings.emplace_back(gBot.chkThrowRock, 2052);
	gBot.chkMute = env->addCheckBox(gGameConfig->botMute, Scale(10, 135, 200, 160), gBot.window, -1, gDataManager->GetSysString(2053).data());
	defaultStrings.emplace_back(gBot.chkMute, 2053);
	env->addStaticText(L"\u4eba\u6a5f\u724c\u7d44", Scale(10, 162, 200, 183), false, false, gBot.window);
	gBot.cbBotDeck = AddComboBox(env, Scale(10, 184, 200, 211), gBot.window, COMBOBOX_BOT_DECK);
	gBot.stBotEngine = env->addStaticText(L"", Scale(10, 195, 200, 220), false, false, gBot.window);
	gBot.stBotEngine->setVisible(false);
	gBot.cbBotEngine = AddComboBox(env, Scale(10, 225, 200, 250), gBot.window, COMBOBOX_BOT_ENGINE);
	gBot.cbBotEngine->setVisible(false);
	gBot.btnAdd = env->addButton(Scale(10, 224, 200, 252), gBot.window, BUTTON_BOT_ADD, gDataManager->GetSysString(2054).data());
	defaultStrings.emplace_back(gBot.btnAdd, 2054);
	if(showWindbotArgs) {
		gBot.btnCommand = env->addButton(Scale(10, 262, 200, 290), gBot.window, BUTTON_BOT_COPY_COMMAND, gDataManager->GetSysString(12120).data());
		defaultStrings.emplace_back(gBot.btnCommand, 12120);
	}
}


#if EDOPRO_WINDOWS
void Game::ResetStudioReplayFeed() {
	std::lock_guard<epro::mutex> lock(studioFeedMutex);
	studioFeedPending.clear();
	studioReplaySummons.clear();
	studioReplayLinks.clear();
	studioReplayResolving=0;
	studioFeedCount=0;
	studioFeedReset=true;
}
void Game::CaptureStudioReplayEvent(const CoreUtils::Packet& packet, unsigned turn) {
	const auto msg=packet.message;
	const auto size=packet.buff_size();
	const auto* bytes=packet.data();
	const bool compat=dInfo.compat_mode;
	const size_t locSize=compat?4:10;
	std::lock_guard<epro::mutex> lock(studioFeedMutex);
	auto push=[&](std::wstring line,int code=0) {
		if(studioFeedPending.size()>=240) studioFeedPending.pop_front();
		studioFeedPending.emplace_back(std::move(line),code);
	};
	auto named=[&](uint32_t code) -> std::wstring {
		if(code && gDataManager->GetCardData(code)) {
			const auto name=gDataManager->GetName(code);
			return epro::format(L"「{}」",name);
		}
		return L"一張卡";
	};
	auto actor=[&](uint8_t player) -> const wchar_t* {
		if(player>1) return L"";
		return LocalPlayer(player)==0 ? L"下方" : L"上方";
	};
	auto emit=[&](epro::wstringview line,int code=0) {
		push(epro::format(L"{:03}  回合 {}  {}",++studioFeedCount,turn,line),code);
	};
	auto noteLine=[&](const wchar_t* label,const wchar_t* note,int code) {
		if(note) push(epro::format(L"　{}：{}",label,note),code);
	};
	auto emitSummons=[&](bool completed) {
		for(const auto& action:studioReplaySummons) {
			emit(epro::format(L"{}{}{}{}",actor(action.player),completed?L"":L"嘗試",
					action.kind==MSG_SUMMONING?L"通常召喚":action.kind==MSG_SPSUMMONING?L"特殊召喚":L"反轉召喚",
					named(action.card)),action.card);
		}
		studioReplaySummons.clear();
	};
	switch(msg) {
	case MSG_SUMMONING: case MSG_SPSUMMONING: case MSG_FLIPSUMMONING:
		if(size>=4+locSize && bytes[4]<=1) {
			if(!studioReplaySummons.empty() && studioReplaySummons.back().kind!=msg) emitSummons(false);
			if(studioReplaySummons.size()>=16) emitSummons(false);
			studioReplaySummons.push_back({uint32_t(StudioReplayLE(bytes,4)),bytes[4],msg});
			return;
		}
		break;
	case MSG_SUMMONED: case MSG_SPSUMMONED: case MSG_FLIPSUMMONED:
		if(!studioReplaySummons.empty() && studioReplaySummons.back().kind+1==msg) {
			emitSummons(true);
			return;
		}
		break;
	case MSG_SET:
		if(size>=4+locSize && bytes[4]<=1) {
			emit(epro::format(L"{}覆蓋一張卡",actor(bytes[4])));
			return;
		}
		break;
	case MSG_CHAINING: {
		if(!studioReplaySummons.empty()) emitSummons(false);
		const auto link=ReadStudioReplayLink(bytes,size,compat);
		if(!link.index || link.index>255 || link.player>1) break;
		studioReplayLinks[link.index]=link.card;
		const auto note=ExplainStudioReplayLink(link.card,link.effectCard,link.effect);
		emit(epro::format(L"{}發動{}（連鎖 {}）",actor(link.player),named(link.card),link.index),link.card);
		noteLine(L"可能用意",note.purpose,link.card);
		noteLine(L"代價",note.cost,link.card);
		noteLine(L"風險",note.risk,link.card);
		return;
	}
	case MSG_CHAIN_NEGATED: case MSG_CHAIN_DISABLED:
		if(size && studioReplayLinks.count(bytes[0])) {
			const auto code=studioReplayLinks.at(bytes[0]);
			emit(epro::format(L"連鎖 {}：{}的{}被無效",bytes[0],named(code),
				msg==MSG_CHAIN_NEGATED?L"發動":L"效果"),code);
		}
		return;
	case MSG_CHAIN_SOLVING:
		studioReplayResolving=size?bytes[0]:0;
		return;
	case MSG_CHAIN_SOLVED:
		studioReplayResolving=0;
		return;
	case MSG_CHAINED:
		return;
	case MSG_CHAIN_END:
		studioReplayResolving=0;
		studioReplayLinks.clear();
		return;
	case MSG_PAY_LPCOST:
		if(size>=5 && bytes[0]<=1) {
			emit(epro::format(L"{}支付 {} LP 作為代價",actor(bytes[0]),StudioReplayLE(bytes+1,4)));
			return;
		}
		break;
	case MSG_MOVE:
		if(size>=8+2*locSize) {
			const auto from=bytes[5],to=bytes[5+locSize];
            const auto oldPos=bytes[compat?7:10];
            const auto newPos=bytes[compat?11:20];
            const bool reveal=(newPos & POS_FACEUP) || ((oldPos & POS_FACEUP) && (from & LOCATION_ONFIELD)) || to==LOCATION_GRAVE;
			const auto code=reveal ? uint32_t(StudioReplayLE(bytes,4)) : 0u;
			const auto reason=StudioReplayLE(bytes+4+2*locSize,4);
			if((reason & REASON_COST) && from!=to) {
				const wchar_t* action=to==LOCATION_GRAVE?((reason&REASON_DISCARD)?L"捨棄":L"送墓"):
					to==LOCATION_REMOVED?L"除外":to==LOCATION_HAND?L"回到手牌":nullptr;
				if(action) emit(epro::format(L"代價：{}{}",named(code),action),code);
			} else if((reason & REASON_EFFECT) && studioReplayResolving && studioReplayLinks.count(studioReplayResolving) && from!=to) {
				const wchar_t* action=to==LOCATION_HAND && from==LOCATION_DECK?L"從牌組加入手牌":
					to==LOCATION_GRAVE && from==LOCATION_DECK?L"從牌組送墓":
					to==LOCATION_HAND && from==LOCATION_GRAVE?L"從墓地加入手牌":
					to==LOCATION_REMOVED?L"被除外":(reason&REASON_DESTROY)?L"被破壞":nullptr;
				if(action) emit(epro::format(L"連鎖 {} 結果：{}{}",studioReplayResolving,named(code),action),code);
			}
		}
		return;
	case MSG_NEW_PHASE: case MSG_NEW_TURN: case MSG_WIN:
		if(!studioReplaySummons.empty()) emitSummons(false);
		break;
	default:
		break;
	}
	const wchar_t* detail=nullptr;
	switch(msg) {
	case MSG_START: detail=L"決鬥開始"; break;
	case MSG_NEW_TURN: detail=L"新回合"; break;
    case MSG_NEW_PHASE: {
        const auto phase=size>=2 ? StudioReplayLE(bytes,2) : 0;
        switch(phase) {
        case PHASE_DRAW: detail=L"抽牌階段";break;
        case PHASE_STANDBY: detail=L"準備階段";break;
        case PHASE_MAIN1: detail=L"主要階段 1";break;
        case PHASE_BATTLE_START: detail=L"戰鬥階段";break;
        case PHASE_MAIN2: detail=L"主要階段 2";break;
        case PHASE_END: detail=L"結束階段";break;
        default: return;
        }
        break;
    }
    case MSG_ATTACK:
        if(size>=locSize) { emit(epro::format(L"{}宣告攻擊",actor(bytes[0]))); return; }
        break;
    case MSG_DAMAGE: case MSG_RECOVER:
        if(size>=5 && bytes[0]<=1) {
            emit(epro::format(L"{}{} {} LP",actor(bytes[0]),msg==MSG_DAMAGE ? L"受到傷害" : L"回復",StudioReplayLE(bytes+1,4)));
            return;
        }
        break;
	case MSG_DRAW: detail=L"抽牌"; break;
	case MSG_SET: detail=L"覆蓋卡片"; break;
	case MSG_SUMMONED: detail=L"通常召喚完成"; break;
	case MSG_SPSUMMONED: detail=L"特殊召喚完成"; break;
	case MSG_FLIPSUMMONED: detail=L"反轉召喚完成"; break;
	case MSG_CHAINING: detail=L"發動效果"; break;
	case MSG_CHAINED: detail=L"加入連鎖"; break;
	case MSG_CHAIN_SOLVING: detail=L"處理連鎖"; break;
	case MSG_CHAIN_SOLVED: detail=L"連鎖處理完成"; break;
	case MSG_CHAIN_END: detail=L"連鎖結束"; break;
	case MSG_BATTLE: detail=L"戰鬥處理"; break;
	case MSG_PAY_LPCOST: detail=L"支付生命值"; break;
	case MSG_LPUPDATE: detail=L"更新生命值"; break;
	case MSG_WIN: detail=L"決鬥結束"; break;
	default: return;
	}
	emit(detail);
}

void Game::UpdateStudioLiveReplay() {
	const bool playing=(dInfo.isReplay || dInfo.isInDuel) && wInfos->isVisible();
	auto* tabs=static_cast<irr::gui::CGUICustomTabControl*>(wInfos);
	if(!playing) {
		if(studioLiveMerged && !dInfo.isReplay && !dInfo.isInDuel) {
			studioLiveMerged=false;
			studioLiveEstimate=-1;
			studioGuideNext->setVisible(false);
			studioGuideGlossary->setVisible(false);
			studioLiveStatus->setVisible(false);
			studioLiveMeter->setVisible(false);
			tabLog->setText(gDataManager->GetSysString(1271).data());
			btnExpandLog->setVisible(true);
			auto clearSize=Resize(160,300-Scale(7),260,325-Scale(7));
			auto expandSize=Resize(40,300-Scale(7),140,325-Scale(7));
			btnClearLog->setRelativePosition(clearSize);
			btnExpandLog->setRelativePosition(expandSize);
			auto list=Resize(10,10,infosExpanded ? 1012 : 290,0);
			list.LowerRightCorner.Y=expandSize.UpperLeftCorner.Y-Scale(10);
			lstLog->setRelativePosition(list);
			studioLiveStatusCache.clear();
		}
		return;
	}
	if(!studioLiveMerged) {
		studioLiveMerged=true;
		tabLog->setText(L"消息與分析");
		tabs->setTrailingTabShown(tabRepositories,false);
		btnExpandLog->setVisible(false);
		studioLiveStatus->setVisible(true);
		studioLiveMeter->setVisible(true);
		wInfos->setActiveTab(tabLog);
	}
	const auto area=tabLog->getRelativePosition();
	const auto w=std::max(area.getWidth(),Scale(120));
	const auto h=std::max(area.getHeight(),Scale(125));
	const auto edge=Scale(9);
	const auto footer=h-Scale(6), buttonTop=footer-Scale(24);
	auto position=[](auto* element, const irr::core::recti& r) {
		if(element->getRelativePosition()!=r)
			element->setRelativePosition(r);
	};
    const bool teaching=dInfo.isSingleMode && studioGuideStage>0;
    const bool eligible=!teaching && !dInfo.isHandTest && dInfo.isStarted && (studioLabView || studioMomentum.ready);
    const int lineHeight=int(guiFont->getDimension(L"勝率").Height)+Scale(3);
    const int summaryHeight=Scale(10)+lineHeight*(eligible && !studioLabView ? 5 : 4);
    studioLiveStatus->setVisible(true);
    studioGuideNext->setVisible(teaching);
    studioGuideGlossary->setVisible(teaching);
    studioLiveMeter->setVisible(eligible);
    if(teaching) {
        if(studioGuideLockEnd && btnEP->isVisible()) btnEP->setEnabled(false);
        studioGuideNext->setText(studioGuideStage==StudioGuideLessons ? L"完成教學" : L"下一課");
        studioGuideNext->setEnabled(studioGuideDone);
        position(studioGuideNext,{edge+Scale(62),buttonTop,edge+Scale(130),footer});
        position(studioGuideGlossary,{edge,buttonTop,edge+Scale(57),footer});
    }

	position(studioLiveStatus,{edge,Scale(6),w-edge,teaching ? Scale(26) : summaryHeight});
	position(studioLiveMeter,{edge,summaryHeight+lineHeight,w-edge,summaryHeight+lineHeight+Scale(10)});
	position(lstLog,{edge,teaching ? Scale(27) : summaryHeight+lineHeight+Scale(19),w-edge,buttonTop-Scale(5)});
	position(btnClearLog,{w-edge-Scale(100),buttonTop,w-edge,footer});
	std::deque<std::pair<std::wstring,int>> pending;
	bool reset=false;
	{
		std::lock_guard<epro::mutex> lock(studioFeedMutex);
		reset=std::exchange(studioFeedReset,false);
		pending.swap(studioFeedPending);
	}
	if(reset) {
		lstLog->clear();
		logParam.clear();
	}
	const auto width=std::max(lstLog->getRelativePosition().getWidth()-Scale(24),int(Scale(36)));
	auto* font=env->getSkin()->getFont();
	auto append=[&](const std::wstring& row,int code) {
		if(lstLog->getItemCount()>=240 && !logParam.empty()) {
			lstLog->removeItem(0);
			logParam.erase(logParam.begin());
		}
		lstLog->addItem(row.c_str());
		logParam.push_back(code);
	};
	for(const auto& event:pending) {
		std::wstring row;
		for(const wchar_t ch:event.first) {
			if(ch==L'\r') continue;
			if(ch==L'\n') {
				append(row,event.second);
				row.clear();
				continue;
			}
			row.push_back(ch);
			if(font && row.size()>1 && int(font->getDimension(row.c_str()).Width)>width &&
			   !(ch>=0xd800 && ch<=0xdbff)) {
				row.pop_back();
				if(!row.empty() && row.back()>=0xd800 && row.back()<=0xdbff) {
					const auto high=row.back();
					row.pop_back();
					append(row,event.second);
					row.assign(1,high);
				} else {
					append(row,event.second);
					row.assign(1,L'　');
				}
				row.push_back(ch);
			}
		}
		if(!row.empty()) append(row,event.second);
	}
	if(!pending.empty() && !env->hasFocus(lstLog))
		lstLog->setSelected(lstLog->getItemCount()-1);
	auto n=[](const auto& zone) { return static_cast<int>(std::count_if(zone.begin(),zone.end(),[](const auto* card){return card!=nullptr;})); };
	const int a=n(dField.mzone[0]), b=n(dField.mzone[1]);
	const int x=n(dField.szone[0]), y=n(dField.szone[1]);
    if(teaching) {
        const std::wstring reason=L"開局：教學不估算整場";
        if(studioLiveStatusCache!=reason) {
            studioLiveStatusCache=reason;
            studioLiveStatus->setText(reason.c_str());
        }
        return;
    }
	const int la=dInfo.lp[0], lb=dInfo.lp[1];
if(studioLabView){
        auto& v=meterView;
        auto& bc=castGame;
        const auto now=device->getTimer()->getRealTime();
        const bool both=dInfo.strLP[0]!=L"？" && dInfo.strLP[1]!=L"？";
        const auto lp=both?dInfo.lp[0]-dInfo.lp[1]:0;
        const int value=bc.momentum.estimate(v.prior,0,lp,8000,0,a-b,x-y,0);
        if(now-v.start>=2575)v.displayed+=(value-v.displayed)*(1-std::exp(-double(now-v.last)/330.));
        v.last=now;studioLiveEstimate=int(std::lround(v.displayed));
        auto status=epro::format(L"下方 {} LP　｜　上方 {} LP\n可見怪獸格 {} : {}　魔陷格 {} : {}\n轉播重建・隱藏資訊未知\n{}",
            dInfo.strLP[0],dInfo.strLP[1],a,b,x,y,bc.index<0?(bc.hasPrior?L"開局依雙方構築粗估":L"開局資料不足，採中性起點"):L"依可見格位與已知 LP 粗估");
        if(studioLiveStatusCache!=status){studioLiveStatusCache=status;studioLiveStatus->setText(status.c_str());}
        return;
    }

    const unsigned lower=LocalPlayer(0),upper=1-lower;
    const auto now=device->getTimer()->getRealTime();
    auto& view=meterView;
    view.active=eligible;
    if(eligible && view.generation!=studioMomentum.generation) {
        view=MeterView{};
        view.active=true;
        view.generation=studioMomentum.generation;
        view.start=view.last=now;
        if(dInfo.turn>1 || dInfo.isCatchingUp) view.start-=2600;
        if(dInfo.isReplay) loadReplayMeter(view);
        else if(!dInfo.isSingleMode && DuelClient::is_local_host && !isHostingOnline) {
            view.builds=studioOpeningMatch.deckBuilds();
            view.prior=studioOpeningMatch.score();
            if(view.prior<0) {
                view.prior=studioOpeningMatch.familyPrior();
                view.construction=studioOpeningMatch.constructionPrior();
            }
            view.names=studioOpeningMatch.axes();
            if(!studioOpeningObserverPerspective) {
                std::swap(view.names[0],view.names[1]);
                if(view.prior>=0) view.prior=1000-view.prior;
            }
        }
        if(!dInfo.isReplay) view.stamp=static_cast<unsigned>(std::time(nullptr));
        for(int seat=0;seat<2;++seat) {
            const auto family=view.builds[seat].family;
            if(family) {
                const auto& recipe=studioRecipes[family];
                view.names[seat]=recipe.name==L"雷盟" &&
                    std::find(recipe.signature.begin(),recipe.signature.end(),34022970u)!=recipe.signature.end()
                    ? L"雷熱渦爐" : recipe.name;
            }
        }
        if(dInfo.isReplay) applyEventDeckNames(view);
        studioMomentum.builds=view.builds;
        studioMomentum.stamp=view.stamp;
        const bool hasRecipe=view.builds[0].family || view.builds[1].family;
        view.neutral=view.prior<0 && !hasRecipe;
        if(!view.neutral) {
            const int base=view.construction && view.builds[0].family && view.builds[1].family ? 500 : view.prior;
            view.forecast=studioForecast(view.builds,view.stamp,base,studioPastResults());
            view.prior=view.forecast.score;
            if(view.forecast.matched || view.forecast.meetings) view.construction=false;
        }
        if(view.neutral) view.prior=500;
        view.displayed=view.prior;
        std::wstring details=L"局內推估依據：生命值、手牌張數、場面、連段與實際無效事件。";
        details+=epro::format(L"\n先攻 {} ／ 後攻 {}\n天梯先後攻統計涵蓋 {} 方・過去對戰 {} 場",
            view.names[0],view.names[1],view.forecast.matched,view.forecast.meetings);
        if(view.forecast.matched) details+=L"\nMyCard 2026/12/13 週資料・依先後攻分組";
        if(!dInfo.isReplay && !dInfo.isSingleMode && DuelClient::is_local_host && !isHostingOnline) {
            const auto& stats=studioOpeningMatch.compositions();
            if(!stats[0].empty()) details+=L"\n起手抽到系列卡（初始視角）\n下方 "+stats[0]+L"\n上方 "+stats[1];
        }
        studioLiveStatus->setToolTipText(details.c_str());
    }
    const int finalScore=studioDuelLiveCounters.finishedLowerPermille(lower);
    auto power=[&](unsigned seat) {
        int total=0;
        for(const auto* card:dField.mzone[seat])
            if(card && (card->position & POS_FACEUP_ATTACK)) total+=std::clamp(int(card->attack),0,15000);
        return total;
    };
    const int prior=lower?1000-view.prior:view.prior;
    const int hand=int(dField.hand[0].size())-int(dField.hand[1].size());
    const int live=studioMomentum.estimate(prior,lower,la-lb,dInfo.startlp,hand,a-b,x-y,power(0)-power(1));
    const bool opening=now-view.start<2575 && finalScore<0;
    const double target=lower?1000-live:live;
    if(!opening) view.displayed+=(target-view.displayed)*(1-std::exp(-double(now-view.last)/300.));
    view.last=now;
    studioLiveEstimate=finalScore>=0?finalScore:int(std::lround(lower?1000-view.displayed:view.displayed));
    auto deckLine=[&](const wchar_t* side,const std::wstring& name) {
        std::wstring label=std::wstring(side)+L"  "+(name.empty()?L"待辨識":name);
        const auto width=std::max(1,w-2*edge-Scale(8));
        if(guiFont->getDimension(label.c_str()).Width<=unsigned(width)) return label;
        while(label.size()>2 && guiFont->getDimension((label+L"…").c_str()).Width>unsigned(width))
            label.pop_back();
        return label+L"…";
    };
    auto status=epro::format(L"下方 {} LP　｜　上方 {} LP\n怪獸 {} : {}　魔陷 {} : {}",la,lb,a,b,x,y);
    if(!eligible) status+=dInfo.isHandTest?L"\n起手練習":L"\n等待開局";
    else {
        status+=epro::format(L"\n{}\n{}",deckLine(L"下方",view.names[lower]),deckLine(L"上方",view.names[upper]));
        if(finalScore>=0) status+=finalScore==500?L"\n平手":finalScore?L"\n下方獲勝":L"\n上方獲勝";
        else if(opening && view.forecast.matched) status+=epro::format(L"\n{}先攻｜天梯涵蓋 {} 方",lower?L"上方":L"下方",view.forecast.matched);
        else if(opening) status+=view.neutral?L"\n開局｜資料不足，雙方等權":view.construction?L"\n開局｜構築粗估・低信心":L"\n開局｜牌組對位推估";
        else if(!studioMomentum.notice.empty())
            status+=epro::format(L"\n{}{}",studioMomentum.noticeSide==lower?L"下方":L"上方",studioMomentum.notice);
        else status+=epro::format(L"\n遭無效 {} : {}",studioDuelLiveCounters.negated[lower].load(),studioDuelLiveCounters.negated[upper].load());
    }
    if(studioLiveStatusCache!=status) {
		studioLiveStatusCache.assign(status.data(),status.size());
		studioLiveStatus->setText(studioLiveStatusCache.c_str());
	}
}
void Game::DrawStudioLiveReplay() {
    using irr::core::recti;
    using irr::video::SColor;
    if(!studioLiveMerged || !studioLiveMeter || !studioLiveMeter->isVisible() ||
       !wInfos->isVisible() || !meterView.active || dInfo.isCatchingUp || !dInfo.isStarted) return;
    {
        const auto target=studioLiveMeter->getAbsolutePosition();
        const auto screen=driver->getScreenSize();
        const int w=int(screen.Width),h=int(screen.Height);
        if(w<320 || h<240) return;
        const auto elapsed=device->getTimer()->getRealTime()-meterView.start;
        const int prior=dInfo.isFirst?meterView.prior:1000-meterView.prior;
        const bool finished=!studioLabView && studioDuelLiveCounters.result.load()>=0;
        const auto frame=elapsed<2575 && !finished ? StudioOpeningAnimation(prior,elapsed):
            StudioOpeningAnimation(studioLiveEstimate,2600);
        const bool dockVisible=studioLiveMerged && wInfos->isVisible() &&
            wInfos->getTab(wInfos->getActiveTab())==tabLog;
        if(frame.dock>=1.0 && !dockVisible) return;
        const int width=std::min(w-Scale(44),std::max(Scale(380),w*64/100));
        const int left=(w-width)/2,top=h*46/100;
        const recti center(left,top,left+width,top+std::max(Scale(30),h*5/100));
        const auto lerp=[&](int a,int b) {return int(std::lround(a+(b-a)*frame.dock));};
        const recti box(lerp(center.UpperLeftCorner.X,target.UpperLeftCorner.X),
                        lerp(center.UpperLeftCorner.Y,target.UpperLeftCorner.Y),
                        lerp(center.LowerRightCorner.X,target.LowerRightCorner.X),
                        lerp(center.LowerRightCorner.Y,target.LowerRightCorner.Y));
        auto* font=guiFont;
        if(!font) return;
        const int x1=box.UpperLeftCorner.X,x2=box.LowerRightCorner.X;
        const int y1=box.UpperLeftCorner.Y,y2=box.LowerRightCorner.Y;
        const int rowH=int(font->getDimension(L"勝率").Height)+Scale(3);
        const int border=std::max(2,Scale(2));
        const int inset=lerp(Scale(14),0);
        const int yLabels=y1-rowH-Scale(3);
        if(frame.dock<1.0) {
            const auto alpha=static_cast<unsigned>(216.0*(1.0-frame.dock));
            driver->draw2DRectangle(SColor(alpha,9,16,34),{x1-inset,yLabels-rowH-Scale(5),x2+inset,y2+rowH});
            const auto titleColor=SColor(static_cast<unsigned>(255.0*(1.0-frame.dock)),247,250,255);
            const auto heading=epro::format(L"開局推估  ｜  {}先攻   ·   天梯涵蓋 {} 方   ·   歷史交手 {} 場",
                dInfo.isFirst?L"下方":L"上方",meterView.forecast.matched,meterView.forecast.meetings);
            font->draw(meterView.forecast.matched?heading.c_str():meterView.neutral?L"開局勝率  ｜  牌組資料不足，採中性起點":meterView.construction?L"開局勝率  ｜  起手構築粗估・低信心":L"開局勝率  ｜  牌組對位推估",recti(x1,yLabels-rowH,x2,yLabels),titleColor,true,true);
        }
        driver->draw2DRectangle(SColor(0xff111a29),{x1-border,y1-border,x2+border,y2+border});
        driver->draw2DRectangle(SColor(0xff2d3a4f),box);
        const int mid=x1+int(std::round((x2-x1)*frame.filledBelow));
        const int rightFill=x2-int(std::round((x2-x1)*frame.filledAbove));
        if(mid>x1) driver->draw2DRectangle(SColor(0xfff4c96c),{x1,y1,mid,y2});
        if(rightFill<x2) driver->draw2DRectangle(SColor(0xff977aec),{std::max(mid,rightFill),y1,x2,y2});
        const auto lower=epro::format(L"下方 {}.{}%",frame.below/10,frame.below%10);
        const auto upper=epro::format(L"上方 {}.{}%",frame.above/10,frame.above%10);
        font->draw(lower.c_str(),recti(x1,yLabels,x2,y1),SColor(0xffffdc94),false,true);
        const int upperWidth=int(font->getDimension(upper.c_str()).Width);
        font->draw(upper.c_str(),recti(std::max(x1,x2-upperWidth),yLabels,x2,y1),SColor(0xffd2c1ff),false,true);
        if(frame.dock>=1.0)
            font->draw(studioLabView?L"觀戰粗估":finished?L"結果":L"局內推估",recti(x1,yLabels,x2,y1),SColor(0xffd7eaff),true,true);
    }
}
#endif

void Game::PopulateTabSettingsWindow() {
	//tab
	infosExpanded = 0;
	wInfos = AlignElementWithParent(irr::gui::CGUICustomTabControl::addCustomTabControl(env, Scale(1, 275, 301, 639), 0, true));
	wInfos->setVisible(false);
	//info
	{
		irr::gui::IGUITab* tabInfo = wInfos->addTab(gDataManager->GetSysString(1270).data());
		defaultStrings.emplace_back(tabInfo, 1270);
		{
			auto name = irr::gui::CGUICustomText::addCustomText(L"", true, env, tabInfo, -1, Scale(10, 10, 287, 32));
			name->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
			name->setTextAutoScrolling(irr::gui::CGUICustomText::LEFT_TO_RIGHT_BOUNCING, 0, 1.0f, 0, 120, 300);
			stName = name;
		}
		stInfo = irr::gui::CGUICustomText::addCustomText(L"", false, env, tabInfo, -1, Scale(15, 37, 287, 60));
		stInfo->setWordWrap(true);
		stInfo->setOverrideColor(skin::CARDINFO_TYPES_COLOR_VAL);
		stDataInfo = irr::gui::CGUICustomText::addCustomText(L"", false, env, tabInfo, -1, Scale(15, 60, 287, 83));
		stDataInfo->setWordWrap(true);
		stDataInfo->setOverrideColor(skin::CARDINFO_STATS_COLOR_VAL);
		stSetName = irr::gui::CGUICustomText::addCustomText(L"", false, env, tabInfo, -1, Scale(15, 83, 287, 106));
		stSetName->setWordWrap(true);
		stSetName->setOverrideColor(skin::CARDINFO_ARCHETYPE_TEXT_COLOR_VAL);
		stSetName->setVisible(!gGameConfig->chkHideSetname);
		stPasscodeScope = irr::gui::CGUICustomText::addCustomText(L"", false, env, tabInfo, -1, Scale(15, 106, 287, 129));
		stPasscodeScope->setWordWrap(true);
		stPasscodeScope->setOverrideColor(skin::CARDINFO_PASSCODE_SCOPE_TEXT_COLOR_VAL);
		stPasscodeScope->setVisible(!gGameConfig->hidePasscodeScope);
		{
			auto text = irr::gui::CGUICustomText::addCustomText(L"", false, env, tabInfo, -1, Scale(15, 129, 287, 324));
			text->enableScrollBar();
			stText = text;
		}
		stText->setWordWrap(true);
	}
	//log
	{
		tabLog = wInfos->addTab(gDataManager->GetSysString(1271).data());
		defaultStrings.emplace_back(tabLog, 1271);
		lstLog = env->addListBox(Scale(10, 10, 290, 290), tabLog, LISTBOX_LOG, false);
		lstLog->setItemHeight(Scale(18));
#if EDOPRO_WINDOWS
		studioLiveStatus=env->addStaticText(L"",Scale(9,6,289,62),false,true,tabLog);
		studioLiveStatus->setOverrideColor(irr::video::SColor(0xfff7f4ff));
		studioLiveStatus->setVisible(false);
		studioLiveMeter=env->addStaticText(L"",Scale(9,66,290,73),false,false,tabLog);
		studioLiveMeter->setVisible(false);
    studioGuideNext=env->addButton(Scale(69,297,138,321),tabLog,StudioGuideNext,L"下一課");
    studioGuideGlossary=env->addButton(Scale(9,297,64,321),tabLog,StudioGuideGlossary,L"關鍵字");
    studioGuideNext->setVisible(false);
    studioGuideGlossary->setVisible(false);
#endif
		btnClearLog = env->addButton(Scale(160, 300, 260, 325), tabLog, BUTTON_CLEAR_LOG, gDataManager->GetSysString(1272).data());
		defaultStrings.emplace_back(btnClearLog, 1272);
		btnExpandLog = env->addButton(Scale(40, 300, 140, 325), tabLog, BUTTON_EXPAND_INFOBOX, gDataManager->GetSysString(2043).data());
		defaultStrings.emplace_back(btnExpandLog, 2043);
	}
	//chat
	{
		tabChat = wInfos->addTab(gDataManager->GetSysString(1279).data());
		defaultStrings.emplace_back(tabChat, 1279);
		lstChat = env->addListBox(Scale(10, 10, 290, 290), tabChat, -1, false);
		lstChat->setItemHeight(Scale(18));
		btnClearChat = env->addButton(Scale(160, 300, 260, 325), tabChat, BUTTON_CLEAR_CHAT, gDataManager->GetSysString(1282).data());
		defaultStrings.emplace_back(btnClearChat, 1282);
		btnExpandChat = env->addButton(Scale(40, 300, 140, 325), tabChat, BUTTON_EXPAND_INFOBOX, gDataManager->GetSysString(2043).data());
		defaultStrings.emplace_back(btnExpandChat, 2043);
	}
	//system
	{
		irr::s32 cur_y = 20;
		constexpr auto y_incr = 30;
		auto GetNextRect = [&cur_y, y_incr, this] {
			auto cur = cur_y;
			cur_y += y_incr;
			return Scale<irr::s32>(20, cur, 280, cur + 25);
		};
		auto GetCurrentRectWithXOffset = [&cur_y, this](irr::s32 x1, irr::s32 x2, bool is_scrollbar = false) {
			return Scale<irr::s32>(x1, cur_y + (is_scrollbar * 5), x2, cur_y + 25 - (is_scrollbar * 5));
		};
		irr::gui::IGUITab* _tabSystem = wInfos->addTab(gDataManager->GetSysString(1273).data());
		defaultStrings.emplace_back(_tabSystem, 1273);
		tabSystem = irr::gui::Panel::addPanel(env, _tabSystem, -1, { {}, _tabSystem->getAbsolutePosition().getSize() }, true, false);
		auto tabPanel = tabSystem->getSubpanel();
		tabSettings.chkIgnoreOpponents = env->addCheckBox(gGameConfig->chkIgnore1, GetNextRect(), tabPanel, CHECKBOX_IGNORE_OPPONENTS, gDataManager->GetSysString(1290).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkIgnoreOpponents);
		defaultStrings.emplace_back(tabSettings.chkIgnoreOpponents, 1290);
		tabSettings.chkIgnoreSpectators = env->addCheckBox(gGameConfig->chkIgnore2, GetNextRect(), tabPanel, CHECKBOX_IGNORE_SPECTATORS, gDataManager->GetSysString(1291).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkIgnoreSpectators);
		defaultStrings.emplace_back(tabSettings.chkIgnoreSpectators, 1291);
		tabSettings.chkQuickAnimation = env->addCheckBox(gGameConfig->quick_animation, GetNextRect(), tabPanel, CHECKBOX_QUICK_ANIMATION, gDataManager->GetSysString(1299).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkQuickAnimation);
		defaultStrings.emplace_back(tabSettings.chkQuickAnimation, 1299);
		tabSettings.chkTopdown = env->addCheckBox(gGameConfig->topdown_view, GetNextRect(), tabPanel, CHECKBOX_TOPDOWN, gDataManager->GetSysString(2093).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkTopdown);
		defaultStrings.emplace_back(tabSettings.chkTopdown, 2093);
		tabSettings.chkKeepFieldRatio = env->addCheckBox(gGameConfig->keep_aspect_ratio, GetNextRect(), tabPanel, CHECKBOX_KEEP_FIELD_ASPECT_RATIO, gDataManager->GetSysString(2094).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkKeepFieldRatio);
		defaultStrings.emplace_back(tabSettings.chkKeepFieldRatio, 2094);
		tabSettings.chkAlternativePhaseLayout = env->addCheckBox(gGameConfig->alternative_phase_layout, GetNextRect(), tabPanel, CHECKBOX_ALTERNATIVE_PHASE_LAYOUT, gDataManager->GetSysString(1298).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkAlternativePhaseLayout);
		defaultStrings.emplace_back(tabSettings.chkAlternativePhaseLayout, 1298);
		tabSettings.chkHideChainButtons = env->addCheckBox(gGameConfig->chkHideHintButton, GetNextRect(), tabPanel, CHECKBOX_CHAIN_BUTTONS, gDataManager->GetSysString(1355).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkHideChainButtons);
		defaultStrings.emplace_back(tabSettings.chkHideChainButtons, 1355);
		tabSettings.chkAutoChainOrder = env->addCheckBox(gGameConfig->chkAutoChain, GetNextRect(), tabPanel, CHECKBOX_AUTO_CHAIN_ORDER, gDataManager->GetSysString(1276).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkAutoChainOrder);
		defaultStrings.emplace_back(tabSettings.chkAutoChainOrder, 1276);
		// audio
		{
			const auto next_rect = GetNextRect();
			tabSettings.stNoAudioBackend = env->addStaticText(gDataManager->GetSysString(2058).data(), next_rect, false, true, tabPanel);
			defaultStrings.emplace_back(tabSettings.stNoAudioBackend, 2058);
			tabSettings.stNoAudioBackend->setVisible(false);
			tabSettings.chkEnableSound = env->addCheckBox(gGameConfig->enablesound, next_rect, tabPanel, CHECKBOX_ENABLE_SOUND, gDataManager->GetSysString(2047).data());
			menuHandler.MakeElementSynchronized(tabSettings.chkEnableSound);
			defaultStrings.emplace_back(tabSettings.chkEnableSound, 2047);
		}
		{
			tabSettings.stSoundVolume = env->addStaticText(gDataManager->GetSysString(2049).data(), GetCurrentRectWithXOffset(20, 80), false, true, tabPanel);
			defaultStrings.emplace_back(tabSettings.stSoundVolume, 2049);
			tabSettings.scrSoundVolume = env->addScrollBar(true, GetCurrentRectWithXOffset(85, 280, true), tabPanel, SCROLL_SOUND_VOLUME);
			menuHandler.MakeElementSynchronized(tabSettings.scrSoundVolume);
			tabSettings.scrSoundVolume->setMax(100);
			tabSettings.scrSoundVolume->setMin(0);
			tabSettings.scrSoundVolume->setPos(gGameConfig->soundVolume);
			tabSettings.scrSoundVolume->setLargeStep(1);
			tabSettings.scrSoundVolume->setSmallStep(1);
			cur_y += y_incr;
		}
		tabSettings.chkEnableMusic = env->addCheckBox(gGameConfig->enablemusic, GetNextRect(), tabPanel, CHECKBOX_ENABLE_MUSIC, gDataManager->GetSysString(2046).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkEnableMusic);
		defaultStrings.emplace_back(tabSettings.chkEnableMusic, 2046);
		{
			tabSettings.stMusicVolume = env->addStaticText(gDataManager->GetSysString(2048).data(), GetCurrentRectWithXOffset(20, 80), false, true, tabPanel);
			defaultStrings.emplace_back(tabSettings.stMusicVolume, 2048);
			tabSettings.scrMusicVolume = env->addScrollBar(true, GetCurrentRectWithXOffset(85, 280, true), tabPanel, SCROLL_MUSIC_VOLUME);
			menuHandler.MakeElementSynchronized(tabSettings.scrMusicVolume);
			tabSettings.scrMusicVolume->setMax(100);
			tabSettings.scrMusicVolume->setMin(0);
			tabSettings.scrMusicVolume->setPos(gGameConfig->musicVolume);
			tabSettings.scrMusicVolume->setLargeStep(1);
			tabSettings.scrMusicVolume->setSmallStep(1);
			cur_y += y_incr;
		}
		tabSettings.chkNoChainDelay = env->addCheckBox(gGameConfig->chkWaitChain, GetNextRect(), tabPanel, CHECKBOX_NO_CHAIN_DELAY, gDataManager->GetSysString(1277).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkNoChainDelay);
		defaultStrings.emplace_back(tabSettings.chkNoChainDelay, 1277);
		tabSettings.chkIgnoreDeckContents = env->addCheckBox(gGameConfig->ignoreDeckContents, GetNextRect(), tabPanel, CHECKBOX_IGNORE_DECK_CONTENTS, gDataManager->GetSysString(12119).data());
		menuHandler.MakeElementSynchronized(tabSettings.chkIgnoreDeckContents);
		defaultStrings.emplace_back(tabSettings.chkIgnoreDeckContents, 12119);
		// Check OnResize for button placement information
		cur_y += 5;
		btnTabShowSettings = env->addButton(GetNextRect(), tabPanel, BUTTON_SHOW_SETTINGS, gDataManager->GetSysString(2059).data());
		defaultStrings.emplace_back(btnTabShowSettings, 2059);
		/* padding = */ env->addStaticText(L"", Scale(20, cur_y, 280, cur_y + 10), false, true, tabPanel, -1, false);
	}
	//repositories
	{
		tabRepositories = wInfos->addTab(gDataManager->GetSysString(2045).data());
		defaultStrings.emplace_back(tabRepositories, 2045);
		mTabRepositories = irr::gui::CGUICustomContextMenu::addCustomContextMenu(env, tabRepositories, -1, Scale(1, 275, 301, 639));
		mTabRepositories->setCloseHandling(irr::gui::ECONTEXT_MENU_CLOSE::ECMC_HIDE);
#if EDOPRO_WINDOWS
        static_cast<irr::gui::CGUICustomTabControl*>(wInfos)->setTrailingTabShown(tabRepositories,false);
#endif
	}
}

void Game::PopulateSettingsWindow() {
	gSettings.tabcontrolwindow = irr::gui::CGUIWindowedTabControl::addCGUIWindowedTabControl(env, Scale(180, 85, 840, 515), gDataManager->GetSysString(1273).data());

	gSettings.window = gSettings.tabcontrolwindow->getWindow();
	defaultStrings.emplace_back(gSettings.window, 1273);
	gSettings.window->setVisible(false);

	irr::s32 cur_y = 5;
	irr::s32 cur_x = 15;
	constexpr auto y_incr = 30;
	constexpr auto x_incr = 325;
	auto ResetXandY = [&cur_y, base_y = cur_y, &cur_x, base_x = cur_x] {
		cur_y = base_y;
		cur_x = base_x;
	};
	auto IncrementXorY = [&cur_y, y_incr, &cur_x, x_incr] {
		if(cur_x > x_incr) {
			cur_x -= x_incr;
			cur_y += y_incr;
		} else
			cur_x += x_incr;
	};
	auto GetNextRect = [&cur_y, &cur_x, &IncrementXorY, this] {
		auto cury = cur_y;
		auto curx = cur_x;
		IncrementXorY();
		return Scale<irr::s32>(curx, cury, curx + 305, cury + 25);
	};
	auto GetCurrentRectWithXOffset = [&cur_y, &cur_x, this](irr::s32 x1, irr::s32 x2, bool is_scrollbar_text = false) {
		const auto x_incr = cur_x - 15;
		return Scale<irr::s32>(x1 + x_incr, cur_y, x2 + x_incr, cur_y + 25 - (is_scrollbar_text * 5));
	};
	{
		gSettings.client.construct(env, gSettings.tabcontrolwindow, gDataManager->GetSysString(2088).data());
		defaultStrings.emplace_back(gSettings.client.tab, 2088);

		auto* sPanel = gSettings.client.panel->getSubpanel();
		gSettings.chkShowScopeLabel = env->addCheckBox(gGameConfig->showScopeLabel, GetNextRect(), sPanel, CHECKBOX_SHOW_SCOPE_LABEL, gDataManager->GetSysString(2076).data());
		defaultStrings.emplace_back(gSettings.chkShowScopeLabel, 2076);
		gSettings.chkShowFPS = env->addCheckBox(gGameConfig->showFPS, GetNextRect(), sPanel, CHECKBOX_SHOW_FPS, gDataManager->GetSysString(1445).data());
		defaultStrings.emplace_back(gSettings.chkShowFPS, 1445);
		gSettings.chkHideSetname = env->addCheckBox(gGameConfig->chkHideSetname, GetNextRect(), sPanel, CHECKBOX_HIDE_ARCHETYPES, gDataManager->GetSysString(1354).data());
		defaultStrings.emplace_back(gSettings.chkHideSetname, 1354);
		gSettings.chkHidePasscodeScope = env->addCheckBox(gGameConfig->hidePasscodeScope, GetNextRect(), sPanel, CHECKBOX_HIDE_PASSCODE_SCOPE, gDataManager->GetSysString(2063).data());
		defaultStrings.emplace_back(gSettings.chkHidePasscodeScope, 2063);
		gSettings.chkFilterBot = env->addCheckBox(gGameConfig->filterBot, GetNextRect(), sPanel, CHECKBOX_FILTER_BOT, gDataManager->GetSysString(2069).data());
		defaultStrings.emplace_back(gSettings.chkFilterBot, 2069);
		{
			gSettings.stCurrentSkin = env->addStaticText(gDataManager->GetSysString(2064).data(), GetCurrentRectWithXOffset(15, 90), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stCurrentSkin, 2064);
			gSettings.cbCurrentSkin = AddComboBox(env, GetCurrentRectWithXOffset(95, 320), sPanel, COMBOBOX_CURRENT_SKIN);
			ReloadCBCurrentSkin();
			IncrementXorY();
		}
		{
			gSettings.stCurrentLocale = env->addStaticText(gDataManager->GetSysString(2067).data(), GetCurrentRectWithXOffset(15, 90), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stCurrentLocale, 2067);
			PopulateLocales();
			gSettings.cbCurrentLocale = AddComboBox(env, GetCurrentRectWithXOffset(95, 320), sPanel, COMBOBOX_CURRENT_LOCALE);
			auto selectedLocale = gSettings.cbCurrentLocale->addItem(L"English");
			for(const auto& _locale : locales) {
				auto& locale = _locale.first;
				auto itemIndex = gSettings.cbCurrentLocale->addItem(Utils::ToUnicodeIfNeeded(locale).data());
				if(gGameConfig->locale == locale) {
					selectedLocale = itemIndex;
				}
			}
			gSettings.cbCurrentLocale->setSelected(selectedLocale);
			IncrementXorY();
		}
		gSettings.btnReloadSkin = env->addButton(GetNextRect(), sPanel, BUTTON_RELOAD_SKIN, gDataManager->GetSysString(2066).data());
		defaultStrings.emplace_back(gSettings.btnReloadSkin, 2066);
		{
			gSettings.stDpiScale = env->addStaticText(gDataManager->GetSysString(2070).data(), GetCurrentRectWithXOffset(15, 90), false, false, sPanel);
			defaultStrings.emplace_back(gSettings.stDpiScale, 2070);
			gSettings.ebDpiScale = env->addEditBox(WStr(gGameConfig->dpi_scale * 100), GetCurrentRectWithXOffset(95, 150), true, sPanel, EDITBOX_NUMERIC);
			env->addStaticText(L"%", GetCurrentRectWithXOffset(155, 170), false, false, sPanel);
			gSettings.ebDpiScale->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
			gSettings.btnRestart = env->addButton(GetCurrentRectWithXOffset(175, 320), sPanel, BUTTON_APPLY_RESTART, gDataManager->GetSysString(2071).data());
			defaultStrings.emplace_back(gSettings.btnRestart, 2071);
			IncrementXorY();
		}
#ifdef UPDATE_URL
		gSettings.chkUpdates = env->addCheckBox(gGameConfig->noClientUpdates, GetNextRect(), sPanel, -1, gDataManager->GetSysString(1466).data());
		defaultStrings.emplace_back(gSettings.chkUpdates, 1466);
#endif
		gSettings.chkHideHandsInReplays = env->addCheckBox(gGameConfig->hideHandsInReplays, GetNextRect(), sPanel, CHECKBOX_HIDE_HANDS_REPLAY, gDataManager->GetSysString(2080).data());
		defaultStrings.emplace_back(gSettings.chkHideHandsInReplays, 2080);
		gSettings.chkConfirmDeckClear = env->addCheckBox(gGameConfig->confirm_clear_deck, GetNextRect(), sPanel, CHECKBOX_CONFIRM_DECK_CLEAR, gDataManager->GetSysString(12104).data());
		defaultStrings.emplace_back(gSettings.chkConfirmDeckClear, 12104);
		gSettings.chkIgnoreDeckContents = env->addCheckBox(gGameConfig->ignoreDeckContents, GetNextRect(), sPanel, CHECKBOX_IGNORE_DECK_CONTENTS, gDataManager->GetSysString(12119).data());
		menuHandler.MakeElementSynchronized(gSettings.chkIgnoreDeckContents);
		defaultStrings.emplace_back(gSettings.chkIgnoreDeckContents, 12119);
		gSettings.chkAddCardNamesInDeckList = env->addCheckBox(gGameConfig->addCardNamesToDeckList, GetNextRect(), sPanel, CHECKBOX_ADD_CARD_NAME_TO_DECK_LIST, gDataManager->GetSysString(12123).data());
		defaultStrings.emplace_back(gSettings.chkAddCardNamesInDeckList, 12123);
	}

	{
		gSettings.system.construct(env, gSettings.tabcontrolwindow, gDataManager->GetSysString(2089).data());
		defaultStrings.emplace_back(gSettings.system.tab, 2089);

		ResetXandY();
		auto* sPanel = gSettings.system.panel->getSubpanel();
		gSettings.chkIgnoreOpponents = env->addCheckBox(gGameConfig->chkIgnore1, GetNextRect(), sPanel, CHECKBOX_IGNORE_OPPONENTS, gDataManager->GetSysString(1290).data());
		menuHandler.MakeElementSynchronized(gSettings.chkIgnoreOpponents);
		defaultStrings.emplace_back(gSettings.chkIgnoreOpponents, 1290);
		gSettings.chkIgnoreSpectators = env->addCheckBox(gGameConfig->chkIgnore2, GetNextRect(), sPanel, CHECKBOX_IGNORE_SPECTATORS, gDataManager->GetSysString(1291).data());
		menuHandler.MakeElementSynchronized(gSettings.chkIgnoreSpectators);
		defaultStrings.emplace_back(gSettings.chkIgnoreSpectators, 1291);
		gSettings.chkQuickAnimation = env->addCheckBox(gGameConfig->quick_animation, GetNextRect(), sPanel, CHECKBOX_QUICK_ANIMATION, gDataManager->GetSysString(1299).data());
		menuHandler.MakeElementSynchronized(gSettings.chkQuickAnimation);
		defaultStrings.emplace_back(gSettings.chkQuickAnimation, 1299);

		gSettings.chkTopdown = env->addCheckBox(gGameConfig->topdown_view, GetNextRect(), sPanel, CHECKBOX_TOPDOWN, gDataManager->GetSysString(2093).data());
		menuHandler.MakeElementSynchronized(gSettings.chkTopdown);
		defaultStrings.emplace_back(gSettings.chkTopdown, 2093);
		gSettings.chkKeepFieldRatio = env->addCheckBox(gGameConfig->keep_aspect_ratio, GetNextRect(), sPanel, CHECKBOX_KEEP_FIELD_ASPECT_RATIO, gDataManager->GetSysString(2094).data());
		menuHandler.MakeElementSynchronized(gSettings.chkKeepFieldRatio);
		defaultStrings.emplace_back(gSettings.chkKeepFieldRatio, 2094);
		gSettings.chkKeepCardRatio = env->addCheckBox(gGameConfig->keep_cardinfo_aspect_ratio, GetNextRect(), sPanel, CHECKBOX_KEEP_CARD_ASPECT_RATIO, gDataManager->GetSysString(2095).data());
		defaultStrings.emplace_back(gSettings.chkKeepCardRatio, 2095);

		gSettings.chkAlternativePhaseLayout = env->addCheckBox(gGameConfig->alternative_phase_layout, GetNextRect(), sPanel, CHECKBOX_ALTERNATIVE_PHASE_LAYOUT, gDataManager->GetSysString(1298).data());
		menuHandler.MakeElementSynchronized(gSettings.chkAlternativePhaseLayout);
		defaultStrings.emplace_back(gSettings.chkAlternativePhaseLayout, 1298);
		gSettings.chkHideChainButtons = env->addCheckBox(gGameConfig->chkHideHintButton, GetNextRect(), sPanel, CHECKBOX_CHAIN_BUTTONS, gDataManager->GetSysString(1355).data());
		menuHandler.MakeElementSynchronized(gSettings.chkHideChainButtons);
		defaultStrings.emplace_back(gSettings.chkHideChainButtons, 1355);
		gSettings.chkAutoChainOrder = env->addCheckBox(gGameConfig->chkAutoChain, GetNextRect(), sPanel, CHECKBOX_AUTO_CHAIN_ORDER, gDataManager->GetSysString(1276).data());
		menuHandler.MakeElementSynchronized(gSettings.chkAutoChainOrder);
		defaultStrings.emplace_back(gSettings.chkAutoChainOrder, 1276);
		gSettings.chkDottedLines = env->addCheckBox(gGameConfig->dotted_lines, GetNextRect(), sPanel, CHECKBOX_DOTTED_LINES, gDataManager->GetSysString(1376).data());
		defaultStrings.emplace_back(gSettings.chkDottedLines, 1376);
#if (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
		{
			const auto type = driver->getDriverType();
			if(type == irr::video::EDT_OGLES1 || type == irr::video::EDT_OGLES2) {
				gSettings.chkDottedLines->setEnabled(false);
				gSettings.chkDottedLines->setChecked(false);
				gGameConfig->dotted_lines = false;
			}
		}
#endif
		gSettings.chkMAutoPos = env->addCheckBox(gGameConfig->chkMAutoPos, GetNextRect(), sPanel, -1, gDataManager->GetSysString(1274).data());
		defaultStrings.emplace_back(gSettings.chkMAutoPos, 1274);
		gSettings.chkSTAutoPos = env->addCheckBox(gGameConfig->chkSTAutoPos, GetNextRect(), sPanel, -1, gDataManager->GetSysString(1278).data());
		defaultStrings.emplace_back(gSettings.chkSTAutoPos, 1278);
		{
			gSettings.chkRandomPos = env->addCheckBox(gGameConfig->chkRandomPos, GetCurrentRectWithXOffset(35, 320), sPanel, -1, gDataManager->GetSysString(1275).data());
			defaultStrings.emplace_back(gSettings.chkRandomPos, 1275);
			IncrementXorY();
		}
		gSettings.chkNoChainDelay = env->addCheckBox(gGameConfig->chkWaitChain, GetNextRect(), sPanel, CHECKBOX_NO_CHAIN_DELAY, gDataManager->GetSysString(1277).data());
		menuHandler.MakeElementSynchronized(gSettings.chkNoChainDelay);
		defaultStrings.emplace_back(gSettings.chkNoChainDelay, 1277);

		gSettings.chkAutoRPS = env->addCheckBox(gGameConfig->chkAutoRPS, GetNextRect(), sPanel, CHECKBOX_AUTO_RPS, gDataManager->GetSysString(12124).data());
		defaultStrings.emplace_back(gSettings.chkAutoRPS, 12124);
	}

	{
		gSettings.sound.construct(env, gSettings.tabcontrolwindow, gDataManager->GetSysString(2090).data());
		defaultStrings.emplace_back(gSettings.sound.tab, 2090);

		ResetXandY();
		auto* sPanel = gSettings.sound.panel->getSubpanel();

		if constexpr(SoundManager::HasMultipleBackends()) {
			gSettings.stAudioBackend = env->addStaticText(gDataManager->GetSysString(12125).data(), GetCurrentRectWithXOffset(15, 115), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stAudioBackend, 12125);
			gSettings.cbAudioBackend = AddComboBox(env, GetCurrentRectWithXOffset(120, 320), sPanel, -1);
			int selected_backend = 0;
			for(const auto& backend : SoundManager::GetSupportedBackends()) {
				if(auto idx = gSettings.cbAudioBackend->addItem(epro::to_wstring(backend).data(), backend); backend == gGameConfig->sound_backend) {
					selected_backend = idx;
				}
			}
			gSettings.cbAudioBackend->setSelected(selected_backend);
			cur_y += y_incr;
		}

		gSettings.chkEnableSound = env->addCheckBox(gGameConfig->enablesound, GetNextRect(), sPanel, CHECKBOX_ENABLE_SOUND, gDataManager->GetSysString(2047).data());
		menuHandler.MakeElementSynchronized(gSettings.chkEnableSound);
		defaultStrings.emplace_back(gSettings.chkEnableSound, 2047);
		{
			gSettings.stSoundVolume = env->addStaticText(gDataManager->GetSysString(2049).data(), GetCurrentRectWithXOffset(15, 75), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stSoundVolume, 2049);
			gSettings.scrSoundVolume = env->addScrollBar(true, GetCurrentRectWithXOffset(80, 320, true), sPanel, SCROLL_SOUND_VOLUME);
			menuHandler.MakeElementSynchronized(gSettings.scrSoundVolume);
			gSettings.scrSoundVolume->setMax(100);
			gSettings.scrSoundVolume->setMin(0);
			gSettings.scrSoundVolume->setPos(gGameConfig->soundVolume);
			gSettings.scrSoundVolume->setLargeStep(1);
			gSettings.scrSoundVolume->setSmallStep(1);
			IncrementXorY();
		}
		gSettings.chkEnableMusic = env->addCheckBox(gGameConfig->enablemusic, GetNextRect(), sPanel, CHECKBOX_ENABLE_MUSIC, gDataManager->GetSysString(2046).data());
		menuHandler.MakeElementSynchronized(gSettings.chkEnableMusic);
		defaultStrings.emplace_back(gSettings.chkEnableMusic, 2046);
		{
			gSettings.stMusicVolume = env->addStaticText(gDataManager->GetSysString(2048).data(), GetCurrentRectWithXOffset(15, 75), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stMusicVolume, 2048);
			gSettings.scrMusicVolume = env->addScrollBar(true, GetCurrentRectWithXOffset(80, 320, true), sPanel, SCROLL_MUSIC_VOLUME);
			menuHandler.MakeElementSynchronized(gSettings.scrMusicVolume);
			gSettings.scrMusicVolume->setMax(100);
			gSettings.scrMusicVolume->setMin(0);
			gSettings.scrMusicVolume->setPos(gGameConfig->musicVolume);
			gSettings.scrMusicVolume->setLargeStep(1);
			gSettings.scrMusicVolume->setSmallStep(1);
			IncrementXorY();
		}
		gSettings.chkLoopMusic = env->addCheckBox(gGameConfig->loopMusic, GetNextRect(), sPanel, CHECKBOX_LOOP_MUSIC, gDataManager->GetSysString(2079).data());
		defaultStrings.emplace_back(gSettings.chkLoopMusic, 2079);
		gSettings.stNoAudioBackend = env->addStaticText(gDataManager->GetSysString(2058).data(), GetCurrentRectWithXOffset(15, 320), false, true, sPanel);
		defaultStrings.emplace_back(gSettings.stNoAudioBackend, 2058);
		gSettings.stNoAudioBackend->setVisible(false);
	}

	{
		gSettings.graphics.construct(env, gSettings.tabcontrolwindow, gDataManager->GetSysString(2091).data());
		defaultStrings.emplace_back(gSettings.graphics.tab, 2091);

		ResetXandY();
		auto* sPanel = gSettings.graphics.panel->getSubpanel();
		gSettings.chkScaleBackground = env->addCheckBox(gGameConfig->scale_background, GetNextRect(), sPanel, CHECKBOX_SCALE_BACKGROUND, gDataManager->GetSysString(2061).data());
		defaultStrings.emplace_back(gSettings.chkScaleBackground, 2061);
		gSettings.chkAccurateBackgroundResize = env->addCheckBox(gGameConfig->accurate_bg_resize, GetNextRect(), sPanel, CHECKBOX_ACCURATE_BACKGROUND_RESIZE, gDataManager->GetSysString(2062).data());
		defaultStrings.emplace_back(gSettings.chkAccurateBackgroundResize, 2062);
		gSettings.chkDrawFieldSpells = env->addCheckBox(gGameConfig->draw_field_spell, GetNextRect(), sPanel, CHECKBOX_DRAW_FIELD_SPELLS, gDataManager->GetSysString(2068).data());
		defaultStrings.emplace_back(gSettings.chkDrawFieldSpells, 2068);
		{
			gSettings.stAntiAlias = env->addStaticText(gDataManager->GetSysString(2075).data(), GetCurrentRectWithXOffset(15, 220), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stAntiAlias, 2075);
			gSettings.ebAntiAlias = env->addEditBox(WStr(gGameConfig->antialias), GetCurrentRectWithXOffset(225, 320), true, sPanel, EDITBOX_NUMERIC);
			IncrementXorY();
		}
		{
			gSettings.stVSync = env->addStaticText(gDataManager->GetSysString(2073).data(), GetCurrentRectWithXOffset(15, 105), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stVSync, 2073);
			gSettings.cbVSync = AddComboBox(env, GetCurrentRectWithXOffset(110, 320), sPanel, COMBOBOX_VSYNC);
			ReloadCBVsync();
			gSettings.cbVSync->setSelected(gGameConfig->vsync);
			IncrementXorY();
		}
		{
			gSettings.stFPSCap = env->addStaticText(gDataManager->GetSysString(2074).data(), GetCurrentRectWithXOffset(15, 220), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stFPSCap, 2074);
			gSettings.ebFPSCap = env->addEditBox(WStr(gGameConfig->maxFPS), GetCurrentRectWithXOffset(225, 275), true, sPanel, EDITBOX_FPS_CAP);
			gSettings.btnFPSCap = env->addButton(GetCurrentRectWithXOffset(280, 320), sPanel, BUTTON_FPS_CAP, gDataManager->GetSysString(1211).data());
			defaultStrings.emplace_back(gSettings.btnFPSCap, 1211);
			IncrementXorY();
		}
		{
			gSettings.stVideoDriver = env->addStaticText(gDataManager->GetSysString(2096).data(), GetCurrentRectWithXOffset(15, 105), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stVideoDriver, 2096);
			gSettings.cbVideoDriver = AddComboBox(env, GetCurrentRectWithXOffset(110, 320), sPanel, -1);
			int selected_driver = 0;
			for(const auto& cur_driver : supported_graphic_drivers) {
				const auto idx = gSettings.cbVideoDriver->addItem(cur_driver.first.data(), cur_driver.second);
				if(cur_driver.second == gGameConfig->driver_type)
					selected_driver = idx;
			}
			gSettings.cbVideoDriver->setSelected(selected_driver);
			IncrementXorY();
		}
	}

	{
		gSettings.system.construct(env, gSettings.tabcontrolwindow, gDataManager->GetSysString(2092).data());
		defaultStrings.emplace_back(gSettings.system.tab, 2092);

		ResetXandY();
		auto* sPanel = gSettings.system.panel->getSubpanel();
		gSettings.chkFullscreen = env->addCheckBox(gGameConfig->fullscreen, GetNextRect(), sPanel, CHECKBOX_FULLSCREEN, gDataManager->GetSysString(2060).data());
		defaultStrings.emplace_back(gSettings.chkFullscreen, 2060);
#if EDOPRO_ANDROID || EDOPRO_IOS
		gSettings.chkFullscreen->setChecked(true);
		gSettings.chkFullscreen->setEnabled(false);
#elif EDOPRO_MACOS
		gSettings.chkFullscreen->setEnabled(false);
#endif
		gSettings.chkShowConsole = env->addCheckBox(gGameConfig->showConsole, GetNextRect(), sPanel, -1, gDataManager->GetSysString(2072).data());
		defaultStrings.emplace_back(gSettings.chkShowConsole, 2072);
#if !EDOPRO_WINDOWS
		gSettings.chkShowConsole->setChecked(false);
		gSettings.chkShowConsole->setEnabled(false);
#endif
		{
			gSettings.stCoreLogOutput = env->addStaticText(gDataManager->GetSysString(1998).data(), GetCurrentRectWithXOffset(15, 105), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stCoreLogOutput, 1998);
			gSettings.cbCoreLogOutput = AddComboBox(env, GetCurrentRectWithXOffset(110, 320), sPanel, COMBOBOX_CORE_LOG_OUTPUT);
			ReloadCBCoreLogOutput();
			IncrementXorY();
		}
		{
			gSettings.stMaxImagesPerFrame = env->addStaticText(gDataManager->GetSysString(2097).data(), GetCurrentRectWithXOffset(15, 270), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stMaxImagesPerFrame, 2097);
			gSettings.ebMaxImagesPerFrame = env->addEditBox(WStr(gGameConfig->maxImagesPerFrame), GetCurrentRectWithXOffset(275, 320), true, sPanel, EDITBOX_NUMERIC);
			IncrementXorY();
		}
		{
			gSettings.stImageLoadThreads = env->addStaticText(gDataManager->GetSysString(2098).data(), GetCurrentRectWithXOffset(15, 270), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stImageLoadThreads, 2098);
			gSettings.ebImageLoadThreads = env->addEditBox(WStr(gGameConfig->imageLoadThreads), GetCurrentRectWithXOffset(275, 320), true, sPanel, EDITBOX_NUMERIC);
			IncrementXorY();
		}
		{
			gSettings.stImageDownloadThreads = env->addStaticText(gDataManager->GetSysString(2099).data(), GetCurrentRectWithXOffset(15, 270), false, true, sPanel);
			defaultStrings.emplace_back(gSettings.stImageDownloadThreads, 2099);
			gSettings.ebImageDownloadThreads = env->addEditBox(WStr(gGameConfig->imageDownloadThreads), GetCurrentRectWithXOffset(275, 320), true, sPanel, EDITBOX_NUMERIC);
			IncrementXorY();
		}
#ifdef DISCORD_APP_ID
		gSettings.chkDiscordIntegration = env->addCheckBox(gGameConfig->discordIntegration, GetNextRect(), sPanel, CHECKBOX_DISCORD_INTEGRATION, gDataManager->GetSysString(2078).data());
		defaultStrings.emplace_back(gSettings.chkDiscordIntegration, 2078);
		gSettings.chkDiscordIntegration->setEnabled(discord.IsInitialized());
#endif
		gSettings.chkLogDownloadErrors = env->addCheckBox(gGameConfig->logDownloadErrors, GetNextRect(), sPanel, CHECKBOX_LOG_DOWNLOAD_ERRORS, gDataManager->GetSysString(12100).data());
		defaultStrings.emplace_back(gSettings.chkLogDownloadErrors, 12100);
#if EDOPRO_MACOS && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
		gSettings.chkIntegratedGPU = env->addCheckBox(gGameConfig->useIntegratedGpu, GetNextRect(), sPanel, -1, gDataManager->GetSysString(12101).data());
		defaultStrings.emplace_back(gSettings.chkIntegratedGPU, 12101);
#endif
#if EDOPRO_ANDROID
		gSettings.chkNativeKeyboard = env->addCheckBox(gGameConfig->native_keyboard, GetNextRect(), sPanel, CHECKBOX_NATIVE_KEYBOARD, gDataManager->GetSysString(12102).data());
		defaultStrings.emplace_back(gSettings.chkNativeKeyboard, 12102);
		gSettings.chkNativeMouse = env->addCheckBox(gGameConfig->native_mouse, GetNextRect(), sPanel, CHECKBOX_NATIVE_MOUSE, gDataManager->GetSysString(12103).data());
		defaultStrings.emplace_back(gSettings.chkNativeMouse, 12103);
#endif
	}
}
#undef WStr
static inline irr::core::matrix4 BuildProjectionMatrix(irr::f32 left, irr::f32 right, irr::f32 ratio = 1.f) {
	irr::core::matrix4 mProjection;
	mProjection.buildProjectionMatrixPerspectiveLH((right - left) * ratio, CAMERA_TOP - CAMERA_BOTTOM, 1.0f, 100.0f);
	mProjection[8] = (CAMERA_LEFT + CAMERA_RIGHT) / (CAMERA_LEFT - CAMERA_RIGHT);
	mProjection[9] = (CAMERA_TOP + CAMERA_BOTTOM) / (CAMERA_BOTTOM - CAMERA_TOP);
	return mProjection;
}

irr::core::vector3df getTarget() {
	return { FIELD_X, 0.f, 0.f };
}
irr::core::vector3df getPosition() {
	if(gGameConfig->topdown_view)
		return { FIELD_X, 0.f, FIELD_Z * 1.4f };
	return { FIELD_X, FIELD_Y, FIELD_Z };
}
irr::core::vector3df getUpVector() {
	if(gGameConfig->topdown_view)
		return { 0.f, -1.f, 0.f };
	return { 0.f, 0.f, 1.f };
}

static const auto defaultProjection = BuildProjectionMatrix(CAMERA_LEFT, CAMERA_RIGHT);

bool Game::MainLoop() {
	StudioReplayClock replayClock;
	irr::core::matrix4 mProjection;
	camera = smgr->addCameraSceneNode(0);
	auto UpdateAspectRatio = [this]() {
		if(!gGameConfig->keep_aspect_ratio) {
			camera->setProjectionMatrix(defaultProjection);
			return;
		}
		const float ratio = ((float)window_size.Width / (float)window_size.Height);
		camera->setProjectionMatrix(BuildProjectionMatrix(CAMERA_BOTTOM, CAMERA_TOP, ratio));
	};
	auto UpdateCameraPosition = [this] {
		camera->setPosition(getPosition());
		camera->setUpVector(getUpVector());
		if(dInfo.isInDuel)
			dField.RefreshAllCards();
	};
	UpdateAspectRatio();

	current_topdown = gGameConfig->topdown_view;
	current_keep_aspect_ratio = gGameConfig->keep_aspect_ratio;

	camera->setTarget(irr::core::vector3df(FIELD_X, 0, 0));
	UpdateCameraPosition();

	smgr->setAmbientLight(irr::video::SColorf(1.0f, 1.0f, 1.0f));
	float atkframe = 0.1f;
#if EDOPRO_LINUX
	bool last_resize = false;
	irr::core::dimension2d<irr::u32> prev_window_size;
#endif
	const irr::ITimer* timer = device->getTimer();
	uint32_t cur_time = 0;
	uint32_t prev_time = timer->getRealTime();
	float frame_counter = 0.0f;
	int fps = 0;
	bool was_connected = false;
	bool update_prompted = false;
	bool update_checked = false;
	if(!driver->queryFeature(irr::video::EVDF_TEXTURE_NPOT)) {
		auto SetClamp = [](irr::video::SMaterialLayer layer[irr::video::MATERIAL_MAX_TEXTURES]) {
			layer[0].TextureWrapU = irr::video::ETC_CLAMP_TO_EDGE;
			layer[0].TextureWrapV = irr::video::ETC_CLAMP_TO_EDGE;
		};
		SetClamp(matManager.mCard.TextureLayer);
		SetClamp(matManager.mTexture.TextureLayer);
		SetClamp(matManager.mBackLine.TextureLayer);
		SetClamp(matManager.mSelField.TextureLayer);
		SetClamp(matManager.mLinkedField.TextureLayer);
		SetClamp(matManager.mMutualLinkedField.TextureLayer);
		SetClamp(matManager.mOutLine.TextureLayer);
		SetClamp(matManager.mTRTexture.TextureLayer);
		SetClamp(matManager.mATK.TextureLayer);
		SetClamp(matManager.mCard.TextureLayer);
	}
	if (gGameConfig->fullscreen) {
		// Synchronize actual fullscreen state with config struct
		bool currentlyFullscreen = false;
		GUIUtils::ToggleFullscreen(device, currentlyFullscreen);
	}
	while(!restart && device->run()) {
		DispatchQueue();
		if(should_reload_skin) {
			should_reload_skin = false;
			if(Utils::ToPathString(gSettings.cbCurrentSkin->getItem(gSettings.cbCurrentSkin->getSelected())) != gGameConfig->skin) {
				gGameConfig->skin = Utils::ToPathString(gSettings.cbCurrentSkin->getItem(gSettings.cbCurrentSkin->getSelected()));
				ApplySkin(gGameConfig->skin);
			} else {
				ApplySkin(EPRO_TEXT(""), true);
			}
		}
		ParseGithubRepositories(gRepoManager->GetReadyRepos());
		if(ServerLobby::HasRefreshedRooms())
			ServerLobby::FillOnlineRooms();
#ifdef YGOPRO_BUILD_DLL
		if(!dInfo.isStarted) {
			LoadCoreFromRepos();
		}
#endif //YGOPRO_BUILD_DLL
		for(auto& repo : gRepoManager->GetRepoStatus()) {
			repoInfoGui[repo.first].progress1->setProgress(repo.second);
			repoInfoGui[repo.first].progress2->setProgress(repo.second);
		}
		gSoundManager->Tick();
		fps++;
		auto now = timer->getRealTime();
		delta_time = now - prev_time;
		prev_time = now;
		cur_time += delta_time;
		gJWrapper->ProcessEvents();
		bool resized = false;
		auto size = driver->getScreenSize();
#if EDOPRO_LINUX
		prev_window_size = std::exchange(window_size, size);
		if(prev_window_size != window_size && !last_resize && prev_window_size.Width != 0 && prev_window_size.Height != 0) {
			last_resize = true;
		} else if((prev_window_size == window_size && last_resize) || (prev_window_size.Width == 0 && prev_window_size.Height == 0)) {
			last_resize = false;
#else
		if(window_size != size) {
#endif
			resized = true;
			window_size = size;
			window_scale.X = (window_size.Width / 1024.0) / gGameConfig->dpi_scale;
			window_scale.Y = (window_size.Height / 640.0) / gGameConfig->dpi_scale;
			cardimagetextureloading = false;
			UpdateAspectRatio();
			should_refresh_hands = true;
			OnResize();
		}
#ifdef YGOPRO_BUILD_DLL
		if(coreJustLoaded) {
			if(stMessage->getText() == gDataManager->GetSysString(1430))
				HideElement(wMessage);
			RefreshUICoreVersion();
			env->setFocus(stACMessage);
			stACMessage->setText(epro::format(gDataManager->GetSysString(1431), corename).data());
			PopupElement(wACMessage, 30);
			coreJustLoaded = false;
		}
#endif //YGOPRO_BUILD_DLL
		driver->beginScene(true, true, irr::video::SColor(0, 0, 0, 0));
		gMutex.lock();
		const auto wall_delta_time = delta_time;
		delta_time=replayClock.tick(wall_delta_time,dInfo.isInDuel && dInfo.isReplay); if(dInfo.isReplay && dInfo.turn>0)delta_time=350;
		frame_counter += (float)delta_time * 60.0f/1000.0f;
		float remainder;
		frame_counter = std::modf(frame_counter, &remainder);
		delta_frames = std::round(remainder);
		for(uint32_t i = 0; i < delta_frames; i++){
			linePatternD3D = (linePatternD3D + 1) % 30;
			linePatternGL = (linePatternGL << 1) | (linePatternGL >> 15);
		}
		atkframe += 0.1f * (float)delta_time * 60.0f / 1000.0f;
		atkdy = (float)sin(atkframe);
		if(dInfo.isInDuel) {
			if(dInfo.isReplay)
				discord.UpdatePresence(DiscordWrapper::REPLAY);
			else if(dInfo.isHandTest)
				discord.UpdatePresence(DiscordWrapper::HAND_TEST);
			else if(dInfo.isSingleMode)
				discord.UpdatePresence(DiscordWrapper::PUZZLE);
			else {
				if(dInfo.isStarted)
					discord.UpdatePresence(DiscordWrapper::DUEL_STARTED);
				else
					discord.UpdatePresence(DiscordWrapper::DUEL);
			}
			if (showcardcode == 1 || showcardcode == 3)
				gSoundManager->PlayBGM(SoundManager::BGM::WIN, gGameConfig->loopMusic);
			else if (showcardcode == 2)
				gSoundManager->PlayBGM(SoundManager::BGM::LOSE, gGameConfig->loopMusic);
			else if (dInfo.lp[0] > 0 && dInfo.lp[0] <= dInfo.lp[1] / 2)
				gSoundManager->PlayBGM(SoundManager::BGM::DISADVANTAGE, gGameConfig->loopMusic);
			else if (dInfo.lp[0] > 0 && dInfo.lp[0] >= dInfo.lp[1] * 2)
				gSoundManager->PlayBGM(SoundManager::BGM::ADVANTAGE, gGameConfig->loopMusic);
			else
				gSoundManager->PlayBGM(SoundManager::BGM::DUEL, gGameConfig->loopMusic);
			EnableMaterial2D(true);
			if(current_topdown)
				DrawBackImage(imageManager.tBackGround_duel_topdown, resized);
			else
				DrawBackImage(imageManager.tBackGround, resized);
			DrawBackGround();
			DrawCards();
			DrawMisc();
			smgr->drawAll();
			driver->setMaterial(irr::video::IdentityMaterial);
			ClearZBuffer(driver);//Without this, "animations" are drawn behind everything
			EnableMaterial2D(false);
		} else if(is_building) {
			if(is_siding)
				discord.UpdatePresence(DiscordWrapper::DECK_SIDING);
			else
				discord.UpdatePresence(DiscordWrapper::DECK);
			gSoundManager->PlayBGM(SoundManager::BGM::DECK, gGameConfig->loopMusic);
			DrawBackImage(imageManager.tBackGround_deck, resized);
			EnableMaterial2D(true);
			DrawDeckBd();
			EnableMaterial2D(false);
		} else {
			if(dInfo.isInLobby)
				discord.UpdatePresence(DiscordWrapper::IN_LOBBY);
			else
				discord.UpdatePresence(DiscordWrapper::MENU);
			gSoundManager->PlayBGM(SoundManager::BGM::MENU, gGameConfig->loopMusic);
			DrawBackImage(imageManager.tBackGround_menu, resized);
		}
		if(current_topdown != gGameConfig->topdown_view || current_keep_aspect_ratio != gGameConfig->keep_aspect_ratio) {
			if(std::exchange(gGameConfig->topdown_view, current_topdown) != gGameConfig->topdown_view)
				UpdateCameraPosition();
			if(std::exchange(gGameConfig->keep_aspect_ratio, current_keep_aspect_ratio) != gGameConfig->keep_aspect_ratio) {
				UpdateAspectRatio();
				ResizePhaseButtons();
				should_refresh_hands = true;
			}
		} else if(should_refresh_hands && dInfo.isInDuel) {
			should_refresh_hands = false;
			dField.RefreshHandHitboxes();
		}
#if !EDOPRO_ANDROID
		// text width is actual size, other pixels are relative to the assumed 1024x640
		// so we recompensate for the scale factor and window resizing
		int fpsCounterWidth = fpsCounter->getTextWidth() / (dpi_scale * window_scale.X);
#else
		int fpsCounterWidth = fpsCounter->getTextWidth() / (dpi_scale * window_scale.X) + 20; // corner may be curved
#endif
		if (is_building || is_siding) {
			fpsCounter->setRelativePosition(Resize(205, CARD_IMG_HEIGHT + 1, 300, CARD_IMG_HEIGHT + 21));
		} else if (wChat->isVisible()) { // Move it above the chat box
			fpsCounter->setRelativePosition(Resize(1020 - fpsCounterWidth, 595, 1020, 615));
		} else { // bottom right of window with a little padding
			fpsCounter->setRelativePosition(Resize(1024 - fpsCounterWidth, 620, 1024, 640));
		}
		wBtnSettings->setVisible(!(is_building || is_siding || dInfo.isInDuel || open_file));
		EnableMaterial2D(true);
#if EDOPRO_WINDOWS
		UpdateStudioLiveReplay();
#endif
		DrawGUI();
		DrawSpec();
		DrawStudioIntro(delta_time);
#if EDOPRO_WINDOWS
		PollStudioReview();
		if(studioReview && !studioWorker && !dInfo.isInDuel && !dInfo.isInLobby && GetTickCount64()>=nextStudioTournamentCheck)
			StartStudioReview(StudioTournamentAuto);
		DrawStudioTimeline();
        drawSeason(*this);
		DrawStudioLiveReplay();
		DrawStudioGlossary(device.get(),env,driver,stText,lstLog);
		DrawStudioDuelGuide();
#endif
		DrawStudioIntro(delta_time,true);
		EnableMaterial2D(false);
		if(cardimagetextureloading) {
			ShowCardInfo(showingcard);
		}
		if(signalFrame > 0) {
			uint32_t movetime = std::min(delta_time, signalFrame);
			signalFrame -= movetime;
			if(!signalFrame)
				frameSignal.Set();
		}
		if(waitFrame >= 0.0f) {
			waitFrame += (float)delta_time * 60.0f / 1000.0f;
			if((int)std::round(waitFrame) % 90 == 0) {
				stHintMsg->setText(gDataManager->GetSysString(1390).data());
			} else if((int)std::round(waitFrame) % 90 == 30) {
				stHintMsg->setText(gDataManager->GetSysString(1391).data());
			} else if((int)std::round(waitFrame) % 90 == 60) {
				stHintMsg->setText(gDataManager->GetSysString(1392).data());
			}
		}
		driver->endScene();
		delta_time=wall_delta_time;
		gMutex.unlock();
		if(closeDuelWindow)
			CloseDuelWindow();
        // A local host's old room is closed by the normal duel teardown.
        // Recreate it only after both connections have released the old port.
        if(auto returnRoom=studioRoomReturn.request()) {
            const auto now=device->getTimer()->getRealTime();
            if(now>returnRoom->deadline) {
                studioRoomReturn.cancel();
                if(wLanWindow->isVisible())
                    PopupMessage(L"暫時無法重建原本房間，原本的房間設定仍保留。");
            } else if(now>=returnRoom->earliest && !dInfo.isInLobby && !dInfo.isInDuel &&
                      !DuelClient::IsConnected() && wLanWindow->isVisible() && !wCreateHost->isVisible()) {
                if(NetServer::StartServer(returnRoom->room.port)) {
                    const auto localAddress=0x100007Fu;
                    if(!returnRoom->deck.empty()) gGameConfig->lastdeck=returnRoom->deck;
                    studioRoomReturn.prepare(*returnRoom);
                    DuelClient::is_local_host=true;
                    if(DuelClient::StartClient({&localAddress,epro::Address::INET},returnRoom->room.port)) {
                        studioRoomReturn.started();
                    } else {
                        NetServer::StopServer();
                        studioRoomReturn.abandonConnection();
                        studioRoomReturn.postpone(now);
                    }
                } else studioRoomReturn.postpone(now);
            }
        }
		if (DuelClient::try_needed) {
			DuelClient::try_needed = false;
			DuelClient::StartClient(DuelClient::temp_ip, DuelClient::temp_port, dInfo.secret.game_id, false);
		}
		{
			std::lock_guard<epro::mutex> lk(popupCheck);
			if(queued_msg.size()) {
				env->addMessageBox(queued_caption.data(), queued_msg.data());
				queued_msg.clear();
				queued_caption.clear();
			}
		}
		{
			std::lock_guard<epro::mutex> lk(progressStatusLock);
			if(progressStatus.newFile) {
				updateProgressText->setText(progressStatus.progressText.data());
				updateProgressTop->setVisible(!progressStatus.subProgressText.empty());
				updateSubprogressText->setText(progressStatus.subProgressText.data());
			}
			updateProgressTop->setProgress(progressStatus.progressTop);
			updateProgressBottom->setProgress(progressStatus.progressBottom);
		}
		discord.Check();
		if(discord.IsConnected() && !was_connected) {
			was_connected = true;
			env->setFocus(stACMessage);
			stACMessage->setText(gDataManager->GetSysString(1437).data());
			PopupElement(wACMessage, 30);
		} else if(!discord.IsConnected() && was_connected) {
			was_connected = false;
			env->setFocus(stACMessage);
			stACMessage->setText(gDataManager->GetSysString(1438).data());
			PopupElement(wACMessage, 30);
		}
		if(!wQuery->isVisible()) {
			if(!update_prompted && gClientUpdater->HasUpdate() && !(dInfo.isInDuel || dInfo.isInLobby || is_siding
				|| wRoomListPlaceholder->isVisible() || wLanWindow->isVisible()
				|| wCreateHost->isVisible() || wHostPrepare->isVisible())) {
				std::lock_guard<epro::mutex> lock(gMutex);
				menuHandler.prev_operation = ACTION_UPDATE_PROMPT;
				stQMessage->setText(epro::format(L"{}\n{}", gDataManager->GetSysString(1460), gDataManager->GetSysString(1461)).data());
				SetCentered(wQuery);
				PopupElement(wQuery);
				update_prompted = true;
			} else if (show_changelog) {
				std::lock_guard<epro::mutex> lock(gMutex);
				menuHandler.prev_operation = ACTION_SHOW_CHANGELOG;
				stQMessage->setText(gDataManager->GetSysString(1451).data());
				SetCentered(wQuery);
				PopupElement(wQuery);
				show_changelog = false;
			}
			else if(needs_to_acknowledge_discord_host) {
				std::lock_guard<epro::mutex> lock(gMutex);
				menuHandler.prev_operation = ACTION_ACKNOWLEDGE_HOST;
				stQMessage->setText(epro::format(gDataManager->GetSysString(1468), dInfo.secret.host.address, dInfo.secret.host.port).data());
				SetCentered(wQuery);
				PopupElement(wQuery);
				needs_to_acknowledge_discord_host = false;
			}
#if EDOPRO_LINUX && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
			else if(gGameConfig->useWayland == 2) {
				std::lock_guard<epro::mutex> lock(gMutex);
				menuHandler.prev_operation = ACTION_TRY_WAYLAND;
				stQMessage->setText(L"Do you want to try the new native wayland backend?\nIf you're having issues after enabling it manually change the useWayland option in your system.conf file.");
				SetCentered(wQuery);
				PopupElement(wQuery);
				show_changelog = false;
			}
#endif
		}
#if EDOPRO_MACOS && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
		if(!wMessage->isVisible() && gGameConfig->useIntegratedGpu == 2) {
			std::lock_guard<epro::mutex> lock(gMutex);
			gGameConfig->useIntegratedGpu = 1;
			SaveConfig();
			stMessage->setText(L"The game is using the integrated gpu, if you want it to use the dedicated one change it from the settings.");
			PopupElement(wMessage);
		}
#endif
		if(!update_checked && gClientUpdater->UpdateDownloaded()) {
			if(gClientUpdater->UpdateFailed()) {
				update_checked = true;
				HideElement(updateWindow);
				stMessage->setText(gDataManager->GetSysString(1467).data());
				PopupElement(wMessage);
			} else {
				update_checked = true;
				gClientUpdater->StartUnzipper(Game::UpdateUnzipBar, mainGame);
			}
		}
		auto wait_frame_ms = [] {
#if EDOPRO_WINDOWS
			if(!gGameConfig->vsync && gGameConfig->maxFPS > 60) {
				static thread_local FrameWaitTimer wait_timer;
				if(wait_timer.WaitOneMillisecond())
					return;
			}
#endif
			epro::this_thread::sleep_for(std::chrono::milliseconds(1));
		};
#if EDOPRO_MACOS
		// Vsync is a lost cause on MacOS, emulate it by hadrcoding to 60 fps
		int fpsLimit = gGameConfig->vsync ? 60 / gGameConfig->vsync : gGameConfig->maxFPS;
		if(fpsLimit > 0) {
#else
		int fpsLimit = gGameConfig->maxFPS;
		if(gGameConfig->maxFPS > 0 && !gGameConfig->vsync) {
#endif
			int64_t delta = std::round(fps * (1000.0f / fpsLimit) - cur_time);
			if(delta > 0) {
				int64_t t = timer->getRealTime();
				while((timer->getRealTime() - t) < delta) {
					wait_frame_ms();
				}
			}
		}
		while(cur_time >= 1000) {
			fpsCounter->setText(epro::format(gDataManager->GetSysString(1444), fps).data());
			fps = 0;
			cur_time -= 1000;
			if(dInfo.time_player == 0 || dInfo.time_player == 1)
				if(dInfo.time_left[dInfo.time_player])
					dInfo.time_left[dInfo.time_player]--;
		}
		if(gGameConfig->maxFPS != -1)
			wait_frame_ms();
	}
	discord.UpdatePresence(DiscordWrapper::TERMINATE);
	{
		std::lock_guard<epro::mutex> lk(gMutex);
		replaySignal.SetNoWait(true);
		actionSignal.SetNoWait(true);
		closeDoneSignal.SetNoWait(true);
		frameSignal.SetNoWait(true);
	}
	DuelClient::StopClient(true);
	//This is set again as waitable in the above call
	frameSignal.SetNoWait(true);
	SingleMode::StopPlay(true);
	ReplayMode::StopReplay(true);
	ClearTextures();
	SaveConfig();
#ifdef YGOPRO_BUILD_DLL
	UnloadCore(ocgcore);
#endif //YGOPRO_BUILD_DLL
	//device->drop();
	return restart;
}
bool Game::ApplySkin(const epro::path_string& skinname, bool reload, bool firstrun) {
	static epro::path_string prev_skin = EPRO_TEXT("");
	bool applied = true;
	auto reapply_colors = [&] () {
		wCardImg->setBackgroundColor(skin::CARDINFO_IMAGE_BACKGROUND_VAL);
		stInfo->setOverrideColor(skin::CARDINFO_TYPES_COLOR_VAL);
		stDataInfo->setOverrideColor(skin::CARDINFO_STATS_COLOR_VAL);
		stSetName->setOverrideColor(skin::CARDINFO_ARCHETYPE_TEXT_COLOR_VAL);
		stPasscodeScope->setOverrideColor(skin::CARDINFO_PASSCODE_SCOPE_TEXT_COLOR_VAL);
		stACMessage->setBackgroundColor(skin::DUELFIELD_ANNOUNCE_TEXT_BACKGROUND_COLOR_VAL);
		auto tmp_color = skin::DUELFIELD_ANNOUNCE_TEXT_COLOR_VAL;
		if(tmp_color != 0) {
			stACMessage->setOverrideColor(tmp_color);
		} else {
			stACMessage->enableOverrideColor(false);
		}
		stHintMsg->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
		tmp_color = skin::DUELFIELD_TOOLTIP_TEXT_COLOR_VAL;
		if(tmp_color != 0) {
			stHintMsg->setOverrideColor(tmp_color);
		} else {
			stHintMsg->enableOverrideColor(false);
		}
		stTip->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
		tmp_color = skin::DUELFIELD_TOOLTIP_TEXT_COLOR_VAL;
		if(tmp_color != 0)
			stTip->setOverrideColor(tmp_color);
		stCardListTip->setBackgroundColor(skin::DUELFIELD_TOOLTIP_TEXT_BACKGROUND_COLOR_VAL);
		if(tmp_color != 0)
			stCardListTip->setOverrideColor(tmp_color);
		stCardListTip->setTextAlignment(irr::gui::EGUIA_CENTER, irr::gui::EGUIA_CENTER);
		auto roomlistcolor = skin::ROOMLIST_TEXTS_COLOR_VAL;
		stVersus->setOverrideColor(roomlistcolor);
		stBestof->setOverrideColor(roomlistcolor);
		ebRoomNameText->setOverrideColor(roomlistcolor);
		((irr::gui::CGUICustomCheckBox*)chkShowPassword)->setColor(roomlistcolor);
		((irr::gui::CGUICustomCheckBox*)chkShowActiveRooms)->setColor(roomlistcolor);
		fpsCounter->setOverrideColor(skin::FPS_TEXT_COLOR_VAL);
		for(auto& repo : repoInfoGui) {
			repo.second.progress1->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
			repo.second.progress2->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
		}
		updateProgressTop->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
		updateProgressBottom->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
		btnPSAD->setImage(imageManager.tCover[0]);
		btnPSDD->setImage(imageManager.tCover[0]);
		btnSettings->setImage(imageManager.tSettings);
		btnHand[0]->setImage(imageManager.tHand[0]);
		btnHand[1]->setImage(imageManager.tHand[1]);
		btnHand[2]->setImage(imageManager.tHand[2]);
	};
	if(!skinSystem || ((skinname == prev_skin || (reload && prev_skin == EPRO_TEXT(""))) && !firstrun))
		return false;
	if(!reload)
		prev_skin = skinname;
	if(prev_skin == NoSkinLabel()) {
		auto skin = env->createSkin(irr::gui::EGST_WINDOWS_METALLIC);
		env->setSkin(skin);
		skin->drop();
		skin::ResetDefaults();
		imageManager.ResetTextures();
	} else {
		if(skinSystem->applySkin(prev_skin.data())) {
#define CLR(val1,val2,val3,val4) irr::video::SColor(val1,val2,val3,val4)
#define DECLR(what,val) skin::what##_VAL = skinSystem->getCustomColor(skin::what,val);
#include "custom_skin_enum.inl"
#undef DECLR
#undef CLR
			imageManager.ChangeTextures(epro::format(EPRO_TEXT("./skin/{}/textures/"), prev_skin));
		} else {
			if(firstrun)
				return false;
			applied = false;
			auto skin = env->createSkin(irr::gui::EGST_WINDOWS_METALLIC);
			env->setSkin(skin);
			skin->drop();
			skin::ResetDefaults();
			imageManager.ResetTextures();
		}
	}
	auto skin = env->getSkin();
	skin->setFont(guiFont);
#define SKIN_SCALE(elem)skin->setSize(elem, Scale(skin->getSize(elem)));
	skin->setSize(irr::gui::EGDS_SCROLLBAR_SIZE, Scale(20));
	SKIN_SCALE(irr::gui::EGDS_MENU_HEIGHT)
	SKIN_SCALE(irr::gui::EGDS_WINDOW_BUTTON_WIDTH)
	SKIN_SCALE(irr::gui::EGDS_CHECK_BOX_WIDTH)
	SKIN_SCALE(irr::gui::EGDS_BUTTON_WIDTH)
	SKIN_SCALE(irr::gui::EGDS_BUTTON_HEIGHT)
	SKIN_SCALE(irr::gui::EGDS_TITLEBARTEXT_DISTANCE_X)
	SKIN_SCALE(irr::gui::EGDS_TITLEBARTEXT_DISTANCE_Y)
	SKIN_SCALE(irr::gui::EGDS_TEXT_DISTANCE_X)
	SKIN_SCALE(irr::gui::EGDS_TEXT_DISTANCE_Y)
	SKIN_SCALE(irr::gui::EGDS_MESSAGE_BOX_GAP_SPACE)
#undef SKIN_SCALE
	if(wInfos) {
		wInfos->setTabHeight(skin->getSize(irr::gui::EGDS_BUTTON_HEIGHT) + Scale(2));
		wInfos->setTabVerticalAlignment(irr::gui::EGUIA_UPPERLEFT);
	}
	if(prev_skin == NoSkinLabel()){
		for (int i = 0; i < irr::gui::EGDC_COUNT; ++i) {
			irr::video::SColor col = skin->getColor((irr::gui::EGUI_DEFAULT_COLOR)i);
			col.setAlpha(224);
			skin->setColor((irr::gui::EGUI_DEFAULT_COLOR)i, col);
		}
	}
	skin->setColor(irr::gui::EGDC_TOOLTIP,irr::video::SColor(0xffffffff));
	skin->setColor(irr::gui::EGDC_TOOLTIP_BACKGROUND,irr::video::SColor(0xff181523));
	if(!firstrun)
		reapply_colors();
	if(wAbout)
		wAbout->setRelativePosition(irr::core::recti(0, 0, std::min(Scale(450), stAbout->getTextWidth() + Scale(20)), std::min(stAbout->getTextHeight() + Scale(40), Scale(700))));
	if(dpi_scale > 1.5f) {
		auto* sprite_texture = imageManager.GetCheckboxScaledTexture(dpi_scale);
		if(sprite_texture) {
			auto* sprites = skin->getSpriteBank();
			auto sprite_id = sprites->addTextureAsSprite(sprite_texture);
			if(sprite_id != -1)
				skin->setIcon(irr::gui::EGDI_CHECK_BOX_CHECKED, sprite_id);
		}
	}
	return applied;
}
void Game::RefreshDeck(irr::gui::IGUIComboBox* cbDeck) {
	cbDeck->clear();
	for(auto& file : Utils::FindFiles(EPRO_TEXT("./deck/"), { EPRO_TEXT("ydk") })) {
		file.erase(file.size() - 4);
		cbDeck->addItem(Utils::ToUnicodeIfNeeded(file).data());
	}
	for(irr::u32 i = 0; i < cbDeck->getItemCount(); ++i) {
		if(gGameConfig->lastdeck == cbDeck->getItem(i)) {
			cbDeck->setSelected(static_cast<irr::s32>(i));
			break;
		}
	}
}
// Recognize only the normal dated OCG/TCG lists, not AE-only, Rush, Speed,
// prereleases or custom lists. Choose the newest installed list per region.
static int CompetitionRegion(std::wstring_view name) {
	if(name.size() != 11 || name[4] != L'.' || name[7] != L' ') return -1;
	for(const auto i : {0,1,2,3,5,6})
		if(name[i] < L'0' || name[i] > L'9') return -1;
	const auto month = (name[5] - L'0') * 10 + (name[6] - L'0');
	if(month < 1 || month > 12) return -1;
	return name.substr(8) == L"OCG" ? 0 : name.substr(8) == L"TCG" ? 1 : -1;
}
LFList* Game::SelectedCompetitionDeckList() const {
	const auto index = cbDBLFList->getSelected();
	if(index >= 0) {
		const auto id = cbDBLFList->getItemData(index);
		for(auto& list : gdeckManager->_lfList)
			if(list.hash == id) return &list;
	}
	return &gdeckManager->_lfList.back();
}
bool Game::ApplyCompetitionHostPreset() {
	const auto index = cbHostLFList->getSelected();
	const auto* list = index < 0 ? nullptr : gdeckManager->GetLFList(cbHostLFList->getItemData(index));
	const auto region = list ? CompetitionRegion(list->listName) : -1;
	if(region < 0) return false;
	const bool tcg = region == 1;
	cbRule->setSelected(region);
	cbDuelRule->setSelected(4);
	duel_param = DUEL_MODE_MR5 | (tcg ? DUEL_TCG_SEGOC_NONPUBLIC : 0);
	forbiddentypes = 0;
	extra_rules = 0;
	for(auto* limit : chkTypeLimit) limit->setChecked(false);
	for(auto* rule : chkRules) rule->setChecked(false);
	chkTcgRulings->setChecked(tcg);
	chkNoShuffleDeck->setChecked(false);
	chkNoCheckDeckContent->setChecked(false);
	chkNoCheckDeckSize->setChecked(false);
	btnRelayMode->setPressed(false);
	ebTeam1->setText(L"1");
	ebTeam2->setText(L"1");
	ebBestOf->setText(L"3");
	ebStartLP->setText(L"8000");
	ebStartHand->setText(L"5");
	ebDrawCount->setText(L"1");
	ebMainMin->setText(L"40");
	ebMainMax->setText(L"60");
	ebExtraMin->setText(L"0");
	ebExtraMax->setText(L"15");
	ebSideMin->setText(L"0");
	ebSideMax->setText(L"15");
	gGameConfig->lastlflist = list->hash;
	return true;
}
void Game::RefreshLFLists() {
	auto selected_id = [](irr::gui::IGUIComboBox* cb, uint32_t fallback) {
		const auto i = cb->getSelected();
		return i < 0 ? fallback : cb->getItemData(i);
	};
	const auto oldHost = selected_id(cbHostLFList, gGameConfig->lastlflist);
	const auto oldDeck = selected_id(cbDBLFList, gGameConfig->lastlflist);
	const LFList* standard[2]{};
	auto prevFilter = std::max(0, cbFilterBanlist->getSelected());
	cbFilterBanlist->clear();
	cbFilterBanlist->addItem(epro::format(L"[{}]", gDataManager->GetSysString(1226)).data());
	for (const auto& list : gdeckManager->_lfList) {
		cbFilterBanlist->addItem(list.listName.data(), list.hash);
		const auto region = CompetitionRegion(list.listName);
		if(region >= 0 && list.hash && !list.whitelist && !list.content.empty()
		   && (!standard[region] || list.listName > standard[region]->listName))
			standard[region] = &list;
	}
	cbHostLFList->clear();
	cbDBLFList->clear();
	for(const auto* list : standard) {
		if(!list) continue;
		const auto region = CompetitionRegion(list->listName);
		const auto label = epro::format(L"{} \u6bd4\u8cfd\uff08{}\uff09",region == 0 ? L"OCG" : L"TCG",list->listName.substr(0,7));
		const auto h = cbHostLFList->addItem(label.c_str(), list->hash);
		const auto d = cbDBLFList->addItem(list->listName.c_str(), list->hash);
		if(oldHost == list->hash) cbHostLFList->setSelected(h);
		if(oldDeck == list->hash) cbDBLFList->setSelected(d);
	}
	if(cbHostLFList->getSelected() < 0 && cbHostLFList->getItemCount()) cbHostLFList->setSelected(0);
	if(cbDBLFList->getSelected() < 0 && cbDBLFList->getItemCount()) cbDBLFList->setSelected(0);
	deckBuilder.filterList = SelectedCompetitionDeckList();
	cbFilterBanlist->setSelected(prevFilter);
	ApplyCompetitionHostPreset();
}
void Game::RefreshAiDecks() {
	gBot.bots.clear();
	gBot.genericEngine = nullptr;
	FileStream windbots{ EPRO_TEXT("./WindBot/bots.json"), FileStream::in };
	if (windbots.good()) {
		nlohmann::json j;
		try {
			windbots >> j;
		}
		catch(const std::exception& e) {
			ErrorLog("Failed to load WindBot Ignite config json: {}", e.what());
		}
		if(j.is_array()) {
#if EDOPRO_WINDOWS
            if(filesystem->existFile(EPRO_TEXT("./WindBot/Runtime2026/WindBot.exe"))) {
                FileStream presets{ EPRO_TEXT("./WindBot/bots-dedicated.json"), FileStream::in };
                if(presets.good()) {
                    try {
                        nlohmann::json extra;
                        presets >> extra;
                        if(extra.is_array()) {
                            for(const auto& bot : j) extra.push_back(bot);
                            j=std::move(extra);
                        }
                    } catch(const std::exception& e) { ErrorLog("Dedicated bot registry: {}", e.what()); }
                }
            }
#endif
#if EDOPRO_LINUX || EDOPRO_MACOS
			{
				auto it = gGameConfig->user_configs.find("posixPathExtension");
				if(it != gGameConfig->user_configs.end() && it->is_string()) {
					WindBot::executablePath = it->get<epro::path_string>();
				} else if((it = gGameConfig->configs.find("posixPathExtension")) != gGameConfig->configs.end()
						  && it->is_string()) {
					WindBot::executablePath = it->get<epro::path_string>();
				}
			}
#endif
			FileStream mine{EPRO_TEXT("./WindBot/trained.json"),FileStream::in};
            if(mine.good()){
                try{nlohmann::json m;mine>>m;
                    if(m.is_array())for(auto& v:m){
                        auto key=v.at("key").get<std::string>();
                        if(key.size()!=16 || key.find_first_not_of("0123456789abcdef")!=std::string::npos)continue;
                        WindBot u;u.deck=L"Lucky";u.difficulty=3;u.masterRules.insert(5);
                        u.name=L"自訓｜"+BufferIO::DecodeUTF8(v.at("label").get<std::string>());
                        if(u.name.find_first_of(L"\"\r\n\\")!=std::wstring::npos)continue;
                        auto p=Utils::ToPathString(L"./WindBot/Learned/"+BufferIO::DecodeUTF8(key)+L".ydk");
                        if(!filesystem->existFile(p.c_str()))continue;
                        u.deckfile=Utils::ToUnicodeIfNeeded(Utils::GetAbsolutePath(p));
                        gBot.bots.push_back(std::move(u));
                    }
                }catch(...){ErrorLog("Invalid training index");}
            }
            WindBot generic_engine_bot;
			for(auto& obj : j) {
				try {
					WindBot bot;
					bot.name = BufferIO::DecodeUTF8(obj.at("name").get_ref<std::string&>());
					bot.deck = BufferIO::DecodeUTF8(obj.at("deck").get_ref<std::string&>());
					bot.deckfile = epro::format(L"AI_{}", bot.deck);
					bot.difficulty = obj.at("difficulty").get<int>();
					for(auto& masterRule : obj.at("masterRules")) {
						if(masterRule.is_number()) {
							bot.masterRules.insert(masterRule.get<int>());
						}
					}
					bool is_generic_engine = bot.deck == L"Lucky";
                    if(is_generic_engine && filesystem->existFile(EPRO_TEXT("./WindBot/Executors/StudioLuckyExecutor.dll")))
                        bot.deck = L"StudioLucky";
					if(is_generic_engine)
						generic_engine_bot = bot;
					else
						gBot.bots.push_back(std::move(bot));
				}
				catch(const std::exception& e) {
					ErrorLog("Failed to parse WindBot Ignite config json entry: {}", e.what());
				}
			}
			if(generic_engine_bot.deck.size()) {
				gBot.bots.push_back(std::move(generic_engine_bot));
				gBot.genericEngine = &gBot.bots.back();
			}
		}
	} else {
		ErrorLog("Failed to open WindBot Ignite config json!");
	}
}
void Game::RefreshReplay() {
	lstReplayList->resetPath();
}
void Game::RefreshSingleplay() {
	lstSinglePlayList->resetPath();
}
template<typename T>
inline void TrySaveInt(T& dest, const irr::gui::IGUIElement* src) {
	try {
		dest = static_cast<T>(std::stoul(src->getText()));
	}
	catch (...) {}
}
void Game::SaveConfig() {
	gGameConfig->nickname = ebNickName->getText();
	gGameConfig->lastallowedcards = cbRule->getSelected();
	gGameConfig->lastDuelParam = duel_param;
	gGameConfig->lastExtraRules = extra_rules;
	gGameConfig->lastDuelForbidden = forbiddentypes;
	TrySaveInt(gGameConfig->timeLimit, ebTimeLimit);
	TrySaveInt(gGameConfig->team1count, ebTeam1);
	TrySaveInt(gGameConfig->team2count, ebTeam2);
	TrySaveInt(gGameConfig->bestOf, ebBestOf);
	TrySaveInt(gGameConfig->startLP, ebStartLP);
	TrySaveInt(gGameConfig->startHand, ebStartHand);
	TrySaveInt(gGameConfig->drawCount, ebDrawCount);
	TrySaveInt(gGameConfig->minMainDeckSize, ebMainMin);
	TrySaveInt(gGameConfig->maxMainDeckSize, ebMainMax);
	TrySaveInt(gGameConfig->minExtraDeckSize, ebExtraMin);
	TrySaveInt(gGameConfig->maxExtraDeckSize, ebExtraMax);
	TrySaveInt(gGameConfig->minSideDeckSize, ebSideMin);
	TrySaveInt(gGameConfig->maxSideDeckSize, ebSideMax);
	TrySaveInt(gGameConfig->antialias, gSettings.ebAntiAlias);
	gGameConfig->showConsole = gSettings.chkShowConsole->isChecked();
	gGameConfig->relayDuel = btnRelayMode->isPressed();
	gGameConfig->noCheckDeckContent = chkNoCheckDeckContent->isChecked();
	gGameConfig->noCheckDeckSize = chkNoCheckDeckSize->isChecked();
	gGameConfig->noShuffleDeck = chkNoShuffleDeck->isChecked();
	gGameConfig->botThrowRock = gBot.chkThrowRock->isChecked();
	gGameConfig->botMute = gBot.chkMute->isChecked();
	auto lastServerIndex = serverChoice->getSelected();
	if(lastServerIndex >= 0)
		gGameConfig->lastServer = serverChoice->getItem(lastServerIndex);
	gGameConfig->chkMAutoPos = gSettings.chkMAutoPos->isChecked();
	gGameConfig->chkSTAutoPos = gSettings.chkSTAutoPos->isChecked();
	gGameConfig->chkRandomPos = gSettings.chkRandomPos->isChecked();
	gGameConfig->chkAutoChain = gSettings.chkAutoChainOrder->isChecked();
	gGameConfig->chkWaitChain = gSettings.chkNoChainDelay->isChecked();
	gGameConfig->chkAutoRPS = gSettings.chkAutoRPS->isChecked();
	gGameConfig->chkIgnore1 = gSettings.chkIgnoreOpponents->isChecked();
	gGameConfig->chkIgnore2 = gSettings.chkIgnoreSpectators->isChecked();
	gGameConfig->chkHideHintButton = gSettings.chkHideChainButtons->isChecked();
	gGameConfig->chkAnime = chkAnime->isChecked();
#ifdef UPDATE_URL
	gGameConfig->noClientUpdates = gSettings.chkUpdates->isChecked();
#endif
	TrySaveInt(gGameConfig->maxImagesPerFrame, gSettings.ebMaxImagesPerFrame);
	TrySaveInt(gGameConfig->imageLoadThreads, gSettings.ebImageLoadThreads);
	TrySaveInt(gGameConfig->imageDownloadThreads, gSettings.ebImageDownloadThreads);
#if EDOPRO_MACOS && (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9)
	gGameConfig->useIntegratedGpu = gSettings.chkIntegratedGPU->isChecked();
#endif
	gGameConfig->driver_type = static_cast<irr::video::E_DRIVER_TYPE>(gSettings.cbVideoDriver->getItemData(gSettings.cbVideoDriver->getSelected()));
	if constexpr(SoundManager::HasMultipleBackends()) {
		gGameConfig->sound_backend = static_cast<SoundManager::BACKEND>(gSettings.cbAudioBackend->getItemData(gSettings.cbAudioBackend->getSelected()));
	}
#if EDOPRO_ANDROID
	if(gGameConfig->Save(epro::format("{}/system.conf", porting::internal_storage))) {
		Utils::FileCopy(epro::format("{}/system.conf", porting::internal_storage), EPRO_TEXT("./config/system.conf"));
		return;
	}
#endif
	gGameConfig->Save(EPRO_TEXT("./config/system.conf"));
}
Game::RepoGui* Game::AddGithubRepositoryStatusWindow(const GitRepo* repo) {
	std::wstring name = BufferIO::DecodeUTF8(repo->repo_name);
	auto a = env->addWindow(Scale(0, 0, 470, 55), false, L"", mRepositoriesInfo);
	a->getCloseButton()->setVisible(false);
	a->setDraggable(false);
	a->setDrawTitlebar(false);
	a->setDrawBackground(false);
	env->addStaticText(name.data(), Scale(5, 5, 90 + 295, 20 + 5), false, false, a);
	auto& grepo = repoInfoGui[repo->repo_path];
	grepo.progress1 = new IProgressBar(env, Scale(5, 20 + 15, 170 + 295, 20 + 30), -1, a);
	grepo.progress1->addBorder(1);
	grepo.progress1->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
	grepo.progress1->drop();
	((irr::gui::CGUICustomContextMenu*)mRepositoriesInfo)->addItem(a, -1);
	grepo.history_button1 = env->addButton(Scale(90 + 295, 0, 170 + 295, 20 + 5), a, BUTTON_REPO_CHANGELOG, gDataManager->GetSysString(1443).data());
	defaultStrings.emplace_back(grepo.history_button1, 1443);
	grepo.history_button1->setEnabled(repo->ready);

	auto b = env->addWindow(Scale(0, 0, 10000, 55), false, L"", tabRepositories);
	b->getCloseButton()->setVisible(false);
	b->setDraggable(false);
	b->setDrawTitlebar(false);
	b->setDrawBackground(false);
	env->addStaticText(name.data(), Scale(5, 5, 300, 20 + 5), false, false, b);
	grepo.progress2 = new IProgressBar(env, Scale(5, 20 + 15, 300 - 5, 20 + 30), -1, b);
	grepo.progress2->addBorder(1);
	grepo.progress2->setColors(skin::PROGRESSBAR_FILL_COLOR_VAL, skin::PROGRESSBAR_EMPTY_COLOR_VAL);
	grepo.progress2->drop();
	((irr::gui::CGUICustomContextMenu*)mTabRepositories)->addItem(b, -1);
	grepo.history_button2 = env->addButton(Scale(200, 5, 300 - 5, 20 + 10), b, BUTTON_REPO_CHANGELOG, gDataManager->GetSysString(1443).data());
	defaultStrings.emplace_back(grepo.history_button2, 1443);
	grepo.history_button2->setEnabled(repo->ready);
	return &grepo;
}
void Game::LoadGithubRepositories() {
	bool update_ready = true;
	for(const auto& repo : gRepoManager->GetAllRepos()) {
		auto grepo = AddGithubRepositoryStatusWindow(repo);
		if(repo->ready && update_ready) {
			UpdateRepoInfo(repo, grepo);
			if(repo->is_language) {
				auto lang = Utils::ToPathString(repo->language);
				const auto find_pred = [&lang](const locale_entry_t& locale) {
					return locale.first == lang;
				};
				const auto it = std::find_if(locales.begin(), locales.end(), find_pred);
				if(it != locales.end())
					it->second.push_back(Utils::ToPathString(repo->data_path));
			}
		} else {
			update_ready = false;
		}
	}
	if(gRepoManager->IsReadOnly())
		ParseGithubRepositories(gRepoManager->GetReadyRepos());
}
void Game::ParseGithubRepositories(const std::vector<const GitRepo*>& repos) {
	if(repos.empty())
		return;
	bool refresh_db = false;
	for(auto& repo : repos) {
		auto grepo = &repoInfoGui[repo->repo_path];
		UpdateRepoInfo(repo, grepo);
		auto data_path = Utils::ToPathString(repo->data_path);
		auto files = Utils::FindFiles(data_path, { EPRO_TEXT("cdb") }, 0);
		if(!repo->is_language) {
			for(auto& file : files) {
				const auto db_path = data_path + file;
				if(gDataManager->LoadDB(db_path)) {
					WindBot::AddDatabase(db_path);
					refresh_db = true;
				}
			}
			gDataManager->LoadStrings(data_path + EPRO_TEXT("strings.conf"));
			refresh_db = gDataManager->LoadIdsMapping(data_path + EPRO_TEXT("mappings.json")) || refresh_db;
		} else {
			if(Utils::ToUTF8IfNeeded(gGameConfig->locale) == repo->language) {
				for(auto& file : files)
					refresh_db = gDataManager->LoadLocaleDB(data_path + file) || refresh_db;
				gDataManager->LoadLocaleStrings(data_path + EPRO_TEXT("strings.conf"));
			}
			auto langpath = Utils::ToPathString(repo->language);
			auto lang = Utils::ToUpperNoAccents(langpath);
			auto it = std::find_if(locales.begin(), locales.end(),
								   [&lang](const auto& locale) {
									   return Utils::ToUpperNoAccents(locale.first) == lang;
								   });
			if(it != locales.end()) {
				it->second.push_back(std::move(data_path));
			} else {
				Utils::MakeDirectory(EPRO_TEXT("./config/languages/") + langpath);
				locales.emplace_back(std::move(langpath), std::vector<epro::path_string>{ std::move(data_path) });
				gSettings.cbCurrentLocale->addItem(BufferIO::DecodeUTF8(repo->language).data());
			}
		}
	}
	if(refresh_db && is_building) {
		if(!is_siding)
			deckBuilder.RefreshCurrentDeck();
		if(deckBuilder.results.size())
			deckBuilder.StartFilter(true);
	}
	if(gRepoManager->GetUpdatingReposNumber() == 0) {
		gdeckManager->StopDummyLoading();
		ReloadElementsStrings();
	}
}
void Game::UpdateRepoInfo(const GitRepo* repo, RepoGui* grepo) {
	if(repo->history.error.size()) {
		ErrorLog("The repo {} couldn't be cloned", repo->url);
		ErrorLog("Error: {}", repo->history.error);
		grepo->history_button1->setText(gDataManager->GetSysString(1434).data());
		defaultStrings.emplace_back(grepo->history_button1, 1434);
		grepo->history_button1->setEnabled(true);
		grepo->history_button2->setText(gDataManager->GetSysString(1434).data());
		defaultStrings.emplace_back(grepo->history_button2, 1434);
		grepo->history_button2->setEnabled(true);
		auto error_string = repo->not_git_repo ? epro::format(gDataManager->GetSysString(1452), BufferIO::DecodeUTF8(repo->repo_path)) :
															  epro::format(gDataManager->GetSysString(1435), BufferIO::DecodeUTF8(repo->url));
		grepo->commit_history_full = epro::format(L"{}\n{}",
												  error_string,
												  epro::format(gDataManager->GetSysString(1436), BufferIO::DecodeUTF8(repo->history.error))
		);
		grepo->commit_history_partial = grepo->commit_history_full;
		return;
	}
	auto get_text = [](const std::vector<std::string>& history) {
		std::string text;
		std::for_each(history.begin(), history.end(), [&text](const std::string& n) { if(n.size()) { text.append(n).append(2, '\n'); }});
		if(text.size())
			text.erase(text.size() - 2, 2);
		return BufferIO::DecodeUTF8(text);
	};
	grepo->commit_history_full = get_text(repo->history.full_history);
	if(repo->history.partial_history.size()) {
		if(repo->history.partial_history.front() == repo->history.full_history.front() && repo->history.partial_history.back() == repo->history.full_history.back()) {
			grepo->commit_history_partial = grepo->commit_history_full;
		} else {
			grepo->commit_history_partial = get_text(repo->history.partial_history);
		}
	} else {
		if(repo->history.warning.size()) {
			grepo->history_button1->setText(gDataManager->GetSysString(1448).data());
			defaultStrings.emplace_back(grepo->history_button1, 1448);
			grepo->history_button2->setText(gDataManager->GetSysString(1448).data());
			defaultStrings.emplace_back(grepo->history_button2, 1448);
			grepo->commit_history_partial = epro::format(L"{}\n{}\n\n{}",
				gDataManager->GetSysString(1449),
				gDataManager->GetSysString(1450),
				BufferIO::DecodeUTF8(repo->history.warning));
		} else {
			grepo->commit_history_partial.assign(gDataManager->GetSysString(1446).data(), gDataManager->GetSysString(1446).size());
		}
	}
	grepo->history_button1->setEnabled(true);
	grepo->history_button2->setEnabled(true);
	if(!repo->is_language) {
		script_dirs.insert(script_dirs.begin(), Utils::ToPathString(repo->script_path));
		auto init_script = epro::format(EPRO_TEXT("{}{}"), script_dirs.front(), EPRO_TEXT("init.lua"));
		if(Utils::FileExists(init_script))
			init_scripts.push_back(std::move(init_script));
		auto script_subdirs = Utils::FindSubfolders(Utils::ToPathString(repo->script_path), 2);
		script_dirs.insert(script_dirs.begin(), std::make_move_iterator(script_subdirs.begin()), std::make_move_iterator(script_subdirs.end()));
		pic_dirs.insert(pic_dirs.begin(), Utils::ToPathString(repo->pics_path));
		if(repo->has_core)
			cores_to_load.insert(cores_to_load.begin(), Utils::ToPathString(repo->core_path));
		auto data_path = Utils::ToPathString(repo->data_path);
		auto lflist_path = Utils::ToPathString(repo->lflist_path);
		if(gdeckManager->LoadLFListSingle(data_path + EPRO_TEXT("lflist.conf")) || gdeckManager->LoadLFListFolder(lflist_path)) {
			gdeckManager->RefreshLFList();
			RefreshLFLists();
		}
	}
}
void Game::LoadServers() {
	for(auto& _config : { &gGameConfig->user_configs, &gGameConfig->configs }) {
		auto& config = *_config;
		auto it = config.find("servers");
		if(it != config.end() && it->is_array()) {
			for(auto& obj : *it) {
				try {
					ServerInfo tmp_server{};
					tmp_server.name = BufferIO::DecodeUTF8(obj.at("name").get_ref<std::string&>());
					tmp_server.address = obj.at("address").get<std::string>();
					tmp_server.roomaddress = obj.at("roomaddress").get<std::string>();
					tmp_server.roomlistport = obj.at("roomlistport").get<uint16_t>();
					tmp_server.duelport = obj.at("duelport").get<uint16_t>();
					{
						auto protocolIt = obj.find("roomlistprotocol");
						if(protocolIt != obj.end() && protocolIt->is_string()) {
							tmp_server.protocol = ServerInfo::GetProtocol(protocolIt->get_ref<std::string&>());
						}
					}
					int i = serverChoice->addItem(tmp_server.name.data());
					if(gGameConfig->lastServer == tmp_server.name)
						serverChoice->setSelected(i);
					ServerLobby::serversVector.push_back(std::move(tmp_server));
				}
				catch(const std::exception& e) {
					ErrorLog("Exception occurred while parsing server entry: {}", e.what());
				}
			}
		}
	}
}
void Game::ShowCardInfo(uint32_t code, bool resize, imgType type) {
	static auto prevtype = imgType::ART;
	if(resize) {
		//Update the text fields beforehand when resizing so that their horizontal size
		//is correct when the text is set and is then broken into pieces
		const auto widthRect = irr::core::recti(Scale(15), 0, Scale(287 * window_scale.X), 10);
		stInfo->setRelativePosition(widthRect);
		stDataInfo->setRelativePosition(widthRect);
		stSetName->setRelativePosition(widthRect);
		stPasscodeScope->setRelativePosition(widthRect);
		stText->setRelativePosition(widthRect);
	}
	if(code == 0) {
		ClearCardInfo(0);
		return;
	}
	auto cd = gDataManager->GetCardData(code);
	if(!cd)
		ClearCardInfo(0);
	bool only_texture = !cd;
	if(showingcard == code) {
		if(!resize && !cardimagetextureloading)
			return;
		only_texture = only_texture || !resize;
	}
	int shouldrefresh = -1;
	auto img = imageManager.GetTextureCard(code, resize ? prevtype : type, false, true, &shouldrefresh);
	cardimagetextureloading = false;
	if(shouldrefresh == 2)
		cardimagetextureloading = true;
	imgCard->setImage(img);
	showingcard = code;
	if(only_texture)
		return;
	auto tmp_code = code;
	if(cd->IsInArtworkOffsetRange())
		tmp_code = cd->alias;
	stName->setText(gDataManager->GetName(tmp_code).data());
	stPasscodeScope->setText(epro::format(L"[{:08}] {}", tmp_code, gDataManager->FormatScope(cd->ot)).data());
	stSetName->setText(L"");
	auto setcodes = cd->setcodes;
	if (cd->alias) {
		auto data = gDataManager->GetCardData(cd->alias);
		if(data)
			setcodes = data->setcodes;
	}
	if (setcodes.size()) {
		stSetName->setText(epro::format(L"{}{}", gDataManager->GetSysString(1329), gDataManager->FormatSetName(setcodes)).data());
	}
	if(cd->type & TYPE_MONSTER) {
		stInfo->setText(epro::format(L"[{}] {} {}", gDataManager->FormatType(cd->type), gDataManager->FormatAttribute(cd->attribute), gDataManager->FormatRace(cd->race)).data());
		std::wstring text;
		if(cd->type & TYPE_LINK){
			if(cd->attack < 0)
				text.append(epro::format(L"?/LINK {}	  ", cd->level));
			else
				text.append(epro::format(L"{}/LINK {}   ", cd->attack, cd->level));
			text.append(gDataManager->FormatLinkMarker(cd->link_marker));
		} else {
			text.append(epro::format(L"[{}{}] ", (cd->type & TYPE_XYZ) ? L"\u2606" : L"\u2605", cd->level));
			if (cd->attack < 0 && cd->defense < 0)
				text.append(L"?/?");
			else if (cd->attack < 0)
				text.append(epro::format(L"?/{}", cd->defense));
			else if (cd->defense < 0)
				text.append(epro::format(L"{}/?", cd->attack));
			else
				text.append(epro::format(L"{}/{}", cd->attack, cd->defense));
		}
		if(cd->type & TYPE_PENDULUM) {
			text.append(epro::format(L"   {}/{}", cd->lscale, cd->rscale));
		}
		stDataInfo->setText(text.data());
	} else {
		if(cd->type & TYPE_SKILL) { // TYPE_SKILL created by hints
			// Hack: Race encodes the character for now
			stInfo->setText(epro::format(L"[{}|{}]", gDataManager->FormatRace(cd->race, true), gDataManager->FormatType(cd->type)).data());
		} else {
			stInfo->setText(epro::format(L"[{}]", gDataManager->FormatType(cd->type)).data());
		}
		if(cd->type & TYPE_LINK) {
			stDataInfo->setText(epro::format(L"LINK {}   {}", cd->level, gDataManager->FormatLinkMarker(cd->link_marker)).data());
		} else
			stDataInfo->setText(L"");
	}
	RefreshCardInfoTextPositions();
	stText->setText(gDataManager->GetText(code).data());
}
void Game::RefreshCardInfoTextPositions() {
	const int xLeft = Scale(15);
	const int xRight = Scale(287 * window_scale.X);
	int offset = Scale(37);
	auto offsetIfVisibleWithContent = [&](irr::gui::IGUIStaticText* st) {
		if (st->isVisible() && wcscmp(st->getText(), L"")) {
			st->setRelativePosition(irr::core::recti(xLeft, offset, xRight, offset + st->getTextHeight()));
			offset += st->getTextHeight();
		}
	};
	offsetIfVisibleWithContent(stInfo);
	offsetIfVisibleWithContent(stDataInfo);
	offsetIfVisibleWithContent(stSetName);
	offsetIfVisibleWithContent(stPasscodeScope);
	stText->setRelativePosition(irr::core::recti(xLeft, offset, xRight, stText->getParent()->getAbsolutePosition().getHeight() - Scale(1)));
}
void Game::ClearCardInfo(int player) {
	imgCard->setImage(imageManager.tCover[player]);
	stName->setText(L"");
	stInfo->setText(L"");
	stDataInfo->setText(L"");
	stSetName->setText(L"");
	stPasscodeScope->setText(L"");
	stText->setText(L"");
	cardimagetextureloading = false;
	showingcard = 0;
}
void Game::AddChatMsg(epro::wstringview msg, int player, int type) {
	for(int i = 7; i > 0; --i) {
		chatMsg[i].swap(chatMsg[i - 1]);
		chatTiming[i] = chatTiming[i - 1];
		chatType[i] = chatType[i - 1];
	}
	chatTiming[0] = 1200.0f;
	chatType[0] = player;
	epro::wstringview sender = L"";
	if(type == 0) {
		gSoundManager->PlaySoundEffect(SoundManager::SFX::CHAT);
		sender = dInfo.selfnames[player];
	} else if(type == 1) {
		gSoundManager->PlaySoundEffect(SoundManager::SFX::CHAT);
		sender = dInfo.opponames[player];
	} else if(type == 2) {
		switch(player) {
		case 7: //local name
			sender = ebNickName->getText();
			break;
		case 8: //system custom message, no prefix.
			gSoundManager->PlaySoundEffect(SoundManager::SFX::CHAT);
			sender = gDataManager->GetSysString(1439);
			break;
		case 9: //error message
			sender = gDataManager->GetSysString(1440);
			break;
		default: //from watcher or unknown
			if(player < 11 || player > 19)
				sender = gDataManager->GetSysString(1441);
		}
	}
	chatMsg[0] = epro::format(L"{}: {}", sender, msg);
	lstChat->addItem(chatMsg[0].data());
}
void Game::AddChatMsg(epro::wstringview name, epro::wstringview msg, int type) {
	for(int i = 7; i > 0; --i) {
		chatMsg[i].swap(chatMsg[i - 1]);
		chatTiming[i] = chatTiming[i - 1];
		chatType[i] = chatType[i - 1];
	}
	chatTiming[0] = 1200.0f;
	switch(type) {
		case STOC_Chat2::PTYPE_DUELIST:
			chatType[0] = 0;
			break;
		case STOC_Chat2::PTYPE_SYSTEM:
			chatType[0] = 12;
			break;
		case STOC_Chat2::PTYPE_SYSTEM_SHOUT:
			chatType[0] = 16;
			break;
		case STOC_Chat2::PTYPE_OBS:
		case STOC_Chat2::PTYPE_SYSTEM_ERROR:
		default:
			chatType[0] = 11;
	}
	if(type == STOC_Chat2::PTYPE_DUELIST || type == STOC_Chat2::PTYPE_OBS)
		chatMsg[0] = epro::format(L"{}: {}", name, msg);
	else
		chatMsg[0] = epro::format(L"System: {}", msg);
	lstChat->addItem(chatMsg[0].data());
	gSoundManager->PlaySoundEffect(SoundManager::SFX::CHAT);
}
void Game::AddLog(epro::wstringview msg, int param) {
#if EDOPRO_WINDOWS
	if(dInfo.isReplay) {
		std::lock_guard<epro::mutex> lock(studioFeedMutex);
		if(studioFeedPending.size()>=240)
			studioFeedPending.pop_front();
		studioFeedPending.emplace_back(std::wstring(msg.data(),msg.size()),param);
		return;
	}
#endif
	logParam.push_back(param);
	lstLog->addItem(msg.data());
	if(!env->hasFocus(lstLog)) {
		lstLog->setSelected(-1);
	}
}
void Game::ClearChatMsg() {
	for(int i = 7; i >= 0; --i) {
		chatTiming[i] = 0;
	}
}
void Game::AddDebugMsg(epro::stringview msg) {
	if (gGameConfig->coreLogOutput & CORE_LOG_TO_CHAT)
		AddChatMsg(BufferIO::DecodeUTF8(msg), 9, 2);
	if (gGameConfig->coreLogOutput & CORE_LOG_TO_FILE)
		ErrorLog("{}: {}", BufferIO::EncodeUTF8(gDataManager->GetSysString(1440)), msg);
}
void Game::ClearTextures() {
	matManager.mCard.setTexture(0, 0);
	imgCard->setImage(imageManager.tCover[0]);
	btnPSAU->setImage();
	btnPSDU->setImage();
	for(int i=0; i<=4; ++i) {
		btnCardSelect[i]->setImage();
		btnCardDisplay[i]->setImage();
	}
	imageManager.ClearTexture();
}
void Game::CloseDuelWindow() {
	for(auto wit = fadingList.begin(); wit != fadingList.end(); ++wit) {
		if(wit->isFadein)
			wit->autoFadeoutFrame = 1;
	}
	mTopMenu->setVisible(true);
	wACMessage->setVisible(false);
	wANAttribute->setVisible(false);
	wANCard->setVisible(false);
	wANNumber->setVisible(false);
	wANRace->setVisible(false);
	wCardImg->setVisible(false);
	wCardSelect->setVisible(false);
	wCardDisplay->setVisible(false);
	wCmdMenu->setVisible(false);
	wFTSelect->setVisible(false);
	wHand->setVisible(false);
	wInfos->setVisible(false);
	wMessage->setVisible(false);
	wOptions->setVisible(false);
	wPhase->setVisible(false);
	wPosSelect->setVisible(false);
	wQuery->setVisible(false);
	wReplayControl->setVisible(false);
	wFileSave->setVisible(false);
	stHintMsg->setVisible(false);
	btnSideOK->setVisible(false);
	btnSideShuffle->setVisible(false);
	btnSideSort->setVisible(false);
	btnSideReload->setVisible(false);
	btnLeaveGame->setVisible(false);
	btnRestartSingle->setVisible(false);
	btnSpectatorSwap->setVisible(false);
	btnChainIgnore->setVisible(false);
	btnChainAlways->setVisible(false);
	btnChainWhenAvail->setVisible(false);
	btnCancelOrFinish->setVisible(false);
	btnShuffle->setVisible(false);
	wChat->setVisible(false);
	lstLog->clear();
	logParam.clear();
	lstHostList->clear();
	DuelClient::hosts.clear();
	ClearTextures();
	stName->setText(L"");
	stInfo->setText(L"");
	stDataInfo->setText(L"");
	stSetName->setText(L"");
	stPasscodeScope->setText(L"");
	stText->setText(L"");
	stTip->setText(L"");
	cardimagetextureloading = false;
	showingcard = 0;
	closeDuelWindow = false;
	closeDoneSignal.Set();
}
void Game::PopupMessage(epro::wstringview text, epro::wstringview caption) {
	std::lock_guard<epro::mutex> lock(popupCheck);
	queued_msg = text.data();
	queued_caption = caption.data();
}
void Game::PopupSaveWindow(epro::wstringview caption, epro::wstringview text, epro::wstringview hint) {
	wFileSave->setText(caption.data());
	ebFileSaveName->setText(text.data());
	stFileSaveHint->setText(hint.data());
	PopupElement(wFileSave);
}
uint8_t Game::LocalPlayer(uint8_t player) {
	return dInfo.isFirst ? player : 1 - player;
}
void Game::UpdateDuelParam() {
	ReloadCBDuelRule();
	uint64_t flag = 0;
	for(auto i = 0u; i < sizeofarr(chkCustomRules); ++i) {
		if(chkCustomRules[i]->isChecked()) {
			if(i == 19)
				flag |= DUEL_USE_TRAPS_IN_NEW_CHAIN;
			else if(i == 20)
				flag |= DUEL_6_STEP_BATLLE_STEP;
			else if(i == 21)
				flag |= DUEL_TRIGGER_WHEN_PRIVATE_KNOWLEDGE;
			else if(i > 21)
				flag |= 0x100ULL << (i - 3);
			else
				flag |= 0x100ULL << i;
		}
	}
	constexpr uint32_t limits[] = { TYPE_FUSION, TYPE_SYNCHRO, TYPE_XYZ, TYPE_PENDULUM, TYPE_LINK };
	uint32_t flag2 = 0;
	for (auto i = 0u; i < sizeofarr(chkTypeLimit); ++i) {
		if (chkTypeLimit[i]->isChecked()) {
			flag2 |= limits[i];
		}
	}
	switch (flag) {
	case DUEL_MODE_SPEED: {
		cbDuelRule->setSelected(5);
		if(flag2 == DUEL_MODE_MR5_FORB) {
			cbDuelRule->removeItem(8);
			break;
		}
	}
	[[fallthrough]];
	case DUEL_MODE_RUSH: {
		cbDuelRule->setSelected(6);
		if(flag2 == DUEL_MODE_MR5_FORB) {
			cbDuelRule->removeItem(8);
			break;
		}
	}
	[[fallthrough]];
	case DUEL_MODE_GOAT: {
		cbDuelRule->setSelected(7);
		if(flag2 == DUEL_MODE_MR1_FORB) {
			cbDuelRule->removeItem(8);
			break;
		}
	}
	[[fallthrough]];
	default:
		switch(flag & ~DUEL_TCG_SEGOC_NONPUBLIC) {
	#define CHECK(MR) \
		case DUEL_MODE_MR##MR:{ \
			cbDuelRule->setSelected(MR - 1); \
			if (flag2 == DUEL_MODE_MR##MR##_FORB) { \
				cbDuelRule->removeItem(8); break; } \
			} \
			[[fallthrough]];
			CHECK(1)
			CHECK(2)
			CHECK(3)
			CHECK(4)
			CHECK(5)
	#undef CHECK
		default: {
			cbDuelRule->addItem(gDataManager->GetSysString(1630).data());
			cbDuelRule->setSelected(8);
			break;
		}
		}
		break;
	}
	duel_param = flag;
	forbiddentypes = flag2;
}
void Game::UpdateExtraRules(bool set) {
	for(auto i = 0u; i < sizeofarr(chkRules); i++)
		chkRules[i]->setEnabled(true);
	if(set) {
		for(auto flag = 1u, i = 0u; i < sizeofarr(chkRules); i++, flag = flag << 1) {
			chkRules[i]->setChecked(extra_rules & flag);
		}
		return;
	}
	if(chkRules[0]->isChecked()) {
		chkRules[1]->setEnabled(false);
		chkRules[4]->setEnabled(false);
	}
	if(chkRules[1]->isChecked()) {
		chkRules[0]->setEnabled(false);
		chkRules[4]->setEnabled(false);
	}
	if(chkRules[4]->isChecked()) {
		chkRules[0]->setEnabled(false);
		chkRules[1]->setEnabled(false);
	}
	if(chkRules[5]->isChecked()) {
		chkRules[6]->setEnabled(false);
		chkRules[7]->setEnabled(false);
	}
	if(chkRules[6]->isChecked()) {
		chkRules[5]->setEnabled(false);
		chkRules[7]->setEnabled(false);
	}
	if(chkRules[7]->isChecked()) {
		chkRules[5]->setEnabled(false);
		chkRules[6]->setEnabled(false);
	}
	extra_rules = 0;
	for(auto flag = 1u, i = 0u; i < sizeofarr(chkRules); i++, flag <<= 1) {
		if(chkRules[i]->isChecked())
			extra_rules |= flag;
	}
}
int Game::GetMasterRule(uint64_t param, uint32_t forbidden, int* truerule) {
	if(truerule)
		*truerule = 0;
#define CHECK(MR) case DUEL_MODE_MR##MR:{ if (truerule && forbidden == DUEL_MODE_MR##MR##_FORB) *truerule = MR; break; }
	switch(param) {
		CHECK(1)
		CHECK(2)
		CHECK(3)
		CHECK(4)
		CHECK(5)
	}
#undef CHECK
	if (truerule && !*truerule)
		*truerule = 6;
	if ((param & DUEL_PZONE) && (param & DUEL_SEPARATE_PZONE) && (param & DUEL_EMZONE))
		return 5;
	else if(param & DUEL_EMZONE)
		return 4;
	else if ((param & DUEL_PZONE) && (param & DUEL_SEPARATE_PZONE))
		return 3;
	else
		return 2;
}
void Game::ResizePhaseButtons() {
	if(gGameConfig->alternative_phase_layout) {
		wPhase->setRelativePosition(Resize(940, 80, 990, 340));
		return;
	} else if(!gGameConfig->keep_aspect_ratio) {
		if(dInfo.HasFieldFlag(DUEL_3_COLUMNS_FIELD | DUEL_EMZONE))
			wPhase->setRelativePosition(Resize(480, 290, 855, 350));
		else
			wPhase->setRelativePosition(Resize(480, 310, 855, 330));
		return;
	}

	// do some random magic computation to get the buttons to align properly
	constexpr irr::s32 DEFAULT_X1 = 480;
	constexpr irr::s32 DEFAULT_X2 = 855;
	constexpr irr::s32 DEFAULT_WIDTH = DEFAULT_X2 - DEFAULT_X1;

	const auto ratio = (window_size.Height * 1.6f) / static_cast<float>(window_size.Width);
	const auto total = DEFAULT_WIDTH * (ratio - 1.f) * window_scale.X;
	const auto offx1 = (1.f / 1.85f) * total;
	const auto offx2 = total - offx1;

	irr::s32 x1 = static_cast<irr::s32>(std::round(DEFAULT_X1 * window_scale.X - offx1));
	irr::s32 x2 = static_cast<irr::s32>(std::round(DEFAULT_X2 * window_scale.X + offx2));
	irr::s32 y1, y2;
	if(dInfo.HasFieldFlag(DUEL_3_COLUMNS_FIELD | DUEL_EMZONE)) {
		y1 = static_cast<irr::s32>(std::round(290 * window_scale.Y));
		y2 = static_cast<irr::s32>(std::round(350 * window_scale.Y));
	} else {
		y1 = static_cast<irr::s32>(std::round(310 * window_scale.Y));
		y2 = static_cast<irr::s32>(std::round(330 * window_scale.Y));
	}
	wPhase->setRelativePosition(Scale(x1, y1, x2, y2));
}
void Game::SetPhaseButtons(bool visibility) {
	if(visibility) {
		btnDP->setVisible(gGameConfig->alternative_phase_layout || btnDP->isSubElement());
		btnSP->setVisible(gGameConfig->alternative_phase_layout || btnSP->isSubElement());
		btnM1->setVisible(gGameConfig->alternative_phase_layout || btnM1->isSubElement());
		btnM2->setVisible(gGameConfig->alternative_phase_layout || btnM2->isSubElement());
		btnBP->setVisible(gGameConfig->alternative_phase_layout || btnBP->isSubElement());
		btnEP->setVisible(gGameConfig->alternative_phase_layout || btnEP->isSubElement());
	}

	// set the phase window to the "default" size so that it's easier to
	// work with the relative button positions by using non scaled values
	if(gGameConfig->alternative_phase_layout)
		wPhase->setRelativePosition({ 940, 80, 990, 340 });
	else if(dInfo.HasFieldFlag(DUEL_3_COLUMNS_FIELD | DUEL_EMZONE))
		wPhase->setRelativePosition({ 480, 290, 855, 350 });
	else
		wPhase->setRelativePosition({ 480, 310, 855, 330 });

	auto UpdatePhaseButtons = [&] {
		if(gGameConfig->alternative_phase_layout) {
			btnDP->setRelativePosition({ 0, 0, 50, 20 });
			btnSP->setRelativePosition({ 0, 40, 50, 60 });
			btnM1->setRelativePosition({ 0, 80, 50, 100 });
			btnBP->setRelativePosition({ 0, 120, 50, 140 });
			btnM2->setRelativePosition({ 0, 160, 50, 180 });
			btnEP->setRelativePosition({ 0, 200, 50, 220 });
			btnShuffle->setRelativePosition({ 0, 240, 50, 260 });
			return;
		}
		// reset master rule 4 phase button position
		if(dInfo.HasFieldFlag(DUEL_3_COLUMNS_FIELD)) {
			if(dInfo.HasFieldFlag(DUEL_EMZONE)) {
				btnShuffle->setRelativePosition({ 0, 40, 50, 60 });
				btnDP->setRelativePosition({ 0, 40, 50, 60 });
				btnSP->setRelativePosition({ 0, 40, 50, 60 });
				btnM1->setRelativePosition({ 160, 20, 210, 40 });
				btnBP->setRelativePosition({ 160, 20, 210, 40 });
				btnM2->setRelativePosition({ 160, 20, 210, 40 });
				btnEP->setRelativePosition({ 310, 0, 360, 20 });
				return;
			}
			btnShuffle->setRelativePosition({ 65, 0, 115, 20 });
			btnDP->setRelativePosition({ 65, 0, 115, 20 });
			btnSP->setRelativePosition({ 65, 0, 115, 20 });
			btnM1->setRelativePosition({ 130, 0, 180, 20 });
			btnBP->setRelativePosition({ 195, 0, 245, 20 });
			btnM2->setRelativePosition({ 195, 0, 245, 20 });
			btnEP->setRelativePosition({ 260, 0, 310, 20 });
			return;
		}
		btnDP->setRelativePosition({ 0, 0, 50, 20 });
		btnEP->setRelativePosition({ 320, 0, 370, 20 });
		btnShuffle->setRelativePosition({ 0, 0, 50, 20 });
		if(dInfo.HasFieldFlag(DUEL_EMZONE)) {
			btnSP->setRelativePosition({ 0, 0, 50, 20 });
			btnM1->setRelativePosition({ 160, 0, 210, 20 });
			btnBP->setRelativePosition({ 160, 0, 210, 20 });
			btnM2->setRelativePosition({ 160, 0, 210, 20 });
			return;
		}
		btnSP->setRelativePosition({ 65, 0, 115, 20 });
		btnM1->setRelativePosition({ 130, 0, 180, 20 });
		btnBP->setRelativePosition({ 195, 0, 245, 20 });
		btnM2->setRelativePosition({ 260, 0, 310, 20 });
	};
	UpdatePhaseButtons();
	ResizePhaseButtons();
}
void Game::SetMessageWindow() {
	if(is_building || dInfo.isInDuel) {
		wMessage->setRelativePosition(ResizeWin(490, 200, 840, 340));
		wACMessage->setRelativePosition(ResizeWin(490, 240, 840, 300));
	} else {
		SetCentered(wMessage);
		SetCentered(wACMessage);
	}
}
void Game::ResizeCardinfoWindow(bool keep_ratio) {
	const auto rect = keep_ratio ?
		ResizeWithCappedWidth(1, 1, 1 + CARD_IMG_WRAPPER_WIDTH, 1 + CARD_IMG_WRAPPER_HEIGHT, CARD_IMG_WRAPPER_ASPECT_RATIO) :
		Resize(1, 1, 1 + CARD_IMG_WIDTH + 20, 1 + CARD_IMG_HEIGHT + 18);
	wCardImg->setRelativePosition(rect);
}
bool Game::HasFocus(irr::gui::EGUI_ELEMENT_TYPE type) const {
	irr::gui::IGUIElement* focus = env->getFocus();
	return focus && focus->hasType(type);
}
void Game::RefreshUICoreVersion() {
	if (coreloaded) {
		int major, minor;
		OCG_GetVersion(&major, &minor);
		auto label = corename.length()
			? epro::format(gDataManager->GetSysString(2013), major, minor, corename)
			: epro::format(gDataManager->GetSysString(2010), major, minor);
		stCoreVersion->setText(label.data());
	} else {
		stCoreVersion->setText(L"");
	}
	auto w1 = stVersion->getTextWidth();
	auto w2 = stCoreVersion->getTextWidth();
	wVersion->setRelativePosition(irr::core::recti(0, 0, Scale(20) + std::max({ Scale(280), w1, w2 }), Scale(135)));
}
std::wstring Game::GetLocalizedExpectedCore() {
	return epro::format(gDataManager->GetSysString(2011), OCG_VERSION_MAJOR, OCG_VERSION_MINOR);
}
std::wstring Game::GetLocalizedCompatVersion() {
	return epro::format(gDataManager->GetSysString(2012), PRO_VERSION >> 12, (PRO_VERSION >> 4) & 0xff, PRO_VERSION & 0xf);
}
void Game::ReloadCBSortType() {
	cbSortType->clear();
	for (int i = 1370; i <= 1373; i++)
		cbSortType->addItem(gDataManager->GetSysString(i).data());
}
void Game::ReloadCBCardType() {
	cbCardType->clear();
	cbCardType->addItem(gDataManager->GetSysString(1310).data());
	cbCardType->addItem(gDataManager->GetSysString(1312).data());
	cbCardType->addItem(gDataManager->GetSysString(1313).data());
	cbCardType->addItem(gDataManager->GetSysString(1314).data());
	cbCardType->addItem(gDataManager->GetSysString(1077).data());
}
void Game::ReloadCBCardType2() {
	cbCardType2->clear();
	cbCardType2->setEnabled(true);
	switch (cbCardType->getSelected()) {
	case 0:
	case 4:
		cbCardType2->setEnabled(false);
		cbCardType2->addItem(gDataManager->GetSysString(1310).data(), 0);
		break;
	case 1:
		cbCardType2->addItem(gDataManager->GetSysString(1080).data(), 0);
		cbCardType2->addItem(gDataManager->GetSysString(1054).data(), TYPE_MONSTER + TYPE_NORMAL);
		cbCardType2->addItem(gDataManager->GetSysString(1055).data(), TYPE_MONSTER + TYPE_EFFECT);
		cbCardType2->addItem(gDataManager->GetSysString(1056).data(), TYPE_MONSTER + TYPE_FUSION);
		cbCardType2->addItem(gDataManager->GetSysString(1057).data(), TYPE_MONSTER + TYPE_RITUAL);
		cbCardType2->addItem(gDataManager->GetSysString(1063).data(), TYPE_MONSTER + TYPE_SYNCHRO);
		cbCardType2->addItem(gDataManager->GetSysString(1073).data(), TYPE_MONSTER + TYPE_XYZ);
		cbCardType2->addItem(gDataManager->GetSysString(1074).data(), TYPE_MONSTER + TYPE_PENDULUM);
		cbCardType2->addItem(gDataManager->GetSysString(1076).data(), TYPE_MONSTER + TYPE_LINK);
		cbCardType2->addItem(gDataManager->GetSysString(1075).data(), TYPE_MONSTER + TYPE_SPSUMMON);
		cbCardType2->addItem(epro::format(L"{}|{}", gDataManager->GetSysString(1054), gDataManager->GetSysString(1062)).data(), TYPE_MONSTER + TYPE_NORMAL + TYPE_TUNER);
		cbCardType2->addItem(epro::format(L"{}|{}", gDataManager->GetSysString(1054), gDataManager->GetSysString(1074)).data(), TYPE_MONSTER + TYPE_NORMAL + TYPE_PENDULUM);
		cbCardType2->addItem(epro::format(L"{}|{}", gDataManager->GetSysString(1063), gDataManager->GetSysString(1062)).data(), TYPE_MONSTER + TYPE_SYNCHRO + TYPE_TUNER);
		cbCardType2->addItem(gDataManager->GetSysString(1062).data(), TYPE_MONSTER + TYPE_TUNER);
		cbCardType2->addItem(gDataManager->GetSysString(1061).data(), TYPE_MONSTER + TYPE_GEMINI);
		cbCardType2->addItem(gDataManager->GetSysString(1060).data(), TYPE_MONSTER + TYPE_UNION);
		cbCardType2->addItem(gDataManager->GetSysString(1059).data(), TYPE_MONSTER + TYPE_SPIRIT);
		cbCardType2->addItem(gDataManager->GetSysString(1071).data(), TYPE_MONSTER + TYPE_FLIP);
		cbCardType2->addItem(gDataManager->GetSysString(1072).data(), TYPE_MONSTER + TYPE_TOON);
		cbCardType2->addItem(gDataManager->GetSysString(1065).data(), TYPE_MONSTER + TYPE_MAXIMUM);
		break;
	case 2:
		cbCardType2->addItem(gDataManager->GetSysString(1080).data(), 0);
		cbCardType2->addItem(gDataManager->GetSysString(1054).data(), TYPE_SPELL);
		cbCardType2->addItem(gDataManager->GetSysString(1066).data(), TYPE_SPELL + TYPE_QUICKPLAY);
		cbCardType2->addItem(gDataManager->GetSysString(1067).data(), TYPE_SPELL + TYPE_CONTINUOUS);
		cbCardType2->addItem(gDataManager->GetSysString(1057).data(), TYPE_SPELL + TYPE_RITUAL);
		cbCardType2->addItem(gDataManager->GetSysString(1068).data(), TYPE_SPELL + TYPE_EQUIP);
		cbCardType2->addItem(gDataManager->GetSysString(1069).data(), TYPE_SPELL + TYPE_FIELD);
		cbCardType2->addItem(gDataManager->GetSysString(1076).data(), TYPE_SPELL + TYPE_LINK);
		break;
	case 3:
		cbCardType2->addItem(gDataManager->GetSysString(1080).data(), 0);
		cbCardType2->addItem(gDataManager->GetSysString(1054).data(), TYPE_TRAP);
		cbCardType2->addItem(gDataManager->GetSysString(1067).data(), TYPE_TRAP + TYPE_CONTINUOUS);
		cbCardType2->addItem(gDataManager->GetSysString(1070).data(), TYPE_TRAP + TYPE_COUNTER);
		break;
	}
}
void Game::ReloadCBLimit() {
	bool white = deckBuilder.filterList && deckBuilder.filterList->whitelist;
	cbLimit->clear();
	cbLimit->addItem(gDataManager->GetSysString(white ? 1269 : 1310).data(), DeckBuilder::LIMITATION_FILTER_NONE);
	cbLimit->addItem(gDataManager->GetSysString(1316).data(), DeckBuilder::LIMITATION_FILTER_BANNED);
	cbLimit->addItem(gDataManager->GetSysString(1317).data(), DeckBuilder::LIMITATION_FILTER_LIMITED);
	cbLimit->addItem(gDataManager->GetSysString(1318).data(), DeckBuilder::LIMITATION_FILTER_SEMI_LIMITED);
	cbLimit->addItem(gDataManager->GetSysString(1320).data(), DeckBuilder::LIMITATION_FILTER_UNLIMITED);
	if(!white) {
		chkAnime->setEnabled(true);
		cbLimit->addItem(gDataManager->GetSysString(1900).data(), DeckBuilder::LIMITATION_FILTER_OCG);
		cbLimit->addItem(gDataManager->GetSysString(1901).data(), DeckBuilder::LIMITATION_FILTER_TCG);
		cbLimit->addItem(gDataManager->GetSysString(1902).data(), DeckBuilder::LIMITATION_FILTER_TCG_OCG);
		cbLimit->addItem(gDataManager->GetSysString(1903).data(), DeckBuilder::LIMITATION_FILTER_PRERELEASE);
		cbLimit->addItem(gDataManager->GetSysString(1910).data(), DeckBuilder::LIMITATION_FILTER_SPEED);
		cbLimit->addItem(gDataManager->GetSysString(1911).data(), DeckBuilder::LIMITATION_FILTER_RUSH);
		cbLimit->addItem(gDataManager->GetSysString(1912).data(), DeckBuilder::LIMITATION_FILTER_LEGEND);
		if(chkAnime->isChecked()) {
			cbLimit->addItem(gDataManager->GetSysString(1265).data(), DeckBuilder::LIMITATION_FILTER_ANIME);
			cbLimit->addItem(gDataManager->GetSysString(1266).data(), DeckBuilder::LIMITATION_FILTER_ILLEGAL);
			cbLimit->addItem(gDataManager->GetSysString(1267).data(), DeckBuilder::LIMITATION_FILTER_VIDEOGAME);
			cbLimit->addItem(gDataManager->GetSysString(1268).data(), DeckBuilder::LIMITATION_FILTER_CUSTOM);
		}
	} else {
		chkAnime->setEnabled(false);
		cbLimit->addItem(gDataManager->GetSysString(1912).data(), DeckBuilder::LIMITATION_FILTER_LEGEND);
		cbLimit->addItem(gDataManager->GetSysString(1266).data(), DeckBuilder::LIMITATION_FILTER_ILLEGAL);
		cbLimit->addItem(gDataManager->GetSysString(1903).data(), DeckBuilder::LIMITATION_FILTER_PRERELEASE);
		cbLimit->addItem(gDataManager->GetSysString(1310).data(), DeckBuilder::LIMITATION_FILTER_ALL);
	}
}
void Game::ReloadCBAttribute() {
	cbAttribute->clear();
	cbAttribute->addItem(gDataManager->GetSysString(1310).data(), 0);
	for (uint32_t filter = 0x1, i = 1010; filter <= ATTRIBUTE_DIVINE; filter <<= 1, i++)
		cbAttribute->addItem(gDataManager->GetSysString(i).data(), filter);
}
void Game::ReloadCBRace() {
	cbRace->clear();
	cbRace->addItem(gDataManager->GetSysString(1310).data(), 0);
	//currently corresponding to RACE_GALAXY
	static constexpr auto CURRENTLY_KNOWN_RACES = 32;
	uint32_t i = 0;
	for(; i < CURRENTLY_KNOWN_RACES; ++i)
		cbRace->addItem(gDataManager->GetSysString(gDataManager->GetRaceStringIndex(i)).data(), i + 1);
	for(; i < 64; ++i) {
		auto idx = gDataManager->GetRaceStringIndex(i);
		if(gDataManager->HasSysString(idx))
			cbRace->addItem(gDataManager->GetSysString(idx).data(), i + 1);
	}
}
void Game::ReloadCBFilterRule() {
	cbFilterRule->clear();
	cbFilterRule->addItem(epro::format(L"[{}]", gDataManager->GetSysString(1225)).data());
	for (auto i = 1900; i <= 1904; ++i)
		cbFilterRule->addItem(gDataManager->GetSysString(i).data());
}
void Game::ReloadCBDuelRule(irr::gui::IGUIComboBox* cb) {
	if (!cb) cb = cbDuelRule;
	cb->clear();
	cb->addItem(gDataManager->GetSysString(1260).data());
	cb->addItem(gDataManager->GetSysString(1261).data());
	cb->addItem(gDataManager->GetSysString(1262).data());
	cb->addItem(gDataManager->GetSysString(1263).data());
	cb->addItem(gDataManager->GetSysString(1264).data());
	cb->addItem(gDataManager->GetSysString(1258).data());
	cb->addItem(gDataManager->GetSysString(1259).data());
	cb->addItem(gDataManager->GetSysString(1248).data());
}
void Game::ReloadCBRule() {
	cbRule->clear();
	for (auto i = 1900; i <= 1904; ++i)
		cbRule->addItem(gDataManager->GetSysString(i).data());
}
void Game::ReloadCBCurrentSkin() {
	gSettings.cbCurrentSkin->clear();
	int selectedSkin = gSettings.cbCurrentSkin->addItem(gDataManager->GetSysString(2065).data());
	for(const auto& skin : skinSystem->listSkins()) {
		auto itemIndex = gSettings.cbCurrentSkin->addItem(Utils::ToUnicodeIfNeeded(skin).data());
		if (gGameConfig->skin == skin)
			selectedSkin = itemIndex;
	}
	gSettings.cbCurrentSkin->setSelected(selectedSkin);
}
void Game::ReloadCBCoreLogOutput() {
	gSettings.cbCoreLogOutput->clear();
	for (uint32_t i = CORE_LOG_NONE; i <= 3; i++) {
		auto itemIndex = gSettings.cbCoreLogOutput->addItem(gDataManager->GetSysString(2000 + i).data(), i);
		if (gGameConfig->coreLogOutput == i) {
			gSettings.cbCoreLogOutput->setSelected(itemIndex);
		}
	}
}
void Game::ReloadCBVsync() {
	gSettings.cbVSync->clear();
	auto max = 12118;
#if (IRRLICHT_VERSION_MAJOR==1 && IRRLICHT_VERSION_MINOR==9) && EDOPRO_WINDOWS
	const auto type = driver->getDriverType();
	if(type == irr::video::EDT_DIRECT3D9 || type == irr::video::EDT_DIRECT3D9_ON_12)
#endif
		max = 12115;
	for(int i = 12114; i <= max; ++i)
		gSettings.cbVSync->addItem(gDataManager->GetSysString(i).data());
}
void Game::ReloadElementsStrings() {
	ShowCardInfo(showingcard, true);

	for(auto& elem : defaultStrings) {
		elem.first->setText(gDataManager->GetSysString(elem.second).data());
	}

	size_t nullLFlist = gdeckManager->_lfList.size() - 1;
	gdeckManager->_lfList[nullLFlist].listName = gDataManager->GetSysString(1442).data();
	auto prev = cbSortType->getSelected();
	ReloadCBSortType();
	cbSortType->setSelected(prev);

	prev = cbCardType->getSelected();
	ReloadCBCardType();
	cbCardType->setSelected(prev);

	prev = cbCardType2->getSelected();
	ReloadCBCardType2();
	cbCardType2->setSelected(prev);

	prev = cbLimit->getSelected();
	ReloadCBLimit();
	cbLimit->setSelected(prev);

	prev = cbAttribute->getSelected();
	ReloadCBAttribute();
	cbAttribute->setSelected(prev);

	prev = cbRace->getSelected();
	ReloadCBRace();
	cbRace->setSelected(prev);

	if(is_building) {
		btnLeaveGame->setText(gDataManager->GetSysString(1306).data());
	} else if(!dInfo.isReplay && !dInfo.isSingleMode && dInfo.player_type < (dInfo.team1 + dInfo.team2)) {
		btnLeaveGame->setText(gDataManager->GetSysString(1351).data());
	} else if(dInfo.player_type == 7) {
		btnLeaveGame->setText(gDataManager->GetSysString(1350).data());
	} else if(dInfo.isSingleMode) {
		btnLeaveGame->setText(gDataManager->GetSysString(1210).data());
	}

	prev = cbFilterRule->getSelected();
	ReloadCBFilterRule();
	cbFilterRule->setSelected(prev);

	ReloadCBDuelRule();
	ApplyCompetitionHostPreset();

	prev = cbHandTestDuelRule->getSelected();
	ReloadCBDuelRule(cbHandTestDuelRule);
	cbHandTestDuelRule->setSelected(prev);

	prev = cbRule->getSelected();
	ReloadCBRule();
	cbRule->setSelected(prev);

	prev = gSettings.cbCoreLogOutput->getSelected();
	ReloadCBCoreLogOutput();
	gSettings.cbCoreLogOutput->setSelected(prev);

	prev = gSettings.cbVSync->getSelected();
	ReloadCBVsync();
	gSettings.cbVSync->setSelected(prev);

	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(1, gDataManager->GetSysString(1225).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(2, gDataManager->GetSysString(1227).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(3, gDataManager->GetSysString(1236).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(4, gDataManager->GetSysString(1226).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(5, gDataManager->GetSysString(2030).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(6, gDataManager->GetSysString(2024).data());
	((irr::gui::CGUICustomTable*)roomListTable)->setColumnText(7, gDataManager->GetSysString(1988).data());
	roomListTable->setColumnWidth(0, roomListTable->getColumnWidth(0));

	mTopMenu->setItemText(0, gDataManager->GetSysString(2045).data()); //mRepositoriesInfo
	mTopMenu->setItemText(1, gDataManager->GetSysString(1970).data()); //mAbout
	mTopMenu->setItemText(2, gDataManager->GetSysString(2040).data()); //mVersion
	RefreshUICoreVersion();
	stExpectedCoreVersion->setText(GetLocalizedExpectedCore().data());
	stCompatVersion->setText(GetLocalizedCompatVersion().data());

#define TYPECHK(id,stringid) chkTypeLimit[id]->setText(epro::sprintf(gDataManager->GetSysString(1627), gDataManager->GetSysString(stringid)).data());
	TYPECHK(0, 1056);
	TYPECHK(1, 1063);
	TYPECHK(2, 1073);
	TYPECHK(3, 1074);
	TYPECHK(4, 1076);
#undef TYPECHK

	ReloadCBCurrentSkin();
}
void Game::OnResize() {
	env->getRootGUIElement()->setRelativePosition(irr::core::recti(0, 0, window_size.Width, window_size.Height));
	{
		const auto waboutcorner = wAbout->getAbsolutePosition().UpperLeftCorner;
		using std::min;
		const auto minwidth = min<uint32_t>(window_size.Width - waboutcorner.X,
											min<uint32_t>(Scale(440), stAbout->getTextWidth() + Scale(10)));
		const auto minheight = min<uint32_t>(window_size.Height - waboutcorner.Y,
											 min<uint32_t>(stAbout->getTextHeight() + Scale(10), Scale(690)));
		stAbout->setRelativePosition(irr::core::recti(10, 10, minwidth, minheight));
	}
	wRoomListPlaceholder->setRelativePosition(irr::core::recti(0, 0, window_size.Width, window_size.Height));
	wMainMenu->setRelativePosition(ResizeWin(mainMenuLeftX, 175, mainMenuRightX, 462));
#if EDOPRO_WINDOWS
	if(studioReview)
		SetCentered(studioReview);
    if(seasonWindow) SetCentered(seasonWindow);
    if(studioSchoolWindow) SetCentered(studioSchoolWindow);
	if(studioTimeline)
		SetCentered(studioTimeline);
#endif
	wBtnSettings->setRelativePosition(ResizeWin(0, 610, 30, 640));
	SetCentered(wCommitsLog);
	SetCentered(updateWindow, false);

	SetCentered(wYdkeManage, false);
	SetCentered(wHandTest, false);

	wCategories->setRelativePosition(ResizeWin(450, 60, 1000, 270));
	wLinkMarks->setRelativePosition(ResizeWin(700, 30, 820, 150));
	stBanlist->setRelativePosition(ResizeWin(10, 9, 100, 29));
	stDeck->setRelativePosition(ResizeWin(10, 39, 100, 59));
	stCategory->setRelativePosition(ResizeWin(10, 5, 70, 25));
	stLimit->setRelativePosition(ResizeWin(205, 5, 280, 25));
	stAttribute->setRelativePosition(ResizeWin(10, 28, 70, 48));
	stRace->setRelativePosition(ResizeWin(10, 51, 70, 71));
	stAttack->setRelativePosition(ResizeWin(205, 28, 280, 48));
	stDefense->setRelativePosition(ResizeWin(205, 51, 280, 71));
	stStar->setRelativePosition(ResizeWin(10, 74, 80, 94));
	stSearch->setRelativePosition(ResizeWin(205, 74, 280, 94));
	stScale->setRelativePosition(ResizeWin(110, 74, 150, 94));

	wLanWindow->setRelativePosition(ResizeWin(220, 100, 800, 520));
	SetCentered(wCreateHost, false);
	if(dInfo.opponames.size() + dInfo.selfnames.size() >= 5) {
		wHostPrepare->setRelativePosition(ResizeWin(270, 120, 750, 500));
		wHostPrepareR->setRelativePosition(ResizeWin(750, 120, 950, 500));
		wHostPrepareL->setRelativePosition(ResizeWin(70, 120, 270, 500));
	} else {
		wHostPrepare->setRelativePosition(ResizeWin(270, 120, 750, 440));
		wHostPrepareR->setRelativePosition(ResizeWin(750, 120, 950, 440));
		wHostPrepareL->setRelativePosition(ResizeWin(70, 120, 270, 440));
	}
	wRules->setRelativePosition(ResizeWin(630, 100, 1000, 310));
	wReplay->setRelativePosition(ResizeWin(220, 100, 800, 520));
	wSinglePlay->setRelativePosition(ResizeWin(220, 100, 800, 520));
	gBot.window->setRelativePosition(irr::core::vector2di(wHostPrepare->getAbsolutePosition().LowerRightCorner.X, wHostPrepare->getAbsolutePosition().UpperLeftCorner.Y));

	wHand->setRelativePosition(ResizeWin(500, 450, 825, 605));
	wFTSelect->setRelativePosition(ResizeWin(550, 240, 780, 340));
	SetMessageWindow();
	wQuery->setRelativePosition(ResizeWin(490, 200, 840, 340));
	wOptions->setRelativePosition(ResizeWinFromCenter(0, 0, wOptions->getRelativePosition().getWidth(), wOptions->getRelativePosition().getHeight(), 135));
	wPosSelect->setRelativePosition(ResizeWin(340, 200, 935, 410));
	wCardSelect->setRelativePosition(ResizeWin(320, 100, 1000, 400));
	wCardDisplay->setRelativePosition(ResizeWin(320, 100, 1000, 400));
	wANNumber->setRelativePosition(ResizeWin(550, 200, 780, 295));
	wANCard->setRelativePosition(ResizeWin(430, 170, 840, 370));
	wANAttribute->setRelativePosition(ResizeWin(500, 200, 830, 285));
	wANRace->setRelativePosition(ResizeWin(480, 200, 850, 410));
	wFileSave->setRelativePosition(ResizeWin(510, 200, 820, 320));
	stHintMsg->setRelativePosition(ResizeWin(500, 60, 820, 90));

	ResizeCardinfoWindow(gGameConfig->keep_cardinfo_aspect_ratio);
	for(auto& window : repoInfoGui) {
		window.second.progress2->setRelativePosition(Scale(5, 20 + 15, (300 - 8) * window_scale.X, 20 + 30));
		window.second.history_button2->setRelativePosition(irr::core::recti(ResizeX(200), 5, ResizeX(300 - 5), Scale(20 + 10)));
	}
	stName->setRelativePosition(Scale(10, 10, 287 * window_scale.X, 32));

	auto clearSize = Resize(160, 300 - Scale(7), 260, 325 - Scale(7));
	auto expandSize = Resize(40, 300 - Scale(7), 140, 325 - Scale(7));

	btnClearLog->setRelativePosition(clearSize);
	btnExpandLog->setRelativePosition(expandSize);

	btnClearChat->setRelativePosition(clearSize);
	btnExpandChat->setRelativePosition(expandSize);

	auto lstsSize = Resize(10, 10, infosExpanded ? 1012 : 290, 0);
	lstsSize.LowerRightCorner.Y = expandSize.UpperLeftCorner.Y - Scale(10);

	lstLog->setRelativePosition(lstsSize);
	lstChat->setRelativePosition(lstsSize);

	imageManager.ClearTexture(true);
	btnPSAD->setImage(imageManager.tCover[0]);
	btnPSDD->setImage(imageManager.tCover[0]);

	ShowCardInfo(showingcard, true);

	tabSystem->setRelativePosition({ {}, tabSystem->getParent()->getAbsolutePosition().getSize() });
	auto repos_with_min_x = [x=std::min(tabSystem->getSubpanel()->getRelativePosition().getWidth() - 21, Scale(300))](irr::gui::IGUIElement* elem) {
		auto cur_pos = elem->getRelativePosition();
		cur_pos.LowerRightCorner.X = x;
		elem->setRelativePosition(cur_pos);
	};

	repos_with_min_x(tabSettings.scrSoundVolume);
	repos_with_min_x(tabSettings.scrMusicVolume);
	repos_with_min_x(btnTabShowSettings);

	SetCentered(gSettings.window);

	ResizePhaseButtons();

	auto prev = roomListTable->getSelected();

	roomListTable->setRelativePosition(irr::core::recti(ResizeX(1), chkShowActiveRooms->getRelativePosition().LowerRightCorner.Y + ResizeY(10), ResizeX(1024 - 2), btnLanRefresh2->getRelativePosition().UpperLeftCorner.Y - ResizeY(25)));
	roomListTable->setColumnWidth(0, window_scale.X * Scale(30));  // lock
	roomListTable->setColumnWidth(1, window_scale.X * Scale(110)); // Allowed Cards:
	roomListTable->setColumnWidth(2, window_scale.X * Scale(150)); // Duel Mode:
	roomListTable->setColumnWidth(3, window_scale.X * Scale(50));  // Master Rule
	roomListTable->setColumnWidth(4, window_scale.X * Scale(130)); // Forbidden List:
	roomListTable->setColumnWidth(5, window_scale.X * Scale(115)); // Players:
	roomListTable->setColumnWidth(6, window_scale.X * Scale(355)); // Notes:
	roomListTable->setColumnWidth(7, window_scale.X * Scale(60));  // Status
	roomListTable->addRow(roomListTable->getRowCount());
	roomListTable->removeRow(roomListTable->getRowCount() - 1);
	roomListTable->setSelected(prev);
}
irr::core::recti Game::Resize(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2) const {
	x = x * window_scale.X;
	y = y * window_scale.Y;
	x2 = x2 * window_scale.X;
	y2 = y2 * window_scale.Y;
	return Scale(x, y, x2, y2);
}
irr::core::recti Game::Resize(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 dx, irr::s32 dy, irr::s32 dx2, irr::s32 dy2) const {
	x = x * window_scale.X + dx;
	y = y * window_scale.Y + dy;
	x2 = x2 * window_scale.X + dx2;
	y2 = y2 * window_scale.Y + dy2;
	return Scale(x, y, x2, y2);
}
irr::core::vector2di Game::Resize(irr::s32 x, irr::s32 y, bool reverse) const {
	if(reverse) {
		x = (x / window_scale.X) / gGameConfig->dpi_scale;
		y = (y / window_scale.Y) / gGameConfig->dpi_scale;
	} else {
		x = x * window_scale.X * gGameConfig->dpi_scale;
		y = y * window_scale.Y * gGameConfig->dpi_scale;
	}
	return { x, y };
}

// Resizes the bounds and caps the width if necessary to maintain the provided targetAspectRatio.
// This prevents the GUI element from appearing too wide if its width is overproportional.
irr::core::recti Game::ResizeWithCappedWidth(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, float targetAspectRatio, bool scale) const {
	x *= window_scale.X;
	y *= window_scale.Y;
	x2 *= window_scale.X;
	y2 *= window_scale.Y;

	const auto dx = x2 - x;
	const auto dy = y2 - y;
	const auto incx = static_cast<irr::s32>(dy * targetAspectRatio);
	if(dx > incx) {
		x2 = x + incx;
	} /* else {
		y2 = y + dx / targetAspectRatio;
	} */ // This commented out part is left in case it is ever necessary to adjust the height too to maintain the aspect ratio.

	return scale ? Scale(x, y, x2, y2) : irr::core::recti{ x, y, x2, y2 };
}

irr::core::recti Game::ResizeWin(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, bool chat) const {
	irr::s32 sx = x2 - x;
	irr::s32 sy = y2 - y;
	if(chat) {
		y = window_size.Height - sy;
		x2 = window_size.Width;
		y2 = y + sy;
		return Scale(x, y, x2, y2);
	}
	x = (x + sx / 2) * window_scale.X - sx / 2;
	y = (y + sy / 2) * window_scale.Y - sy / 2;
	x2 = sx + x;
	y2 = sy + y;
	return Scale(x, y, x2, y2);
}
void Game::SetCentered(irr::gui::IGUIElement* elem, bool use_offset) const {
	if(use_offset && (is_building || dInfo.isInDuel))
		elem->setRelativePosition(ResizeWinFromCenter(0, 0, elem->getRelativePosition().getWidth(), elem->getRelativePosition().getHeight(), Scale(155)));
	else
		elem->setRelativePosition(ResizeWinFromCenter(0, 0, elem->getRelativePosition().getWidth(), elem->getRelativePosition().getHeight()));
}
irr::core::recti Game::ResizeElem(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, bool scale) const {
	irr::s32 sx = x2 - x;
	irr::s32 sy = y2 - y;
	x = (x + sx / 2 - 100) * window_scale.X - sx / 2 + 100;
	y = y * window_scale.Y;
	x2 = sx + x;
	y2 = sy + y;
	return scale ? Scale(x, y, x2, y2) : irr::core::recti{x, y, x2, y2};
}
irr::core::recti Game::ResizePhaseHint(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 width) const {
	auto res = Resize(x, y, x2, y2);
	res.UpperLeftCorner.X -= width / 2;
	return res;
}
irr::core::recti Game::ResizeWinFromCenter(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 xoff, irr::s32 yoff) const {
	auto size = driver->getScreenSize();
	irr::core::recti rect(0, 0, size.Width, size.Height);
	auto center = rect.getCenter();
	irr::core::dimension2du sizes((x + x2) / 2, (y + y2) / 2);
	return irr::core::recti((center.X - sizes.Width) + xoff, center.Y - sizes.Height + yoff, center.X + sizes.Width + xoff, center.Y + sizes.Height + yoff);
}
void Game::ValidateName(irr::gui::IGUIElement* obj) {
	std::wstring text = obj->getText();
	const auto oldsize = text.size();
	static constexpr wchar_t chars[] = LR"(<>:"/\|?*)";
	for(auto& forbid : chars)
		text.erase(std::remove(text.begin(), text.end(), forbid), text.end());
	if(text.size() != oldsize)
		obj->setText(text.data());
}
epro::path_string Game::FindScript(epro::path_stringview name, irr::io::IReadFile** retarchive) {
	for(auto& path : script_dirs) {
		if(path == EPRO_TEXT("archives")) {
			if(auto tmp = Utils::FindFileInArchives(EPRO_TEXT("script/"), name)) {
				if(retarchive)
					*retarchive = tmp;
				else
					tmp->drop();
				return path;
			}
		} else {
			auto tmp = path + name.data();
			if(Utils::FileExists(tmp))
				return tmp;
		}
	}
	if(Utils::FileExists(name))
		return name.data();
	return EPRO_TEXT("");
}
static inline void seek(irr::io::IReadFile& file) { file.seek(0); }
static inline void seek(FileStream& file) { file.seekg(0); }
std::vector<char> Game::FindAndReadScript(epro::stringview name) {
	irr::io::IReadFile* tmp{ nullptr };
	auto path = FindScript(Utils::ToPathString(name), &tmp);
	return ReadScript(path, tmp);
}
std::vector<char> Game::ReadScript(epro::path_stringview path, irr::io::IReadFile* archive) {
	auto SkipBom = [](auto& stream) -> auto& {
		char bom[3]{};
		stream.read(bom, 3);
		if(bom[0] != '\xEF' || bom[1] != '\xBB' || bom[2] != '\xBF')
			seek(stream);
		return stream;
	};
	if(archive) {
		SkipBom(*archive);
		std::vector<char> buffer(archive->getSize() - archive->getPos());
		if(archive->read(buffer.data(), buffer.size()) != buffer.size())
			buffer.clear();
		archive->drop();
		return buffer;
	}
	if(path.empty())
		return {};
	FileStream script{ path.data(), FileStream::in | FileStream::binary };
	if(!script.fail())
		return { std::istreambuf_iterator<char>(SkipBom(script)), std::istreambuf_iterator<char>() };
	return {};
}
bool Game::LoadScript(OCG_Duel pduel, epro::stringview script_name) {
	auto buf = FindAndReadScript(script_name);
	return buf.size() && OCG_LoadScript(pduel, buf.data(), static_cast<uint32_t>(buf.size()), script_name.data());
}
OCG_Duel Game::SetupDuel(OCG_DuelOptions opts) {
	opts.cardReader = DataManager::CardReader;
	opts.payload1 = gDataManager;
	opts.scriptReader = ScriptReader;
	opts.payload2 = this;
	opts.logHandler = MessageHandler;
	opts.payload3 = this;
	opts.enableUnsafeLibraries = 1;
	OCG_Duel pduel = nullptr;
	OCG_CreateDuel(&pduel, &opts);
	LoadScript(pduel, "constant.lua");
	LoadScript(pduel, "utility.lua");
	for(const auto& script : init_scripts) {
		auto buf = ReadScript(script);
		if(buf.size())
			OCG_LoadScript(pduel, buf.data(), static_cast<uint32_t>(buf.size()), Utils::ToUTF8IfNeeded(script).data());
	}
	return pduel;
}
int Game::ScriptReader(void* payload, OCG_Duel duel, const char* name) {
	return static_cast<Game*>(payload)->LoadScript(duel, name);
}
void Game::MessageHandler(void* payload, const char* string, int type) {
	Game* game = static_cast<Game*>(payload);
	std::stringstream ss(string);
	std::string str;
	while(std::getline(ss, str)) {
		auto pos = str.find('\r');
		if(str.size() && pos != std::string::npos)
			str.erase(pos);
		game->AddDebugMsg(str);
		if(type > 1)
			epro::print("{}\n", str);
	}
}
void Game::UpdateDownloadBar(int percentage, int cur, int tot, const char* filename, bool is_new, void* payload) {
	Game* game = static_cast<Game*>(payload);
	std::lock_guard<epro::mutex> lk(game->progressStatusLock);
	auto& status = game->progressStatus;
	status.progressBottom = percentage;
	game->updateProgressBottom->setProgress(percentage);
	if((status.newFile |= is_new) == true)
		status.progressText = epro::format(L"{}\n{}",
										  epro::format(gDataManager->GetSysString(1462), BufferIO::DecodeUTF8(filename)),
										  epro::format(gDataManager->GetSysString(1464), cur, tot));
}
void Game::UpdateUnzipBar(unzip_payload* payload) {
	UnzipperPayload* unzipper = static_cast<UnzipperPayload*>(payload->payload);
	Game* game = static_cast<Game*>(unzipper->payload);
	std::lock_guard<epro::mutex> lk(game->progressStatusLock);
	auto& status = game->progressStatus;
	// current archive
	if((status.newFile |= payload->is_new) == true) {
		status.progressText = epro::format(L"{}\n{}",
										  epro::format(gDataManager->GetSysString(1463), Utils::ToUnicodeIfNeeded(unzipper->filename)),
										  epro::format(gDataManager->GetSysString(1464), unzipper->cur, unzipper->tot));
		status.subProgressText = epro::format(gDataManager->GetSysString(1465), Utils::ToUnicodeIfNeeded(payload->filename));
	}
	status.progressTop = static_cast<irr::s32>(((double)payload->cur / (double)payload->tot) * 100);
	// current file in archive
	status.progressBottom = payload->percentage;
}
void Game::PopulateResourcesDirectories() {
	if(Utils::FileExists(EPRO_TEXT("./init.lua")))
		init_scripts.push_back(EPRO_TEXT("./init.lua"));
	script_dirs.push_back(EPRO_TEXT("./expansions/script/"));
	auto expansions_subdirs = Utils::FindSubfolders(EPRO_TEXT("./expansions/script/"));
	script_dirs.insert(script_dirs.end(), std::make_move_iterator(expansions_subdirs.begin()), std::make_move_iterator(expansions_subdirs.end()));
	script_dirs.push_back(EPRO_TEXT("archives"));
	script_dirs.push_back(EPRO_TEXT("./script/"));
	auto script_subdirs = Utils::FindSubfolders(EPRO_TEXT("./script/"));
	script_dirs.insert(script_dirs.end(), std::make_move_iterator(script_subdirs.begin()), std::make_move_iterator(script_subdirs.end()));
	pic_dirs.push_back(EPRO_TEXT("./expansions/pics/"));
	pic_dirs.push_back(EPRO_TEXT("archives"));
	pic_dirs.push_back(EPRO_TEXT("./pics/"));
	cover_dirs.push_back(EPRO_TEXT("./expansions/pics/cover/"));
	cover_dirs.push_back(EPRO_TEXT("archives"));
	cover_dirs.push_back(EPRO_TEXT("./pics/cover/"));
	field_dirs.push_back(EPRO_TEXT("./expansions/pics/field/"));
	field_dirs.push_back(EPRO_TEXT("archives"));
	field_dirs.push_back(EPRO_TEXT("./pics/field/"));
}

void Game::PopulateLocales() {
	locales.clear();
	for(auto& locale : Utils::FindSubfolders(EPRO_TEXT("./config/languages/"), 1, false)) {
		locales.emplace_back(locale, std::vector<epro::path_string>());
	}
}

void Game::ApplyLocale(size_t index, bool forced) {
	static size_t previndex = 0;
	if(index > locales.size())
		return;
	if(previndex == index && !forced)
		return;
	previndex = index;
	gDataManager->ClearLocaleStrings();
	gDataManager->ClearLocaleTexts();
	if(index > 0) {
		try {
			gGameConfig->locale = locales[index - 1].first;
			auto locale = epro::format(EPRO_TEXT("./config/languages/{}"), gGameConfig->locale);
			for(auto& file : Utils::FindFiles(locale, { EPRO_TEXT("cdb") })) {
				gDataManager->LoadLocaleDB(epro::format(EPRO_TEXT("{}/{}"), locale, file));
			}
			gDataManager->LoadLocaleStrings(epro::format(EPRO_TEXT("{}/strings.conf"), locale));
			auto& extra = locales[index - 1].second;
			bool refresh_db = false;
			for(auto& path : extra) {
				for(auto& file : Utils::FindFiles(path, { EPRO_TEXT("cdb") }, 0))
					refresh_db = gDataManager->LoadLocaleDB(path + file) || refresh_db;
				gDataManager->LoadLocaleStrings(path + EPRO_TEXT("strings.conf"));
			}
			if(refresh_db && is_building && deckBuilder.results.size())
				deckBuilder.StartFilter(true);
		}
		catch(...) {
			return;
		}
	} else
		gGameConfig->locale = EPRO_TEXT("en");
	ReloadElementsStrings();
}

}
