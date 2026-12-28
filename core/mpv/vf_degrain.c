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

// Takes the grain out of D3D11 frames.
//
// Every picture is joined with those before and after it. Grain is different in each of
// them and disappears in the average. What moves is followed first, block by block, from a
// very small picture up to one of half the size, and only what is the same goes into the
// average. So moving things stay sharp.
//
// Everything stays on the graphics card, and the CPU does not wait for it. The result has
// ten bits, because the average is finer than the film.

#include <windows.h>
#include <d3d11_4.h>

#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>

#include "common/common.h"
#include "common/tags.h"
#include "filters/filter.h"
#include "filters/filter_internal.h"
#include "filters/user_filters.h"
#include "osdep/windows_utils.h"
#include "video/hwdec.h"
#include "video/fmt-conversion.h"
#include "video/mp_image.h"
#include "vf_degrain_shaders.h"

#define MAX_SIDE 2                  // pictures before, and as many after
#define MAX_NEAR (2 * MAX_SIDE)
#define MAX_KEPT (MAX_NEAR + 1)
#define MAX_LEVELS 5                // 1/2, 1/4 ... 1/32 of the size
#define MAX_SRV 10

struct opts {
    int level;
};

// The same layout as in the shaders.
struct shader_const {
    float frame[2];
    float level, first, num, strong, unit, pad;
};

struct kept {
    struct mp_image *img;
    ID3D11Texture2D *small;         // brightness, all levels
    ID3D11ShaderResourceView *all, *srv[MAX_LEVELS];
    ID3D11UnorderedAccessView *uav[MAX_LEVELS];
};

struct field {
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    ID3D11UnorderedAccessView *uav;
    int w, h;
};

struct priv {
    struct opts *opts;

    AVBufferRef *d3d_ref;
    ID3D11Device *dev;
    ID3D11DeviceContext *ctx, *deferred;
    ID3D11ComputeShader *cs_half, *cs_search, *cs_trust, *cs_join[2];
    ID3D11SamplerState *sampler;
    ID3D11Buffer *constants;

    // Changes with the format
    struct mp_image_params params;
    bool configured;
    int w, h, levels;
    int small_w, small_h;
    AVBufferRef *in_pool, *out_pool;
    struct field motion[MAX_LEVELS], found[MAX_NEAR], trust;

    struct kept kept[MAX_KEPT];     // from old to new
    int num_kept;
    int next;                       // the first one that was not given out yet
    struct mp_frame waiting;        // comes after everything that is still kept

    bool broken;
    const char *state;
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

static void free_field(struct field *t)
{
    SAFE_RELEASE(t->srv);
    SAFE_RELEASE(t->uav);
    SAFE_RELEASE(t->tex);
}

static void forget(struct priv *p)
{
    for (int i = 0; i < MAX_KEPT; i++)
        mp_image_unrefp(&p->kept[i].img);
    p->num_kept = p->next = 0;
}

static void unconfigure(struct priv *p)
{
    forget(p);
    for (int i = 0; i < MAX_KEPT; i++) {
        struct kept *k = &p->kept[i];
        for (int n = 0; n < MAX_LEVELS; n++) {
            SAFE_RELEASE(k->srv[n]);
            SAFE_RELEASE(k->uav[n]);
        }
        SAFE_RELEASE(k->all);
        SAFE_RELEASE(k->small);
    }
    for (int i = 0; i < MAX_LEVELS; i++)
        free_field(&p->motion[i]);
    for (int i = 0; i < MAX_NEAR; i++)
        free_field(&p->found[i]);
    free_field(&p->trust);
    av_buffer_unref(&p->in_pool);
    av_buffer_unref(&p->out_pool);
    p->configured = false;
}

static int side(struct priv *p)
{
    return p->opts->level ? 2 : 1;
}

static bool make_field(struct mp_filter *f, struct field *t, int w, int h, DXGI_FORMAT fmt)
{
    struct priv *p = f->priv;
    D3D11_TEXTURE2D_DESC desc = {
        .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .SampleDesc.Count = 1, .Format = fmt,
        .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
    };
    t->w = w;
    t->h = h;
    HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &t->tex));
    HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)t->tex, NULL, &t->srv));
    HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)t->tex, NULL, &t->uav));
    return true;
fail:
    return false;
}

