#include <pa/renderer/pixel_renderer.h>
#include <pa/core/log.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx12.h>
#include <cstring>
#include <cmath>

namespace pa {

// Crisp 5x7 ASCII bitmap font (chars 32..95) embedded for zero-dependency retro pixel HUD!
static const uint8_t kFont5x7[64][7] = {
    {0,0,0,0,0,0,0}, // ' '
    {4,4,4,4,4,0,4}, // '!'
    {10,10,0,0,0,0,0}, // '"'
    {10,31,10,10,31,10,0}, // '#'
    {4,15,20,14,5,30,4}, // '$'
    {24,25,2,4,8,19,3}, // '%'
    {12,18,20,8,21,18,13}, // '&'
    {4,4,0,0,0,0,0}, // '''
    {2,4,8,8,8,4,2}, // '('
    {8,4,2,2,2,4,8}, // ')'
    {0,4,21,14,21,4,0}, // '*'
    {0,4,4,31,4,4,0}, // '+'
    {0,0,0,0,0,4,8}, // ','
    {0,0,0,31,0,0,0}, // '-'
    {0,0,0,0,0,0,4}, // '.'
    {1,2,2,4,8,8,16}, // '/'
    {14,17,19,21,25,17,14}, // '0'
    {4,12,4,4,4,4,14}, // '1'
    {14,17,1,6,8,16,31}, // '2'
    {31,2,4,6,1,17,14}, // '3'
    {2,6,10,18,31,2,2}, // '4'
    {31,16,30,1,1,17,14}, // '5'
    {6,8,16,30,17,17,14}, // '6'
    {31,1,2,4,8,8,8}, // '7'
    {14,17,17,14,17,17,14}, // '8'
    {14,17,17,15,1,2,12}, // '9'
    {0,0,4,0,0,4,0}, // ':'
    {0,0,4,0,0,4,8}, // ';'
    {2,4,8,16,8,4,2}, // '<'
    {0,0,31,0,31,0,0}, // '='
    {8,4,2,1,2,4,8}, // '>'
    {14,17,1,2,4,0,4}, // '?'
    {14,17,23,21,23,16,14}, // '@'
    {14,17,17,31,17,17,17}, // 'A'
    {30,17,17,30,17,17,30}, // 'B'
    {14,17,16,16,16,17,14}, // 'C'
    {28,18,17,17,17,18,28}, // 'D'
    {31,16,16,30,16,16,31}, // 'E'
    {31,16,16,30,16,16,16}, // 'F'
    {14,17,16,23,17,17,15}, // 'G'
    {17,17,17,31,17,17,17}, // 'H'
    {14,4,4,4,4,4,14}, // 'I'
    {7,2,2,2,2,18,12}, // 'J'
    {17,18,20,24,20,18,17}, // 'K'
    {16,16,16,16,16,16,31}, // 'L'
    {17,27,21,21,17,17,17}, // 'M'
    {17,25,21,19,17,17,17}, // 'N'
    {14,17,17,17,17,17,14}, // 'O'
    {30,17,17,30,16,16,16}, // 'P'
    {14,17,17,17,21,18,13}, // 'Q'
    {30,17,17,30,20,18,17}, // 'R'
    {15,16,16,14,1,1,30}, // 'S'
    {31,4,4,4,4,4,4}, // 'T'
    {17,17,17,17,17,17,14}, // 'U'
    {17,17,17,17,17,10,4}, // 'V'
    {17,17,17,21,21,27,17}, // 'W'
    {17,17,10,4,10,17,17}, // 'X'
    {17,17,10,4,4,4,4}, // 'Y'
    {31,1,2,4,8,16,31}, // 'Z'
    {14,8,8,8,8,8,14}, // '['
    {16,8,8,4,2,2,1}, // '\'
    {14,2,2,2,2,2,14}, // ']'
    {4,10,17,0,0,0,0}, // '^'
    {0,0,0,0,0,0,31} // '_'
};

PixelRenderer::~PixelRenderer() {
    shutdown();
}

bool PixelRenderer::init(D3D12Context& ctx, const std::string& shaderDir) {
    m_ctx = &ctx;
    m_shaderDir = shaderDir;

    if (!createOffscreenTargets(m_flags.logicWidth, m_flags.logicHeight)) return false;
    createBuiltInTextures();
    if (!buildPipelines(&m_lastShaderError)) return false;
    return true;
}

void PixelRenderer::shutdown() {
    if (!m_ctx) return;
    m_ctx->waitForGPU();
    releaseOffscreenTargets();
    m_shadowTex.release();
    m_fontTex.release();
    m_psoSky.Reset();
    m_psoWorld.Reset();
    m_psoChar.Reset();
    m_psoXRay.Reset();
    m_psoOutline.Reset();
    m_psoVfxDepth.Reset();
    m_psoVfxOverlay.Reset();
    m_psoDebugLine.Reset();
    m_psoBlit.Reset();
    m_ctx = nullptr;
}

void PixelRenderer::createBuiltInTextures() {
    // 1. Crisp pixelated dark oval shadow anchor texture (32x32)
    std::vector<uint8_t> sh(32 * 32 * 4, 0);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            float dx = (x - 15.5f) / 14.0f;
            float dy = (y - 15.5f) / 14.0f;
            float d2 = dx * dx + dy * dy;
            if (d2 <= 1.0f) {
                uint8_t a = (d2 < 0.72f) ? 210 : 120;
                int idx = (y * 32 + x) * 4;
                sh[idx + 0] = 20; sh[idx + 1] = 28; sh[idx + 2] = 44; sh[idx + 3] = a;
            }
        }
    }
    m_shadowTex = m_ctx->createTexture2DFromRGBA(sh.data(), 32, 32);

    // 2. Crisp 5x7 Pixel Font Atlas (16x4 glyphs, each cell 8x8 -> 128x32)
    std::vector<uint8_t> fnt(128 * 32 * 4, 0);
    for (int ch = 0; ch < 64; ++ch) {
        int gx = (ch % 16) * 8;
        int gy = (ch / 16) * 8;
        for (int r = 0; r < 7; ++r) {
            uint8_t rowBits = kFont5x7[ch][r];
            for (int c = 0; c < 5; ++c) {
                if (rowBits & (1 << (4 - c))) {
                    int idx = ((gy + r) * 128 + (gx + c)) * 4;
                    fnt[idx + 0] = 255; fnt[idx + 1] = 255; fnt[idx + 2] = 255; fnt[idx + 3] = 255;
                }
            }
        }
    }
    m_fontTex = m_ctx->createTexture2DFromRGBA(fnt.data(), 128, 32);
}

