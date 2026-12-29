<p align="center"><a href="https://moonlit.fanxy.ca/"><img src="docs/intro/images/moon-zh.webp" alt="月亮从 Fanxy Moonlit 上方升起：先是原片的 12 张画面，再是 30 张和 60 张，蓝色的是补出来的"></a></p>

<p align="center"><sub>点一下月亮，到我们的网站自己切换 24、60 和 120 帧。</sub></p>

<h1 align="center">电影缺的画面，Fanxy Moonlit 帮你补上</h1>

<p align="center">Windows 10 和 11 上的免费视频播放器。你看片的同时，AI 会补出两张画面之间的动作，<br>一顿一顿的横移镜头，就变得顺滑。</p>

<p align="center"><a href="../../releases/latest"><img src="docs/intro/images/download-zh.svg" height="48" alt="下载 Windows 版"></a></p>

<p align="center">▶ <a href="https://youtu.be/juy6WJb0rLs">看演示视频</a>（54 秒，在 YouTube 上）</p>

<p align="center"><a href="README.md">English</a> · <b>简体中文</b> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><a href="#需要什么">需要什么</a> · <a href="../../issues">反馈问题</a></p>

## 24 帧、60 帧、120 帧

电影每秒 24 帧，Moonlit 可以补到 60 帧或 120 帧。下面是同一个一秒多的镜头，放慢以后，任何屏幕都看得出差别：

<details open>
<summary><b>四分之一速度</b></summary>
<br>

![同一个镜头的慢动作：24 帧一格一格地跳，60 帧顺了很多，120 帧像在滑动](docs/intro/images/slow.webp)

</details>

<details>
<summary><b>原速</b>：上面 24 帧，下面 60 帧</summary>
<br>

![同一个镜头的正常速度，上面 24 帧，下面 60 帧](docs/intro/images/motion.webp)

屏幕有 120 Hz 或更高的话，可以看[三种帧率的原速视频](docs/intro/images/compare-120fps.mp4?raw=true)（2.5 MB）。

</details>

在播放器里只是一个开关。AI 插帧需要 NVIDIA RTX 显卡，第一次用要下载一个组件。

## 控制条会走开，画面留给你

![玻璃控制条出现，打开“画面”面板，随后都消失](docs/intro/images/controls-zh.webp)

动一下鼠标，一整块玻璃浮出来；停下，它就消失。和画面有关的都在一个小面板里：

- **插帧**：补到每秒 60 或 120 帧。
- **RTX 超分**：小视频放到大屏幕上看。**RTX HDR**：普通视频在 HDR 屏幕上看。
- **去颗粒**，还有亮度、播放速度和画面旋转。

所有增强默认关闭，你打开才生效。点一下**原片**，马上回到没动过的画面。

## 记得你看到哪里

<p>
<img src="docs/intro/images/start-zh.jpg" width="49%" alt="开始画面，提示继续看上次的影片">
<img src="docs/intro/images/playlist-zh.jpg" width="49%" alt="播放列表在影片旁边，每个视频有一个小月亮">
</p>

打开 Moonlit，上次的影片就停在你离开的地方。播放列表在画面旁边打开，从不盖在上面；每个视频旁边有一个小月亮，看得越多越圆。选过的音轨和字幕，下一集照样用。这些记录只留在你的电脑里。

![小月亮随着观看慢慢变圆：没看过、看了一点、一半、快看完、看完](docs/intro/images/phases-zh.svg)

## 还没坐稳，片子就开了

![从打开影片到看见画面：Fanxy Moonlit 0.85 秒，mpv 1.02 秒，电影和电视 1.17 秒，PotPlayer 2.68 秒](docs/intro/images/chart-zh.jpg)

<sub>RTX 2080 SUPER，1080p 影片，每个程序各开 5 次。<a href="#measurements">全部实测数据</a></sub>

## 月光、樱花、枫叶

![“画面”面板的三种主题：月光、樱花和枫叶](docs/intro/images/themes-zh.jpg)

自带三种主题。想要自己的颜色，写一个小文本文件就行。

## 下载

**[下载最新版](../../releases/latest)**，免费，没有广告，不用注册。

- **`setup.exe`**：安装版，只装给你自己用，不需要管理员权限。
- **`portable.zip`**：免安装版，解压后打开 `moonlit.exe`。

现在是测试版。文件还没有数字签名，Windows 可能提示“未知发布者”：点 **更多信息**，再点 **仍要运行**。想确认文件没有被改过，可以和下载页的 `SHA256.txt` 对比。

## 需要什么

64 位的 Windows 10（22H2）或 Windows 11。没有 NVIDIA 显卡也能播放，下面这些功能要求高一些：

| | 需要 |
|---|---|
| AI 插帧 | NVIDIA RTX 20、30、40 或 50 系，另外下载 340 到 500 MB 的组件，播放器会按显卡选好 |
| 不下载组件的插帧 | NVIDIA RTX 30、40 或 50 系 |
| RTX 超分 | NVIDIA RTX 显卡，并在 NVIDIA App 里打开 RTX 视频增强 |
| RTX HDR | 同上，还要一块 HDR 屏幕 |

