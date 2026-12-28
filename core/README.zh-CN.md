# 播放核心

Moonlit 用的 libmpv 加上插帧。没有它也能编译：`tools\fetch-libmpv.ps1` 下载官方 libmpv，设置里的“插帧”会写明这个核心不带插帧。

| 文件 | 内容 |
|---|---|
| `mpv/vf_fruc.c`、`vf_fruc.hlsl` | mpv 滤镜 `fruc`：决定要补哪些画面、识别镜头切换、合成画面 |
| `mpv/vf_fruc_flow.c` | 硬件方式：通过 Vulkan 的 `VK_NV_optical_flow` 使用显卡的光流单元 |
| `mpv/vf_degrain.c`、`vf_degrain.hlsl` | mpv 滤镜 `degrain`：在显卡上去颗粒 |
| `mpv/vf_fruc_shaders.py` | 把两个 `.hlsl` 提前编译成头文件，打开视频时不用再等 |
| `mpv/mpv.patch` | 对 mpv 自己的几处小改动，基于 mpv `af4a2cd749` |
| `ai/` | AI 方式：`moonlit_ai.dll`，在 TensorRT 上运行 RIFE，与播放器共用显存里的画面。得知影片大小后就开始载入网络（`moonlit_ai_warm()`），不等画面设备和解码器 |
| `build.sh`、`ai/build.ps1`、`pack.py` | 编译滤镜和 mpv、编译 AI 库、把需要的文件集中到 `third_party/core` |

## 滤镜

`fruc=fps=120:ai=yes`。`fps` 是目标帧数，`ai=yes` 用 AI，没准备好或不能用时先用硬件；`ai=no` 只用硬件。补出的画面不超过屏幕的刷新率，并尽量取每帧 1、1.5、2、2.5… 倍，让更多原始画面原样显示。镜头切换处不混合前后画面。只处理显卡解码的 4:2:0 视频，其余原样通过。

滤镜通过 `vf-metadata/<标签>` 汇报状态，播放器据此写设置页和播放详情：

| 名称 | 值 |
|---|---|
| `state` | `ai`、`flow`（硬件）；没有使用时是原因：`smooth`、`software`、`format`、`card`、`error` |
| `ai` | `ready`、`loading`、`building`（第一次准备）、`missing`、`failed`、`off` |
| `fps` | 实际输出的帧数 |

硬件方式先问显卡能给多细的运动：能逐像素就逐像素（选项 `grid=1`），旧显卡只有 4×4 就用 4×4。日志里写着 `optical flow of this card`。显卡不能同时算两个方向时不使用，状态是 `card`。

AI 对每种显卡和画面大小要先生成一个 `.engine` 文件，要几分钟，只做一次。换片时继续，关掉播放器就停止，下次重新开始。尺寸只有四种，16:9 的 720p 到 4K 都用 1440×832，所以组件下载完后会自动先做这一种（`moonlit_ai_prepare()`），设置里也能手动开始和取消。一次只做一个：正在播放的影片需要别的尺寸时先做它的，做完再继续。`moonlit_ai_progress()` 报告已用多久、做成和失败了几个。

换片时，载入好的 AI 会留 15 秒，下一部画面大小相同就直接接着用，不用再载入；没有用上就释放显存。

补帧失败时逐级处理：第一次只少一帧，第二次重建全部，第三次从 AI 改用硬件，再多就按原片播放 10 秒后重试，最多重试三次。连续补好 100 帧后重新计数。光流启动失败也一样：显卡本来就没有光流时不再试，其他原因（比如显存不够）10 秒后重试，最多三次。AI 被放弃后，它占的显存 15 秒内释放。显卡重置后不再逐个释放网络的对象，因为 TensorRT 这时会崩溃，它们已经随显卡一起没了。选项 `fail=N` 让 N 帧、`fail-start=N` 让 N 次启动故意失败，只给测试用。

## 去颗粒

`degrain=level=mid|strong`。每帧和前后各 1 帧（`mid`）或各 2 帧（`strong`）合成。颗粒每帧都不同，平均后就消失。合成前先逐块找出画面移到了哪里，只用对得上的部分，所以移动的细节不会糊。结果是 10 位的 P010。

`vf-metadata/grain/by-key/state` 是 `on`，或者没有使用的原因：`software`（不是显卡解码）、`format`（不是 4:2:0）、`card`。播放器这时改用处理器上的 `atadenoise`，它不跟踪移动，4K 也慢得多。

## 精确快进

精确快进要从前一个关键帧解码过去，中间的画面不会显示。补丁在所有滤镜之前就把它们丢掉，只留目标前的三四帧给去颗粒和插帧参考，以及最后一张（快进到片尾以后要显示它）。全部增强打开时，快进一次从约 0.4 秒降到不到 0.1 秒。

## RTX HDR 的位置

NVIDIA 驱动按第一次使用的先后给每个视频处理器排位置，RTX HDR 只有排在第一个才正确，否则颜色过浓、发红。补丁让 `d3d11vpp` 的其他用途（放大、转换格式）第一次使用时先由一个临时的占住第一位，用完就让出来。

## 解码和等待显卡

补丁还改了三处，画面不变，只省显存和处理器：

- 显卡解码的画面池按影片自己的级别（level）决定大小，不再总按 16 张参考画面准备。影片不守自己的级别、池子用完时，换成完整的池子重新开始，会等到下一个关键帧。
- 读取显卡算出的亮度时，用信号等待，不让驱动空转。为此 libplacebo 静态链接，`pl_buf_read` 由 `video/out/d3d11/context.c` 里的函数替换。
- D3D11 设备不开驱动自己的线程。