bool PixelRenderer::createOffscreenTargets(uint32_t w, uint32_t h) {
    uint32_t colorSrv = m_sceneColor.srvIndex;
    uint32_t colorRtv = m_sceneColor.rtvIndex;
    uint32_t normSrv  = m_sceneNormal.srvIndex;
    uint32_t normRtv  = m_sceneNormal.rtvIndex;
    uint32_t maskSrv  = m_actorMask.srvIndex;
    uint32_t maskRtv  = m_actorMask.rtvIndex;
    uint32_t depthSrv = m_sceneDepth.srvIndex;
    uint32_t depthDsv = m_sceneDepth.dsvIndex;
    uint32_t postSrv  = m_postColor.srvIndex;
    uint32_t postRtv  = m_postColor.rtvIndex;

    releaseOffscreenTargets();

    m_sceneColor  = m_ctx->createRenderTarget(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, colorSrv, colorRtv);
    m_sceneNormal = m_ctx->createRenderTarget(w, h, DXGI_FORMAT_R10G10B10A2_UNORM, normSrv, normRtv);
    m_actorMask   = m_ctx->createRenderTarget(w, h, DXGI_FORMAT_R8_UINT, maskSrv, maskRtv, true);
    m_sceneDepth  = m_ctx->createDepthTarget(w, h, depthSrv, depthDsv);
    m_postColor   = m_ctx->createRenderTarget(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, postSrv, postRtv);

    return m_sceneColor.resource && m_sceneNormal.resource && m_actorMask.resource && m_sceneDepth.resource && m_postColor.resource;
}

void PixelRenderer::releaseOffscreenTargets() {
    m_sceneColor.release();
    m_sceneNormal.release();
    m_actorMask.release();
    m_sceneDepth.release();
    m_postColor.release();
}

void PixelRenderer::resizeLogicBuffer(uint32_t w, uint32_t h) {
    w = std::clamp(w, 320u, 1280u);
    h = std::clamp(h, 180u, 720u);
    if (w == m_flags.logicWidth && h == m_flags.logicHeight) return;
    m_ctx->waitForGPU();
    m_flags.logicWidth = w;
    m_flags.logicHeight = h;
    createOffscreenTargets(w, h);
    logInfo("Logic pixel buffer resized to " + std::to_string(w) + "x" + std::to_string(h));
}

bool PixelRenderer::reloadShaders(std::string* outError) {
    m_ctx->waitForGPU();
    std::string err;
    bool ok = buildPipelines(&err);
    m_lastShaderError = err;
    if (outError) *outError = err;
    if (ok) logInfo("All D3D12 pixel shaders compiled & PSOs updated cleanly.");
    return ok;
}

