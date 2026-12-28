/*
 * This file is part of mpv.
 *
 * mpv is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * mpv is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with mpv.  If not, see <http://www.gnu.org/licenses/>.
 */

// Frame interpolation for D3D11 frames.
//
// Two source frames are copied to small pictures. From these, either a neural network
// (RIFE on TensorRT, in a library of its own) or the optical flow unit of the graphics
// card gives the motion. Both end in the same small texture: for every place of the new
// picture where it comes from in the two neighbours, and which of them shows it. A
// shader then builds the new picture from the full-size frames.
//
// Everything stays on the graphics card. Shared fences synchronise the APIs, and the CPU
// does not wait for pictures. Source frames pass unchanged.

#include <math.h>
#include <windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>

#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>

#include "common/common.h"
#include "filters/filter.h"
#include "filters/filter_internal.h"
#include "filters/user_filters.h"
#include "common/tags.h"
#include "osdep/timer.h"
#include "osdep/windows_utils.h"
#include "video/hwdec.h"
#include "video/fmt-conversion.h"
#include "video/mp_image.h"
#include "video/out/gpu/d3d11_helpers.h"
#include "vf_fruc_ai.h"
#include "vf_fruc_flow.h"
#include "vf_fruc_shaders.h"

#define THUMB_W 64
#define GAIN_PART 16    // PART in the shader
#define THUMB_H 36
#define PASSES 6

#define AI_FUNCS(X) \
    X(moonlit_ai_create) X(moonlit_ai_state) X(moonlit_ai_input) X(moonlit_ai_output) \
    X(moonlit_ai_fence) X(moonlit_ai_picture) X(moonlit_ai_run) X(moonlit_ai_counters) X(moonlit_ai_destroy)

struct opts {
    double fps;
    int perf;
    int grid;
    int size;
    float cut;
    int ai;
    int fail, fail_start;
};

enum { AI_NO, AI_YES, AI_WAIT };

// The same layout as in the shaders.
struct shader_const {
    float frame[2], net[2], used[2];
    float scale, plane;
    float kr, kb, low, range, crange, time, grid, pad;
};

struct priv {
    struct opts *opts;

    AVBufferRef *d3d_ref;
    ID3D11Device *dev;
    ID3D11Device5 *dev5;
    ID3D11DeviceContext *ctx;
    ID3D11DeviceContext4 *ctx4;
    ID3D11DeviceContext *deferred;
    ID3D11ComputeShader *cs_thumb, *cs_rgb, *cs_grey, *cs_motion[PASSES], *cs_warp[2];
    ID3D11SamplerState *sampler;
    ID3D11Buffer *constants;

    // Motion from a neural network
    HMODULE ai_lib;
#define X(n) __typeof__(n) *n;
    AI_FUNCS(X)
#undef X
    moonlit_ai *ai;
    int ai_w, ai_h;
    bool ai_on;             // it is in use for this time line
    bool ai_failed;
    struct shader_const ai_const;
    ID3D11UnorderedAccessView *ai_uav[MOONLIT_AI_INPUTS];
    ID3D11ShaderResourceView *ai_srv[MOONLIT_AI_OUTPUTS];
    uint64_t ai_d3d, ai_net;
    int ai_next;
    ID3D11ComputeShader *cs_bend, *cs_gain;
    ID3D11Texture2D *bend_tex[2];       // result, last motion of the interval before
    ID3D11ShaderResourceView *bend_srv[2];
    ID3D11UnorderedAccessView *bend_uav;
    int64_t bend_n;                     // number of that interval
    int ai_last;
    int64_t ai_last_n;

    // Motion from the optical flow unit
    struct fruc_flow *flow;
    struct shader_const grey_const, flow_const;
    ID3D11Texture2D *motion_tex;
    ID3D11UnorderedAccessView *motion_uav;
    ID3D11ShaderResourceView *motion_srv;
    ID3D11Texture2D *grey_tex[FLOW_LUMA], *field_tex[2];   // grey with mipmaps
    ID3D11ShaderResourceView *grey_srv[FLOW_LUMA], *field_srv[2];
    ID3D11UnorderedAccessView *field_uav[2];
    uint64_t flow_d3d, flow_done;

    // Changes with the format
    struct mp_image_params params;
    bool configured;
    bool broken;
    double flow_from;       // optical flow could not start: not to be tried before, INFINITY for never
    int num_starts;
    const char *unused;     // why the film plays without interpolation now, or NULL
    int w, h;
    AVBufferRef *d3d_pool;
    ID3D11Texture2D *thumb_tex, *thumb_staging;
    ID3D11UnorderedAccessView *thumb_uav;
    ID3D11Texture2D *gain_tex;          // strength of the fine detail
    ID3D11UnorderedAccessView *gain_uav;
    ID3D11ShaderResourceView *gain_srv;
    double mul;             // output frames per source frame
    double want_mul;

    // Time line
    int64_t n;              // number of the newest source frame
    struct mp_image *prev, *cur;
    bool cut;               // do not mix prev and cur
    bool smooth;            // the interval before belongs to the same movement
    int64_t last_cut;       // number of the first frame after the last cut or start
    int64_t k, k_end;       // next and last output of this interval
    double film_fps;        // of the film
    double last_pts;
    double steps[8];        // to find the rate of a film that does not tell it
    int num_steps;
    double guess;
    int num_guesses;
    int halves;             // steps of half the length in a row
    bool twice;             // the real rate is twice as high
    struct mp_stream_info *info;
    float thumb[2][THUMB_W * THUMB_H];
    float likes[4];         // likeness of the last pairs of this shot
    int num_likes;

    bool seen;              // a picture has arrived
    int64_t num_cuts, num_generated, num_missing;

    // After something went wrong
    int errors;             // since it last went well for a while
    int fine;               // pictures without an error in a row
    bool repair;            // something is to be done about it with the next frame
    double rest_until;      // the film plays as it is until then
    int num_rests;
    int num_tried;
};

#define HR(call) do { \
        HRESULT hr_ = (call); \
        if (FAILED(hr_)) { \
            MP_ERR(f, "%s:%d failed: %s\n", __func__, __LINE__, mp_HRESULT_to_str(hr_)); \
            goto fail; \
        } } while (0)
#define AV(call) do { \
        int r_ = (call); \
        if (r_ < 0) { \
            MP_ERR(f, "%s:%d failed: %s\n", __func__, __LINE__, av_err2str(r_)); \
            goto fail; \
        } } while (0)

static void free_flow(struct priv *p)
{
    fruc_flow_destroy(p->flow);
    p->flow = NULL;
    SAFE_RELEASE(p->motion_srv);
    SAFE_RELEASE(p->motion_uav);
    SAFE_RELEASE(p->motion_tex);
    for (int i = 0; i < FLOW_LUMA; i++) {
        SAFE_RELEASE(p->grey_srv[i]);
        SAFE_RELEASE(p->grey_tex[i]);
    }
    for (int i = 0; i < 2; i++) {
        SAFE_RELEASE(p->field_srv[i]);
        SAFE_RELEASE(p->field_uav[i]);
        SAFE_RELEASE(p->field_tex[i]);
    }
    p->flow_d3d = p->flow_done = 0;
}

