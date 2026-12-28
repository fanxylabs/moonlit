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

#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR

#include <windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <vulkan/vulkan.h>

#include <libavutil/buffer.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_vulkan.h>

#include "common/common.h"
#include "common/msg.h"
#include "osdep/windows_utils.h"
#include "vf_fruc_flow.h"

#define CMDS 4

#define VK_FUNCS(X) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) \
    X(vkCreateImageView) X(vkDestroyImageView) \
    X(vkGetMemoryWin32HandlePropertiesKHR) X(vkAllocateMemory) X(vkFreeMemory) \
    X(vkBindImageMemory) X(vkCreateSemaphore) X(vkDestroySemaphore) \
    X(vkImportSemaphoreWin32HandleKHR) X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkCmdPipelineBarrier2) X(vkCmdCopyImage) \
    X(vkQueueSubmit2) X(vkWaitSemaphores) X(vkGetDeviceQueue2) \
    X(vkCreateOpticalFlowSessionNV) X(vkDestroyOpticalFlowSessionNV) \
    X(vkBindOpticalFlowSessionImageNV) X(vkCmdOpticalFlowExecuteNV)

struct image {
    VkImage img;
    VkDeviceMemory mem;
    VkImageView view;       // only for our own ones
    ID3D11Texture2D *tex;   // only for shared ones
};

struct flow_priv {
    struct fruc_flow pub;   // must be first
    struct mp_log *log;
    ID3D11Device *dev;
    ID3D11Device5 *dev5;

    AVBufferRef *vk_ref;
    AVVulkanDeviceContext *vk;
    VkQueue queue;
    int family;
    VkPhysicalDeviceMemoryProperties memory;
#define X(n) PFN_##n n;
    VK_FUNCS(X)
#undef X
    VkSemaphore sem_d3d, sem_vk;
    uint64_t vk_value;
    VkCommandPool pool;
    VkCommandBuffer cmd[CMDS];
    uint64_t cmd_done[CMDS];
    int next_cmd;

    struct image luma[FLOW_LUMA], flow[FLOW_PAIRS][2];
    // The optical flow unit works with these. There are two sessions, for even and
    // odd numbers, so that no session has to be bound to other pictures.
    struct image in[2], out[2][2];
    VkOpticalFlowSessionNV session[2];
};

#define HR(call) do { \
        HRESULT hr_ = (call); \
        if (FAILED(hr_)) { \
            mp_err(p->log, "%s:%d failed: %s\n", __func__, __LINE__, mp_HRESULT_to_str(hr_)); \
            goto fail; \
        } } while (0)
#define VK(call) do { \
        VkResult r_ = (call); \
        if (r_ != VK_SUCCESS) { \
            mp_err(p->log, "%s:%d failed: VkResult %d\n", __func__, __LINE__, r_); \
            goto fail; \
        } } while (0)

// The driver keeps a few handles for every Vulkan device, also after its end, and
// starting one takes long. So it belongs to the D3D11 device: all films use the same
// one, and it ends in order when the player closes its output.
struct keeper {
    IUnknown base;
    LONG refs;
    AVBufferRef *vk;
};

static const GUID keeper_id =
    {0x5a0b7f3e, 0x41c6, 0x4d0e, {0x9b, 0x52, 0x7c, 0x1e, 0x60, 0xd3, 0x8a, 0x24}};

static HRESULT STDMETHODCALLTYPE keeper_query(IUnknown *it, REFIID id, void **out)
{
    *out = NULL;
    if (!IsEqualGUID(id, &IID_IUnknown))
        return E_NOINTERFACE;
    IUnknown_AddRef(it);
    *out = it;
    return S_OK;
}

static ULONG STDMETHODCALLTYPE keeper_add(IUnknown *it)
{
    return InterlockedIncrement(&((struct keeper *)it)->refs);
}

static ULONG STDMETHODCALLTYPE keeper_release(IUnknown *it)
{
    struct keeper *k = (void *)it;
    LONG left = InterlockedDecrement(&k->refs);
    if (!left) {
        av_buffer_unref(&k->vk);
        free(k);
    }
    return left;
}

