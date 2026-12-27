#pragma once
#include <cstdint>

namespace pa {

enum class SfxType {
    SlashLight,
    SlashHeavy,
    Uppercut,
    HitImpact,
    Jump,
    SlamShockwave,
    EquipSwap
};

// Lightweight procedural retro-arcade audio synthesizer powered by miniaudio (disabled automatically in headless mode!)
class AudioSystem {
public:
    ~AudioSystem();
    bool init(bool enabled);
    void shutdown();
    void play(SfxType type);

private:
    struct Impl;
    Impl* m_impl = nullptr;
};

} // namespace pa
