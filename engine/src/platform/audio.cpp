#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#include <pa/platform/audio.h>
#include <pa/core/log.h>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>

namespace pa {

struct Voice {
    bool active = false;
    SfxType type = SfxType::SlashLight;
    float time = 0.0f;
    float duration = 0.12f;
    uint32_t rng = 12345u;
};

struct AudioSystem::Impl {
    ma_device device{};
    bool initialized = false;
    std::mutex mtx;
    std::array<Voice, 16> voices{};

    static void dataCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
        auto* self = reinterpret_cast<Impl*>(pDevice->pUserData);
        float* out = reinterpret_cast<float*>(pOutput);
        const float dt = 1.0f / 44100.0f;
        std::lock_guard<std::mutex> lock(self->mtx);
        for (ma_uint32 f = 0; f < frameCount; ++f) {
            float sample = 0.0f;
            for (auto& v : self->voices) {
                if (!v.active) continue;
                float u = v.time / v.duration;
                if (u >= 1.0f) { v.active = false; continue; }
                float env = (1.0f - u) * (1.0f - u);
                v.rng = v.rng * 1664525u + 1013904223u;
                float noise = (float)((int)(v.rng >> 16) - 32768) / 32768.0f;
                float s = 0.0f;
                switch (v.type) {
                    case SfxType::SlashLight:
                        s = noise * 0.25f + std::sin(v.time * (950.0f - 600.0f * u) * 6.28318f) * 0.15f;
                        break;
                    case SfxType::SlashHeavy:
                        s = noise * 0.32f + std::sin(v.time * (520.0f - 380.0f * u) * 6.28318f) * 0.28f;
                        break;
                    case SfxType::Uppercut:
                        s = std::sin(v.time * (320.0f + 780.0f * u) * 6.28318f) * 0.25f + noise * 0.15f;
                        break;
                    case SfxType::HitImpact:
                        s = noise * 0.40f + std::sin(v.time * (190.0f - 130.0f * u) * 6.28318f) * 0.38f;
                        break;
                    case SfxType::Jump:
                        s = std::sin(v.time * (280.0f + 420.0f * u) * 6.28318f) * 0.18f;
                        break;
                    case SfxType::SlamShockwave:
                        s = noise * 0.45f + std::sin(v.time * (130.0f - 95.0f * u) * 6.28318f) * 0.45f;
                        break;
                    case SfxType::EquipSwap:
                        s = (u < 0.5f ? std::sin(v.time * 587.0f * 6.28318f) : std::sin(v.time * 880.0f * 6.28318f)) * 0.18f;
                        break;
                }
                sample += s * env;
                v.time += dt;
            }
            sample = std::fmax(-0.8f, std::fmin(0.8f, sample * 0.55f));
            out[f * 2 + 0] = sample;
            out[f * 2 + 1] = sample;
        }
    }
};

AudioSystem::~AudioSystem() {
    shutdown();
}

bool AudioSystem::init(bool enabled) {
    if (!enabled) return true;
    m_impl = new Impl();
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 44100;
    cfg.dataCallback = Impl::dataCallback;
    cfg.pUserData = m_impl;
    if (ma_device_init(nullptr, &cfg, &m_impl->device) != MA_SUCCESS) {
        logWarn("Audio device unavailable; continuing muted.");
        delete m_impl;
        m_impl = nullptr;
        return false;
    }
    if (ma_device_start(&m_impl->device) != MA_SUCCESS) {
        ma_device_uninit(&m_impl->device);
        delete m_impl;
        m_impl = nullptr;
        return false;
    }
    m_impl->initialized = true;
    return true;
}

void AudioSystem::shutdown() {
    if (m_impl) {
        if (m_impl->initialized) {
            ma_device_uninit(&m_impl->device);
        }
        delete m_impl;
        m_impl = nullptr;
    }
}

void AudioSystem::play(SfxType type) {
    if (!m_impl || !m_impl->initialized) return;
    std::lock_guard<std::mutex> lock(m_impl->mtx);
    for (auto& v : m_impl->voices) {
        if (!v.active) {
            v.active = true;
            v.type = type;
            v.time = 0.0f;
            switch (type) {
                case SfxType::SlashLight: v.duration = 0.11f; break;
                case SfxType::SlashHeavy: v.duration = 0.22f; break;
                case SfxType::Uppercut:   v.duration = 0.18f; break;
                case SfxType::HitImpact:  v.duration = 0.13f; break;
                case SfxType::Jump:       v.duration = 0.12f; break;
                case SfxType::SlamShockwave: v.duration = 0.28f; break;
                case SfxType::EquipSwap:  v.duration = 0.14f; break;
            }
            return;
        }
    }
}

} // namespace pa
