<p align="center"><a href="https://moonlit.fanxy.ca/"><img src="docs/intro/images/moon-ja.webp" alt="Fanxy Moonlit の上に月が昇る。まず映画にある 12 フレーム、次に 30、そして 60 フレーム。青い月が補ったフレーム"></a></p>

<p align="center"><sub>月をクリックすると、ウェブサイトで 24・60・120 フレームを自分で切り替えられます。</sub></p>

<h1 align="center">映画に足りないフレームを、<br>Fanxy Moonlit が描き足します</h1>

<p align="center">Windows 10 と 11 で使える無料の動画プレーヤーです。見ている間に AI がフレームとフレームの間の動きを補い、<br>カクカクしていたパンが滑らかになります。</p>

<p align="center"><a href="../../releases/latest"><img src="docs/intro/images/download-ja.svg" height="48" alt="Windows 版をダウンロード"></a></p>

<p align="center">▶ <a href="https://youtu.be/juy6WJb0rLs">紹介動画を見る</a>（54 秒、YouTube）</p>

<p align="center"><a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a> · <b>日本語</b></p>

<p align="center"><a href="#必要なもの">必要なもの</a> · <a href="../../issues">問題を報告</a></p>

## 24、60、120 フレーム

映画は毎秒 24 フレームです。Moonlit は 60 または 120 フレームで表示できます。下は同じ 1 秒半ほどの場面です。スローで見れば、どんな画面でも違いがわかります。

<details open>
<summary><b>4 分の 1 の速度</b></summary>
<br>

![同じ場面のスロー再生。24 フレームは段階的に動き、60 はより滑らかで、120 は滑るように動く](docs/intro/images/slow.webp)

</details>

<details>
<summary><b>通常の速度</b>：上が 24、下が 60 フレーム</summary>
<br>

![同じ場面の通常再生。上が毎秒 24 フレーム、下が 60 フレーム](docs/intro/images/motion.webp)

120 Hz 以上の画面をお使いなら、[3 つを通常の速度で比べた動画](docs/intro/images/compare-120fps.mp4?raw=true)もどうぞ（2.5 MB）。

</details>

プレーヤーではスイッチ 1 つで切り替えられます。AI によるフレーム補間には NVIDIA RTX のグラフィックスカードと、最初に 1 回だけのダウンロードが必要です。

## 操作バーは消え、映画だけが残ります

![ガラスの操作バーが現れ、「映像」パネルが開き、どちらも消える](docs/intro/images/controls-ja.webp)

マウスを動かすと、1 枚のガラスが浮かび上がります。止めれば消えます。映像に関する設定は、小さなパネル 1 つにまとまっています。

- **フレーム補間**：毎秒 60 または 120 フレームに。
- **RTX 超解像**：小さな動画を大きな画面で。**RTX HDR**：通常の動画を HDR 画面で。
- **粒子除去**のほか、明るさ、再生速度、回転。

補正はすべて、オンにするまで働きません。**オリジナル**を押せば、すぐに元の映像に戻ります。

## どこまで見たか、覚えています

<p>
<img src="docs/intro/images/start-ja.jpg" width="49%" alt="前回の映画の続きを見るか尋ねる開始画面">
<img src="docs/intro/images/playlist-ja.jpg" width="49%" alt="映画の横に並ぶ再生リスト。動画ごとに小さな月が付いている">
</p>

Moonlit を開くと、前回の映画が止めたところで待っています。再生リストは映像の横に開き、映像に重なることはありません。動画ごとに小さな月が付き、見るほどに満ちていきます。選んだ音声と字幕は、次の話でもそのまま使われます。これらの記録は、お使いのパソコンにだけ保存されます。

![見るほどに満ちていく小さな月：未視聴、見始め、半分、あと少し、視聴済み](docs/intro/images/phases-ja.svg)

## 座り直す前に、もう始まっています

![ファイルを開いてから映像が出るまで：Fanxy Moonlit 0.85 秒、mpv 1.02 秒、映画 & テレビ 1.17 秒、PotPlayer 2.68 秒](docs/intro/images/chart-ja.jpg)

<sub>RTX 2080 SUPER、1080p の映画、各プログラムで 5 回ずつ。<a href="#measurements">すべての測定結果</a></sub>

## 月光、さくら、もみじ

![「映像」パネルの 3 つのテーマ：月光、さくら、もみじ](docs/intro/images/themes-ja.jpg)

テーマは 3 つ入っています。自分の色にしたいときは、小さなテキストファイルを 1 つ書くだけです。

## ダウンロード

**[最新版をダウンロード](../../releases/latest)**。無料で、広告も登録もありません。

- **`setup.exe`**：インストール版。自分のアカウントだけに入り、管理者権限は不要です。
- **`portable.zip`**：インストール不要版。展開して `moonlit.exe` を開きます。

現在はテスト版です。ファイルにはまだデジタル署名がないため、Windows が「不明な発行元」と警告することがあります。**詳細情報**、**実行** の順に選んでください。ファイルが改変されていないかは、ダウンロードページの `SHA256.txt` と照合して確かめられます。

## 必要なもの

64 ビット版の Windows 10（22H2）または Windows 11。NVIDIA のグラフィックスカードがなくても再生できます。次の機能にはさらに条件があります。

| | 必要なもの |
|---|---|
| AI フレーム補間 | NVIDIA RTX 20、30、40、50 シリーズと、340〜500 MB の追加ダウンロード。カードに合うものをプレーヤーが選びます |
| ダウンロード不要のフレーム補間 | NVIDIA RTX 30、40、50 シリーズ |
| RTX 超解像 | NVIDIA RTX カード。NVIDIA App で RTX のビデオ機能をオンにします |
| RTX HDR | 上と同じ条件に加えて、HDR 画面 |