static void free_ai(struct priv *p)
{
    for (int i = 0; i < MOONLIT_AI_INPUTS; i++)
        SAFE_RELEASE(p->ai_uav[i]);
    for (int i = 0; i < MOONLIT_AI_OUTPUTS; i++)
        SAFE_RELEASE(p->ai_srv[i]);
    SAFE_RELEASE(p->bend_uav);
    for (int i = 0; i < 2; i++) {
        SAFE_RELEASE(p->bend_srv[i]);
        SAFE_RELEASE(p->bend_tex[i]);
    }
    if (p->ai) {
        uint64_t *last = p->moonlit_ai_counters(p->ai);
        last[0] = p->ai_d3d;
        last[1] = p->ai_net;
        p->moonlit_ai_destroy(p->ai);
    }
    p->ai = NULL;
    p->ai_on = false;
    p->ai_w = p->ai_h = 0;
    p->ai_d3d = p->ai_net = 0;
}

static void unconfigure(struct mp_filter *f)
{
    struct priv *p = f->priv;
    free_flow(p);
    SAFE_RELEASE(p->thumb_uav);
    SAFE_RELEASE(p->thumb_tex);
    SAFE_RELEASE(p->thumb_staging);
    SAFE_RELEASE(p->gain_uav);
    SAFE_RELEASE(p->gain_srv);
    SAFE_RELEASE(p->gain_tex);
    av_buffer_unref(&p->d3d_pool);
    p->configured = false;
}

// Forget the time line, but keep everything else.
static void reset(struct mp_filter *f)
{
    struct priv *p = f->priv;
    mp_image_unrefp(&p->prev);
    mp_image_unrefp(&p->cur);
    p->k = 0;
    p->k_end = -1;
}

static bool load_shader(struct mp_filter *f, const BYTE *code, size_t size,
                        ID3D11ComputeShader **out)
{
    struct priv *p = f->priv;
    HRESULT hr = ID3D11Device_CreateComputeShader(p->dev, code, size, NULL, out);
    if (FAILED(hr))
        MP_ERR(f, "shader failed: %s\n", mp_HRESULT_to_str(hr));
    return SUCCEEDED(hr);
}
#define LOAD(name, out) load_shader(f, fruc_##name, sizeof(fruc_##name), out)

static void ai_log(void *user, int error, const char *text)
{
    struct mp_log *log = user;
    if (error) {
        mp_warn(log, "%s\n", text);
    } else {
        mp_verbose(log, "%s\n", text);
    }
}

// The library and its files are in the folder "ai" next to this one.
static bool load_ai(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (p->ai_lib)
        return true;

    HMODULE self = NULL;
    wchar_t path[1024];
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (void *)load_ai, &self);
    DWORD len = GetModuleFileNameW(self, path, MP_ARRAY_SIZE(path) - 32);
    wchar_t *name = len && len < MP_ARRAY_SIZE(path) - 32 ? wcsrchr(path, L'\\') : NULL;
    if (!name)
        return false;
    wcscpy(name + 1, L"ai\\moonlit_ai.dll");
    p->ai_lib = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                           LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!p->ai_lib) {
        MP_WARN(f, "The library for AI motion could not be loaded: %s\n", mp_LastError_to_str());
        return false;
    }
#define X(n) p->n = (void *)GetProcAddress(p->ai_lib, #n); if (!p->n) goto fail;
    AI_FUNCS(X)
#undef X
    return true;
fail:
    FreeLibrary(p->ai_lib);
    p->ai_lib = NULL;
    return false;
}

static struct shader_const make_const(struct priv *p, struct mp_image *img,
                                      int w, int h, float scale)
{
    bool full = img->params.repr.levels == PL_COLOR_LEVELS_FULL;
    bool wide = img->params.repr.sys == PL_COLOR_SYSTEM_BT_2020_NC;
    bool old = img->params.repr.sys == PL_COLOR_SYSTEM_BT_601;
    return (struct shader_const){
        .frame = {p->w, p->h}, .net = {w, h}, .used = {p->w * scale, p->h * scale},
        .scale = scale, .grid = 1,
        .kr = wide ? 0.2627 : old ? 0.299 : 0.2126,
        .kb = wide ? 0.0593 : old ? 0.114 : 0.0722,
        .low = full ? 0 : 16 / 255.0, .range = full ? 1 : 255 / 219.0,
        .crange = full ? 1 : 255 / 224.0,
    };
}

static bool configure_flow(struct mp_filter *f, struct mp_image *img, bool *missing)
{
    struct priv *p = f->priv;
    if (p->num_starts < p->opts->fail_start)
        return false;
    float scale = MPMIN(1.0f, MPMIN(p->opts->size / (float)p->w, p->opts->size / (float)p->h));
    int w = MP_ALIGN_UP((int)ceilf(p->w * scale), 8), h = MP_ALIGN_UP((int)ceilf(p->h * scale), 8);
    int perf = p->opts->perf >= 0 ? p->opts->perf : 1;
    for (int i = 0; i < PASSES && !p->cs_motion[PASSES - 1]; i++) {
        if (!load_shader(f, fruc_motion[i].code, fruc_motion[i].size, &p->cs_motion[i]))
            return false;
    }
    if (!p->cs_grey && !LOAD(grey, &p->cs_grey))
        return false;
    p->flow = fruc_flow_create(f->log, p->dev, MPMAX(w, 64), MPMAX(h, 64),
                               p->opts->grid ? p->opts->grid : 1, perf, missing);
    if (!p->flow)
        return false;
    int grid = p->flow->grid;
    p->grey_const = make_const(p, img, p->flow->w, p->flow->h, scale);
    p->flow_const = make_const(p, img, p->flow->gw, p->flow->gh, scale / grid);
    p->flow_const.grid = grid;
    D3D11_TEXTURE2D_DESC desc = {
        .Width = p->flow->gw, .Height = p->flow->gh * 5, .MipLevels = 1, .ArraySize = 1,
        .SampleDesc.Count = 1, .Format = DXGI_FORMAT_R16_FLOAT,
        .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
    };
    HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->motion_tex));
    HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)p->motion_tex, NULL, &p->motion_uav));
    HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)p->motion_tex, NULL, &p->motion_srv));
    desc.Height = p->flow->gh;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    for (int i = 0; i < 2; i++) {
        HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->field_tex[i]));
        HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)p->field_tex[i], NULL, &p->field_uav[i]));
        HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)p->field_tex[i], NULL, &p->field_srv[i]));
    }
    desc.Width = p->flow->w;
    desc.Height = p->flow->h;
    desc.MipLevels = 6;
    desc.Format = DXGI_FORMAT_R8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    for (int i = 0; i < FLOW_LUMA; i++) {
        HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->grey_tex[i]));
        HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)p->grey_tex[i], NULL, &p->grey_srv[i]));
    }
    MP_VERBOSE(f, "optical flow %dx%d, grid %d, perf %d\n", p->flow->w, p->flow->h, grid, perf);
    return true;
fail:
    return false;
}

