#pragma once
#include <cstdint>
#include <cstddef>

namespace ygo {
struct StudioReplayNote {
	const wchar_t* purpose{};
	const wchar_t* cost{};
	const wchar_t* risk{};
};
inline constexpr uint64_t StudioReplayLE(const uint8_t* data, size_t count) {
	uint64_t result=0;
	for(size_t i=0;i<count;++i)
		result |= uint64_t(data[i]) << (8*i);
	return result;
}
struct StudioReplayLink {
	uint32_t card{}, effectCard{}, effect{}, index{};
	uint8_t player{255};
};
inline StudioReplayLink ReadStudioReplayLink(const uint8_t* data,size_t length,bool compat) {
	const size_t desc=compat ? 11 : 20, descSize=compat ? 4 : 8;
	if(length < (compat ? 16u : 32u)) return {};
	const auto effect=StudioReplayLE(data+desc,descSize);
	return {uint32_t(StudioReplayLE(data,4)),uint32_t(effect>>(compat?4:20)),
	        uint32_t(effect & (compat?0xf:0xfffff)),uint32_t(StudioReplayLE(data+desc+descSize,compat?1:4)),
	        data[compat?8:14]};
}
inline StudioReplayNote ExplainStudioReplayLink(uint32_t card,uint32_t effectCard,uint32_t effect) {
	// A Lua string ID must identify this exact effect. Simple one-effect cards
	// can be explained without it; never use another card's description.
	switch(card) {
	case 14558127: case 14558128: return {L"阻止對手從牌組拿牌、叫怪或送墓",L"捨棄這張卡"};
	case 97268402: case 97268403: case 97268404: return {L"暫時無效對手場上怪獸",L"把這張卡從手牌送墓"};
	case 73642296: case 73642297: return {L"阻止涉及墓地移動的效果",L"捨棄這張卡"};
	case 23434538: return {L"對手特殊召喚時可以抽牌",L"把這張卡從手牌送墓"};
	case 10045474: return {L"暫時無效對手場上怪獸"};
	case 24224830: return {L"除外對手墓地怪獸並壓制同名效果",nullptr,L"自己的同名怪獸效果也可能被無效"};
	case 27345070: return {L"把同系列怪獸從墓地回收或叫回場上",L"支付 500 LP"};
	case 42141493: return {L"對手從牌組或額外牌組特殊召喚時可以抽牌",L"捨棄這張卡"};
	case 84192580: return {L"對手從手牌召喚時可以抽牌",L"捨棄這張卡"};
	}
	if(card!=effectCard && !(card==27420824 && effectCard==27420823)) return {};
	switch(effectCard) {
	case 80181649:
		if(effect==0) return {L"從牌組找一張 K9 怪獸"};
		if(effect==1) return {L"從牌組或墓地覆蓋 K9 速攻魔法"};
		break;
	case 47960073:
		if(effect==1) return {L"從牌組叫出非機械族 K9 怪獸",nullptr,L"該怪獸在場時，額外牌組只可叫 K9"};
		if(effect==2) return {L"查看對手手牌",L"把己方一張表側 K9 卡送墓"};
		break;
	case 92248362:
		if(effect==1) return {L"從手牌補一隻 K9 怪獸到場上"};
		if(effect==2) return {L"把另一張 K9 卡從牌組送墓"};
		break;
	case 91025875:
		if(effect==0) return {L"從手牌或墓地補一隻怪獸",nullptr,L"離場時會被除外"};
		if(effect==1) return {L"在對手回合用這張卡進行超量召喚"};
		break;
	case 27420823:
		if(effect==0) return {L"從牌組找一張 K9 卡",L"取除 1 個超量素材"};
		if(effect==1) return {L"無效對手在手牌或墓地發動的怪獸效果",L"取除 1 個超量素材"};
		break;
	case 31286915:
		if(effect==0) return {L"把對手的墓地或除外卡洗回牌組"};
		if(effect==1) return {L"無效對手怪獸效果，然後破壞全場",L"取除 2 個超量素材",L"己方場上的卡也會被破壞"};
		break;
	case 67515699:
		if(effect==0) return {L"破壞場上一隻怪獸",L"取除 1 個超量素材"};
		break;
	case 9091064:
		if(effect==0) return {L"從手牌補一隻怪獸到場上"};
		if(effect==2) return {L"改變場上一隻怪獸的表示形式",L"公開手中 1 隻炎屬性怪獸"};
		if(effect==3) return {L"從牌組找這張以外的同系列卡",L"公開手中 2 隻炎屬性怪獸"};
		break;
	case 29280200:
		if(effect==0) return {L"從牌組找同系列的魔法或陷阱"};
		break;
	case 29302858:
		if(effect==0) return {L"從牌組找同系列的非戰士族怪獸"};
		break;
	}
	return {};
}
}