static AVBufferRef *make_pool(struct mp_filter *f, enum AVPixelFormat fmt)
{
    struct priv *p = f->priv;
    AVBufferRef *pool = av_hwframe_ctx_alloc(p->d3d_ref);
    AV(pool ? 0 : AVERROR(ENOMEM));
    AVHWFramesContext *fc = (void *)pool->data;
    fc->format = AV_PIX_FMT_D3D11;
    fc->sw_format = fmt;
    fc->width = p->w;
    fc->height = p->h;
    ((AVD3D11VAFramesContext *)fc->hwctx)->BindFlags =
        D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    AV(av_hwframe_ctx_init(pool));
    return pool;
fail:
    av_buffer_unref(&pool);
    return NULL;
}

static bool configure(struct mp_filter *f, struct mp_image *img)
{
    struct priv *p = f->priv;
    unconfigure(p);
    p->w = MP_ALIGN_UP(img->w, 2);
    p->h = MP_ALIGN_UP(img->h, 2);
    p->small_w = p->w / 2;
    p->small_h = p->h / 2;
    p->levels = 1;
    while (p->levels < MAX_LEVELS && MPMIN(p->small_w, p->small_h) >> p->levels >= 16)
        p->levels++;
    if (!(p->in_pool = make_pool(f, imgfmt2pixfmt(img->params.hw_subfmt))) ||
        !(p->out_pool = make_pool(f, AV_PIX_FMT_P010)))
        goto fail;

    for (int i = 0; i < 2 * side(p) + 1; i++) {
        struct kept *k = &p->kept[i];
        D3D11_TEXTURE2D_DESC desc = {
            .Width = p->small_w, .Height = p->small_h, .MipLevels = p->levels, .ArraySize = 1,
            .SampleDesc.Count = 1, .Format = DXGI_FORMAT_R16_FLOAT,
            .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
        };
        HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &k->small));
        HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)k->small, NULL, &k->all));
        for (int n = 0; n < p->levels; n++) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {
                .Format = desc.Format, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D,
                .Texture2D = {.MostDetailedMip = n, .MipLevels = 1},
            };
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {
                .Format = desc.Format, .ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D, .Texture2D.MipSlice = n,
            };
            HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)k->small, &sd, &k->srv[n]));
            HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)k->small, &ud, &k->uav[n]));
        }
    }
    for (int n = 0; n < p->levels; n++) {
        int w = ((p->small_w >> n) + 3) / 4, h = ((p->small_h >> n) + 3) / 4;
        for (int i = 0; i < (n ? 1 : 2 * side(p)); i++) {
            if (!make_field(f, n ? &p->motion[n] : &p->found[i], w, h, DXGI_FORMAT_R16G16_FLOAT))
                goto fail;
        }
    }
    if (!make_field(f, &p->trust, p->small_w, p->small_h, DXGI_FORMAT_R8G8B8A8_UNORM))
        goto fail;
    p->params = img->params;
    p->configured = true;
    return true;
fail:
    unconfigure(p);
    return false;
}

static struct mp_image *new_image(struct mp_filter *f, AVBufferRef *pool, struct mp_image *like)
{
    struct mp_image *res = NULL;
    AVFrame *av = av_frame_alloc();
    MP_HANDLE_OOM(av);
    AV(av_hwframe_get_buffer(pool, av, 0));
    res = mp_image_from_av_frame(av);
    if (res) {
        int fmt = res->params.hw_subfmt;
        mp_image_copy_attributes(res, like);
        res->params = like->params;
        res->params.hw_subfmt = fmt;
        res->w = like->w;
        res->h = like->h;
    }
fail:
    av_frame_free(&av);
    return res;
}

// A plane of a frame of our own as shader input or output.
static HRESULT plane_view(struct priv *p, struct mp_image *img, int plane,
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
        D3D11_SHADER_RESOURCE_VIEW_DESC d = {.Format = fmt, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D};
        d.Texture2D.MipLevels = 1;
        if (td.ArraySize > 1) {
            d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            d.Texture2DArray = (D3D11_TEX2D_ARRAY_SRV){.MipLevels = 1, .FirstArraySlice = slice, .ArraySize = 1};
        }
        return ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)tex, &d, srv);
    }
    D3D11_UNORDERED_ACCESS_VIEW_DESC d = {.Format = fmt, .ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D};
    if (td.ArraySize > 1) {
        d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
        d.Texture2DArray = (D3D11_TEX2D_ARRAY_UAV){.FirstArraySlice = slice, .ArraySize = 1};
    }
    return ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)tex, &d, uav);
}