// Start the network for this picture size. It is ready later.
static void configure_ai(struct mp_filter *f, struct mp_image *img)
{
    struct priv *p = f->priv;
    int w = 0, h = 0;
    float best = moonlit_ai_size(p->w, p->h, &w, &h);
    if (p->ai_failed || !load_ai(f)) {
        p->ai_failed = true;
        free_ai(p);     // nothing uses it any more
        return;
    }
    p->ai_on = false;
    if (w != p->ai_w || h != p->ai_h || (p->ai && p->moonlit_ai_state(p->ai) < 0)) {
        free_ai(p);
        p->ai = p->moonlit_ai_create(p->dev, w, h, ai_log, f->log);
        p->ai_d3d = p->moonlit_ai_counters(p->ai)[0];
        p->ai_net = p->moonlit_ai_counters(p->ai)[1];
        p->ai_w = w;
        p->ai_h = h;
    }
    p->ai_const = make_const(p, img, w, h, best);
    p->ai_const.grid = 0;
}

// Whether the network can take over from this source frame on.
static bool ai_ready(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (!p->ai || p->ai_failed)
        return false;
    int state = p->moonlit_ai_state(p->ai);
    // Reading a finished engine is as quick as starting optical flow. Building one takes
    // minutes, and optical flow helps out until then.
    double limit = mp_time_sec() + 2;
    while (p->opts->ai == AI_WAIT ? state >= 0 && state != MOONLIT_AI_READY
                                  : state == MOONLIT_AI_LOADING && mp_time_sec() < limit && !p->configured) {
        mp_sleep_ns(MP_TIME_MS_TO_NS(5));
        state = p->moonlit_ai_state(p->ai);
    }
    if (state < 0) {
        MP_WARN(f, "AI motion is not available, using optical flow.\n");
        p->ai_failed = true;
    }
    if (state != MOONLIT_AI_READY)
        return false;
    if (p->ai_uav[0])
        return true;
    for (int i = 0; i < MOONLIT_AI_INPUTS; i++) {
        HR(ID3D11Device_CreateUnorderedAccessView(p->dev,
            (ID3D11Resource *)p->moonlit_ai_input(p->ai, i), NULL, &p->ai_uav[i]));
    }
    for (int i = 0; i < MOONLIT_AI_OUTPUTS; i++) {
        HR(ID3D11Device_CreateShaderResourceView(p->dev,
            (ID3D11Resource *)p->moonlit_ai_output(p->ai, i), NULL, &p->ai_srv[i]));
    }
    D3D11_TEXTURE2D_DESC desc = {
        .Width = p->ai_w, .Height = p->ai_h * 5, .MipLevels = 1, .ArraySize = 1,
        .SampleDesc.Count = 1, .Format = DXGI_FORMAT_R16_FLOAT,
        .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
    };
    for (int i = 0; i < 2; i++) {
        HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->bend_tex[i]));
        HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)p->bend_tex[i], NULL, &p->bend_srv[i]));
    }
    HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)p->bend_tex[0], NULL, &p->bend_uav));
    return true;
fail:
    p->ai_failed = true;
    return false;
}

static bool configure(struct mp_filter *f, struct mp_image *img)
{
    struct priv *p = f->priv;
    unconfigure(f);

    p->w = MP_ALIGN_UP(img->w, 2);
    p->h = MP_ALIGN_UP(img->h, 2);

    if (p->opts->ai)
        configure_ai(f, img);
    bool ready = ai_ready(f);
    if (!ready) {
        if (mp_time_sec() < p->flow_from)
            goto fail;
        bool missing = false;
        if (!configure_flow(f, img, &missing)) {
            // It may only have been short of memory.
            p->flow_from = missing || ++p->num_starts > 3 ? INFINITY : mp_time_sec() + 10;
            goto fail;
        }
    }

    AV((p->d3d_pool = av_hwframe_ctx_alloc(p->d3d_ref)) ? 0 : AVERROR(ENOMEM));
    AVHWFramesContext *fc = (void *)p->d3d_pool->data;
    fc->format = AV_PIX_FMT_D3D11;
    fc->sw_format = imgfmt2pixfmt(img->params.hw_subfmt);
    fc->width = p->w;
    fc->height = p->h;
    ((AVD3D11VAFramesContext *)fc->hwctx)->BindFlags =
        D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    AV(av_hwframe_ctx_init(p->d3d_pool));

    D3D11_TEXTURE2D_DESC desc = {
        .Width = THUMB_W, .Height = THUMB_H, .MipLevels = 1, .ArraySize = 1,
        .SampleDesc.Count = 1, .BindFlags = D3D11_BIND_UNORDERED_ACCESS,
        .Format = DXGI_FORMAT_R32_FLOAT,
    };
    HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->thumb_tex));
    HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)p->thumb_tex,
                                              NULL, &p->thumb_uav));
    D3D11_TEXTURE2D_DESC gain = {
        .Width = (p->w + GAIN_PART - 1) / GAIN_PART, .Height = (p->h + GAIN_PART - 1) / GAIN_PART,
        .MipLevels = 1, .ArraySize = 1, .SampleDesc.Count = 1, .Format = DXGI_FORMAT_R16_FLOAT,
        .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
    };
    HR(ID3D11Device_CreateTexture2D(p->dev, &gain, NULL, &p->gain_tex));
    HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)p->gain_tex, NULL, &p->gain_uav));
    HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)p->gain_tex, NULL, &p->gain_srv));
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &p->thumb_staging));

    p->ai_on = ready;
    p->params = img->params;
    p->n = -1;
    p->bend_n = p->ai_last_n = -9;
    p->configured = true;
    return true;
fail:
    unconfigure(f);
    return false;
}

// Dispatches are recorded separately and executed in one call that restores the
// state, because the VO uses the same immediate context from another thread.
static void dispatch(struct priv *p, ID3D11ComputeShader *cs, ID3D11ShaderResourceView *srv,
                     ID3D11UnorderedAccessView *uav, int x, int y)
{
    ID3D11DeviceContext_CSSetShader(p->deferred, cs, NULL, 0);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(p->deferred, 0, 1, &uav, NULL);
    ID3D11DeviceContext_CSSetShaderResources(p->deferred, 0, 1, &srv);
    ID3D11DeviceContext_Dispatch(p->deferred, x, y, 1);
    srv = NULL;
    uav = NULL;
    ID3D11DeviceContext_CSSetShaderResources(p->deferred, 0, 1, &srv);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(p->deferred, 0, 1, &uav, NULL);
}

static void dispatch_const(struct priv *p, struct shader_const *c, ID3D11ComputeShader *cs, int num,
                        ID3D11ShaderResourceView **srv, ID3D11UnorderedAccessView *uav,
                        int plane, int x, int y)
{
    c->plane = plane;
    ID3D11DeviceContext_UpdateSubresource(p->deferred, (ID3D11Resource *)p->constants, 0, NULL,
                                          c, 0, 0);
    ID3D11DeviceContext_CSSetConstantBuffers(p->deferred, 0, 1, &p->constants);
    ID3D11DeviceContext_CSSetSamplers(p->deferred, 0, 1, &p->sampler);
    if (num > 1)
        ID3D11DeviceContext_CSSetShaderResources(p->deferred, 1, num - 1, srv + 1);
    dispatch(p, cs, srv[0], uav, (x + 7) / 8, (y + 7) / 8);
    ID3D11ShaderResourceView *none[7] = {0};
    ID3D11DeviceContext_CSSetShaderResources(p->deferred, 0, 7, none);
}