bool PixelRenderer::buildPipelines(std::string* outError) {
    auto compile = [&](const std::string& file, const std::string& entry, const std::string& prof) -> CompiledShader {
        std::string err;
        auto sh = m_ctx->compileShader(m_shaderDir + "/" + file, entry, prof, m_shaderDir, &err);
        if (!sh.valid() && outError) *outError = file + ": " + err;
        return sh;
    };

    auto vsSky = compile("sky_parallax.hlsl", "VSMain", "vs_6_0");
    auto psSky = compile("sky_parallax.hlsl", "PSMain", "ps_6_0");
    auto vsWld = compile("world_3d_pixel.hlsl", "VSMain", "vs_6_0");
    auto psWld = compile("world_3d_pixel.hlsl", "PSMain", "ps_6_0");
    auto vsChr = compile("char_3d_skinned.hlsl", "VSMain", "vs_6_0");
    auto psChr = compile("char_3d_skinned.hlsl", "PSMain", "ps_6_0");
    auto vsXry = compile("char_occluded_xray.hlsl", "VSMain", "vs_6_0");
    auto psXry = compile("char_occluded_xray.hlsl", "PSMain", "ps_6_0");
    auto vsOut = compile("outline_1px.hlsl", "VSMain", "vs_6_0");
    auto psOut = compile("outline_1px.hlsl", "PSMain", "ps_6_0");
    auto vsVfx = compile("vfx_pixel_2d.hlsl", "VSMain", "vs_6_0");
    auto psVfx = compile("vfx_pixel_2d.hlsl", "PSMain", "ps_6_0");
    auto vsDbg = compile("debug_line.hlsl", "VSMain", "vs_6_0");
    auto psDbg = compile("debug_line.hlsl", "PSMain", "ps_6_0");
    auto vsBlt = compile("blit_present.hlsl", "VSMain", "vs_6_0");
    auto psBlt = compile("blit_present.hlsl", "PSMain", "ps_6_0");

    if (!vsSky.valid() || !psSky.valid() || !vsWld.valid() || !psWld.valid() ||
        !vsChr.valid() || !psChr.valid() || !vsXry.valid() || !psXry.valid() ||
        !vsOut.valid() || !psOut.valid() || !vsVfx.valid() || !psVfx.valid() ||
        !vsDbg.valid() || !psDbg.valid() || !vsBlt.valid() || !psBlt.valid()) {
        return false;
    }

    D3D12_INPUT_ELEMENT_DESC meshLayout[] = {
        {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR",        0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT,  0, 48, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 56, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
    };

    D3D12_INPUT_ELEMENT_DESC dbgLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
    };

    auto makeBase = [&]() {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = m_ctx->globalRootSig();
        d.SampleMask = UINT_MAX;
        d.SampleDesc.Count = 1;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable = TRUE;
        for (int i = 0; i < 8; ++i) {
            d.BlendState.RenderTarget[i].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        return d;
    };

    auto enableAlphaBlend = [](D3D12_GRAPHICS_PIPELINE_STATE_DESC& d) {
        auto& rt = d.BlendState.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    };

    auto createPSO = [&](const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d, ComPtr<ID3D12PipelineState>& out) -> bool {
        ComPtr<ID3D12PipelineState> pso;
        if (FAILED(m_ctx->device()->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso)))) {
            if (outError) *outError = "CreateGraphicsPipelineState failed.";
            return false;
        }
        out = pso;
        return true;
    };

    // 1. Sky Parallax
    {
        auto d = makeBase();
        d.VS = {vsSky.bytecode.data(), vsSky.bytecode.size()};
        d.PS = {psSky.bytecode.data(), psSky.bytecode.size()};
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (!createPSO(d, m_psoSky)) return false;
    }

    // 2. 3D Pixel World (3 RTVs: Color + Normal + ActorID, Depth Write)
    {
        auto d = makeBase();
        d.VS = {vsWld.bytecode.data(), vsWld.bytecode.size()};
        d.PS = {psWld.bytecode.data(), psWld.bytecode.size()};
        d.InputLayout = {meshLayout, _countof(meshLayout)};
        d.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 3;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.RTVFormats[1] = DXGI_FORMAT_R10G10B10A2_UNORM;
        d.RTVFormats[2] = DXGI_FORMAT_R8_UINT;
        if (!createPSO(d, m_psoWorld)) return false;
    }

    // 3. 3D Skinned Pixelized Characters (3 RTVs: Color + Normal + ActorID, Depth Write)
    {
        auto d = makeBase();
        d.VS = {vsChr.bytecode.data(), vsChr.bytecode.size()};
        d.PS = {psChr.bytecode.data(), psChr.bytecode.size()};
        d.InputLayout = {meshLayout, _countof(meshLayout)};
        d.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 3;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.RTVFormats[1] = DXGI_FORMAT_R10G10B10A2_UNORM;
        d.RTVFormats[2] = DXGI_FORMAT_R8_UINT;
        if (!createPSO(d, m_psoChar)) return false;
    }

    // 4. Reverse-Depth Bayer 2x2 Occluded Hero X-Ray Silhouette
    {
        auto d = makeBase();
        d.VS = {vsXry.bytecode.data(), vsXry.bytecode.size()};
        d.PS = {psXry.bytecode.data(), psXry.bytecode.size()};
        d.InputLayout = {meshLayout, _countof(meshLayout)};
        d.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        enableAlphaBlend(d);
        if (!createPSO(d, m_psoXRay)) return false;
    }

    // 5. Depth-Aware 1px Outline & Inner Crease Post Pass
    {
        auto d = makeBase();
        d.VS = {vsOut.bytecode.data(), vsOut.bytecode.size()};
        d.PS = {psOut.bytecode.data(), psOut.bytecode.size()};
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (!createPSO(d, m_psoOutline)) return false;
    }

    // 6. Pure 2D Pixel VFX (Depth Tested, Alpha Blend, No Depth Write)
    {
        auto d = makeBase();
        d.VS = {vsVfx.bytecode.data(), vsVfx.bytecode.size()};
        d.PS = {psVfx.bytecode.data(), psVfx.bytecode.size()};
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        enableAlphaBlend(d);
        if (!createPSO(d, m_psoVfxDepth)) return false;
    }

    // 7. Pure 2D Pixel HUD Overlay (No Depth)
    {
        auto d = makeBase();
        d.VS = {vsVfx.bytecode.data(), vsVfx.bytecode.size()};
        d.PS = {psVfx.bytecode.data(), psVfx.bytecode.size()};
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        enableAlphaBlend(d);
        if (!createPSO(d, m_psoVfxOverlay)) return false;
    }

    // 8. Debug Wireframe Lines (Hitbox/Hurtbox/Terrain Overlay)
    {
        auto d = makeBase();
        d.VS = {vsDbg.bytecode.data(), vsDbg.bytecode.size()};
        d.PS = {psDbg.bytecode.data(), psDbg.bytecode.size()};
        d.InputLayout = {dbgLayout, _countof(dbgLayout)};
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        enableAlphaBlend(d);
        if (!createPSO(d, m_psoDebugLine)) return false;
    }

    // 9. Point Integer Upscale Blit to Swapchain
    {
        auto d = makeBase();
        d.VS = {vsBlt.bytecode.data(), vsBlt.bytecode.size()};
        d.PS = {psBlt.bytecode.data(), psBlt.bytecode.size()};
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (!createPSO(d, m_psoBlit)) return false;
    }

    return true;
}