**目前试过的**

- **RTX 4090**：全部功能。
- **RTX 2080 SUPER**：AI 插帧到 60 帧和去颗粒可以用；RTX 超分没有生效，RTX HDR 还没有试。
- **RTX 30、50 系和 AMD 显卡**：还没有试过。
- **Windows 10**：只在没有显卡的虚拟机里试过播放。

第一次用 AI 插帧要准备几分钟，期间影片照常播放。电脑跟不上时，Moonlit 会自己降一档，并告诉你。

## 还有这些

- **格式**：MKV、MP4、MOV、AVI、WebM、TS、M2TS 等，支持 HDR10 和 HLG。
- **蓝光原盘文件夹**：把没有加密的原盘文件夹拖进来就播正片，有章节和音轨、字幕语言。不支持原盘菜单和 ISO 文件。
- **相机素材**：支持 Log，也能用自己的 `.cube` LUT。
- **链接**：视频文件的直接链接和 `.m3u8`，可以边看边下载。装上可选组件后能打开很多视频网站的页面，有些网站有时会拒绝。
- **常用工具**：章节、进度条预览、截图、逐帧、重复一段、旋转画面、小窗。
- **界面语言**：简体中文、繁體中文、English、日本語。

<details>
<summary><b>快捷键</b></summary>

| 按键 | 作用 |
|---|---|
| <kbd>空格</kbd> | 播放、暂停 |
| <kbd>←</kbd> <kbd>→</kbd> | 后退、前进 |
| <kbd>↑</kbd> <kbd>↓</kbd> | 音量 |
| <kbd>F</kbd> | 全屏 |
| <kbd>L</kbd> | 播放列表 |
| <kbd>P</kbd> | 小窗 |
| <kbd>A</kbd> <kbd>S</kbd> | 切换音轨、切换字幕 |
| <kbd>C</kbd> | 截图 |
| <kbd>I</kbd> | 播放详情 |

完整的列表在 **设置 → 快捷键**。

</details>

<a id="measurements"></a>
<details>
<summary><b>实测数据</b></summary>

**打开影片。** RTX 2080 SUPER，1080p H.264，每个程序各开 5 次。PotPlayer 是刚拷过去、全新设置的。第一次打开，Moonlit 用 1.18 秒，“电影和电视”1.41 秒，mpv 1.50 秒，PotPlayer 3.52 秒。

**内存。** 同一台电脑、同样的视频，窗口最大化，都用显卡解码，和默认设置的 mpv 对比：

| | Moonlit | mpv |
|---|---|---|
| 内存，1080p | **206 MB** | 229 MB |
| 内存，4K HDR 60 帧 | **490 MB** | 709 MB |
| 显存，1080p | **302 MB** | 321 MB |
| 显存，4K HDR 60 帧 | **831 MB** | 1091 MB |

在更早的一次测试里，MPC-BE 和 PotPlayer 的显存更少：播放 4K HDR 是 850 MB 和 700 MB，当时 Moonlit 用得比现在多。打开画面增强会多占一些：4K HDR 用 AI 插帧到 120 帧，约需 1730 MB 显存。

**插帧。** 从八段影片里抽掉一半画面，再看各个软件补出来的和真正的画面差多少。Moonlit 的 AI 和 SVP 4 Pro 的 AI 方式一样接近原片，而且更清晰：原片为 1，Moonlit 是 0.96，SVP 是 0.90。其中四段也用来调整过 Moonlit。

**本页的对比图。** 在 RTX 4090 上用 AI 插帧，以 240 Hz 直接录自 Moonlit 的窗口。数出来每秒有 24.0、60.0 和 120.1 张不同的画面，没有掉帧。

<sub>2026 年 12 月。内存和插帧：RTX 4090 和 Core i9-13900KF，Moonlit 开发版。测试次数不多，小的差别不算数。</sub>

</details>

## 致谢

Fanxy Moonlit 建立在 [mpv](https://mpv.io) 和 [FFmpeg](https://ffmpeg.org) 之上，AI 插帧使用 [RIFE](https://github.com/hzwer/Practical-RIFE)。Moonlit 可以免费使用，见[使用条款](LICENSE.txt)（英文）；其他人做的部分按[各自的许可](licenses/THIRD-PARTY.md)使用，我们改过的 mpv 源码和每次的下载放在一起。Moonlit 不是 NVIDIA 的产品，也没有得到它的认可。

<sub>本页画面来自 *Tears of Steel*（© Blender Foundation，[mango.blender.org](https://mango.blender.org)）和 *Big Buck Bunny*（© 2008 Blender Foundation，[peach.blender.org](https://peach.blender.org)），均采用 [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。画面经过裁剪和缩小，章节名是我们加的，对比图里有 Moonlit 补出来的画面。</sub>