static HRESULT execute(struct priv *p)
{
    ID3D11CommandList *list = NULL;
    HRESULT hr = ID3D11DeviceContext_FinishCommandList(p->deferred, FALSE, &list);
    if (SUCCEEDED(hr))
        ID3D11DeviceContext_ExecuteCommandList(p->ctx, list, TRUE);
    SAFE_RELEASE(list);
    return hr;
}

// Likeness of the structure, 1 = the same. It does not depend on the brightness, so
// fades are no cuts and dark scenes work as well.
static double likeness(const float *a, const float *b)
{
    const int num = THUMB_W * THUMB_H;
    double ma = 0, mb = 0, aa = 0, bb = 0, ab = 0;
    for (int i = 0; i < num; i++) {
        ma += a[i];
        mb += b[i];
    }
    ma /= num;
    mb /= num;
    for (int i = 0; i < num; i++) {
        double x = a[i] - ma, y = b[i] - mb;
        aa += x * x;
        bb += y * y;
        ab += x * y;
    }
    // Without the last term, noise in black pictures would count as structure.
    return (ab / num + 1e-6) / (sqrt(aa * bb) / num + 1e-6);
}

enum { BLOCK = 8, BLOCK_STEP = 4, BLOCKS_X = (THUMB_W - BLOCK) / BLOCK_STEP + 1,
       BLOCKS_Y = (THUMB_H - BLOCK) / BLOCK_STEP + 1 };
typedef int blocks[BLOCKS_Y][BLOCKS_X][2];

// Where every block of b fits best in a.
static void find_blocks(const float *a, const float *b, blocks from)
{
    enum { RX = 8, RY = 5 };
    for (int q = 0; q < BLOCKS_Y; q++) {
        for (int r = 0; r < BLOCKS_X; r++) {
            int x = r * BLOCK_STEP, y = q * BLOCK_STEP;
            float best = INFINITY;
            for (int v = MPMAX(-RY, -y); v <= MPMIN(RY, THUMB_H - BLOCK - y); v++) {
                for (int u = MPMAX(-RX, -x); u <= MPMIN(RX, THUMB_W - BLOCK - x); u++) {
                    float e = 1e-5f * (abs(u) + abs(v));    // rather the near one
                    for (int j = 0; j < BLOCK && e < best; j++) {
                        for (int i = 0; i < BLOCK; i++) {
                            float d = a[(y + v + j) * THUMB_W + x + u + i] -
                                      b[(y + j) * THUMB_W + x + i];
                            e += d * d;
                        }
                    }
                    if (e < best) {
                        best = e;
                        from[q][r][0] = u;
                        from[q][r][1] = v;
                    }
                }
            }
        }
    }
}

static int compare_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

// Every block goes where most of its neighbours go.
static void agree(blocks from, blocks out)
{
    for (int q = 0; q < BLOCKS_Y; q++) {
        for (int r = 0; r < BLOCKS_X; r++) {
            for (int c = 0; c < 2; c++) {
                int t[9], n = 0;
                for (int y = MPMAX(0, q - 1); y <= MPMIN(BLOCKS_Y - 1, q + 1); y++) {
                    for (int x = MPMAX(0, r - 1); x <= MPMIN(BLOCKS_X - 1, r + 1); x++)
                        t[n++] = from[y][x][c];
                }
                qsort(t, n, sizeof(t[0]), compare_int);
                out[q][r][c] = n & 1 ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2;
            }
        }
    }
}

// How much b is like a picture built from these pieces of a, so that movement
// disappears and only new content stays different.
static double likeness_moved(const float *a, const float *b, blocks from)
{
    float sum[THUMB_W * THUMB_H] = {0}, num[THUMB_W * THUMB_H] = {0};
    for (int q = 0; q < BLOCKS_Y; q++) {
        for (int r = 0; r < BLOCKS_X; r++) {
            int x = r * BLOCK_STEP, y = q * BLOCK_STEP;
            int u = MPCLAMP(x + from[q][r][0], 0, THUMB_W - BLOCK);
            int v = MPCLAMP(y + from[q][r][1], 0, THUMB_H - BLOCK);
            for (int j = 0; j < BLOCK; j++) {
                for (int i = 0; i < BLOCK; i++) {
                    sum[(y + j) * THUMB_W + x + i] += a[(v + j) * THUMB_W + u + i];
                    num[(y + j) * THUMB_W + x + i]++;
                }
            }
        }
    }
    for (int i = 0; i < THUMB_W * THUMB_H; i++)
        sum[i] /= MPMAX(num[i], 1);
    return likeness(sum, b);
}

// Movement and a new shot both change the picture. But what moves mostly did so before,
// and its pieces go together, while a new shot comes suddenly. Pieces alone can build one
// quiet picture from another one rather well.
static bool is_cut(struct mp_filter *f)
{
    struct priv *p = f->priv;
    const float *ab[2] = {p->thumb[(p->n - 1) & 1], p->thumb[p->n & 1]};
    double like = likeness(ab[0], ab[1]), pieces = like, together = like, limit = 0;
    if (like < 0.9 && p->opts->cut > 0) {
        for (int i = 0; i < 2; i++) {
            blocks from, most;
            find_blocks(ab[i], ab[!i], from);
            agree(from, most);
            pieces = MPMAX(pieces, likeness_moved(ab[i], ab[!i], from));
            together = MPMAX(together, likeness_moved(ab[i], ab[!i], most));
        }
        limit = p->opts->cut - 0.1;     // nothing is known at the beginning of a shot
        if (p->num_likes) {
            // Drawn films hold a picture for up to three frames and then move.
            double before = 1;
            for (int i = 0; i < MPMIN(p->num_likes, MP_ARRAY_SIZE(p->likes)); i++)
                before = MPMIN(before, p->likes[i]);
            limit = MPMIN(0.96, p->opts->cut - 0.3 + MPMAX(0, before - like));
        }
    }
    bool cut = pieces < limit && together < 0.85;
    p->likes[p->num_likes++ % MP_ARRAY_SIZE(p->likes)] = like;
    if (cut)
        p->num_likes = 0;
    MP_TRACE(f, "frame %"PRId64" pts %f like %.4f %.4f %.4f limit %.4f%s\n", p->n, p->cur->pts,
             like, pieces, together, limit, cut ? " cut" : "");
    return cut;
}

static struct mp_image *new_image(struct mp_filter *f, struct mp_image *like)
{
    struct priv *p = f->priv;
    struct mp_image *res = NULL;
    AVFrame *av = av_frame_alloc();
    MP_HANDLE_OOM(av);
    AV(av_hwframe_get_buffer(p->d3d_pool, av, 0));
    res = mp_image_from_av_frame(av);
    if (res) {
        mp_image_copy_attributes(res, like);
        res->params = like->params;
        res->w = like->w;
        res->h = like->h;
    }
fail:
    av_frame_free(&av);
    return res;
}