void PixelRenderer::beginScene(const Camera& camera, float timeSec, float stepped12Sec, uint32_t skyTexIdx) {
    m_worldDraws.clear();
    m_charDraws.clear();
    m_bonePool.clear();
    m_vfxDepth.clear();
    m_vfxOverlay.clear();
    m_debugLines.clear();
    m_pointLightCount = 0;
    m_skyTexIdx = skyTexIdx;

    Vec3 eye{};
    float horizonUV = 0.25f;
    Vec2 subpxUV{};
    camera.buildMatrices(m_flags.logicWidth, m_flags.logicHeight,
                         m_frameCB.view, m_frameCB.proj, m_frameCB.viewProj,
                         eye, horizonUV, subpxUV);

    m_frameCB.cameraPos[0] = eye.x;
    m_frameCB.cameraPos[1] = eye.y;
    m_frameCB.cameraPos[2] = eye.z;
    m_frameCB.cameraPos[3] = camera.params.pitchDeg * DEG2RAD;

    float sy = m_flags.sunYawDeg * DEG2RAD;
    float sp = m_flags.sunPitchDeg * DEG2RAD;
    Vec3 sunDir{std::sin(sy) * std::cos(sp), std::sin(sp), -std::cos(sy) * std::cos(sp)};
    sunDir = sunDir.normalized();
    m_frameCB.sunDir[0] = sunDir.x;
    m_frameCB.sunDir[1] = sunDir.y;
    m_frameCB.sunDir[2] = sunDir.z;
    m_frameCB.sunDir[3] = m_flags.sunIntensity;

    m_frameCB.skyHorizon[0] = horizonUV;
    m_frameCB.skyHorizon[1] = camera.focus().x;
    m_frameCB.skyHorizon[2] = timeSec;
    m_frameCB.skyHorizon[3] = m_flags.stepped12fps ? stepped12Sec : timeSec;

    m_frameCB.screenInfo[0] = static_cast<float>(m_flags.logicWidth);
    m_frameCB.screenInfo[1] = static_cast<float>(m_flags.logicHeight);
    m_frameCB.screenInfo[2] = 1.0f / static_cast<float>(m_flags.logicWidth);
    m_frameCB.screenInfo[3] = 1.0f / static_cast<float>(m_flags.logicHeight);

    m_frameCB.subpixelInfo[0] = subpxUV.x;
    m_frameCB.subpixelInfo[1] = subpxUV.y;
    m_frameCB.subpixelInfo[2] = m_flags.outlineEnabled ? 1.0f : 0.0f;
    m_frameCB.subpixelInfo[3] = m_flags.xrayEnabled ? 1.0f : 0.0f;

    m_frameCB.renderFlags[0] = 3.0f;
    m_frameCB.renderFlags[1] = 1.0f;
    m_frameCB.renderFlags[2] = 0.0f;
    m_frameCB.renderFlags[3] = 0.0f;
}

void PixelRenderer::addPointLight(const Vec3& pos, float radius, const Vec3& color, float intensity) {
    if (m_pointLightCount >= 8) return;
    auto& pl = m_frameCB.pointLights[m_pointLightCount++];
    pl.pos[0] = pos.x; pl.pos[1] = pos.y; pl.pos[2] = pos.z;
    pl.radius = radius;
    pl.color[0] = color.x; pl.color[1] = color.y; pl.color[2] = color.z;
    pl.intensity = intensity;
    m_frameCB.renderFlags[2] = static_cast<float>(m_pointLightCount);
}

