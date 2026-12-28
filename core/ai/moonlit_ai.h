// Motion between two pictures with a RIFE network on TensorRT, for D3D11.
// Plain C, so that the player core (gcc) and this library (MSVC) fit together.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct ID3D11Device;
struct ID3D11Texture2D;
struct ID3D11Fence;
typedef struct moonlit_ai moonlit_ai;
typedef void (*moonlit_ai_log)(void *user, int error, const char *text);

enum { MOONLIT_AI_FAILED = -1, MOONLIT_AI_LOADING = 0, MOONLIT_AI_BUILDING = 1, MOONLIT_AI_READY = 2 };
enum { MOONLIT_AI_INPUTS = 2, MOONLIT_AI_OUTPUTS = 1 };

#ifdef MOONLIT_AI_BUILD
#define MOONLIT_AI_API __declspec(dllexport)
#else
#define MOONLIT_AI_API
#endif
// width and height are those of the network and multiples of 32. Returns at once; the
// work goes on in a thread. The first use of a size builds an engine, which takes minutes.
MOONLIT_AI_API moonlit_ai *moonlit_ai_create(struct ID3D11Device *device, int width, int height, moonlit_ai_log log, void *user);
// Every size needs an engine of its own, so there are only a few. Finds the one for a video
// and returns by how much the video is made smaller.
static inline float moonlit_ai_size(int video_width, int video_height, int *width, int *height)
{
    static const int sizes[][2] = {{960, 544}, {1088, 832}, {1440, 608}, {1440, 832}};
    float best = 0;
    for (int i = 0; i < 4; i++) {
        float x = sizes[i][0] / (float)video_width, y = sizes[i][1] / (float)video_height;
        float s = x < y ? x : y;
        if (s > 1)
            s = 1;
        if (s > best * 1.02) {
            best = s;
            *width = sizes[i][0];
            *height = sizes[i][1];
        }
    }
    return best;
}
// Starts CUDA for the graphics card that shows the player, and with the size of a video also
// the network for it, so that the film need not wait for them. Blocks for some seconds, for a
// thread of its own, and lets go again of what nobody took.
MOONLIT_AI_API void moonlit_ai_warm(int video_width, int video_height);
MOONLIT_AI_API int moonlit_ai_state(moonlit_ai *ai);
// All of these belong to the library and exist once it is ready.
// Input: R16F, width x 3 height, the planes R G B below each other, 0..1.
// Output: R16F, width x 5 height, the planes x0 y0 x1 y1 (in pixels of the network) and the weight of a.
MOONLIT_AI_API struct ID3D11Texture2D *moonlit_ai_input(moonlit_ai *ai, int slot);
MOONLIT_AI_API struct ID3D11Texture2D *moonlit_ai_output(moonlit_ai *ai, int slot);
// D3D11 signals the first, the network the second.
MOONLIT_AI_API struct ID3D11Fence *moonlit_ai_fence(moonlit_ai *ai, int second);
// Both queue work on the graphics card and do not wait for it. "wait" is a value of the first fence, "signal" of the second.
// Tells that a new picture is in this input. It may be overwritten after "signal".
MOONLIT_AI_API int moonlit_ai_picture(moonlit_ai *ai, int slot, uint64_t wait, uint64_t signal);
// The motion from the picture of the input "first" to that of the other one.
MOONLIT_AI_API int moonlit_ai_run(moonlit_ai *ai, int first, float time, int output, uint64_t wait, uint64_t signal);
// The last values of the two fences, kept here by the caller, because the next film may get
// the same object again.
MOONLIT_AI_API uint64_t *moonlit_ai_counters(moonlit_ai *ai);
// Keeps it for some seconds: the next film mostly needs the same.
MOONLIT_AI_API void moonlit_ai_destroy(moonlit_ai *ai);
// Ends the work on engines that goes on by itself, so that the files can be removed.
MOONLIT_AI_API void moonlit_ai_stop_builds(void);
// Builds the engine for a video of this size before any film needs it. A film that needs another
// one goes first and ends this. Returns the state: ready, building (this or another one) or failed.
// Blocks for a moment.
MOONLIT_AI_API int moonlit_ai_prepare(int video_width, int video_height);
// Whether an engine is being built, 2 when a film waits for it, for how many seconds, and how many have ended well and badly
// since the start of the player.
MOONLIT_AI_API int moonlit_ai_progress(int *seconds, int *good, int *bad);
#ifdef __cplusplus
}
#endif