// A plane of a frame as shader input or output. The texture can be an array.
static HRESULT plane_view(struct mp_image *img, int plane, ID3D11Device *dev,
                          ID3D11ShaderResourceView **srv, ID3D11UnorderedAccessView **uav)
{
    ID3D11Texture2D *tex = (void *)img->planes[0];
    int slice = (intptr_t)img->planes[1];
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D_GetDesc(tex, &td);
    bool ten = td.Format == DXGI_FORMAT_P010;
    DXGI_FORMAT fmt = plane ? (ten ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R8G8_UNORM)
                            : (ten ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM);
    if (srv) {
        D3D11_SHADER_RESOURCE_VIEW_DESC d = {.Format = fmt};
        if (td.ArraySize == 1) {
            d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            d.Texture2D.MipLevels = 1;
        } else {
            d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            d.Texture2DArray.MipLevels = 1;
            d.Texture2DArray.FirstArraySlice = slice;
            d.Texture2DArray.ArraySize = 1;
        }
        return ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)tex, &d, srv);
    }
    D3D11_UNORDERED_ACCESS_VIEW_DESC d = {.Format = fmt};
    if (td.ArraySize == 1) {
        d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    } else {
        d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
        d.Texture2DArray.FirstArraySlice = slice;
        d.Texture2DArray.ArraySize = 1;
    }
    return ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)tex, &d, uav);
}

// Copy of a source frame in our own pool. Everything that leaves this filter has
// to come from one pool, or the filters behind it start again with every frame.
static struct mp_image *own_copy(struct mp_filter *f, struct mp_image *img)
{
    struct priv *p = f->priv;
    struct mp_image *res = new_image(f, img);
    if (res) {
        D3D11_BOX box = {0, 0, 0, p->w, p->h, 1};
        ID3D11DeviceContext_CopySubresourceRegion(p->ctx,
            (ID3D11Resource *)res->planes[0], (intptr_t)res->planes[1], 0, 0, 0,
            (ID3D11Resource *)img->planes[0], (intptr_t)img->planes[1], &box);
    }
    return res;
}

// Small copy of a source frame for the network.
static bool feed_ai(struct mp_filter *f, struct mp_image *img, int64_t n)
{
    struct priv *p = f->priv;
    ID3D11ShaderResourceView *srv[2] = {0};
    bool ok = false;
    for (int i = 0; i < 2; i++)
        HR(plane_view(img, i, p->dev, &srv[i], NULL));
    dispatch_const(p, &p->ai_const, p->cs_rgb, 2, srv, p->ai_uav[n % MOONLIT_AI_INPUTS], 0, p->ai_w, p->ai_h);
    ok = true;
fail:
    for (int i = 0; i < 2; i++)
        SAFE_RELEASE(srv[i]);
    return ok;
}

// Hand a source frame to the network or to the optical flow unit.
static bool feed(struct mp_filter *f, struct mp_image *img, bool pair)
{
    struct priv *p = f->priv;
    ID3D11ShaderResourceView *srv = NULL;
    bool ok = false, both = false;      // the picture before is new for the network, too

    if (!p->ai_on && ai_ready(f)) {
        MP_VERBOSE(f, "AI motion takes over\n");
        free_flow(p);
        p->ai_on = true;
        both = p->prev;
        if (both && !feed_ai(f, p->prev, p->n))
            goto fail;
    }
    int64_t n = p->n + 1;
    HR(plane_view(img, 0, p->dev, &srv, NULL));
    if (p->ai_on) {
        if (!feed_ai(f, img, n))
            goto fail;
        if (p->ai_last_n == p->n && pair) {
            ID3D11DeviceContext_CopyResource(p->deferred, (ID3D11Resource *)p->bend_tex[1],
                (ID3D11Resource *)p->moonlit_ai_output(p->ai, p->ai_last));
            p->bend_n = p->n;
        }
    } else {
        dispatch_const(p, &p->grey_const, p->cs_grey, 1, &srv, p->flow->luma_uav[n % FLOW_LUMA],
                       0, p->flow->w, p->flow->h);
        ID3D11Resource *from;
        ID3D11ShaderResourceView_GetResource(p->flow->luma_srv[n % FLOW_LUMA], &from);
        ID3D11DeviceContext_CopySubresourceRegion(p->deferred,
            (ID3D11Resource *)p->grey_tex[n % FLOW_LUMA], 0, 0, 0, 0, from, 0, NULL);
        ID3D11Resource_Release(from);
        ID3D11DeviceContext_GenerateMips(p->deferred, p->grey_srv[n % FLOW_LUMA]);
        if (p->flow_done)
            HR(ID3D11DeviceContext4_Wait(p->ctx4, p->flow->fence_vk, p->flow_done));
    }
    dispatch(p, p->cs_thumb, srv, p->thumb_uav, THUMB_W / 4, THUMB_H / 4);
    ID3D11DeviceContext_CopyResource(p->deferred, (ID3D11Resource *)p->thumb_staging,
                                     (ID3D11Resource *)p->thumb_tex);
    // The network may still read the picture that was in this place before.
    if (p->ai_on)
        HR(ID3D11DeviceContext4_Wait(p->ctx4, p->moonlit_ai_fence(p->ai, 1), p->ai_net));
    HR(execute(p));
    if (p->ai_on) {
        HR(ID3D11DeviceContext4_Signal(p->ctx4, p->moonlit_ai_fence(p->ai, 0), ++p->ai_d3d));
        for (int64_t i = both ? n - 1 : n; i <= n; i++) {
            if (!p->moonlit_ai_picture(p->ai, i % MOONLIT_AI_INPUTS, p->ai_d3d, p->ai_net + 1))
                goto fail;
            p->ai_net++;
        }
    } else {
        HR(ID3D11DeviceContext4_Signal(p->ctx4, p->flow->fence_d3d, ++p->flow_d3d));
    }
    ID3D11DeviceContext_Flush(p->ctx);
    if (!p->ai_on && !(p->flow_done = fruc_flow_run(p->flow, n, pair, p->flow_d3d)))
        goto fail;
    p->n = n;

    // Waiting inside of Map() would keep the device from the video output meanwhile.
    D3D11_MAPPED_SUBRESOURCE map;
    HRESULT ready;
    double limit = mp_time_sec() + 2;
    while ((ready = ID3D11DeviceContext_Map(p->ctx, (ID3D11Resource *)p->thumb_staging, 0,
                                            D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &map))
           == DXGI_ERROR_WAS_STILL_DRAWING && mp_time_sec() < limit)
        mp_sleep_ns(MP_TIME_US_TO_NS(200));
    HR(ready);
    for (int y = 0; y < THUMB_H; y++) {
        memcpy(&p->thumb[p->n & 1][y * THUMB_W], (char *)map.pData + y * map.RowPitch,
               THUMB_W * sizeof(float));
    }
    ID3D11DeviceContext_Unmap(p->ctx, (ID3D11Resource *)p->thumb_staging, 0);
    ok = true;
fail:
    SAFE_RELEASE(srv);
    return ok;
}

