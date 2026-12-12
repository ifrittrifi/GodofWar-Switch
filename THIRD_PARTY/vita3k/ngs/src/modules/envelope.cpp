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

#include <ngs/modules/envelope.h>
#include <util/log.h>

#include <algorithm>
#include <cstdio>

namespace ngs {
bool diag_is_looper(void *v);   // player.cpp (diagnosa suara berulang)

// Port GoW: envelope amplitudo per voice. Sebelumnya hanya meneruskan suara, sehingga suara yang dibuat berulang
// (loop_count -1) dengan amplitudo yang turun ke 0 lewat envelope terus terdengar keras (suara skill gow2 menumpuk).
// Titik k bernilai fAmplitude dan menuju titik k+1 dalam uMsecsToNextPoint ms; setelah titik terakhir amplitudo
// ditahan; bila nLoopEnd >= 0, saat mencapai titik nLoopEnd kembali ke uLoopStart. Lengkung CURVED didekati linear.
// Pelepasan (key off) tidak dibuat: scheduler mengakhiri voice yang di-key-off pada update berikutnya.
static float envelope_amp(const SceNgsEnvelopeParams *p, const uint32_t n, const int32_t point, const float pos_ms) {
    if (point >= static_cast<int32_t>(n) - 1)
        return p->envelopePoints[n - 1].fAmplitude;
    const float a = p->envelopePoints[point].fAmplitude, b = p->envelopePoints[point + 1].fAmplitude;
    const float len = static_cast<float>(p->envelopePoints[point].uMsecsToNextPoint);
    const float t = len > 0.f ? std::clamp(pos_ms / len, 0.f, 1.f) : 1.f;
    return a + (b - a) * t;
}

static void envelope_advance(const SceNgsEnvelopeParams *p, const uint32_t n, SceNgsEnvelopeStates *st, const float ms) {
    st->fPosition += ms;
    for (int guard = 0; guard < 16 && st->nCurrentPoint < static_cast<int32_t>(n) - 1; guard++) {
        const float len = static_cast<float>(p->envelopePoints[st->nCurrentPoint].uMsecsToNextPoint);
        if (st->fPosition < len)
            break;
        st->fPosition -= len;
        st->nCurrentPoint++;
        if (p->nLoopEnd >= 0 && st->nCurrentPoint >= p->nLoopEnd && static_cast<int32_t>(p->uLoopStart) < p->nLoopEnd)
            st->nCurrentPoint = static_cast<int32_t>(p->uLoopStart);
    }
    if (st->nCurrentPoint >= static_cast<int32_t>(n) - 1)
        st->fPosition = 0.f;
}

void EnvelopeModule::on_state_change(const MemState &mem, ModuleData &data, const VoiceState previous) {
    if (data.parent->state == VOICE_STATE_ACTIVE && previous == VOICE_STATE_AVAILABLE) {
        SceNgsEnvelopeStates *st = data.get_state<SceNgsEnvelopeStates>();
        *st = {};
        st->fReleaseScale = 1.f;
    }
}

bool EnvelopeModule::process(KernelState &kern, const MemState &mem, const SceUID thread_id, ModuleData &data, std::unique_lock<std::recursive_mutex> &scheduler_lock, std::unique_lock<std::mutex> &voice_lock) {
    if (data.is_bypassed)
        return false;
    const SceNgsEnvelopeParams *params = data.get_parameters<SceNgsEnvelopeParams>(mem);
    if (!params || params->desc.id != SCE_NGS_ENVELOPE_PARAMS_STRUCT_ID)
        return false;
    const uint32_t n = std::min<uint32_t>(params->uNumPoints, SCE_NGS_ENVELOPE_MAX_POINTS);
    const float *in = reinterpret_cast<const float *>(data.parent->products[0].data);
    if (n == 0 || !in)
        return false;

    SceNgsEnvelopeStates *st = data.get_state<SceNgsEnvelopeStates>();
    if (diag_is_looper(data.parent)) {
        static int logged;
        if (logged++ < 20)
            std::fprintf(stderr, "[ngs-ulang] envelope voice berulang %p: %u titik (%.3f/%ums %.3f/%ums %.3f/%ums %.3f) loop %u..%d posisi titik %d\n",
                static_cast<void *>(data.parent), n, params->envelopePoints[0].fAmplitude, params->envelopePoints[0].uMsecsToNextPoint,
                params->envelopePoints[1].fAmplitude, params->envelopePoints[1].uMsecsToNextPoint, params->envelopePoints[2].fAmplitude,
                params->envelopePoints[2].uMsecsToNextPoint, params->envelopePoints[3].fAmplitude, params->uLoopStart, params->nLoopEnd, st->nCurrentPoint);
    }

    const int32_t granularity = data.parent->rack->system->granularity;
    const float block_ms = 1000.f * static_cast<float>(granularity) / static_cast<float>(data.parent->rack->system->sample_rate);
    const float a0 = envelope_amp(params, n, st->nCurrentPoint, st->fPosition);
    envelope_advance(params, n, st, block_ms);
    const float a1 = envelope_amp(params, n, st->nCurrentPoint, st->fPosition);
    st->fCurrentHeight = a1;

    data.ensure_scratch_size(static_cast<size_t>(granularity) * sizeof(float) * 2);
    float *out = reinterpret_cast<float *>(data.scratch_data.data());
    for (int32_t i = 0; i < granularity; i++) {
        const float g = a0 + (a1 - a0) * (static_cast<float>(i) / static_cast<float>(granularity));
        out[2 * i] = in[2 * i] * g;
        out[2 * i + 1] = in[2 * i + 1] * g;
    }
    data.parent->products[0].data = data.scratch_data.data();
    return false;
}
} // namespace ngs
