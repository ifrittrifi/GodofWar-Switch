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

#include <ngs/modules/reverb.h>
#include <util/log.h>

#include <cmath>

namespace ngs {

bool ReverbModule::process(KernelState &kern, const MemState &mem, const SceUID thread_id, ModuleData &data, std::unique_lock<std::recursive_mutex> &scheduler_lock, std::unique_lock<std::mutex> &voice_lock) {
    if (!data.is_bypassed) {
        const SceNgsParamsDescriptor *desc = data.get_parameters<SceNgsParamsDescriptor>(mem);
        if (desc->id == SCE_NGS_REVERB_PARAMS_STRUCT_ID) {
            LOG_WARN_ONCE("Game is using unimplemented reverb audio module");
            // Gema (wet) belum ada, tetapi jalur kering harus mengikuti fDryMB (milibel). Tanpa ini buss reverb
            // meneruskan masukannya utuh, jadi semua yang dikirim ke reverb ikut terdengar dua kali (keras/terpotong).
            const SceNgsReverbParams *params = data.get_parameters<SceNgsReverbParams>(mem);
            const float gain = params->fDryMB <= -10000.f ? 0.f : std::pow(10.f, params->fDryMB / 2000.f);
            const int32_t granularity = data.parent->rack->system->granularity;
            data.ensure_scratch_size(static_cast<size_t>(granularity) * sizeof(float) * 2);
            float *out = reinterpret_cast<float *>(data.scratch_data.data());
            const float *in = reinterpret_cast<const float *>(data.parent->products[0].data);
            for (int32_t i = 0; i < granularity * 2; i++)
                out[i] = in ? in[i] * gain : 0.f;
            data.parent->products[0].data = data.scratch_data.data();
        }
    }

    return false;
}
} // namespace ngs
