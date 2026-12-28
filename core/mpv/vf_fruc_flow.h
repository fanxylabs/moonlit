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

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <d3d11_4.h>

#define FLOW_LUMA 4     // small pictures that exist at the same time
#define FLOW_PAIRS 3    // results that exist at the same time

struct mp_log;

// Motion between two pictures from the optical flow unit of NVIDIA cards. D3D11
// writes small grey pictures and reads vectors; Vulkan runs in between.
struct fruc_flow {
    int w, h;                                   // size of the grey pictures
    int grid, gw, gh;                           // one vector for grid x grid pixels
    ID3D11UnorderedAccessView *luma_uav[FLOW_LUMA];
    ID3D11ShaderResourceView *luma_srv[FLOW_LUMA];
    // From the older to the newer picture and back, in 1/32 pixel (R16G16_SINT)
    ID3D11ShaderResourceView *flow_srv[FLOW_PAIRS][2];
    ID3D11Texture2D *flow_tex[FLOW_PAIRS][2];
    ID3D11Fence *fence_d3d, *fence_vk;          // signalled by D3D11 and by Vulkan
};

// *missing is set when this card can never do it.
struct fruc_flow *fruc_flow_create(struct mp_log *log, ID3D11Device *dev, int w, int h,
                                   int grid, int perf, bool *missing);
// Picture n is in luma[n % FLOW_LUMA] once fence_d3d has the value d3d_value. With pair,
// the motion from n - 1 to n is written to flow[n % FLOW_PAIRS]. Returns the value of
// fence_vk to wait for, 0 on failure. The CPU does not wait.
uint64_t fruc_flow_run(struct fruc_flow *flow, int64_t n, bool pair, uint64_t d3d_value);
void fruc_flow_destroy(struct fruc_flow *flow);
