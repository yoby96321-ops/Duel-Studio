#pragma once
// Included in game.cpp's private UI namespace.
constexpr int SeasonOpen=StudioSeasonEntry,SeasonBack=191261,SeasonScenario=191262;
irr::gui::IGUIWindow* seasonWindow=nullptr;
int seasonScenario=1,seasonPage=0;
struct SeasonPage {
    std::wstring title;
    std::vector<std::vector<std::wstring>> table;
    std::array<std::wstring,2> notes;
};
std::array<SeasonPage,3> seasonReport;
bool seasonLoaded=false;
void loadSeasonModel(){
    seasonLoaded=false;
    try{
        FileStream f{EPRO_TEXT("./studio/season-research.json"),FileStream::in};
        if(f.fail())return;
        nlohmann::json j; f>>j;
        if(j.at("schema")!=1 || j.at("pages").size()!=3)return;
        auto str=[](const nlohmann::json& v){return BufferIO::DecodeUTF8(v.get<std::string>());};
        int sizes[]={11,8,6};
        for(int i=0;i<3;++i){
            auto& r=seasonReport[i];const auto& p=j.at("pages").at(i);
            if(p.at("table").size()!=size_t(sizes[i]))return;
            r.title=str(p.at("title"));r.table.clear();
            for(const auto& line:p.at("table")){
                if(line.size()!=(i==2?4u:5u))return;
                r.table.emplace_back();
                for(const auto& v:line)r.table.back().push_back(str(v));
            }
            for(int k=0;k<2;++k)r.notes[k]=str(p.at("notes").at(k));
        }
        seasonLoaded=true;
    }catch(const std::exception&){}
}
struct SeasonRing {
    struct Span { int x,y,end; unsigned index; };
    std::vector<Span> spans;
    std::array<int,7> previous{};
    int radius=0;
    void draw(irr::video::IVideoDriver* driver,int cx,int cy,int r,const std::array<int,7>& shares) {
        if(radius!=r || previous!=shares) {
            radius=r;
            previous=shares;
            spans.clear();
            for(int y=-r;y<=r;++y) {
                int start=-r;
                unsigned prior=7;
                for(int x=-r;x<=r+1;++x) {
                    const int d=x*x+y*y;
                    unsigned index=7;
                    if(d<=r*r && d>=r*r*34/100) {
                        double angle=std::atan2(double(x),double(-y))/6.283185307179586;
                        if(angle<0) angle+=1;
                        int value=int(angle*1000);
                        index=0;
                        while(index<6 && value>=shares[index]) value-=shares[index++];
                    }
                    if(index==prior) continue;
                    if(prior<7) spans.push_back({start,y,x,prior});
                    start=x;
                    prior=index;
                }
            }
        }
        for(const auto& row:spans)
            driver->draw2DRectangle(seasonColors[row.index],{cx+row.x,cy+row.y,cx+row.end,cy+row.y+1});
    }
};
void drawSeason(Game& game) {
    if(!seasonWindow || !seasonWindow->isVisible()) return;
    const auto area=seasonWindow->getAbsolutePosition();
    if(area.getWidth()<game.Scale(810) || area.getHeight()<game.Scale(500)) return;
    const auto origin=area.UpperLeftCorner;
    auto box=[&](int x,int y,int w,int h) {
        return irr::core::recti(origin.X+game.Scale(x),origin.Y+game.Scale(y),
            origin.X+game.Scale(x+w),origin.Y+game.Scale(y+h));
    };
    auto label=[&](const std::wstring& s,int x,int y,int w,unsigned color=0xfff5f8ff) {
        game.guiFont->draw(s.c_str(),box(x,y,w,26),color,true,true);
    };
    if(seasonPage<3){
        auto* dr=game.driver;
        dr->draw2DRectangle(0xff101a2c,box(10,34,840,411));
        if(!seasonLoaded){label(L"模型檔案無法讀取，請檢查 studio/season-research.json",20,204,820);return;}
        const auto& data=seasonReport[seasonPage];
        label(data.title,15,41,830,0xff80e9d3);
        int boundaries[][6]={{18,232,430,560,699,844},{16,278,396,516,644,844},{16,301,455,626,844,844}};
        auto x=boundaries[seasonPage];
        int step=seasonPage==0?26:seasonPage==1?36:47;
        for(size_t i=0;i<data.table.size();i++){
            const int y=76+int(i)*step;
            if(i%2==0)dr->draw2DRectangle(i?0xff18263d:0xff293b58,box(16,y,828,step-1));
            if(!seasonPage && i==6)dr->draw2DRectangle(0xff6483a5,box(16,y,828,1));
            const auto& row=data.table[i];
            for(size_t k=0;k<row.size();k++){
                unsigned color=!i?0xff9ddcff:!k?(seasonPage==0 && i>5?0xffffcf88:0xff7ee7cc):0xfff1f6ff;
                if(i && seasonPage==1 && (k==1||k==3))color=row[k][0]==L'-'?0xffffaa93:0xff8febc7;
                label(row[k],x[k],y+(step-26)/2,x[k+1]-x[k],color);
            }
        }
        label(data.notes[0],15,374,830,0xffffd390);
        label(data.notes[1],15,406,830,0xffc6d4e9);
        return;
    }
    auto pct=[](int v) {return epro::format(L"{}.{}%",v/10,v%10);};
    // YGO 資訊站, season-meta-source-v3.json, 2026.10 OCG through Dec 6.
    constexpr int n=711;
    constexpr int counts[]={125,75,53,53,50,1,354};
    constexpr const wchar_t* names[]={L"耀聖",L"升月",L"亞馬遜",L"混沌",L"三幻魔",L"青眼系",L"其他"};
    // PRIDE AND SOUL scenarios from season-tests/recent.json.
    constexpr int blueEyes[]={8,13,28};
    constexpr const wchar_t* scenario[]={L"保守",L"基準",L"樂觀"};
    const int predicted=blueEyes[seasonScenario];
    std::array<int,7> observed{},future{};
    // Trend sample is a separate dated subset. Never add it to n.
    // Shrink October-to-November changes toward the whole-season mix.
    std::array<double,7> mass{};
    double total=0;
    for(int i=0;i<7;++i) {
        observed[i]=int(std::lround(1000.*counts[i]/n));
        if(i==5) continue;
        double trend=0;
        if(i<5) {
            const double early=(studioMonthly[0][i]+2.)/(106+14.);
            const double late=(studioMonthly[1][i]+2.)/(88+14.);
            trend=std::clamp(std::log(late/early),-0.8,0.8);
        }
        mass[i]=counts[i]*std::exp(trend*(0.10+0.1*seasonScenario));
        total+=mass[i];
    }
    int remaining=1000;
    for(int i=0;i<6;++i) {
        future[i]=i==5?predicted:int(std::lround((1000-predicted)*mass[i]/total));
        remaining-=future[i];
    }
    future[6]=remaining;
    observed[6]=1000;
    for(int i=0;i<6;++i) observed[6]-=observed[i];
    auto* driver=game.driver;
    driver->draw2DRectangle(0xff101a2c,box(10,34,840,411));
    label(L"本季上位占比",12,48,248,0xff83e7ff);
    label(L"下季占比情境",600,48,248,0xffffd390);
    label(L"2026.10  OCG",12,76,248,0xffb4c4de);
    label(L"2027.01  OCG",600,76,248,0xffb4c4de);
    static SeasonRing rings[2];
    for(int i=0;i<2;++i) {
        const int center=i?724:136;
        rings[i].draw(driver,origin.X+game.Scale(center),origin.Y+game.Scale(222),game.Scale(108),i?future:observed);
        label(i?scenario[seasonScenario]:L"711 副",center-60,196,120);
        label(i?L"規則情境":L"上位牌組",center-60,222,120,0xffacbddd);
    }
    label(L"牌組系列",276,62,100);
    label(L"本季",380,62,68);
    label(L"下季",450,62,68);
    label(L"變動",520,62,64);
    for(int i=0;i<7;++i) {
        const int y=96+35*i;
        driver->draw2DRectangle(seasonColors[i],box(277,y+6,13,13));
        label(names[i],292,y,86);
        label(pct(observed[i]),380,y,68,0xffc7d7ef);
        label(pct(future[i]),450,y,68);
        const int diff=future[i]-observed[i];
        label(diff?epro::format(L"{}{}.{}",diff>0?L"+":L"−",std::abs(diff)/10,std::abs(diff)%10):L"—",
            520,y,64,diff>0?0xff62e3bd:diff<0?0xffffae91:0xff8095b0);
    }
    label(epro::format(L"青眼系  {}  →  {}   ｜   假設禁限表不變，依 7 張公開新卡評分推估",pct(observed[5]),pct(predicted)),15,350,830,0xffffdb98);
    label(L"前五系列參考 10、11 月共 194 副上位牌表的占比趨勢，變動單位為百分點。",15,379,830,0xffc7d7ef);
    label(L"YGO 資訊站  ·  截至 2026/12/06 的上位牌組樣本  ·  PRIDE AND SOUL 新卡情境",15,408,830,0xff9bb3d4);
}