换用新的 `mpv.patch` 之前，要先用旧的补丁还原 `mpv-src`（`git apply --reverse`），再运行 `sh core/build.sh setup`。

AI 方式把网络的一次运行录下来（CUDA graph），之后每张只要重放，一次调用代替几百次。

## AI 网络分成两个

RIFE 原来每补一张画面都要重新提取前后两张原片画面的特征。从 24 补到 120 帧时，同一张画面要重复算很多次，所以拆成两个网络：

| 网络 | 何时运行 | 引擎文件 |
|---|---|---|
| `pictures.onnx` | 每张原片画面一次（`moonlit_ai_picture()`） | `…_v2p_trt….engine` |
| `motion.onnx` | 每张补出的画面一次（`moonlit_ai_run()`） | `…_v2_trt….engine` |

网络里按运动移动画面的部分由自己的一层（`ai/gather.cu`、`ai/gather.h`）完成，TensorRT 原来做这部分比全部卷积还慢。这一层在 `moonlit_ai.dll` 里，生成引擎时由 `trtexec` 载入；NVIDIA 的文件在别的文件夹时，会把它复制过去，名为 `moonlit_layer.dll`。

RTX 4090 上补一张（1440×832）从 2.50 毫秒降到 1.16（24 补到 120）或 1.37 毫秒（60 补到 120），18 段公开影片的评分不变。

改了网络或这一层，要把引擎文件名里的 `_v2` 换成新的，否则会读到旧的引擎。旧网络的引擎会在下次使用 AI 时自动删除。

## HDR 的第一帧

补丁加了 `hdr-target-peak`、`hdr-target-contrast`、`hdr-target-gamut` 三个选项。播放器一开始就把屏幕对 HDR 影片和普通影片的参数都交给核心，核心画每一帧时自己选。等知道影片是 HDR 再去设 `target-peak` 就晚了：第一帧亮度不对，着色器还要在播放中重做一遍，会掉帧。官方 libmpv 没有这三个选项，播放器会改用原来的做法。

## 控制条的玻璃

补丁给 mpv 的 D3D11 输出加了两个选项，由播放器自己设置：

| 选项 | 作用 |
|---|---|
| `d3d11-present-hook` | 一个地址，指向函数和它的参数。每帧画好、送上屏幕之前在输出线程上调用，交出交换链和亮度曲线（0 SDR，1 线性，2 PQ）；显卡设备要释放时不带交换链再调用一次 |
| `d3d11-present-again` | 换一个数就把当前画面重画一遍，暂停时也行 |

播放器在这一刻取控制条下面的画面，折射、模糊后画进自己的交换链（`src/ui/glass.cpp`），所以玻璃和画面同时上屏。官方 libmpv 没有这两个选项，播放器会改用普通底色。

## 编译

工具都放在不提交的 `build/toolchain`：

| 位置 | 内容 |
|---|---|
| `msys64` | MSYS2，UCRT64 环境，软件包 gcc meson ninja pkgconf libplacebo libass shaderc spirv-cross vulkan-headers vulkan-loader luajit |
| `ffmpeg` | FFmpeg 的 LGPL shared 开发包 |
| `mpv-src` | mpv 源码，提交 `af4a2cd749` |
| `trt/include` | TensorRT 10.14.1 的头文件 |
| `trt/lib/ai` | `nvinfer_10.dll`、`nvinfer_plugin_10.dll`、`nvonnxparser_10.dll`、`trtexec.exe`，这块显卡的 `nvinfer_builder_resource_sm*_10.dll`（RTX 20/30/40/50 是 sm75/86/89/120），以及 `pictures.onnx` 和 `motion.onnx` |

TensorRT 的头文件和库都在 [NVIDIA 官方压缩包](https://developer.nvidia.com/downloads/compute/machine-learning/tensorrt/10.14.1/zip/TensorRT-10.14.1.48.Windows.win10.cuda-12.9.zip)里。换版本时，`src/ai/ai_part.cpp` 里各文件的位置、大小和校验码要一起改。

`pictures.onnx` 和 `motion.onnx` 由 `ai/network.py` 从 [vs-mlrt 发布的 RIFE 4.16 lite](https://github.com/AmusementClub/vs-mlrt/releases/download/external-models/rife_v4.16_lite.7z) 生成：计算和权重不变，只是分成两个，并把最后合成画面前的移动和权重作为输出。

还需要 CUDA Toolkit（有 12 版时用它编译显卡代码，较旧的驱动也能用）、Visual Studio 2022、Python 和 Git Bash。

```sh
sh core/build.sh setup        # 以后只要 sh core/build.sh
powershell -ExecutionPolicy Bypass -File core/ai/build.ps1
python core/pack.py
```

然后运行 `tools\build.ps1`，它优先用 `third_party/core`。NVIDIA 的文件和网络模型有各自的许可，不进仓库。NVIDIA 的文件也不随播放器分发，由用户在播放器里自己从官网下载，可以和 `moonlit_ai.dll` 放在一起，也可以在播放器数据文件夹的 `ai` 里；`.engine` 总是和它们放在一起。`moonlit_ai.dll`、`pictures.onnx` 和 `motion.onnx`（RIFE，作者 hzwer，MIT 许可，全文在 `ai/RIFE-LICENSE.txt`）随播放器带上。
