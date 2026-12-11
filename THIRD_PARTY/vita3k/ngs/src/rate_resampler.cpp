// Vita3K emulator project
// Copyright (C) 2026 Vita3K team
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

#include <ngs/rate_resampler.h>
#include <util/log.h>

#include <cstdint>

namespace ngs {

void destroy_stereo_rate_resampler(StereoRateResamplerRuntimeState &runtime) {
    runtime.source_rate = 0;
    runtime.dest_rate = 0;
}

bool ensure_stereo_rate_resampler(StereoRateResamplerRuntimeState &runtime, StereoRateResamplerLogicalState &logical,
    const int source_rate, const int dest_rate) {
    if (source_rate <= 0 || dest_rate <= 0) {
        LOG_ERROR("Invalid stereo rate resampler configuration {} -> {} Hz.", source_rate, dest_rate);
        return false;
    }
    runtime.source_rate = source_rate;
    runtime.dest_rate = dest_rate;
    if (logical.needs_reset) {
        logical.phase = 0.0;
        logical.have_last = false;
        logical.needs_reset = false;
    }
    return true;
}

uint32_t process_stereo_rate_resampler(StereoRateResamplerRuntimeState &runtime, StereoRateResamplerLogicalState &logical,
    const uint8_t *input, const uint32_t input_frames, PCMFrameQueue &output) {
    if (!input || input_frames == 0 || runtime.source_rate <= 0 || runtime.dest_rate <= 0)
        return 0;
    const float *x = reinterpret_cast<const float *>(input);
    if (!logical.have_last) {
        logical.last[0] = x[0];
        logical.last[1] = x[1];
        logical.have_last = true;
    }
    const double step = static_cast<double>(runtime.source_rate) / runtime.dest_rate;
    const double n = static_cast<double>(input_frames);
    double t = logical.phase;
    // keluaran maksimum: (n - t) / step + 1
    const size_t max_out = static_cast<size_t>((n - t) / step) + 2;
    const size_t old_samples = output.samples.size();
    output.samples.resize(old_samples + max_out * 2);
    float *out = output.samples.data() + old_samples;
    uint32_t produced = 0;
    // s[-1] = last, s[i] = x[i]; posisi t berada di antara s[floor(t)-1] dan s[floor(t)]
    while (t < n && produced < max_out) {
        const uint32_t i = static_cast<uint32_t>(t);
        const float f = static_cast<float>(t - i);
        const float *a = i ? x + 2 * (i - 1) : logical.last;
        const float *b = x + 2 * i;
        out[2 * produced] = a[0] + (b[0] - a[0]) * f;
        out[2 * produced + 1] = a[1] + (b[1] - a[1]) * f;
        produced++;
        t += step;
    }
    output.samples.resize(old_samples + static_cast<size_t>(produced) * 2);
    logical.phase = t - n;
    logical.last[0] = x[2 * (input_frames - 1)];
    logical.last[1] = x[2 * (input_frames - 1) + 1];
    return produced;
}

} // namespace ngs
