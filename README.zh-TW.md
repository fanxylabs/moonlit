<p align="center"><a href="https://moonlit.fanxy.ca/"><img src="docs/intro/images/moon-zht.webp" alt="月亮從 Fanxy Moonlit 上方升起：先是原片的 12 張畫面，再是 30 張和 60 張，藍色的是補出來的"></a></p>

<p align="center"><sub>點一下月亮，到我們的網站自己切換 24、60 和 120 幀。</sub></p>

<h1 align="center">電影缺的畫面，Fanxy Moonlit 幫你補上</h1>

<p align="center">Windows 10 和 11 上的免費影片播放器。你看片的同時，AI 會補出兩張畫面之間的動作，<br>一頓一頓的橫移鏡頭，就變得順暢。</p>

<p align="center"><a href="../../releases/latest"><img src="docs/intro/images/download-zht.svg" height="48" alt="下載 Windows 版"></a></p>

<p align="center">▶ <a href="https://youtu.be/juy6WJb0rLs">看示範影片</a>（54 秒，在 YouTube 上）</p>

<p align="center"><a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a> · <b>繁體中文</b> · <a href="README.ja.md">日本語</a></p>

<p align="center"><a href="#需要什麼">需要什麼</a> · <a href="../../issues">回報問題</a></p>

## 24 幀、60 幀、120 幀

電影每秒 24 幀，Moonlit 可以補到 60 幀或 120 幀。下面是同一個一秒多的鏡頭，放慢以後，任何螢幕都看得出差別：

<details open>
<summary><b>四分之一速度</b></summary>
<br>

![同一個鏡頭的慢動作：24 幀一格一格地跳，60 幀順了很多，120 幀像在滑動](docs/intro/images/slow.webp)

</details>

<details>
<summary><b>原速</b>：上面 24 幀，下面 60 幀</summary>
<br>

![同一個鏡頭的正常速度，上面 24 幀，下面 60 幀](docs/intro/images/motion.webp)

螢幕有 120 Hz 或更高的話，可以看[三種幀率的原速影片](docs/intro/images/compare-120fps.mp4?raw=true)（2.5 MB）。

</details>

在播放器裡只是一個開關。AI 補幀需要 NVIDIA RTX 顯示卡，第一次使用要下載一個元件。

## 控制列會走開，畫面留給你

![玻璃控制列出現，打開「畫面」面板，隨後都消失](docs/intro/images/controls-zht.webp)

動一下滑鼠，一整塊玻璃浮出來；停下，它就消失。和畫面有關的都在一個小面板裡：

- **補幀**：補到每秒 60 或 120 幀。
- **RTX 超解析度**：小影片放到大螢幕上看。**RTX HDR**：一般影片在 HDR 螢幕上看。
- **去除顆粒**，還有亮度、播放速度和畫面旋轉。

所有增強預設關閉，你打開才生效。點一下**原片**，馬上回到沒動過的畫面。

## 記得你看到哪裡

<p>
<img src="docs/intro/images/start-zht.jpg" width="49%" alt="開始畫面，提示繼續看上次的影片">
<img src="docs/intro/images/playlist-zht.jpg" width="49%" alt="播放清單在影片旁邊，每部影片有一個小月亮">
</p>

打開 Moonlit，上次的影片就停在你離開的地方。播放清單在畫面旁邊打開，從不蓋在上面；每部影片旁邊有一個小月亮，看得越多越圓。選過的音軌和字幕，下一集照樣用。這些紀錄只留在你的電腦裡。

![小月亮隨著觀看慢慢變圓：沒看過、看了一點、一半、快看完、看完](docs/intro/images/phases-zht.svg)

## 還沒坐穩，片子就開了

![從開啟影片到看見畫面：Fanxy Moonlit 0.85 秒，mpv 1.02 秒，電影與電視 1.17 秒，PotPlayer 2.68 秒](docs/intro/images/chart-zht.jpg)

<sub>RTX 2080 SUPER，1080p 影片，每個程式各開 5 次。<a href="#measurements">全部實測數據</a></sub>

## 月光、櫻花、楓葉

![「畫面」面板的三種主題：月光、櫻花和楓葉](docs/intro/images/themes-zht.jpg)

內建三種主題。想要自己的顏色，寫一個小文字檔就行。

## 下載

**[下載最新版](../../releases/latest)**，免費，沒有廣告，不用註冊。

- **`setup.exe`**：安裝版，只裝給你自己用，不需要系統管理員權限。
- **`portable.zip`**：免安裝版，解壓縮後打開 `moonlit.exe`。

現在是測試版。檔案還沒有數位簽章，Windows 可能提示「未知的發行者」：點 **其他資訊**，再點 **仍要執行**。想確認檔案沒有被改過，可以和下載頁的 `SHA256.txt` 比對。

## 需要什麼

64 位元的 Windows 10（22H2）或 Windows 11。沒有 NVIDIA 顯示卡也能播放，下面這些功能要求高一些：

| | 需要 |
|---|---|
| AI 補幀 | NVIDIA RTX 20、30、40 或 50 系列，另外下載 340 到 500 MB 的元件，播放器會依顯示卡選好 |
| 不下載元件的補幀 | NVIDIA RTX 30、40 或 50 系列 |
| RTX 超解析度 | NVIDIA RTX 顯示卡，並在 NVIDIA App 裡打開 RTX 影片增強 |
| RTX HDR | 同上，還要一台 HDR 螢幕 |

