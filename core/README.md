# The playback core of Moonlit

Moonlit plays films with `libmpv-2.dll`, a changed version of [mpv](https://github.com/mpv-player/mpv). This folder has those changes, under the same licence as mpv: LGPL 2.1 or later, see [LICENSE.LGPL](LICENSE.LGPL).

| File | What it does |
|---|---|
| `mpv/vf_fruc.c`, `vf_fruc.hlsl` | The filter `fruc`: decides which frames to add, notices cuts and mixes the frames |
| `mpv/vf_fruc_flow.c`, `vf_fruc_flow.h` | Interpolation without AI, with the optical flow unit of NVIDIA cards |
| `mpv/vf_degrain.c`, `vf_degrain.hlsl` | The filter `degrain`: removes film grain on the graphics card |
| `mpv/vf_fruc_shaders.py` | Compiles the two `.hlsl` files before mpv is built |
| `mpv/mpv.patch` | Changes to mpv itself, based on commit `af4a2cd749` |
| `ai/moonlit_ai.h` | The interface to the AI library |
| `build.sh` | Builds the library with MSYS2 (UCRT64) |

The complete source of the library in each version, with mpv, is `Moonlit-<version>-source.zip`, beside the download. You can replace the library in Moonlit's folder `core` with one you built.

The player and the AI library `moonlit_ai.dll` are separate programs. Their source is not published. The core works without the AI library and then interpolates with the graphics card's own unit.

[A longer description in Chinese](README.zh-CN.md) also mentions files that are not here.