// One failure is only one missing picture. When it goes on, everything is made anew, then
// optical flow takes over from the network, and then the film plays as it is for a while.
static void failed(struct mp_filter *f)
{
    struct priv *p = f->priv;
    ID3D11CommandList *list = NULL;     // what was recorded so far must not run later
    ID3D11DeviceContext_FinishCommandList(p->deferred, FALSE, &list);
    SAFE_RELEASE(list);
    p->fine = 0;
    if (p->repair)
        return;     // this frame has had its failure
    p->repair = true;
    if (++p->errors <= 4)
        return;
    p->broken = true;
    p->unused = "error";
    if (p->num_rests++ < 3)
        p->rest_until = mp_time_sec() + 10;
    MP_WARN(f, "Too many failures, playing without interpolation%s.\n", p->rest_until ? " for 10 s" : "");
}

// Before the next frame of the film.
static void repair(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (p->broken && p->rest_until && mp_time_sec() > p->rest_until) {
        p->broken = false;
        p->rest_until = 0;
        p->errors = 0;
        p->repair = true;
    }
    if (!p->repair || p->broken)
        return;
    p->repair = false;
    if (p->errors == 1)
        return;
    if (p->errors == 3 && p->ai_on) {
        MP_WARN(f, "AI motion fails, using optical flow.\n");
        p->ai_failed = true;
    }
    reset(f);
    unconfigure(f);
    if (p->ai_failed)
        free_ai(p);
}

// The picture at the time "at" between prev and cur.
static struct mp_image *fetch(struct mp_filter *f, double at)
{
    struct priv *p = f->priv;
    ID3D11ShaderResourceView *srv[2][6] = {0};
    ID3D11UnorderedAccessView *uav[2] = {0};
    int o = p->ai_next++ % MOONLIT_AI_OUTPUTS;
    struct mp_image *res = new_image(f, p->prev);
    if (!res)
        goto fail;
    if (p->broken)
        goto fail;
    if (p->opts->fail && ++p->num_tried > 50 && p->num_tried <= 50 + p->opts->fail)
        goto fail;

    ID3D11ShaderResourceView *motion = p->motion_srv;
    struct shader_const *c = &p->flow_const;
    if (p->ai_on) {
        // It waits for everything before, including the last use of its output.
        if (!p->moonlit_ai_run(p->ai, (p->n - 1) % MOONLIT_AI_INPUTS, at, o, p->ai_d3d, p->ai_net + 1))
            goto fail;
        c = &p->ai_const;
        c->time = at;
        ID3D11ShaderResourceView *in[2] = {p->ai_srv[o], p->bend_srv[1]};
        bool bend = p->smooth && p->bend_n == p->n - 1;
        dispatch_const(p, c, p->cs_bend, 2, in, p->bend_uav, bend, p->ai_w / 2, p->ai_h / 2);   // groups of 16
        motion = p->bend_srv[0];
        p->ai_last = o;
        p->ai_last_n = p->n;
        HR(ID3D11DeviceContext4_Wait(p->ctx4, p->moonlit_ai_fence(p->ai, 1), ++p->ai_net));
    } else {
        struct fruc_flow *w = p->flow;
        ID3D11ShaderResourceView **flow = w->flow_srv[p->n % FLOW_PAIRS];
        c->time = at;
        for (int i = 0; i < PASSES; i++) {
            // The last two are the motion of the interval before, if there is one.
            ID3D11ShaderResourceView **before = w->flow_srv[(p->n - 1 + FLOW_PAIRS) % FLOW_PAIRS];
            ID3D11ShaderResourceView *in[7] = {
                p->grey_srv[(p->n - 1) % FLOW_LUMA], p->grey_srv[p->n % FLOW_LUMA],
                flow[0], flow[1], p->field_srv[!(i & 1)],
                p->smooth ? before[0] : NULL, p->smooth ? before[1] : NULL,
            };
            dispatch_const(p, c, p->cs_motion[i], 7, in,
                           i == PASSES - 1 ? p->motion_uav : p->field_uav[i & 1], 0, w->gw, w->gh);
        }
        HR(ID3D11DeviceContext4_Wait(p->ctx4, w->fence_vk, p->flow_done));
    }
    for (int i = 0; i < 2; i++) {
        HR(plane_view(p->prev, i, p->dev, &srv[i][0], NULL));
        HR(plane_view(p->cur, i, p->dev, &srv[i][1], NULL));
        HR(plane_view(res, i, p->dev, NULL, &uav[i]));
        srv[i][2] = motion;
        srv[i][3] = srv[0][0];
        srv[i][4] = srv[0][1];
        srv[i][5] = p->gain_srv;
        if (!i) {
            dispatch_const(p, c, p->cs_gain, 5, srv[i], p->gain_uav, 0,
                           (p->w + GAIN_PART - 1) / GAIN_PART, (p->h + GAIN_PART - 1) / GAIN_PART);
        }
        dispatch_const(p, c, p->cs_warp[i], 6, srv[i], uav[i], i, p->w >> i, p->h >> i);
    }
    HR(execute(p));
    if (p->ai_on)
        HR(ID3D11DeviceContext4_Signal(p->ctx4, p->moonlit_ai_fence(p->ai, 0), ++p->ai_d3d));
    ID3D11DeviceContext_Flush(p->ctx);
    goto done;
fail:
    TA_FREEP(&res);
    failed(f);
done:
    for (int i = 0; i < 2; i++) {
        SAFE_RELEASE(srv[i][0]);
        SAFE_RELEASE(srv[i][1]);
        SAFE_RELEASE(uav[i]);
    }
    return res;
}

// Next frame of the current interval, which goes from prev (exclusive) to cur
// (inclusive).
static struct mp_image *next_output(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (!p->cur || p->k > p->k_end)
        return NULL;

    int64_t k = p->k++;
    double at = k / p->mul - (p->n - 1);
    double length = p->cur->pts - p->prev->pts;
    double snap = 0.1 / p->mul;     // so close to a source frame that it is used itself
    struct mp_image *res = NULL;
    if (at >= 1 - snap) {
        res = mp_image_new_ref(p->cur);
    } else if (at <= snap || p->cut) {
        res = mp_image_new_ref(p->prev);
    } else if ((res = fetch(f, at))) {
        p->num_generated++;
        if (++p->fine >= 100)
            p->errors = 0;
    } else {
        p->num_missing++;
        MP_WARN(f, "no generated frame %"PRId64"\n", k);
        res = mp_image_new_ref(at < 0.5 ? p->prev : p->cur);
    }
    res->pts = at >= 1 - snap ? p->cur->pts : p->prev->pts + at * length;
    res->dts = MP_NOPTS_VALUE;
    res->pkt_duration = length / p->mul;
    res->nominal_fps = p->prev->nominal_fps * p->mul;
    return res;
}