**目前試過的**

- **RTX 4090**：全部功能。
- **RTX 2080 SUPER**：AI 補幀到 60 幀和去除顆粒可以用；RTX 超解析度沒有生效，RTX HDR 還沒有試。
- **RTX 30、50 系列和 AMD 顯示卡**：還沒有試過。
- **Windows 10**：只在沒有顯示卡的虛擬機器裡試過播放。

第一次用 AI 補幀要準備幾分鐘，期間影片照常播放。電腦跟不上時，Moonlit 會自己降一級，並告訴你。

## 還有這些

- **格式**：MKV、MP4、MOV、AVI、WebM、TS、M2TS 等，支援 HDR10 和 HLG。
- **藍光原盤資料夾**：把沒有加密的原盤資料夾拖進來就播正片，有章節和音軌、字幕語言。不支援原盤選單和 ISO 檔。
- **相機素材**：支援 Log，也能用自己的 `.cube` LUT。
- **連結**：影片檔的直接連結和 `.m3u8`，可以邊看邊下載。裝上選用元件後能打開很多影片網站的頁面，有些網站有時會拒絕。
- **常用工具**：章節、進度列預覽、擷取畫面、逐幀、重複一段、旋轉畫面、小視窗。
- **介面語言**：繁體中文、简体中文、English、日本語。

<details>
<summary><b>快速鍵</b></summary>

| 按鍵 | 作用 |
|---|---|
| <kbd>空白鍵</kbd> | 播放、暫停 |
| <kbd>←</kbd> <kbd>→</kbd> | 倒退、快轉 |
| <kbd>↑</kbd> <kbd>↓</kbd> | 音量 |
| <kbd>F</kbd> | 全螢幕 |
| <kbd>L</kbd> | 播放清單 |
| <kbd>P</kbd> | 小視窗 |
| <kbd>A</kbd> <kbd>S</kbd> | 切換音軌、切換字幕 |
| <kbd>C</kbd> | 擷取畫面 |
| <kbd>I</kbd> | 播放詳情 |

完整的清單在 **設定 → 快速鍵**。

</details>

<a id="measurements"></a>
<details>
<summary><b>實測數據</b></summary>

**開啟影片。** RTX 2080 SUPER，1080p H.264，每個程式各開 5 次。PotPlayer 是剛複製過去、全新設定的。第一次開啟，Moonlit 用 1.18 秒，「電影與電視」1.41 秒，mpv 1.50 秒，PotPlayer 3.52 秒。

**記憶體。** 同一台電腦、同樣的影片，視窗最大化，都用顯示卡解碼，和預設設定的 mpv 對比：

| | Moonlit | mpv |
|---|---|---|
| 記憶體，1080p | **206 MB** | 229 MB |
| 記憶體，4K HDR 60 幀 | **490 MB** | 709 MB |
| 顯示記憶體，1080p | **302 MB** | 321 MB |
| 顯示記憶體，4K HDR 60 幀 | **831 MB** | 1091 MB |

在更早的一次測試裡，MPC-BE 和 PotPlayer 的顯示記憶體更少：播放 4K HDR 是 850 MB 和 700 MB，當時 Moonlit 用得比現在多。打開畫面增強會多佔一些：4K HDR 用 AI 補幀到 120 幀，約需 1730 MB 顯示記憶體。

**補幀。** 從八段影片裡抽掉一半畫面，再看各個軟體補出來的和真正的畫面差多少。Moonlit 的 AI 和 SVP 4 Pro 的 AI 模式一樣接近原片，而且更清晰：原片為 1，Moonlit 是 0.96，SVP 是 0.90。其中四段也用來調整過 Moonlit。

**本頁的對比圖。** 在 RTX 4090 上用 AI 補幀，以 240 Hz 直接錄自 Moonlit 的視窗。數出來每秒有 24.0、60.0 和 120.1 張不同的畫面，沒有掉幀。

<sub>2026 年 12 月。記憶體和補幀：RTX 4090 和 Core i9-13900KF，Moonlit 開發版。測試次數不多，小的差別不算數。</sub>

</details>

## 致謝

Fanxy Moonlit 建立在 [mpv](https://mpv.io) 和 [FFmpeg](https://ffmpeg.org) 之上，AI 補幀使用 [RIFE](https://github.com/hzwer/Practical-RIFE)。Moonlit 可以免費使用，見[使用條款](LICENSE.txt)（英文）；其他人做的部分按[各自的授權](licenses/THIRD-PARTY.md)使用，我們改過的 mpv 原始碼和每次的下載放在一起。Moonlit 不是 NVIDIA 的產品，也沒有得到它的認可。

<sub>本頁畫面來自 *Tears of Steel*（© Blender Foundation，[mango.blender.org](https://mango.blender.org)）和 *Big Buck Bunny*（© 2008 Blender Foundation，[peach.blender.org](https://peach.blender.org)），均採用 [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。畫面經過裁切和縮小，章節名是我們加的，對比圖裡有 Moonlit 補出來的畫面。</sub>