uint32_t PixelRenderer::pushBoneMatrices(const Mat4* matrices, uint32_t count) {
    uint32_t offset = static_cast<uint32_t>(m_bonePool.size());
    m_bonePool.insert(m_bonePool.end(), matrices, matrices + count);
    return offset;
}

void PixelRenderer::submitWorldMesh(const WorldDrawCmd& cmd) {
    if (!cmd.mesh || !cmd.mesh->valid()) return;
    if (cmd.isCharacter) m_charDraws.push_back(cmd);
    else m_worldDraws.push_back(cmd);
}

void PixelRenderer::submitVfxQuad(const VfxQuadGPU& quad, bool depthTested) {
    if (depthTested) m_vfxDepth.push_back(quad);
    else m_vfxOverlay.push_back(quad);
}

void PixelRenderer::submitGroundShadow(const Vec3& groundPos, float radiusX, float radiusZ, float alpha) {
    VfxQuadGPU q{};
    q.posSize[0] = groundPos.x;
    q.posSize[1] = groundPos.y + 0.025f;
    q.posSize[2] = groundPos.z;
    q.posSize[3] = 1.0f;
    q.color[0] = 1.0f; q.color[1] = 1.0f; q.color[2] = 1.0f; q.color[3] = alpha;
    q.uvRect[0] = 0.0f; q.uvRect[1] = 0.0f; q.uvRect[2] = 1.0f; q.uvRect[3] = 1.0f;
    q.sizeXY[0] = radiusX * 2.0f;
    q.sizeXY[1] = radiusZ * 2.0f;
    q.texIdx = m_shadowTex.srvIndex;
    q.flags = 8u; // groundFlatXZ
    m_vfxDepth.push_back(q);
}

void PixelRenderer::submitDebugLine(const Vec3& a, const Vec3& b, const Vec4& color) {
    m_debugLines.push_back({{a.x, a.y, a.z}, {color.x, color.y, color.z, color.w}});
    m_debugLines.push_back({{b.x, b.y, b.z}, {color.x, color.y, color.z, color.w}});
}

