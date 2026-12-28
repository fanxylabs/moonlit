# Parts made by others

Moonlit plays video with the libraries in its folder `core`. They are separate files, so you can replace them with your own versions. The texts of the licences are in this folder.

## Playback

| Part | Version | Licence | Source |
|---|---|---|---|
| mpv (`libmpv-2.dll`), changed for Moonlit, built with `-Dgpl=false` | commit af4a2cd749 | LGPL 2.1 or later | `Moonlit-<version>-source.zip`, beside the installer |
| libplacebo (inside `libmpv-2.dll`) | 7.387.0 | LGPL 2.1 or later | <https://code.videolan.org/videolan/libplacebo> |
| FFmpeg (`av*-*.dll`, `sw*-*.dll`), unchanged, built by BtbN without the GPL and non-free parts | commit 2e805fa820, 24 December 2026 | LGPL 3 or later | <https://github.com/FFmpeg/FFmpeg/tree/2e805fa820>, <https://github.com/BtbN/FFmpeg-Builds> |

This software uses libraries from the FFmpeg project under the LGPL.

FFmpeg contains: libaom, libaribb24, libaribcaption, libass, libbluray, libcurl, libdav1d, libfreetype, fontconfig, libfribidi, libgme, libharfbuzz, libjxl, libkvazaar, lcms2, liblcevc-dec, libmp3lame, liboapv, libopencore-amr, libopenh264, libopenjpeg, libopenmpt, libopus, libplacebo, librav1e, librist, librsvg, libsnappy, libsoxr, libsrt, libssh, libsvtav1, libtheora, libtwolame, libuavs3d, libvmaf, libvorbis, libvpl, libvpx, libvvenc, libwebp, libxml2, zimg, libzmq, lv2, chromaprint, GMP, libiconv, OpenAL Soft, SDL2, xz and zlib. The scripts of BtbN name the exact version, source and licence of each.

## Libraries that mpv needs

These are the unchanged packages of [MSYS2](https://packages.msys2.org) (UCRT64). Their source is at <https://mirror.msys2.org/mingw/sources/>.

| Part | Version | Licence | Text |
|---|---|---|---|
| libass | 0.17.5 | ISC | libass.txt |
| Brotli | 1.2.1 | MIT | brotli.txt |
| bzip2 | 1.0.8 | bzip2 | bzip2.txt |
| libdovi | 3.4.0 | MIT | libdovi.txt |
| Expat | 2.11.0 | MIT | expat.txt |
| Fontconfig | 2.18.4 | MIT-style | fontconfig.txt |
| FreeType | 2.15.0 | FreeType License | freetype.txt |
| FriBidi | 1.0.18 | LGPL 2.1 or later | LGPL-2.1.txt |
| GCC runtime (libgcc, libstdc++) | 16.2.0 | GPL 3 with the runtime exception | GPL-3.0.txt, GCC-runtime-exception.txt |
| GLib | 2.90.3 | LGPL 2.1 or later | LGPL-2.1.txt |
| Graphite2 | 1.3.15 | LGPL 2.1 or later | graphite2.txt |
| HarfBuzz | 15.2.0 | MIT | harfbuzz.txt |
| libiconv | 1.19.1 | LGPL 2.1 or later | LGPL-2.1.txt |
| gettext runtime (libintl) | 1.0 | LGPL 2.1 or later | LGPL-2.1.txt |
| libjpeg-turbo | 3.2.2 | BSD and IJG | libjpeg-turbo.txt |
| Little CMS | 2.20 | MIT | lcms2.txt |
| PCRE2 | 10.50 | BSD | pcre2.txt |
| libpng | 1.6.59 | libpng | libpng.txt |
| shaderc | 2026.5 | Apache 2.0 | Apache-2.0.txt |
| SPIRV-Cross | 1.4.370.0 | Apache 2.0 | Apache-2.0.txt |
| libunibreak | 7.0 | zlib | libunibreak.txt |
| winpthreads | 14.0.0 | MIT and BSD | libwinpthread.txt |
| zlib | 1.4 | zlib | zlib.txt |

Portions of this software are copyright © The FreeType Project (<https://freetype.org>). All rights reserved. This software is based in part on the work of the Independent JPEG Group.

## The rest

- **AI interpolation** uses the RIFE model by hzwer, MIT licence: `core/ai/RIFE-LICENSE.txt`. NVIDIA TensorRT is not included. When you ask for AI interpolation, Moonlit downloads it from NVIDIA, under [NVIDIA's terms](https://docs.nvidia.com/deeplearning/tensorrt/10.x.x/reference/sla.html).
- **Links of video websites** are recognised with the address rules of [yt-dlp](https://github.com/yt-dlp/yt-dlp) (public domain, Unlicense). yt-dlp and Deno (MIT) are not included. Moonlit downloads them from their makers when you ask for it.
- **The setup program** is made with [Inno Setup](https://jrsoftware.org/isinfo.php), © Jordan Russell and Martijn Laan.
