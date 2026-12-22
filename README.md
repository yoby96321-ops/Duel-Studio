# 決鬥研習室 · Duel Studio

資料科學第五組在 EDOPro 41.0.2 和 WindBot 上開發的 Windows 研究專題，涵蓋開局與局內勝率、賽季分析、牌組訓練與賽事推演。

[下載 Windows 壓縮檔](https://github.com/yoby96321-ops/Duel-Studio/releases/latest/download/Duel-Studio-Windows.zip) · [發行紀錄](https://github.com/yoby96321-ops/Duel-Studio/releases)

## 安裝

1. 準備 Windows、含 WindBot 的 [EDOPro 41.0.2](https://github.com/ProjectIgnis/EDOPro)、.NET Framework 4.8 和 Python 3.11。請使用 Python 官方安裝程式的目前使用者預設路徑，以供遊戲內按鈕啟動 Python。
2. 完整解壓 Windows ZIP，於解壓目錄開啟 PowerShell。下列第一個路徑請換成本機 EDOPro 資料夾，第二個路徑請選新的空白位置。

```powershell
py -3.11 -m pip install -r requirements.txt
py -3.11 install.py "D:\EDOPro" --output "D:\DuelStudio"
```

3. 開啟新資料夾中的 Start.cmd。安裝程式從指定的 EDOPro 複製核心、卡庫、腳本、音效、字型、介面資源及 WindBot 相依套件。需要繁中介面時，原安裝請先備妥 Chinese-Traditional-TW 語言包。卡圖可自行從有權使用的來源放進 app/pics。預覽卡須有相符版本的卡庫和腳本。
4. 在「賽季分析」查看三頁模型結果。牌組編輯有 20 副專屬牌組和 6 副研究牌組。賽事影片功能需要網路和可用的影片來源，部分轉檔需 FFmpeg。未公開的對局資訊由模擬器推演。

## 研究結果

單卡判斷勝率是否提升，逐年驗證命中 27/42。賽季前五在十季命中 28/50，沿用上季前五命中 27/50。新卡表情境可能涵蓋季初未知的卡。2027.01 暫沿用 2026.10 禁限表。

![單卡回測](research/launch/v2/scatter.png)
![十季前五](research/launch/v2/quarters.png)
![自然洗牌配對](research/launch/v2/forest.png)

## 程式碼與建置

- native/ForecastStage 包含客戶端、勝率與賽季頁面。native/TacticsQA 包含訓練和比賽用的固定種子核心。native/core 保存決鬥核心原始碼。
- windbot 和 bot-training 包含機器人策略及路線學習原始碼。app/studio 包含分析、影片與訓練工具，app/WindBot 收錄牌表和訓練權重。
- research 收錄研究用程式碼與彙整結果。完整課程用卡片快照、逐局紀錄和賽事網頁由研究者另存，公開包使用已算好的預測結果。
- 建置需依上游專案安裝 32 位 MinGW 和 EDOPro 的相依程式庫，並備妥 libevent、Irrlicht、clzma 等依賴。在每個 native 階段的 build 子目錄執行 mingw32-make -f ygoprodll.make config=release_win32。TacticsQA 的 ab_duel、autoplay 和 reenact 對應各自的 make 檔。WindBot 使用 Visual Studio 建置 WindBot.sln，需補齊上游 SQLite 組件。發行包採專題現有編譯環境，另移除官方客戶端圖示後重新連結。

## 授權與來源

本專題為非官方修改版。原作者版權和 AGPL、GPL 及相依元件條款請參閱 [EDOPro 授權](native/ForecastStage/LICENSE)、[WindBot 授權](windbot/LICENSE) 和各目錄的 COPYING、notices。牌圖、卡片文字資料庫與影音素材由使用者自行提供。