static void dispatch(struct priv *p, struct shader_const *c, ID3D11ComputeShader *cs,
                     ID3D11ShaderResourceView **srv, ID3D11UnorderedAccessView *uav, int w, int h)
{
    ID3D11DeviceContext *d = p->deferred;
    ID3D11ShaderResourceView *no_srv[MAX_SRV] = {0};
    ID3D11UnorderedAccessView *no_uav = NULL;
    ID3D11DeviceContext_UpdateSubresource(d, (ID3D11Resource *)p->constants, 0, NULL, c, 0, 0);
    ID3D11DeviceContext_CSSetConstantBuffers(d, 0, 1, &p->constants);
    ID3D11DeviceContext_CSSetSamplers(d, 0, 1, &p->sampler);
    ID3D11DeviceContext_CSSetShader(d, cs, NULL, 0);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(d, 0, 1, &uav, NULL);
    ID3D11DeviceContext_CSSetShaderResources(d, 0, MAX_SRV, srv);
    ID3D11DeviceContext_Dispatch(d, (w + 7) / 8, (h + 7) / 8, 1);
    ID3D11DeviceContext_CSSetShaderResources(d, 0, MAX_SRV, no_srv);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(d, 0, 1, &no_uav, NULL);
}

// Recorded separately and executed in one call that restores the state, because the VO
// uses the same immediate context from another thread.
static HRESULT execute(struct priv *p, bool run)
{
    ID3D11CommandList *list = NULL;
    HRESULT hr = ID3D11DeviceContext_FinishCommandList(p->deferred, FALSE, &list);
    if (SUCCEEDED(hr) && run)
        ID3D11DeviceContext_ExecuteCommandList(p->ctx, list, TRUE);
    SAFE_RELEASE(list);
    return hr;
}

// Takes a new picture and makes the small ones of it. The decoder needs its own back.
static bool keep(struct mp_filter *f, struct mp_image *img)
{
    struct priv *p = f->priv;
    ID3D11ShaderResourceView *plane = NULL;
    struct mp_image *copy = NULL;
    if (p->num_kept == 2 * side(p) + 1) {
        struct kept old = p->kept[0];
        mp_image_unrefp(&old.img);
        for (int i = 1; i < p->num_kept; i++)
            p->kept[i - 1] = p->kept[i];
        p->kept[--p->num_kept] = old;
        p->next--;
    }
    struct kept *k = &p->kept[p->num_kept];
    if (!(copy = new_image(f, p->in_pool, img)))
        goto fail;
    D3D11_BOX box = {0, 0, 0, p->w, p->h, 1};
    ID3D11DeviceContext_CopySubresourceRegion(p->ctx,
        (ID3D11Resource *)copy->planes[0], (intptr_t)copy->planes[1], 0, 0, 0,
        (ID3D11Resource *)img->planes[0], (intptr_t)img->planes[1], &box);
    HR(plane_view(p, copy, 0, &plane, NULL));
    struct shader_const c = {0};
    for (int n = 0; n < p->levels; n++) {
        ID3D11ShaderResourceView *srv[MAX_SRV] = {n ? k->srv[n - 1] : plane};
        dispatch(p, &c, p->cs_half, srv, k->uav[n], p->small_w >> n, p->small_h >> n);
    }
    HR(execute(p, true));
    SAFE_RELEASE(plane);
    k->img = copy;
    p->num_kept++;
    return true;
fail:
    SAFE_RELEASE(plane);
    talloc_free(copy);
    return false;
}