// Some files do not tell their frame rate. It follows from the distance of some frames.
static void guess_rate(struct priv *p, struct mp_image *img)
{
    double step = img->pts - p->last_pts;
    if (step <= 0 || step > 0.5)
        p->num_steps = 0;   // the first one, or after a jump
    else
        p->steps[p->num_steps++] = step;
    if (p->num_steps == MP_ARRAY_SIZE(p->steps)) {
        double sum = 0;
        for (int i = 0; i < p->num_steps; i++)
            sum += p->steps[i];
        double mean = sum / p->num_steps;
        p->num_guesses++;
        bool even = true;   // but for the rounding to milliseconds
        for (int i = 0; i < p->num_steps; i++)
            even &= fabs(p->steps[i] - mean) < 0.3 * mean;
        // Small differences are only the rounding, and every change is visible.
        if (even && fabs(p->guess * mean - 1) > 0.05) {
            static const double usual[] = {24000 / 1001.0, 25, 30000 / 1001.0, 50, 60000 / 1001.0};
            p->guess = 1 / mean;
            for (int i = 0; i < MP_ARRAY_SIZE(usual); i++) {
                if (fabs(p->guess / usual[i] - 1) < 0.01)
                    p->guess = usual[i];
            }
        }
        p->num_steps = 0;
    }
    img->nominal_fps = p->guess;
}

// A deinterlacer makes two pictures out of one, but does not say so in the frame rate.
static void correct_rate(struct priv *p, struct mp_image *img)
{
    double step = (img->pts - p->last_pts) * img->nominal_fps;
    if (img->nominal_fps < 1) {
        guess_rate(p, img);
        p->last_pts = img->pts;
        return;
    }
    p->last_pts = img->pts;
    if (step > 0.45 && step < 0.55) {
        p->halves = MPMIN(p->halves + 1, 4);
    } else if (step > 0.55 && step < 10) {
        p->halves = MPMAX(p->halves - 1, 0);
    }
    if (p->halves == 4)
        p->twice = true;
    if (p->halves == 0)
        p->twice = false;
    if (p->twice)
        img->nominal_fps *= 2;
}

// How many pictures to make out of one: not more than wanted, and not more than the
// display can show when the film plays faster.
static double get_mul(struct priv *p, struct mp_image *img)
{
    if (img->nominal_fps < 1)
        return 0;
    double speed = p->info && p->info->speed && *p->info->speed > 0 ? *p->info->speed : 1;
    double display = p->info && p->info->get_display_fps ? p->info->get_display_fps(p->info) : 0;
    double mul = p->opts->fps > 0 ? p->opts->fps / img->nominal_fps : 5;
    // 24 and 23.976 fps give exactly 5 pictures per frame at 120 fps and 2.5 at 60 fps,
    // so that as many pictures as possible are those of the film.
    if (fabs(mul * 2 - rint(mul * 2)) < 0.02)
        mul = rint(mul * 2) / 2;
    double shown = img->nominal_fps * speed;
    if (display > 1 && mul * shown > display * 1.01) {
        mul = display * 0.9995 / shown; // one for each refresh, and rather one too few
        double half = rint(mul * 2) / 2;
        if (fabs(mul - half) < 0.01 && half * shown <= display * 1.01)
            mul = half;                 // as above
    }
    if (p->opts->fps > 0)
        mul = MPMIN(mul, MPMAX(p->opts->fps * 1.3 / shown, 1));
    // The speed also changes a little to follow the sound.
    if (p->want_mul > 0 && fabs(mul / p->want_mul - 1) < 0.01)
        mul = p->want_mul;
    return mul;
}

static void process(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (!mp_pin_in_needs_data(f->ppins[1]))
        return;

    struct mp_image *out = next_output(f);
    if (out) {
        mp_pin_in_write(f->ppins[1], MAKE_FRAME(MP_FRAME_VIDEO, out));
        return;
    }

    struct mp_frame frame = mp_pin_out_read(f->ppins[0]);
    if (frame.type != MP_FRAME_VIDEO) {
        if (frame.type == MP_FRAME_EOF)
            reset(f);
        mp_pin_in_write(f->ppins[1], frame);
        return;
    }

    struct mp_image *img = frame.data;
    correct_rate(p, img);
    repair(f);
    double mul = get_mul(p, img);
    const char *unused = NULL;
    if (p->broken) {
        unused = p->unused;
    } else if (img->imgfmt != IMGFMT_D3D11) {
        unused = "software";    // decoded by the processor
    } else if (mul > 0 && mul < 1.2) {
        unused = "smooth";
    } else if (img->nominal_fps < 1 && p->num_guesses < 5) {
        unused = "waiting";     // for the rate
    } else if (mul <= 0 || mul > 10 || img->pts == MP_NOPTS_VALUE ||
               (img->params.hw_subfmt != IMGFMT_NV12 && img->params.hw_subfmt != IMGFMT_P010)) {
        unused = "format";
    }
    if (!unused && p->configured && mul != p->want_mul) {
        reset(f);   // shows this frame as it is and goes on from there
        p->mul = p->want_mul = mul;
    }
    if (!unused && (!p->configured ||
        img->w != p->params.w || img->h != p->params.h ||
        img->params.hw_subfmt != p->params.hw_subfmt))
    {
        reset(f);
        p->mul = p->want_mul = mul;
        double start = mp_time_sec();
        if (configure(f, img)) {
            MP_VERBOSE(f, "%dx%d %.3f fps x%.4f, ready in %.0f ms\n", img->w, img->h,
                       img->nominal_fps, mul, (mp_time_sec() - start) * 1000);
        } else {
            unused = "card";
            // Without optical flow the film plays as it is until the network is ready.
            bool waits = p->ai && !p->ai_failed && p->moonlit_ai_state(p->ai) >= 0;
            p->broken = !waits || mp_time_sec() >= p->flow_from;
            if (p->broken && p->flow_from < INFINITY && p->num_rests++ < 3)
                p->rest_until = mp_time_sec() + 10;
        }
    }
    if (unused && (!p->unused || strcmp(p->unused, unused)))
        MP_WARN(f, "Playing without interpolation (%s).\n", unused);
    p->unused = unused;
    p->seen = true;
    if (unused) {
        reset(f);
        mp_pin_in_write(f->ppins[1], frame);
        return;
    }

    bool first = !p->cur || img->pts <= p->cur->pts || img->pts > p->cur->pts + 0.5;
    mp_image_unrefp(&p->prev);
    p->prev = p->cur;
    p->cur = own_copy(f, img);
    if (!p->cur) {
        mp_pin_in_write(f->ppins[1], frame);
        reset(f);
        failed(f);
        return;
    }
    talloc_free(img);
    img = p->cur;
    if (p->info && p->info->skip_to &&
        img->pts + 1.5 / img->nominal_fps < *p->info->skip_to)
    {
        // Thrown away by the player anyway.
        mp_pin_in_write(f->ppins[1], MAKE_FRAME(MP_FRAME_VIDEO, mp_image_new_ref(img)));
        reset(f);
        return;
    }
    if (!feed(f, img, !first)) {
        mp_pin_in_write(f->ppins[1], MAKE_FRAME(MP_FRAME_VIDEO, mp_image_new_ref(img)));
        reset(f);
        failed(f);
        return;
    }
    if (first) {
        // Show the first one at once, without looking back.
        mp_image_unrefp(&p->prev);
        p->last_cut = p->n;
        p->num_likes = 0;
        p->k = 0;
        p->k_end = -1;
        mp_pin_in_write(f->ppins[1], MAKE_FRAME(MP_FRAME_VIDEO, mp_image_new_ref(img)));
        return;
    }
    p->cut = is_cut(f);
    if (p->cut)
        p->last_cut = p->n;
    p->smooth = p->n - p->last_cut >= 2;
    p->film_fps = img->nominal_fps;
    p->num_cuts += p->cut;
    // Everything in (n - 1, n], where numbers next to a source frame belong to it.
    double snap = 0.1;
    p->k = (int64_t)floor((p->n - 1) * p->mul + snap) + 1;
    p->k_end = (int64_t)floor(p->n * p->mul + snap);
    mp_filter_internal_mark_progress(f);
}

