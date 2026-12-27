#pragma once
#include <pa/rhi/d3d12_context.h>
#include <pa/renderer/camera.h>
#include <pa/renderer/mesh.h>
#include <vector>
#include <string>
#include <functional>

namespace pa {

struct RenderFlags {
    uint32_t logicWidth = 640;
    uint32_t logicHeight = 360;
    bool stepped12fps = true;
    bool snap8Dir = true;
    bool outlineEnabled = true;
    bool xrayEnabled = true;
    bool showHitboxes = false;
    bool showPixelHud = true;
    float sunYawDeg = 38.0f;
    float sunPitchDeg = 52.0f;
    float sunIntensity = 1.0f;
};

struct WorldDrawCmd {
    const Mesh3D* mesh = nullptr;
    uint32_t submeshIndex = 0xFFFFFFFFu; // 0xFFFFFFFF = draw all submeshes
    uint32_t hideSubmeshMask = 0;
    DrawInstanceGPU instance{};
    bool isCharacter = false;
    bool drawXRayWhenOccluded = false;
};

struct DebugLineVertex {
    float pos[3];
    float color[4];
};

class PixelRenderer {
public:
    ~PixelRenderer();

    bool init(D3D12Context& ctx, const std::string& shaderDir);
    void shutdown();

    bool reloadShaders(std::string* outError = nullptr);
    void resizeLogicBuffer(uint32_t w, uint32_t h);

    // Per-frame submission API
    void beginScene(const Camera& camera, float timeSec, float stepped12Sec, uint32_t skyTexIdx);
    void addPointLight(const Vec3& pos, float radius, const Vec3& color, float intensity);
    uint32_t pushBoneMatrices(const Mat4* matrices, uint32_t count);
    void submitWorldMesh(const WorldDrawCmd& cmd);
    void submitVfxQuad(const VfxQuadGPU& quad, bool depthTested = true);
    void submitGroundShadow(const Vec3& groundPos, float radiusX, float radiusZ, float alpha = 0.45f);
    void submitDebugBox(const Vec3& center, const Vec3& halfExtents, const Vec4& color);
    void submitDebugLine(const Vec3& a, const Vec3& b, const Vec4& color);
    void drawPixelText(float pxX, float pxY, const std::string& text, const Vec4& color, float scale = 1.0f, bool dropShadow = true);
    void drawPixelRect(float pxX, float pxY, float w, float h, const Vec4& color);

    // Executes full 7-Pass D3D12 pipeline + optional ImGui draw callback + Present
    void renderAndPresent(bool vsync, const std::function<void()>& imguiBuildFn);

    // Screenshot helpers (exact 640x360 pixel art OR full upscaled Swapchain)
    bool capturePixelArtPNG(const std::string& path);
    bool captureSwapchainPNG(const std::string& path);

    RenderFlags& flags() { return m_flags; }
    const RenderFlags& flags() const { return m_flags; }
    uint32_t shadowTexIdx() const { return m_shadowTex.srvIndex; }
    const std::string& lastShaderError() const { return m_lastShaderError; }

private:
    bool createOffscreenTargets(uint32_t w, uint32_t h);
    void releaseOffscreenTargets();
    bool buildPipelines(std::string* outError);
    void createBuiltInTextures();

    D3D12Context* m_ctx = nullptr;
    std::string m_shaderDir;
    std::string m_lastShaderError;
    RenderFlags m_flags{};

    // Offscreen low-res G-Buffer targets
    GpuTexture m_sceneColor;
    GpuTexture m_sceneNormal;
    GpuTexture m_actorMask;
    GpuTexture m_sceneDepth;
    GpuTexture m_postColor;

    // Built-in procedural textures (crisp oval shadow, 8x8 pixel font)
    GpuTexture m_shadowTex;
    GpuTexture m_fontTex;

    // PSOs
    ComPtr<ID3D12PipelineState> m_psoSky;
    ComPtr<ID3D12PipelineState> m_psoWorld;
    ComPtr<ID3D12PipelineState> m_psoChar;
    ComPtr<ID3D12PipelineState> m_psoXRay;
    ComPtr<ID3D12PipelineState> m_psoOutline;
    ComPtr<ID3D12PipelineState> m_psoVfxDepth;
    ComPtr<ID3D12PipelineState> m_psoVfxOverlay;
    ComPtr<ID3D12PipelineState> m_psoDebugLine;
    ComPtr<ID3D12PipelineState> m_psoBlit;

    // Per-frame queues
    FrameCB m_frameCB{};
    uint32_t m_skyTexIdx = INVALID_TEX_IDX;
    uint32_t m_pointLightCount = 0;
    std::vector<WorldDrawCmd> m_worldDraws;
    std::vector<WorldDrawCmd> m_charDraws;
    std::vector<Mat4> m_bonePool;
    std::vector<VfxQuadGPU> m_vfxDepth;
    std::vector<VfxQuadGPU> m_vfxOverlay;
    std::vector<DebugLineVertex> m_debugLines;
};

} // namespace pa