static struct mp_image *join(struct mp_filter *f, int which)
{
    struct priv *p = f->priv;
    struct kept *cur = &p->kept[which], *others[MAX_NEAR];
    ID3D11ShaderResourceView *trust[MAX_SRV] = {cur->all}, *planes[MAX_SRV] = {0};
    ID3D11UnorderedAccessView *uav = NULL;
    int num = 0;
    struct mp_image *out = new_image(f, p->out_pool, cur->img);
    if (!out)
        return NULL;
    for (int i = MPMAX(0, which - side(p)); i <= MPMIN(p->num_kept - 1, which + side(p)); i++) {
        if (i != which)
            others[num++] = &p->kept[i];
    }
    bool ten = p->params.hw_subfmt == IMGFMT_P010;
    struct shader_const c = {
        .frame = {p->small_w, p->small_h},
        .num = num,
        .strong = p->opts->level,
        .unit = ten ? 1 : p->params.repr.levels == PL_COLOR_LEVELS_FULL ? 1023 * 64 / 65535.0f
                                                                         : 255 * 256 / 65535.0f,
    };
    for (int i = 0; i < num; i++) {
        for (int n = p->levels - 1; n >= 0; n--) {
            struct field *to = n ? &p->motion[n] : &p->found[i];
            bool first = n == p->levels - 1;
            ID3D11ShaderResourceView *srv[MAX_SRV] = {cur->all, others[i]->all, first ? NULL : p->motion[n + 1].srv};
            c.level = n;
            c.first = first;
            dispatch(p, &c, p->cs_search, srv, to->uav, to->w, to->h);
        }
        trust[1 + i] = others[i]->all;
        trust[1 + MAX_NEAR + i] = p->found[i].srv;
    }
    dispatch(p, &c, p->cs_trust, trust, p->trust.uav, p->trust.w, p->trust.h);
    for (int plane = 0; plane < 2; plane++) {
        HR(plane_view(p, cur->img, plane, &planes[0], NULL));
        for (int i = 0; i < num; i++) {
            HR(plane_view(p, others[i]->img, plane, &planes[1 + i], NULL));
            planes[1 + MAX_NEAR + i] = p->found[i].srv;
        }
        planes[1 + 2 * MAX_NEAR] = p->trust.srv;
        HR(plane_view(p, out, plane, NULL, &uav));
        dispatch(p, &c, p->cs_join[plane], planes, uav, p->w >> plane, p->h >> plane);
        for (int i = 0; i <= num; i++)
            SAFE_RELEASE(planes[i]);
        SAFE_RELEASE(uav);
    }
    HR(execute(p, true));
    return out;
fail:
    for (int i = 0; i <= num; i++)
        SAFE_RELEASE(planes[i]);
    SAFE_RELEASE(uav);
    talloc_free(out);
    return NULL;
}

static void set_state(struct mp_filter *f, const char *state)
{
    struct priv *p = f->priv;
    if (strcmp(state, "on") && (!p->state || strcmp(p->state, state)))
        MP_WARN(f, "The grain stays (%s).\n", state);
    p->state = state;
}

static void failed(struct mp_filter *f)
{
    struct priv *p = f->priv;
    execute(p, false);      // what was recorded so far must not run later
    unconfigure(p);
    p->broken = true;
    set_state(f, "card");
}

static const char *unusable(struct priv *p, struct mp_image *img)
{
    return p->broken ? "card" : img->imgfmt != IMGFMT_D3D11 ? "software" :
           img->params.hw_subfmt != IMGFMT_NV12 && img->params.hw_subfmt != IMGFMT_P010 ? "format" : NULL;
}

static void process(struct mp_filter *f)
{
    struct priv *p = f->priv;
    if (!mp_pin_in_needs_data(f->ppins[1]))
        return;

    // A picture is ready when those after it are there, or when none will come.
    if (p->next < p->num_kept && (p->waiting.type || p->broken || p->next + side(p) < p->num_kept)) {
        struct mp_image *plain = p->kept[p->next].img, *out = p->broken ? NULL : join(f, p->next);
        if (!out) {
            out = mp_image_new_ref(plain);
            struct mp_image *rest[MAX_KEPT];
            int num = 0;
            for (int i = p->next + 1; i < p->num_kept; i++)
                rest[num++] = mp_image_new_ref(p->kept[i].img);
            failed(f);
            for (int i = 0; i < num; i++)
                p->kept[p->num_kept++].img = rest[i];
        } else {
            p->next++;
        }
        mp_pin_in_write(f->ppins[1], MAKE_FRAME(MP_FRAME_VIDEO, out));
        return;
    }

    struct mp_frame frame = p->waiting;
    p->waiting = MP_NO_FRAME;
    bool fresh = !frame.type;
    if (fresh)
        frame = mp_pin_out_read(f->ppins[0]);
    if (!frame.type)
        return;
    struct mp_image *img = frame.type == MP_FRAME_VIDEO ? frame.data : NULL;
    const char *no = img ? unusable(p, img) : NULL;
    bool other = img && p->configured && (img->w != p->params.w || img->h != p->params.h ||
                                          !mp_image_params_static_equal(&img->params, &p->params));
    if (fresh && (!img || no || other) && p->next < p->num_kept) {
        p->waiting = frame;
        mp_filter_internal_mark_progress(f);
        return;
    }
    if (!img || no) {
        forget(p);
        if (no)
            set_state(f, no);
        mp_pin_in_write(f->ppins[1], frame);
        return;
    }
    if (((!p->configured || other) && !configure(f, img)) || !keep(f, img)) {
        // Only this one is lost if others are still kept: they come first.
        p->waiting = frame;
        if (p->next < p->num_kept)
            p->broken = true;
        else
            failed(f);
        mp_filter_internal_mark_progress(f);
        return;
    }
    talloc_free(img);
    set_state(f, "on");
    mp_filter_internal_mark_progress(f);
}