static void destroy(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (p->configured) {
        MP_VERBOSE(f, "%"PRId64" generated, %"PRId64" missing, %"PRId64" cuts\n",
                   p->num_generated, p->num_missing, p->num_cuts);
    }
    reset(f);
    unconfigure(f);
    free_ai(p);
    if (p->ai_lib)
        FreeLibrary(p->ai_lib);
    SAFE_RELEASE(p->cs_rgb);
    SAFE_RELEASE(p->cs_grey);
    SAFE_RELEASE(p->cs_bend);
    SAFE_RELEASE(p->cs_gain);
    for (int i = 0; i < PASSES; i++)
        SAFE_RELEASE(p->cs_motion[i]);
    SAFE_RELEASE(p->sampler);
    SAFE_RELEASE(p->constants);
    for (int i = 0; i < 2; i++)
        SAFE_RELEASE(p->cs_warp[i]);
    SAFE_RELEASE(p->cs_thumb);
    SAFE_RELEASE(p->deferred);
    SAFE_RELEASE(p->ctx4);
    SAFE_RELEASE(p->ctx);
    SAFE_RELEASE(p->dev5);
    SAFE_RELEASE(p->dev);
    av_buffer_unref(&p->d3d_ref);
}

// For the player: what is in use, or why nothing is.
static bool command(struct mp_filter *f, struct mp_filter_command *cmd)
{
    struct priv *p = f->priv;
    if (cmd->type != MP_FILTER_COMMAND_GET_META)
        return false;
    struct mp_tags *t = talloc_zero(NULL, struct mp_tags);
    int ai = p->ai ? p->moonlit_ai_state(p->ai) : MOONLIT_AI_FAILED;
    mp_tags_set_str(t, "state", !p->seen ? "waiting" : p->unused ? p->unused : p->ai_on ? "ai" : "flow");
    mp_tags_set_str(t, "ai", !p->opts->ai ? "off" : !p->seen ? "waiting" :
                    ai == MOONLIT_AI_READY && !p->ai_failed ? "ready" :
                    ai == MOONLIT_AI_BUILDING ? "building" : ai == MOONLIT_AI_LOADING ? "loading" :
                    p->ai_failed && !p->ai_lib ? "missing" : p->ai_failed || p->ai ? "failed" : "waiting");
    if (p->seen && !p->unused)
        mp_tags_set_str(t, "fps", mp_tprintf(40, "%.3f", p->film_fps * p->mul));
    *(struct mp_tags **)cmd->res = t;
    return true;
}

static const struct mp_filter_info vf_fruc_filter = {
    .name = "fruc",
    .process = process,
    .reset = reset,
    .command = command,
    .destroy = destroy,
    .priv_size = sizeof(struct priv),
};

static struct mp_filter *create(struct mp_filter *parent, void *options)
{
    struct mp_filter *f = mp_filter_create(parent, &vf_fruc_filter);
    if (!f) {
        talloc_free(options);
        return NULL;
    }
    mp_filter_add_pin(f, MP_PIN_IN, "in");
    mp_filter_add_pin(f, MP_PIN_OUT, "out");
    struct priv *p = f->priv;
    p->opts = talloc_steal(p, options);
    p->k_end = -1;
    p->info = mp_filter_find_stream_info(f);

    struct mp_hwdec_ctx *hw = mp_filter_load_hwdec_device(f, IMGFMT_D3D11,
                                                          AV_HWDEVICE_TYPE_D3D11VA);
    if (!hw || !hw->av_device_ref)
        goto fail;
    p->d3d_ref = av_buffer_ref(hw->av_device_ref);
    p->dev = ((AVD3D11VADeviceContext *)((AVHWDeviceContext *)p->d3d_ref->data)->hwctx)->device;
    ID3D11Device_AddRef(p->dev);
    HR(ID3D11Device_QueryInterface(p->dev, &IID_ID3D11Device5, (void **)&p->dev5));
    ID3D11Device_GetImmediateContext(p->dev, &p->ctx);
    HR(ID3D11DeviceContext_QueryInterface(p->ctx, &IID_ID3D11DeviceContext4, (void **)&p->ctx4));
    HR(ID3D11Device_CreateDeferredContext(p->dev, 0, &p->deferred));
    if (!LOAD(thumb, &p->cs_thumb) ||
        !LOAD(rgb, &p->cs_rgb) ||
        !LOAD(bend, &p->cs_bend) ||
        !LOAD(gain, &p->cs_gain) ||
        !LOAD(warp_luma, &p->cs_warp[0]) ||
        !LOAD(warp_chroma, &p->cs_warp[1]))
        goto fail;
    D3D11_SAMPLER_DESC sd = {
        .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR,
        .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP,
        .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxLOD = D3D11_FLOAT32_MAX,
    };
    HR(ID3D11Device_CreateSamplerState(p->dev, &sd, &p->sampler));
    D3D11_BUFFER_DESC bd = {
        .ByteWidth = sizeof(struct shader_const), .BindFlags = D3D11_BIND_CONSTANT_BUFFER,
    };
    HR(ID3D11Device_CreateBuffer(p->dev, &bd, NULL, &p->constants));
    return f;
fail:
    // The player would show no picture at all without the filter.
    p->broken = true;
    p->unused = "card";
    MP_WARN(f, "Playing without interpolation: it needs D3D11.4 output.\n");
    return f;
}

#define OPT_BASE_STRUCT struct opts
const struct mp_user_filter_entry vf_fruc = {
    .desc = {
        .description = "Frame interpolation with NVIDIA optical flow",
        .name = "fruc",
        .priv_size = sizeof(OPT_BASE_STRUCT),
        .priv_defaults = &(const OPT_BASE_STRUCT) {
            .fps = 0,
            .perf = -1,
            .size = 640,
            .cut = 0.8,
        },
        .options = (const m_option_t[]) {
            {"fps", OPT_DOUBLE(fps), M_RANGE(0, 1000)},
            {"perf", OPT_CHOICE(perf, {"auto", -1}, {"slow", 0}, {"medium", 1}, {"fast", 2})},
            {"grid", OPT_CHOICE(grid, {"auto", 0}, {"1", 1}, {"2", 2}, {"4", 4}, {"8", 8})},
            {"size", OPT_INT(size), M_RANGE(128, 4096)},
            {"cut", OPT_FLOAT(cut), M_RANGE(0, 1)},
            {"fail", OPT_INT(fail), M_RANGE(0, 100000)},    // for tests: so many pictures fail
            {"fail-start", OPT_INT(fail_start), M_RANGE(0, 100)},   // and so many starts
            {"ai", OPT_CHOICE(ai, {"no", AI_NO}, {"yes", AI_YES}, {"wait", AI_WAIT})},
            {0}
        },
    },
    .create = create,
};