static IUnknownVtbl keeper_functions = {keeper_query, keeper_add, keeper_release};

static AVBufferRef *kept_device(ID3D11Device *dev)
{
    struct keeper *k = NULL;
    UINT size = sizeof(k);
    if (FAILED(ID3D11Device_GetPrivateData(dev, &keeper_id, &size, &k)) || !k)
        return NULL;
    AVBufferRef *res = av_buffer_ref(k->vk);
    IUnknown_Release(&k->base);
    return res;
}

static void keep_device(ID3D11Device *dev, AVBufferRef *vk)
{
    struct keeper *k = calloc(1, sizeof(*k));
    if (!k)
        return;
    k->base.lpVtbl = &keeper_functions;
    k->refs = 1;
    k->vk = av_buffer_ref(vk);
    if (k->vk)
        ID3D11Device_SetPrivateDataInterface(dev, &keeper_id, &k->base);
    IUnknown_Release(&k->base);
}

// After an error the next film starts a new one.
static void forget_device(struct flow_priv *p)
{
    ID3D11Device_SetPrivateDataInterface(p->dev, &keeper_id, NULL);
}

// Vulkan's number for the adapter that D3D11 uses, or -1.
static int find_adapter(LUID luid)
{
    int result = -1;
    VkInstance inst = NULL;
    PFN_vkDestroyInstance destroy = NULL;

    HMODULE lib = LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib)
        goto fail;
    PFN_vkGetInstanceProcAddr get = (void *)GetProcAddress(lib, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance create = get ? (void *)get(NULL, "vkCreateInstance") : NULL;
    if (!create)
        goto fail;
    VkResult r = create(&(VkInstanceCreateInfo){
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &(VkApplicationInfo){
            .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
            .apiVersion = VK_API_VERSION_1_3,
        },
    }, NULL, &inst);
    if (r != VK_SUCCESS)
        goto fail;
    destroy = (void *)get(inst, "vkDestroyInstance");
    PFN_vkEnumeratePhysicalDevices list = (void *)get(inst, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties2 props = (void *)get(inst, "vkGetPhysicalDeviceProperties2");
    VkPhysicalDevice devs[16];
    uint32_t num = MP_ARRAY_SIZE(devs);
    r = list(inst, &num, devs);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE)
        goto fail;
    for (int i = 0; i < num; i++) {
        VkPhysicalDeviceIDProperties id = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES,
        };
        VkPhysicalDeviceProperties2 pr = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
            .pNext = &id,
        };
        props(devs[i], &pr);
        if (id.deviceLUIDValid && !memcmp(id.deviceLUID, &luid, 8)) {
            result = i;
            break;
        }
    }

fail:
    if (inst && destroy)
        destroy(inst, NULL);
    if (lib)
        FreeLibrary(lib);
    return result;
}

static bool get_luid(struct flow_priv *p, LUID *luid)
{
    bool ok = false;
    IDXGIDevice *dxgi = NULL;
    IDXGIAdapter *adapter = NULL;
    DXGI_ADAPTER_DESC desc;
    HR(ID3D11Device_QueryInterface(p->dev, &IID_IDXGIDevice, (void **)&dxgi));
    HR(IDXGIDevice_GetAdapter(dxgi, &adapter));
    HR(IDXGIAdapter_GetDesc(adapter, &desc));
    *luid = desc.AdapterLuid;
    ok = true;
fail:
    SAFE_RELEASE(adapter);
    SAFE_RELEASE(dxgi);
    return ok;
}

