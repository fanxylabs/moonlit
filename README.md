<p align="center"><a href="https://moonlit.fanxy.ca/"><img src="docs/intro/images/moon.webp" alt="A moon rises over Fanxy Moonlit, first with the 12 frames a film has for it, then with 30 and with 60: the added ones are blue"></a></p>

<p align="center"><sub>Click the moon to switch between 24, 60 and 120 yourself, on our website.</sub></p>

<h1 align="center">Fanxy Moonlit draws the frames<br>your films never had</h1>

<p align="center">A free video player for Windows 10 and 11. While you watch, its AI fills in the movement<br>between the frames of a film, so that a jerky pan becomes a smooth one.</p>

<p align="center"><a href="../../releases/latest"><img src="docs/intro/images/download.svg" height="48" alt="Download for Windows"></a></p>

<p align="center">▶ <a href="https://youtu.be/juy6WJb0rLs">Watch the video</a> (54 seconds, on YouTube)</p>

<p align="center"><b>English</b> · <a href="README.zh-CN.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><a href="#what-you-need">What you need</a> · <a href="../../issues">Report a problem</a></p>

## 24, 60 and 120

Films have 24 frames per second. Moonlit can show you 60 or 120. This is the same second and a half three times. Slowed down, any screen can show the difference:

<details open>
<summary><b>Quarter speed</b></summary>
<br>

![The same shot in slow motion: 24 frames per second moves in steps, 60 is smoother, 120 glides](docs/intro/images/slow.webp)

</details>

<details>
<summary><b>Full speed</b>: 24 above, 60 below</summary>
<br>

![The same shot at normal speed, 24 frames per second above and 60 below](docs/intro/images/motion.webp)

If your screen runs at 120 Hz or more, watch [all three at full speed](docs/intro/images/compare-120fps.mp4?raw=true) (video, 2.5 MB).

</details>

It is one switch in the player. The AI needs an NVIDIA RTX card and a one-time download.

## The controls leave, the film stays

![The glass controls appear, the Picture panel opens, and both disappear again](docs/intro/images/controls.webp)

Move the mouse and a single piece of glass appears. Stop, and it is gone. Everything that changes the picture is in one small panel:

- **Frame interpolation** to 60 or 120 frames per second.
- **RTX upscaling** for small videos on a big screen, and **RTX HDR** for ordinary videos on an HDR screen.
- **Grain reduction**, brightness, speed and rotation.

Everything is off until you turn it on. **Original** takes you back to the untouched film with one click.

## It knows where you were

<p>
<img src="docs/intro/images/start.jpg" width="49%" alt="The start screen offers to continue the last film">
<img src="docs/intro/images/playlist.jpg" width="49%" alt="The playlist beside the film, with a small moon for each video">
</p>

Open Moonlit and your last film is waiting where you stopped. The playlist opens beside the picture, never on top of it, and a small moon next to each video fills up as you watch. The audio track and subtitles you choose stay chosen for the next episode. All of this is stored only on your computer.

![A small moon fills up while you watch: not seen, just started, halfway, nearly done, seen](docs/intro/images/phases.svg)

## It opens before you settle in

![Time from opening a film to seeing it: Fanxy Moonlit 0.85 s, mpv 1.02 s, Movies & TV 1.17 s, PotPlayer 2.68 s](docs/intro/images/chart.jpg)

<sub>RTX 2080 SUPER, a 1080p film, each program opened five times. <a href="#measurements">All measurements</a></sub>

## Moonlight, Sakura or Maple

![The Picture panel in the three themes Moonlight, Sakura and Maple](docs/intro/images/themes.jpg)

Three themes are included. A small text file is enough to make your own.

## Download

**[Get the latest version](../../releases/latest)**, free, without ads or an account.

- **`setup.exe`** installs Moonlit for you alone and needs no administrator rights.
- **`portable.zip`** needs no installation: unpack it and open `moonlit.exe`.

This is a test version. The files are not signed yet, so Windows may warn about an unknown publisher: choose **More info**, then **Run anyway**. `SHA256.txt` beside the download lets you check that the file is ours.

## What you need

Windows 10 (22H2) or Windows 11, 64-bit. Films play without an NVIDIA card. The extras ask for more:

| | You need |
|---|---|
| AI interpolation | NVIDIA RTX 20, 30, 40 or 50, and a download of 340 to 500 MB that the player picks for your card |
| Interpolation without the download | NVIDIA RTX 30, 40 or 50 |
| RTX upscaling | NVIDIA RTX, with RTX Video turned on in the NVIDIA App |
| RTX HDR | The same, and an HDR screen |

