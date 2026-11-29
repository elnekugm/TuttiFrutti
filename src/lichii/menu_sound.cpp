// SPDX-FileCopyrightText: Copyright 2026 TuttiFrutti Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "common/common_types.h"
#include "lichii/menu_sound.h"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace UiSound {
namespace {

constexpr int SampleRate = 44100;
constexpr double Pi = 3.14159265358979323846;

void AppendU16(std::vector<u8>& out, u16 value) {
    out.push_back(static_cast<u8>(value & 0xFF));
    out.push_back(static_cast<u8>((value >> 8) & 0xFF));
}

void AppendU32(std::vector<u8>& out, u32 value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<u8>((value >> (8 * i)) & 0xFF));
    }
}

/// A 16-bit mono PCM WAV made of short notes, each with a quick attack and a smooth decay.
std::vector<u8> MakeChime(const std::vector<std::pair<double, double>>& notes, double gain) {
    std::vector<double> samples;
    for (const auto& [frequency, seconds] : notes) {
        const int count = static_cast<int>(SampleRate * seconds);
        for (int i = 0; i < count; ++i) {
            const double t = static_cast<double>(i) / std::max(1, count);
            // A little glide in and a soft octave give the note a chime-like body.
            const double freq = frequency * (1.0 + 0.02 * t);
            const double phase = 2.0 * Pi * freq * i / SampleRate;
            const double attack = std::min(1.0, static_cast<double>(i) / (SampleRate * 0.004));
            const double decay = std::pow(1.0 - t, 2.2);
            const double wave = std::sin(phase) + 0.25 * std::sin(2.0 * phase);
            samples.push_back(wave * attack * decay);
        }
    }

    const u32 data_bytes = static_cast<u32>(samples.size() * sizeof(int16_t));
    std::vector<u8> out;
    out.reserve(44 + data_bytes);
    out.insert(out.end(), {'R', 'I', 'F', 'F'});
    AppendU32(out, 36 + data_bytes);
    out.insert(out.end(), {'W', 'A', 'V', 'E'});
    out.insert(out.end(), {'f', 'm', 't', ' '});
    AppendU32(out, 16);
    AppendU16(out, 1);                      // PCM
    AppendU16(out, 1);                      // mono
    AppendU32(out, SampleRate);
    AppendU32(out, SampleRate * sizeof(int16_t));
    AppendU16(out, sizeof(int16_t));
    AppendU16(out, 16);
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    AppendU32(out, data_bytes);
    for (const double sample : samples) {
        const double clipped = std::clamp(sample * gain, -1.0, 1.0);
        const auto value = static_cast<int16_t>(clipped * 32767.0);
        AppendU16(out, static_cast<u16>(value));
    }
    return out;
}

const std::vector<u8>& SelectWav() {
    static const std::vector<u8> wav = MakeChime({{1320.0, 0.05}}, 0.32);
    return wav;
}

const std::vector<u8>& LaunchWav() {
    static const std::vector<u8> wav =
        MakeChime({{660.0, 0.11}, {990.0, 0.09}, {1320.0, 0.18}}, 0.36);
    return wav;
}

} // namespace

void Play(Kind kind) {
#ifdef _WIN32
    const std::vector<u8>& wav = kind == Kind::Launch ? LaunchWav() : SelectWav();
    if (wav.size() > 44) {
        // The buffers are static, so SND_ASYNC can keep reading them after this returns.
        PlaySoundA(reinterpret_cast<LPCSTR>(wav.data()), nullptr,
                   SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
#else
    (void)kind;
#endif
}

} // namespace UiSound