static bool init_vulkan(struct flow_priv *p, bool *missing)
{
    p->vk_ref = kept_device(p->dev);
    if (!p->vk_ref) {
        LUID luid;
        int index = get_luid(p, &luid) ? find_adapter(luid) : -1;
        char name[16];
        snprintf(name, sizeof(name), "%d", index);
        int r = index < 0 ? AVERROR(ENODEV)
                          : av_hwdevice_ctx_create(&p->vk_ref, AV_HWDEVICE_TYPE_VULKAN, name, NULL, 0);
        if (r < 0) {
            mp_err(p->log, "No Vulkan device: %s\n", av_err2str(r));
            return false;
        }
        keep_device(p->dev, p->vk_ref);
    }
    p->vk = ((AVHWDeviceContext *)p->vk_ref->data)->hwctx;

    bool flow = false;
    for (int i = 0; i < p->vk->nb_enabled_dev_extensions; i++)
        flow |= !strcmp(p->vk->enabled_dev_extensions[i], "VK_NV_optical_flow");
    p->family = -1;
    for (int i = 0; i < p->vk->nb_qf && p->family < 0; i++) {
        if (p->vk->qf[i].flags & VK_QUEUE_OPTICAL_FLOW_BIT_NV)
            p->family = p->vk->qf[i].idx;
    }
    if (!flow || p->family < 0) {
        mp_err(p->log, "This graphics card has no optical flow.\n");
        *missing = true;
        return false;
    }

    PFN_vkGetPhysicalDeviceMemoryProperties memory =
        (void *)p->vk->get_proc_addr(p->vk->inst, "vkGetPhysicalDeviceMemoryProperties");
    memory(p->vk->phys_dev, &p->memory);
    PFN_vkGetDeviceProcAddr get =
        (void *)p->vk->get_proc_addr(p->vk->inst, "vkGetDeviceProcAddr");
#define X(n) \
    if (!(p->n = (void *)get(p->vk->act_dev, #n))) { \
        mp_err(p->log, "missing " #n "\n"); \
        return false; \
    }
    VK_FUNCS(X)
#undef X

    p->vkGetDeviceQueue2(p->vk->act_dev, &(VkDeviceQueueInfo2){
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_INFO_2,
        .flags = p->vk->queue_flags,
        .queueFamilyIndex = p->family,
    }, &p->queue);
    return !!p->queue;
}

// Older cards only give one vector for 4x4 pixels. This is the finest grid of this card
// that is not finer than the wanted one, or 0 when it cannot do what is needed.
static int usable_grid(struct flow_priv *p, int wanted, bool *missing)
{
    PFN_vkGetPhysicalDeviceProperties2 get =
        (void *)p->vk->get_proc_addr(p->vk->inst, "vkGetPhysicalDeviceProperties2");
    if (!get)
        return wanted;
    VkPhysicalDeviceOpticalFlowPropertiesNV can = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPTICAL_FLOW_PROPERTIES_NV,
    };
    get(p->vk->phys_dev, &(VkPhysicalDeviceProperties2){
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
        .pNext = &can,
    });
    // The bits have the values 1, 2, 4, 8.
    uint32_t grids = can.supportedOutputGridSizes;
    mp_verbose(p->log, "optical flow of this card: grids %#x, both directions %d, %dx%d to %dx%d\n",
               grids, can.bidirectionalFlowSupported, can.minWidth, can.minHeight,
               can.maxWidth, can.maxHeight);
    int grid = wanted;
    while (grid <= 8 && !(grids & grid))
        grid *= 2;
    if (grid > 8 || !can.bidirectionalFlowSupported) {
        mp_err(p->log, "The optical flow of this graphics card cannot do what is needed.\n");
        *missing = true;
        return 0;
    }
    return grid;
}

static bool import_fence(struct flow_priv *p, ID3D11Fence **fence, VkSemaphore *sem)
{
    HANDLE handle = NULL;
    HR(ID3D11Device5_CreateFence(p->dev5, 0, D3D11_FENCE_FLAG_SHARED,
                                 &IID_ID3D11Fence, (void **)fence));
    HR(ID3D11Fence_CreateSharedHandle(*fence, NULL, GENERIC_ALL, NULL, &handle));
    VK(p->vkCreateSemaphore(p->vk->act_dev, &(VkSemaphoreCreateInfo){
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        .pNext = &(VkSemaphoreTypeCreateInfo){
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
            .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
        },
    }, NULL, sem));
    VK(p->vkImportSemaphoreWin32HandleKHR(p->vk->act_dev,
        &(VkImportSemaphoreWin32HandleInfoKHR){
            .sType = VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR,
            .semaphore = *sem,
            .handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT,
            .handle = handle,
        }));
    CloseHandle(handle);
    return true;
fail:
    if (handle)
        CloseHandle(handle);
    return false;
}

// A picture that both APIs can access.
static bool shared_image(struct flow_priv *p, struct image *s, int w, int h,
                         DXGI_FORMAT dxgi, VkFormat format,
                         ID3D11ShaderResourceView **srv, ID3D11UnorderedAccessView **uav)
{
    HANDLE handle = NULL;
    IDXGIResource1 *res = NULL;
    VkDevice dev = p->vk->act_dev;
    D3D11_TEXTURE2D_DESC desc = {
        .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .SampleDesc.Count = 1,
        .Format = dxgi,
        .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS,
        .MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE,
    };
    HR(ID3D11Device_CreateTexture2D(p->dev, &desc, NULL, &s->tex));
    HR(ID3D11Device_CreateShaderResourceView(p->dev, (ID3D11Resource *)s->tex, NULL, srv));
    if (uav)
        HR(ID3D11Device_CreateUnorderedAccessView(p->dev, (ID3D11Resource *)s->tex, NULL, uav));
    HR(ID3D11Texture2D_QueryInterface(s->tex, &IID_IDXGIResource1, (void **)&res));
    HR(IDXGIResource1_CreateSharedHandle(res, NULL,
        DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, NULL, &handle));

    VK(p->vkCreateImage(dev, &(VkImageCreateInfo){
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .pNext = &(VkExternalMemoryImageCreateInfo){
            .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
            .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT,
        },
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {w, h, 1},
        .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
    }, NULL, &s->img));
    VkMemoryRequirements need;
    p->vkGetImageMemoryRequirements(dev, s->img, &need);
    VkMemoryWin32HandlePropertiesKHR hp = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR,
    };
    VK(p->vkGetMemoryWin32HandlePropertiesKHR(dev,
        VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT, handle, &hp));
    uint32_t types = need.memoryTypeBits & hp.memoryTypeBits;
    if (!types)
        goto fail;
    VK(p->vkAllocateMemory(dev, &(VkMemoryAllocateInfo){
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .pNext = &(VkImportMemoryWin32HandleInfoKHR){
            .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR,
            .pNext = &(VkMemoryDedicatedAllocateInfo){
                .sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,
                .image = s->img,
            },
            .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT,
            .handle = handle,
        },
        .allocationSize = need.size,
        .memoryTypeIndex = __builtin_ctz(types),
    }, NULL, &s->mem));
    VK(p->vkBindImageMemory(dev, s->img, s->mem, 0));
    CloseHandle(handle);
    SAFE_RELEASE(res);
    return true;
fail:
    if (handle)
        CloseHandle(handle);
    SAFE_RELEASE(res);
    return false;
}

// A picture for the optical flow unit.
static bool own_image(struct flow_priv *p, struct image *s, int w, int h, VkFormat format,
                      VkOpticalFlowUsageFlagsNV usage)
{
    VkDevice dev = p->vk->act_dev;
    VkOpticalFlowImageFormatInfoNV info = {
        .sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_IMAGE_FORMAT_INFO_NV,
        .usage = usage,
    };
    VK(p->vkCreateImage(dev, &(VkImageCreateInfo){
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .pNext = &info,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {w, h, 1},
        .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT,
    }, NULL, &s->img));
    VkMemoryRequirements need;
    p->vkGetImageMemoryRequirements(dev, s->img, &need);
    int type = -1;
    for (int i = 0; i < p->memory.memoryTypeCount && type < 0; i++) {
        if ((need.memoryTypeBits >> i & 1) &&
            (p->memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
            type = i;
    }
    if (type < 0)
        goto fail;
    VK(p->vkAllocateMemory(dev, &(VkMemoryAllocateInfo){
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = need.size,
        .memoryTypeIndex = type,
    }, NULL, &s->mem));
    VK(p->vkBindImageMemory(dev, s->img, s->mem, 0));
    VK(p->vkCreateImageView(dev, &(VkImageViewCreateInfo){
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = s->img,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    }, NULL, &s->view));
    return true;
fail:
    return false;
}

static void free_image(struct flow_priv *p, struct image *s)
{
    if (s->view)
        p->vkDestroyImageView(p->vk->act_dev, s->view, NULL);
    if (s->img)
        p->vkDestroyImage(p->vk->act_dev, s->img, NULL);
    if (s->mem)
        p->vkFreeMemory(p->vk->act_dev, s->mem, NULL);
    SAFE_RELEASE(s->tex);
    *s = (struct image){0};
}

void fruc_flow_destroy(struct fruc_flow *flow)
{
    struct flow_priv *p = (void *)flow;
    if (!p)
        return;
    for (int i = 0; i < FLOW_LUMA; i++) {
        SAFE_RELEASE(flow->luma_srv[i]);
        SAFE_RELEASE(flow->luma_uav[i]);
    }
    for (int i = 0; i < FLOW_PAIRS * 2; i++)
        SAFE_RELEASE(flow->flow_srv[i / 2][i % 2]);
    if (p->vkWaitSemaphores && p->queue) {
        VkDevice dev = p->vk->act_dev;
        // Not vkDeviceWaitIdle, because another film may already use the device.
        if (p->vk_value && p->vkWaitSemaphores(dev, &(VkSemaphoreWaitInfo){
                .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
                .semaphoreCount = 1, .pSemaphores = &p->sem_vk, .pValues = &p->vk_value,
            }, 2000000000ull) != VK_SUCCESS)
        {
            // Lost or stuck: what may still be in use has to stay.
            forget_device(p);
            return;
        }
        for (int i = 0; i < 2; i++) {
            if (p->session[i])
                p->vkDestroyOpticalFlowSessionNV(dev, p->session[i], NULL);
            free_image(p, &p->in[i]);
            free_image(p, &p->out[i][0]);
            free_image(p, &p->out[i][1]);
        }
        for (int i = 0; i < FLOW_LUMA; i++)
            free_image(p, &p->luma[i]);
        for (int i = 0; i < FLOW_PAIRS * 2; i++)
            free_image(p, &p->flow[i / 2][i % 2]);
        if (p->pool)
            p->vkDestroyCommandPool(dev, p->pool, NULL);
        if (p->sem_d3d)
            p->vkDestroySemaphore(dev, p->sem_d3d, NULL);
        if (p->sem_vk)
            p->vkDestroySemaphore(dev, p->sem_vk, NULL);
    }
    SAFE_RELEASE(flow->fence_d3d);
    SAFE_RELEASE(flow->fence_vk);
    av_buffer_unref(&p->vk_ref);
    SAFE_RELEASE(p->dev5);
    SAFE_RELEASE(p->dev);
    talloc_free(p);
}

struct fruc_flow *fruc_flow_create(struct mp_log *log, ID3D11Device *dev, int w, int h,
                                   int grid, int perf, bool *missing)
{
    struct flow_priv *p = talloc_zero(NULL, struct flow_priv);
    struct fruc_flow *pub = &p->pub;
    p->log = log;
    p->dev = dev;
    ID3D11Device_AddRef(dev);
    pub->w = w;
    pub->h = h;
    HR(ID3D11Device_QueryInterface(dev, &IID_ID3D11Device5, (void **)&p->dev5));
    if (!init_vulkan(p, missing) || !(grid = usable_grid(p, grid, missing)) ||
        !import_fence(p, &pub->fence_d3d, &p->sem_d3d) ||
        !import_fence(p, &pub->fence_vk, &p->sem_vk))
        goto fail;
    pub->grid = grid;
    pub->gw = (w + grid - 1) / grid;
    pub->gh = (h + grid - 1) / grid;

    VK(p->vkCreateCommandPool(p->vk->act_dev, &(VkCommandPoolCreateInfo){
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = p->family,
    }, NULL, &p->pool));
    VK(p->vkAllocateCommandBuffers(p->vk->act_dev, &(VkCommandBufferAllocateInfo){
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = p->pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = CMDS,
    }, p->cmd));

    for (int i = 0; i < FLOW_LUMA; i++) {
        if (!shared_image(p, &p->luma[i], w, h, DXGI_FORMAT_R8_UNORM, VK_FORMAT_R8_UNORM,
                          &pub->luma_srv[i], &pub->luma_uav[i]))
            goto fail;
    }
    for (int i = 0; i < FLOW_PAIRS; i++) {
        for (int k = 0; k < 2; k++) {
            if (!shared_image(p, &p->flow[i][k], pub->gw, pub->gh, DXGI_FORMAT_R16G16_SINT,
                              VK_FORMAT_R16G16_SINT, &pub->flow_srv[i][k], NULL))
                goto fail;
            pub->flow_tex[i][k] = p->flow[i][k].tex;
        }
    }
    const VkFormat vectors = VK_FORMAT_R16G16_SFIXED5_NV;
    for (int i = 0; i < 2; i++) {
        if (!own_image(p, &p->in[i], w, h, VK_FORMAT_R8_UNORM, VK_OPTICAL_FLOW_USAGE_INPUT_BIT_NV))
            goto fail;
        for (int k = 0; k < 2; k++) {
            if (!own_image(p, &p->out[i][k], pub->gw, pub->gh, vectors,
                           VK_OPTICAL_FLOW_USAGE_OUTPUT_BIT_NV))
                goto fail;
        }
    }
    for (int i = 0; i < 2; i++) {
        VK(p->vkCreateOpticalFlowSessionNV(p->vk->act_dev, &(VkOpticalFlowSessionCreateInfoNV){
            .sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_SESSION_CREATE_INFO_NV,
            .width = w, .height = h,
            .imageFormat = VK_FORMAT_R8_UNORM,
            .flowVectorFormat = vectors,
            .outputGridSize = grid,     // the bits have the values 1, 2, 4, 8
            .performanceLevel = VK_OPTICAL_FLOW_PERFORMANCE_LEVEL_SLOW_NV + perf,
            .flags = VK_OPTICAL_FLOW_SESSION_CREATE_BOTH_DIRECTIONS_BIT_NV,
        }, NULL, &p->session[i]));
        // Session i is for pictures n with n % 2 == i.
        const struct { VkOpticalFlowSessionBindingPointNV at; VkImageView view; } bind[] = {
            {VK_OPTICAL_FLOW_SESSION_BINDING_POINT_INPUT_NV, p->in[!i].view},
            {VK_OPTICAL_FLOW_SESSION_BINDING_POINT_REFERENCE_NV, p->in[i].view},
            {VK_OPTICAL_FLOW_SESSION_BINDING_POINT_FLOW_VECTOR_NV, p->out[i][0].view},
            {VK_OPTICAL_FLOW_SESSION_BINDING_POINT_BACKWARD_FLOW_VECTOR_NV, p->out[i][1].view},
        };
        for (int k = 0; k < MP_ARRAY_SIZE(bind); k++) {
            VK(p->vkBindOpticalFlowSessionImageNV(p->vk->act_dev, p->session[i], bind[k].at,
                                                  bind[k].view, VK_IMAGE_LAYOUT_GENERAL));
        }
    }
    return pub;
fail:
    forget_device(p);
    fruc_flow_destroy(pub);
    return NULL;
}

static void barrier(struct flow_priv *p, VkCommandBuffer cmd, struct image *s,
                    bool shared, bool discard, bool back)
{
    p->vkCmdPipelineBarrier2(cmd, &(VkDependencyInfo){
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &(VkImageMemoryBarrier2){
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
            .oldLayout = discard ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL,
            .newLayout = VK_IMAGE_LAYOUT_GENERAL,
            .srcQueueFamilyIndex = !shared ? VK_QUEUE_FAMILY_IGNORED
                                 : back ? p->family : VK_QUEUE_FAMILY_EXTERNAL,
            .dstQueueFamilyIndex = !shared ? VK_QUEUE_FAMILY_IGNORED
                                 : back ? VK_QUEUE_FAMILY_EXTERNAL : p->family,
            .image = s->img,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        },
    });
}

static void copy(struct flow_priv *p, VkCommandBuffer cmd, struct image *from,
                 struct image *to, int w, int h)
{
    VkImageSubresourceLayers layer = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    p->vkCmdCopyImage(cmd, from->img, VK_IMAGE_LAYOUT_GENERAL, to->img, VK_IMAGE_LAYOUT_GENERAL,
                      1, &(VkImageCopy){layer, {0}, layer, {0}, {w, h, 1}});
}

uint64_t fruc_flow_run(struct fruc_flow *flow, int64_t n, bool pair, uint64_t d3d_value)
{
    struct flow_priv *p = (void *)flow;
    int c = p->next_cmd++ % CMDS, s = n % 2;
    VkCommandBuffer cmd = p->cmd[c];

    // Only waits if the graphics card is far behind.
    if (p->cmd_done[c]) {
        VK(p->vkWaitSemaphores(p->vk->act_dev, &(VkSemaphoreWaitInfo){
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .semaphoreCount = 1, .pSemaphores = &p->sem_vk, .pValues = &p->cmd_done[c],
        }, 2000000000ull));
    }
    VK(p->vkBeginCommandBuffer(cmd, &(VkCommandBufferBeginInfo){
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    }));
    struct image *luma = &p->luma[n % FLOW_LUMA];
    barrier(p, cmd, luma, true, false, false);
    barrier(p, cmd, &p->in[s], false, true, false);
    copy(p, cmd, luma, &p->in[s], flow->w, flow->h);
    barrier(p, cmd, luma, true, false, true);
    barrier(p, cmd, &p->in[s], false, false, false);
    if (pair) {
        for (int k = 0; k < 2; k++)
            barrier(p, cmd, &p->out[s][k], false, true, false);
        p->vkCmdOpticalFlowExecuteNV(cmd, p->session[s], &(VkOpticalFlowExecuteInfoNV){
            .sType = VK_STRUCTURE_TYPE_OPTICAL_FLOW_EXECUTE_INFO_NV,
            .flags = VK_OPTICAL_FLOW_EXECUTE_DISABLE_TEMPORAL_HINTS_BIT_NV,
        });
        for (int k = 0; k < 2; k++) {
            struct image *to = &p->flow[n % FLOW_PAIRS][k];
            barrier(p, cmd, &p->out[s][k], false, false, false);
            barrier(p, cmd, to, true, true, false);
            copy(p, cmd, &p->out[s][k], to, flow->gw, flow->gh);
            barrier(p, cmd, to, true, false, true);
        }
    }
    VK(p->vkEndCommandBuffer(cmd));

    AVHWDeviceContext *dctx = (void *)p->vk_ref->data;
    VkSemaphoreSubmitInfo wait = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = p->sem_d3d, .value = d3d_value,
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
    }, signal = wait;
    signal.semaphore = p->sem_vk;
    signal.value = p->vk_value + 1;
    p->vk->lock_queue(dctx, p->family, 0);
    VkResult r = p->vkQueueSubmit2(p->queue, 1, &(VkSubmitInfo2){
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = 1, .pWaitSemaphoreInfos = &wait,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &(VkCommandBufferSubmitInfo){
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
            .commandBuffer = cmd,
        },
        .signalSemaphoreInfoCount = 1, .pSignalSemaphoreInfos = &signal,
    }, NULL);
    p->vk->unlock_queue(dctx, p->family, 0);
    VK(r);
    return p->cmd_done[c] = ++p->vk_value;
fail:
    forget_device(p);
    return 0;
}