**これまでに試した環境**

- **RTX 4090**：すべての機能。
- **RTX 2080 SUPER**：60 フレームへの AI 補間と粒子除去は動作しました。RTX 超解像は効果がなく、RTX HDR は未確認です。
- **RTX 30、50 シリーズと AMD のカード**：まだ試していません。
- **Windows 10**：グラフィックスカードのない仮想マシンで、再生だけを確認しました。

AI 補間を初めて使うときは、準備に数分かかります。その間も映画は再生されます。パソコンの処理が追いつかないときは、Moonlit が自動で 1 段下げてお知らせします。

## ほかにも

- **形式**：MKV、MP4、MOV、AVI、WebM、TS、M2TS など。HDR10 と HLG に対応。
- **ブルーレイのフォルダー**：暗号化されていないディスクのフォルダーをドロップすると、本編が再生されます。チャプターと、音声・字幕の言語も表示されます。ディスクメニューと ISO ファイルには対応していません。
- **カメラの素材**：Log に対応し、自分の `.cube` LUT も使えます。
- **リンク**：動画ファイルへの直接リンクと `.m3u8`。見ながら保存できます。任意の追加コンポーネントを入れると、多くの動画サイトのページを開けますが、サイトによっては拒否されることがあります。
- **ツール**：チャプター、シークバーのプレビュー、スクリーンショット、コマ送り、区間リピート、回転、ミニ ウィンドウ。
- **表示言語**：日本語、English、简体中文、繁體中文。

<details>
<summary><b>ショートカット</b></summary>

| キー | 動作 |
|---|---|
| <kbd>Space</kbd> | 再生、一時停止 |
| <kbd>←</kbd> <kbd>→</kbd> | 戻る、進む |
| <kbd>↑</kbd> <kbd>↓</kbd> | 音量 |
| <kbd>F</kbd> | 全画面 |
| <kbd>L</kbd> | 再生リスト |
| <kbd>P</kbd> | ミニ ウィンドウ |
| <kbd>A</kbd> <kbd>S</kbd> | 音声の切り替え、字幕の切り替え |
| <kbd>C</kbd> | スクリーンショット |
| <kbd>I</kbd> | 再生の詳細 |

すべての一覧は **設定 → ショートカット** にあります。

</details>

<a id="measurements"></a>
<details>
<summary><b>測定結果</b></summary>

**映画を開く。** RTX 2080 SUPER、1080p H.264、各プログラムで 5 回ずつ。PotPlayer はコピーしたばかりの初期設定です。最初の 1 回は Moonlit が 1.18 秒、「映画 & テレビ」が 1.41 秒、mpv が 1.50 秒、PotPlayer が 3.52 秒でした。

**メモリ。** 同じパソコンと同じ動画で、ウィンドウを最大化し、どちらもグラフィックスカードでデコードして、初期設定の mpv と比べました。

| | Moonlit | mpv |
|---|---|---|
| メモリ、1080p | **206 MB** | 229 MB |
| メモリ、4K HDR 60 フレーム | **490 MB** | 709 MB |
| ビデオメモリ、1080p | **302 MB** | 321 MB |
| ビデオメモリ、4K HDR 60 フレーム | **831 MB** | 1091 MB |

以前の測定では、MPC-BE と PotPlayer のほうがビデオメモリは少なく、4K HDR で 850 MB と 700 MB でした。当時の Moonlit は今より多く使っていました。補正を使うとさらに必要です。4K HDR を AI で 120 フレームに補間すると、ビデオメモリは約 1730 MB になります。

**フレーム補間。** 8 つの場面から 1 フレームおきに抜き取り、各プログラムが補ったフレームを本物と比べました。Moonlit の AI は SVP 4 Pro の AI モードと同じくらい元の映像に近く、より鮮明でした。元の映像を 1 とすると、Moonlit は 0.96、SVP は 0.90 です。このうち 4 つの場面は Moonlit の調整にも使いました。

**このページの比較映像。** RTX 4090 で AI 補間を使い、Moonlit のウィンドウを 240 Hz で直接録画しました。数えた結果、異なるフレームは毎秒 24.0、60.0、120.1 で、フレーム落ちはありませんでした。

<sub>2026 年 12 月。メモリとフレーム補間：RTX 4090 と Core i9-13900KF、Moonlit の開発版。測定回数が少ないため、小さな差に意味はありません。</sub>

</details>

## クレジット

Fanxy Moonlit は [mpv](https://mpv.io) と [FFmpeg](https://ffmpeg.org) をもとに作られ、AI フレーム補間には [RIFE](https://github.com/hzwer/Practical-RIFE) を使っています。Moonlit は無料で使えます。[利用条件](LICENSE.txt)（英語）をご覧ください。ほかの方が作った部分には[それぞれのライセンス](licenses/THIRD-PARTY.md)が適用され、変更した mpv のソースは毎回のダウンロードと一緒に置いています。Moonlit は NVIDIA の製品ではなく、NVIDIA の承認も受けていません。

<sub>このページの映像は *Tears of Steel*（© Blender Foundation、[mango.blender.org](https://mango.blender.org)）と *Big Buck Bunny*（© 2008 Blender Foundation、[peach.blender.org](https://peach.blender.org)）で、どちらも [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) です。切り抜きと縮小をしており、チャプター名は私たちが付けたもので、比較映像には Moonlit が補ったフレームが含まれます。</sub>