void PixelRenderer::submitDebugBox(const Vec3& c, const Vec3& h, const Vec4& col) {
    Vec3 p[8] = {
        {c.x - h.x, c.y - h.y, c.z - h.z}, {c.x + h.x, c.y - h.y, c.z - h.z},
        {c.x + h.x, c.y + h.y, c.z - h.z}, {c.x - h.x, c.y + h.y, c.z - h.z},
        {c.x - h.x, c.y - h.y, c.z + h.z}, {c.x + h.x, c.y - h.y, c.z + h.z},
        {c.x + h.x, c.y + h.y, c.z + h.z}, {c.x - h.x, c.y + h.y, c.z + h.z}
    };
    int edges[12][2] = {{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
    for (auto& e : edges) submitDebugLine(p[e[0]], p[e[1]], col);
}

void PixelRenderer::drawPixelRect(float pxX, float pxY, float w, float h, const Vec4& color) {
    VfxQuadGPU q{};
    q.posSize[0] = pxX; q.posSize[1] = pxY; q.posSize[2] = 0; q.posSize[3] = 1.0f;
    q.color[0] = color.x; q.color[1] = color.y; q.color[2] = color.z; q.color[3] = color.w;
    q.uvRect[0] = 0; q.uvRect[1] = 0; q.uvRect[2] = 1; q.uvRect[3] = 1;
    q.sizeXY[0] = w; q.sizeXY[1] = h;
    q.texIdx = INVALID_TEX_IDX;
    q.flags = 1u; // screenSpacePx
    m_vfxOverlay.push_back(q);
}

void PixelRenderer::drawPixelText(float pxX, float pxY, const std::string& text, const Vec4& color, float scale, bool dropShadow) {
    auto emitChar = [&](float x, float y, char ch, const Vec4& col) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        int idx = static_cast<int>(ch) - 32;
        if (idx <= 0 || idx >= 64) return;
        float u0 = ((idx % 16) * 8.0f) / 128.0f;
        float v0 = ((idx / 16) * 8.0f) / 32.0f;
        float u1 = u0 + 6.0f / 128.0f;
        float v1 = v0 + 7.0f / 32.0f;
        VfxQuadGPU q{};
        q.posSize[0] = x; q.posSize[1] = y; q.posSize[2] = 0; q.posSize[3] = 1.0f;
        q.color[0] = col.x; q.color[1] = col.y; q.color[2] = col.z; q.color[3] = col.w;
        q.uvRect[0] = u0; q.uvRect[1] = v0; q.uvRect[2] = u1; q.uvRect[3] = v1;
        q.sizeXY[0] = 6.0f * scale; q.sizeXY[1] = 7.0f * scale;
        q.texIdx = m_fontTex.srvIndex;
        q.flags = 1u;
        m_vfxOverlay.push_back(q);
    };

    float cx = pxX;
    for (char ch : text) {
        if (dropShadow) emitChar(cx + scale, pxY + scale, ch, {0.06f, 0.07f, 0.12f, color.w * 0.9f});
        emitChar(cx, pxY, ch, color);
        cx += 6.0f * scale;
    }
}

void PixelRenderer::renderAndPresent(bool vsync, const std::function<void()>& imguiBuildFn) {
    auto* cmd = m_ctx->beginFrame();
    m_ctx->bindGlobalDescriptors(cmd);

    // 1. Upload FrameCB, DrawInstances, Bones, VFX Quads to per-frame ring buffer
    auto frameAlloc = m_ctx->allocateUpload(sizeof(FrameCB), 256);
    std::memcpy(frameAlloc.cpuPtr, &m_frameCB, sizeof(FrameCB));
    cmd->SetGraphicsRootConstantBufferView(1, frameAlloc.gpuAddr);

    std::vector<DrawInstanceGPU> allInstances;
    allInstances.reserve(m_worldDraws.size() + m_charDraws.size() + 1);
    for (const auto& w : m_worldDraws) allInstances.push_back(w.instance);
    uint32_t charBaseIdx = static_cast<uint32_t>(allInstances.size());
    for (const auto& c : m_charDraws) allInstances.push_back(c.instance);
    if (allInstances.empty()) allInstances.push_back(DrawInstanceGPU{});

    auto drawAlloc = m_ctx->allocateUpload(allInstances.size() * sizeof(DrawInstanceGPU), 64);
    std::memcpy(drawAlloc.cpuPtr, allInstances.data(), allInstances.size() * sizeof(DrawInstanceGPU));
    cmd->SetGraphicsRootShaderResourceView(2, drawAlloc.gpuAddr);

    if (m_bonePool.empty()) m_bonePool.push_back(Mat4::identity());
    auto boneAlloc = m_ctx->allocateUpload(m_bonePool.size() * sizeof(Mat4), 64);
    std::memcpy(boneAlloc.cpuPtr, m_bonePool.data(), m_bonePool.size() * sizeof(Mat4));
    cmd->SetGraphicsRootShaderResourceView(4, boneAlloc.gpuAddr);

    std::vector<VfxQuadGPU> allVfx;
    allVfx.reserve(m_vfxDepth.size() + m_vfxOverlay.size() + 1);
    allVfx.insert(allVfx.end(), m_vfxDepth.begin(), m_vfxDepth.end());
    uint32_t overlayBaseIdx = static_cast<uint32_t>(allVfx.size());
    allVfx.insert(allVfx.end(), m_vfxOverlay.begin(), m_vfxOverlay.end());
    if (allVfx.empty()) allVfx.push_back(VfxQuadGPU{});

    auto vfxAlloc = m_ctx->allocateUpload(allVfx.size() * sizeof(VfxQuadGPU), 64);
    std::memcpy(vfxAlloc.cpuPtr, allVfx.data(), allVfx.size() * sizeof(VfxQuadGPU));
    cmd->SetGraphicsRootShaderResourceView(3, vfxAlloc.gpuAddr);

    // Logic resolution viewport & scissor
    D3D12_VIEWPORT vpLogic{0.0f, 0.0f, static_cast<float>(m_flags.logicWidth), static_cast<float>(m_flags.logicHeight), 0.0f, 1.0f};
    D3D12_RECT scLogic{0, 0, static_cast<LONG>(m_flags.logicWidth), static_cast<LONG>(m_flags.logicHeight)};
    cmd->RSSetViewports(1, &vpLogic);
    cmd->RSSetScissorRects(1, &scLogic);

    // Transition G-Buffer to write states
    m_ctx->transition(cmd, m_sceneColor,  D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_ctx->transition(cmd, m_sceneNormal, D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_ctx->transition(cmd, m_actorMask,   D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_ctx->transition(cmd, m_sceneDepth,  D3D12_RESOURCE_STATE_DEPTH_WRITE);

    auto rtvColor = m_ctx->rtvHandle(m_sceneColor.rtvIndex);
    auto rtvNorm  = m_ctx->rtvHandle(m_sceneNormal.rtvIndex);
    auto rtvMask  = m_ctx->rtvHandle(m_actorMask.rtvIndex);
    auto dsv      = m_ctx->dsvHandle(m_sceneDepth.dsvIndex);

    float clearZero[4] = {0, 0, 0, 0};
    float clearNorm[4] = {0.5f, 1.0f, 0.5f, 1.0f};
    cmd->ClearRenderTargetView(rtvColor, clearZero, 0, nullptr);
    cmd->ClearRenderTargetView(rtvNorm, clearNorm, 0, nullptr);
    cmd->ClearRenderTargetView(rtvMask, clearZero, 0, nullptr);
    cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

    // ---------------- PASS 1: Sky & Parallax Vista ----------------
    cmd->OMSetRenderTargets(1, &rtvColor, FALSE, nullptr);
    cmd->SetPipelineState(m_psoSky.Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    DrawRootConstants rcSky{};
    rcSky.aux0 = m_skyTexIdx;
    cmd->SetGraphicsRoot32BitConstants(0, 8, &rcSky, 0);
    cmd->DrawInstanced(3, 1, 0, 0);

    // ---------------- PASS 2 & 4: 3D Pixel World + 3D Skinned Pixelized Characters ----------------
    D3D12_CPU_DESCRIPTOR_HANDLE gbufRtvs[3] = {rtvColor, rtvNorm, rtvMask};
    cmd->OMSetRenderTargets(3, gbufRtvs, FALSE, &dsv);

    auto drawMeshCmd = [&](const WorldDrawCmd& item, uint32_t instIdx) {
        DrawRootConstants rc{};
        rc.instanceIndex = instIdx;
        cmd->SetGraphicsRoot32BitConstants(0, 8, &rc, 0);
        cmd->IASetVertexBuffers(0, 1, &item.mesh->vbView);
        cmd->IASetIndexBuffer(&item.mesh->ibView);
        if (item.submeshIndex != 0xFFFFFFFFu && item.submeshIndex < item.mesh->submeshes.size()) {
            const auto& sm = item.mesh->submeshes[item.submeshIndex];
            cmd->DrawIndexedInstanced(sm.indexCount, 1, sm.indexOffset, 0, 0);
        } else {
            for (const auto& sm : item.mesh->submeshes) {
                if (item.hideSubmeshMask & (1u << sm.bodyMaskBit)) continue;
                cmd->DrawIndexedInstanced(sm.indexCount, 1, sm.indexOffset, 0, 0);
            }
        }
    };

    cmd->SetPipelineState(m_psoWorld.Get());
    for (uint32_t i = 0; i < m_worldDraws.size(); ++i) {
        drawMeshCmd(m_worldDraws[i], i);
    }

    cmd->SetPipelineState(m_psoChar.Get());
    for (uint32_t i = 0; i < m_charDraws.size(); ++i) {
        drawMeshCmd(m_charDraws[i], charBaseIdx + i);
    }

    // ---------------- PASS 4.5: Occluded Hero Reverse-Depth Bayer 2x2 X-Ray Silhouette ----------------
    // Transition ActorMask to SRV so X-Ray shader discards pixels already belonging to the Hero!
    m_ctx->transition(cmd, m_actorMask, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    if (m_flags.xrayEnabled) {
        cmd->OMSetRenderTargets(1, &rtvColor, FALSE, &dsv);
        cmd->SetPipelineState(m_psoXRay.Get());
        for (uint32_t i = 0; i < m_charDraws.size(); ++i) {
            if (m_charDraws[i].drawXRayWhenOccluded) {
                DrawRootConstants rc{};
                rc.instanceIndex = charBaseIdx + i;
                rc.aux3 = m_actorMask.srvIndex;
                cmd->SetGraphicsRoot32BitConstants(0, 8, &rc, 0);
                cmd->IASetVertexBuffers(0, 1, &m_charDraws[i].mesh->vbView);
                cmd->IASetIndexBuffer(&m_charDraws[i].mesh->ibView);
                for (const auto& sm : m_charDraws[i].mesh->submeshes) {
                    if (m_charDraws[i].hideSubmeshMask & (1u << sm.bodyMaskBit)) continue;
                    cmd->DrawIndexedInstanced(sm.indexCount, 1, sm.indexOffset, 0, 0);
                }
            }
        }
    }

    // ---------------- PASS 4.6: Depth-Aware 1px Outline & Subtle Internal Crease ----------------
    m_ctx->transition(cmd, m_sceneColor,  D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_ctx->transition(cmd, m_sceneNormal, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_ctx->transition(cmd, m_sceneDepth,  D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_ctx->transition(cmd, m_postColor,   D3D12_RESOURCE_STATE_RENDER_TARGET);

    auto rtvPost = m_ctx->rtvHandle(m_postColor.rtvIndex);
    cmd->OMSetRenderTargets(1, &rtvPost, FALSE, nullptr);
    cmd->SetPipelineState(m_psoOutline.Get());
    DrawRootConstants rcOut{};
    rcOut.aux0 = m_sceneColor.srvIndex;
    rcOut.aux1 = m_sceneDepth.srvIndex;
    rcOut.aux2 = m_sceneNormal.srvIndex;
    rcOut.aux3 = m_actorMask.srvIndex;
    cmd->SetGraphicsRoot32BitConstants(0, 8, &rcOut, 0);
    cmd->DrawInstanced(3, 1, 0, 0);

    // ---------------- PASS 5: Pure 2D Stepped-Pixel VFX + Ground Shadows + Debug Wireframes + Pixel HUD ----------------
    // Transition depth back to DEPTH_WRITE so standard DSV binding is 100% D3D12-Debug-Layer clean
    m_ctx->transition(cmd, m_sceneDepth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    // 5a: Depth-tested world VFX & ground shadows
    if (!m_vfxDepth.empty()) {
        cmd->OMSetRenderTargets(1, &rtvPost, FALSE, &dsv);
        cmd->SetPipelineState(m_psoVfxDepth.Get());
        DrawRootConstants rcV{};
        rcV.instanceIndex = 0;
        cmd->SetGraphicsRoot32BitConstants(0, 8, &rcV, 0);
        cmd->DrawInstanced(6, static_cast<UINT>(m_vfxDepth.size()), 0, 0);
    }

    // 5b: Debug Wireframes (Hitbox/Hurtbox/Terrain)
    if (!m_debugLines.empty()) {
        auto lineAlloc = m_ctx->allocateUpload(m_debugLines.size() * sizeof(DebugLineVertex), 16);
        std::memcpy(lineAlloc.cpuPtr, m_debugLines.data(), m_debugLines.size() * sizeof(DebugLineVertex));
        D3D12_VERTEX_BUFFER_VIEW lvbv{lineAlloc.gpuAddr, static_cast<UINT>(lineAlloc.size), sizeof(DebugLineVertex)};
        cmd->OMSetRenderTargets(1, &rtvPost, FALSE, nullptr);
        cmd->SetPipelineState(m_psoDebugLine.Get());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
        cmd->IASetVertexBuffers(0, 1, &lvbv);
        cmd->DrawInstanced(static_cast<UINT>(m_debugLines.size()), 1, 0, 0);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    // 5c: Screen-space crisp pixel HUD
    if (m_flags.showPixelHud && !m_vfxOverlay.empty()) {
        cmd->OMSetRenderTargets(1, &rtvPost, FALSE, nullptr);
        cmd->SetPipelineState(m_psoVfxOverlay.Get());
        DrawRootConstants rcHud{};
        rcHud.instanceIndex = overlayBaseIdx;
        cmd->SetGraphicsRoot32BitConstants(0, 8, &rcHud, 0);
        cmd->DrawInstanced(6, static_cast<UINT>(m_vfxOverlay.size()), 0, 0);
    }

    // ---------------- PASS 6: Nearest-Neighbor Blit to Swapchain + Native-Res Dear ImGui ----------------
    m_ctx->transition(cmd, m_postColor, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_ctx->transitionResource(cmd, m_ctx->backbufferResource(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

    auto rtvSwap = m_ctx->backbufferRtv();
    float clearBg[4] = {0.04f, 0.05f, 0.08f, 1.0f};
    cmd->ClearRenderTargetView(rtvSwap, clearBg, 0, nullptr);
    cmd->OMSetRenderTargets(1, &rtvSwap, FALSE, nullptr);

    // Aspect-preserving 16:9 viewport on Swapchain
    float sw = static_cast<float>(m_ctx->swapchainWidth());
    float sh = static_cast<float>(m_ctx->swapchainHeight());
    float targetAspect = static_cast<float>(m_flags.logicWidth) / static_cast<float>(m_flags.logicHeight);
    float curAspect = sw / std::max(1.0f, sh);
    D3D12_VIEWPORT vpSwap{0, 0, sw, sh, 0.0f, 1.0f};
    if (curAspect > targetAspect + 0.001f) {
        float w = std::round(sh * targetAspect);
        vpSwap.TopLeftX = std::floor((sw - w) * 0.5f);
        vpSwap.Width = w;
    } else if (curAspect < targetAspect - 0.001f) {
        float h = std::round(sw / targetAspect);
        vpSwap.TopLeftY = std::floor((sh - h) * 0.5f);
        vpSwap.Height = h;
    }
    D3D12_RECT scSwap{0, 0, static_cast<LONG>(m_ctx->swapchainWidth()), static_cast<LONG>(m_ctx->swapchainHeight())};
    cmd->RSSetViewports(1, &vpSwap);
    cmd->RSSetScissorRects(1, &scSwap);

    cmd->SetPipelineState(m_psoBlit.Get());
    DrawRootConstants rcBlt{};
    rcBlt.aux0 = m_postColor.srvIndex;
    cmd->SetGraphicsRoot32BitConstants(0, 8, &rcBlt, 0);
    cmd->DrawInstanced(3, 1, 0, 0);

    // Native-resolution ImGui overlay
    if (m_ctx->imguiReady() && imguiBuildFn) {
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        imguiBuildFn();
        ImGui::Render();
        D3D12_VIEWPORT vpFull{0, 0, sw, sh, 0.0f, 1.0f};
        cmd->RSSetViewports(1, &vpFull);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmd);
    }

    m_ctx->transitionResource(cmd, m_ctx->backbufferResource(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    m_ctx->endFrameAndPresent(vsync);
}

bool PixelRenderer::capturePixelArtPNG(const std::string& path) {
    return m_ctx->captureTextureToPNG(m_postColor, path);
}

bool PixelRenderer::captureSwapchainPNG(const std::string& path) {
    return m_ctx->captureBackbufferToPNG(path);
}

} // namespace pa