**What we have tried so far**

- **RTX 4090:** everything.
- **RTX 2080 SUPER:** AI interpolation to 60 and grain reduction work. RTX upscaling had no effect, and RTX HDR has not been tried.
- **RTX 30 and 50, and AMD cards:** not tried yet.
- **Windows 10:** only playback, in a virtual machine without a graphics card.

The first time you use AI interpolation, it needs a few minutes to get ready. The film keeps playing meanwhile. If your computer can't keep up, Moonlit steps down by itself and tells you.

## Also inside

- **Formats:** MKV, MP4, MOV, AVI, WebM, TS, M2TS and more, with HDR10 and HLG.
- **Blu-ray folders:** Drop in an unencrypted disc folder and the main film plays, with chapters and track languages. No disc menus or ISO files.
- **Camera footage:** Log profiles and your own `.cube` LUTs.
- **Links:** Direct links to video files and `.m3u8` streams, which you can save while you watch. An optional component opens the pages of many video websites; some may refuse at times.
- **Tools:** Chapters, seek previews, screenshots, frame stepping, A–B repeat, rotation, mini window.
- **Languages:** English, 简体中文, 繁體中文, 日本語.

<details>
<summary><b>Shortcuts</b></summary>

| Key | Action |
|---|---|
| <kbd>Space</kbd> | Play or pause |
| <kbd>←</kbd> <kbd>→</kbd> | Skip back or forward |
| <kbd>↑</kbd> <kbd>↓</kbd> | Volume |
| <kbd>F</kbd> | Full screen |
| <kbd>L</kbd> | Playlist |
| <kbd>P</kbd> | Mini window |
| <kbd>A</kbd> <kbd>S</kbd> | Next audio track, next subtitles |
| <kbd>C</kbd> | Screenshot |
| <kbd>I</kbd> | Playback details |

The full list is in **Settings → Shortcuts**.

</details>

<a id="measurements"></a>
<details>
<summary><b>Measurements</b></summary>

**Opening a film.** RTX 2080 SUPER, 1080p H.264, each program opened five times. PotPlayer was a fresh copy with new settings. The very first opening took 1.18 s in Moonlit, 1.41 s in Movies & TV, 1.50 s in mpv and 3.52 s in PotPlayer.

**Memory.** The same videos on the same computer, maximized, decoded by the graphics card, against mpv with its default settings:

| | Moonlit | mpv |
|---|---|---|
| Memory, 1080p | **206 MB** | 229 MB |
| Memory, 4K HDR at 60 fps | **490 MB** | 709 MB |
| Graphics memory, 1080p | **302 MB** | 321 MB |
| Graphics memory, 4K HDR at 60 fps | **831 MB** | 1091 MB |

MPC-BE and PotPlayer needed less graphics memory in an earlier test: 850 MB and 700 MB for 4K HDR, when Moonlit needed more than it does now. The enhancements need extra: about 1730 MB of graphics memory for 4K HDR with AI interpolation to 120.

**Interpolation.** We removed every second frame of eight film scenes and compared the frames each program made with the real ones. Moonlit's AI came as close to the film as the AI mode of SVP 4 Pro, and its frames were sharper: 0.96 against 0.90, where the film is 1. Four of the scenes were also used to tune Moonlit.

**The comparison on this page.** Recorded from Moonlit's own window at 240 Hz on an RTX 4090, with AI interpolation. We counted 24.0, 60.0 and 120.1 different pictures per second, and no frame was dropped.

<sub>December 2026. Memory and interpolation: RTX 4090 and Core i9-13900KF, development versions of Moonlit. Few runs, so small differences mean little.</sub>

</details>

## Credits

Fanxy Moonlit is built on [mpv](https://mpv.io) and [FFmpeg](https://ffmpeg.org). AI interpolation uses [RIFE](https://github.com/hzwer/Practical-RIFE). Moonlit is free to use, see [the terms](LICENSE.txt); the parts made by others keep [their own licenses](licenses/THIRD-PARTY.md), and the source of the changed mpv is beside every download. Moonlit is not made or endorsed by NVIDIA.

<sub>The pictures show *Tears of Steel*, © Blender Foundation, [mango.blender.org](https://mango.blender.org), and *Big Buck Bunny*, © 2008 Blender Foundation, [peach.blender.org](https://peach.blender.org), both [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). They were cropped and made smaller, the chapter names are ours, and the comparisons contain frames added by Moonlit.</sub>