static void reset(struct mp_filter *f)
{
    struct priv *p = f->priv;
    forget(p);
    mp_frame_unref(&p->waiting);
}

static void destroy(struct mp_filter *f)
{
    struct priv *p = f->priv;
    reset(f);
    unconfigure(p);
    SAFE_RELEASE(p->cs_half);
    SAFE_RELEASE(p->cs_search);
    SAFE_RELEASE(p->cs_trust);
    SAFE_RELEASE(p->cs_join[0]);
    SAFE_RELEASE(p->cs_join[1]);
    SAFE_RELEASE(p->sampler);
    SAFE_RELEASE(p->constants);
    SAFE_RELEASE(p->deferred);
    SAFE_RELEASE(p->ctx);
    SAFE_RELEASE(p->dev);
    av_buffer_unref(&p->d3d_ref);
}

// For the player: whether it works, or why not.
static bool command(struct mp_filter *f, struct mp_filter_command *cmd)
{
    struct priv *p = f->priv;
    if (cmd->type != MP_FILTER_COMMAND_GET_META)
        return false;
    struct mp_tags *t = talloc_zero(NULL, struct mp_tags);
    mp_tags_set_str(t, "state", p->state ? p->state : "waiting");
    *(struct mp_tags **)cmd->res = t;
    return true;
}

static const struct mp_filter_info vf_degrain_filter = {
    .name = "degrain",
    .process = process,
    .reset = reset,
    .command = command,
    .destroy = destroy,
    .priv_size = sizeof(struct priv),
};

static struct mp_filter *create(struct mp_filter *parent, void *options)
{
    struct mp_filter *f = mp_filter_create(parent, &vf_degrain_filter);
    if (!f) {
        talloc_free(options);
        return NULL;
    }
    mp_filter_add_pin(f, MP_PIN_IN, "in");
    mp_filter_add_pin(f, MP_PIN_OUT, "out");
    struct priv *p = f->priv;
    p->opts = talloc_steal(p, options);

    struct mp_hwdec_ctx *hw = mp_filter_load_hwdec_device(f, IMGFMT_D3D11, AV_HWDEVICE_TYPE_D3D11VA);
    if (!hw || !hw->av_device_ref)
        goto fail;
    p->d3d_ref = av_buffer_ref(hw->av_device_ref);
    p->dev = ((AVD3D11VADeviceContext *)((AVHWDeviceContext *)p->d3d_ref->data)->hwctx)->device;
    ID3D11Device_AddRef(p->dev);
    ID3D11Device_GetImmediateContext(p->dev, &p->ctx);
    HR(ID3D11Device_CreateDeferredContext(p->dev, 0, &p->deferred));
#define LOAD(name, out) HR(ID3D11Device_CreateComputeShader(p->dev, degrain_##name, sizeof(degrain_##name), NULL, out))
    LOAD(half, &p->cs_half);
    LOAD(search, &p->cs_search);
    LOAD(trust, &p->cs_trust);
    LOAD(join_luma, &p->cs_join[0]);
    LOAD(join_chroma, &p->cs_join[1]);
#undef LOAD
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
    set_state(f, "card");
    return f;
}

#define OPT_BASE_STRUCT struct opts
const struct mp_user_filter_entry vf_degrain = {
    .desc = {
        .description = "Takes out grain on the graphics card",
        .name = "degrain",
        .priv_size = sizeof(OPT_BASE_STRUCT),
        .options = (const m_option_t[]) {
            {"level", OPT_CHOICE(level, {"mid", 0}, {"strong", 1})},
            {0}
        },
    },
    .create = create,
};
