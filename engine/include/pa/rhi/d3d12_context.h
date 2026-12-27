#pragma once
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <D3D12MemAlloc.h>
#include <pa/rhi/gpu_types.h>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>

namespace pa {

using Microsoft::WRL::ComPtr;

constexpr uint32_t FRAMES_IN_FLIGHT = 2;
constexpr uint32_t BINDLESS_HEAP_START = 64;
constexpr uint32_t BINDLESS_HEAP_CAPACITY = 2048;

struct GpuBuffer {
    D3D12MA::Allocation* alloc = nullptr;
    ID3D12Resource* resource = nullptr;
    uint64_t size = 0;
    D3D12_GPU_VIRTUAL_ADDRESS gpuAddr = 0;
    void release();
};

struct GpuTexture {
    D3D12MA::Allocation* alloc = nullptr;
    ID3D12Resource* resource = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    uint32_t srvIndex = INVALID_TEX_IDX; // relative to BINDLESS_HEAP_START
    uint32_t rtvIndex = 0xFFFFFFFFu;
    uint32_t dsvIndex = 0xFFFFFFFFu;
    D3D12_RESOURCE_STATES currentState = D3D12_RESOURCE_STATE_COMMON;
    std::string sourcePath;
    void release();
};

struct UploadAllocation {
    void* cpuPtr = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS gpuAddr = 0;
    uint64_t size = 0;
};

struct CompiledShader {
    std::vector<uint8_t> bytecode;
    bool valid() const { return !bytecode.empty(); }
};

class D3D12Context {
public:
    ~D3D12Context();

    bool init(HWND hwnd, uint32_t width, uint32_t height, bool enableDebugLayer = false);
    void shutdown();

    void resizeSwapchain(uint32_t width, uint32_t height);
    void waitForGPU();

    // Per-frame command lifecycle
    ID3D12GraphicsCommandList* beginFrame();
    void endFrameAndPresent(bool vsync = true);

    // Ring upload buffer allocation for current frame (auto-aligned)
    UploadAllocation allocateUpload(uint64_t size, uint64_t alignment = 256);

    // Static GPU resource builders (blocking one-shot upload for clean init/hot-reload)
    GpuBuffer createStaticBuffer(const void* data, uint64_t size, D3D12_RESOURCE_STATES finalState);
    GpuTexture createTexture2DFromRGBA(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t reuseSrvIndex = INVALID_TEX_IDX);
    GpuTexture loadTextureFromPNG(const std::string& path, uint32_t reuseSrvIndex = INVALID_TEX_IDX);

    // Render targets & depth targets
    GpuTexture createRenderTarget(uint32_t w, uint32_t h, DXGI_FORMAT fmt, uint32_t reuseSrvIndex = INVALID_TEX_IDX, uint32_t reuseRtvIndex = 0xFFFFFFFFu, bool isUIntSrv = false);
    GpuTexture createDepthTarget(uint32_t w, uint32_t h, uint32_t reuseSrvIndex = INVALID_TEX_IDX, uint32_t reuseDsvIndex = 0xFFFFFFFFu);

    void transition(ID3D12GraphicsCommandList* cmd, GpuTexture& tex, D3D12_RESOURCE_STATES targetState);
    void transitionResource(ID3D12GraphicsCommandList* cmd, ID3D12Resource* res, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

    // Shader compilation via Windows SDK DXC (SM 6.0)
    CompiledShader compileShader(const std::string& hlslPath, const std::string& entryPoint, const std::string& targetProfile, const std::string& includeDir, std::string* outErrors = nullptr);

    // Global shared Root Signature
    ID3D12RootSignature* globalRootSig() const { return m_rootSig.Get(); }
    void bindGlobalDescriptors(ID3D12GraphicsCommandList* cmd);

    // Descriptor handle helpers
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle(uint32_t idx) const;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle(uint32_t idx) const;
    D3D12_CPU_DESCRIPTOR_HANDLE srvCpuHandle(uint32_t bindlessIdx) const;
    D3D12_GPU_DESCRIPTOR_HANDLE srvGpuHandle(uint32_t bindlessIdx) const;
    uint32_t allocBindlessSrvIndex();
    uint32_t allocRtvIndex();
    uint32_t allocDsvIndex();

    // GPU Screenshot Readback to PNG (reads back an R8G8B8A8_UNORM texture cleanly on GPU)
    bool captureTextureToPNG(GpuTexture& tex, const std::string& pngPath);
    bool captureBackbufferToPNG(const std::string& pngPath);

    // Accessors
    ID3D12Device* device() const { return m_device.Get(); }
    ID3D12CommandQueue* queue() const { return m_queue.Get(); }
    ID3D12DescriptorHeap* srvHeap() const { return m_srvHeap.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE backbufferRtv() const { return rtvHandle(m_backbufferIdx); }
    ID3D12Resource* backbufferResource() const { return m_backbuffers[m_backbufferIdx].Get(); }
    uint32_t swapchainWidth() const { return m_swapW; }
    uint32_t swapchainHeight() const { return m_swapH; }
    uint32_t frameIndex() const { return m_frameIdx; }
    const std::string& adapterName() const { return m_adapterName; }

    // ImGui helpers
    bool initImGui(HWND hwnd);
    void shutdownImGui();
    bool imguiReady() const { return m_imguiReady; }

private:
    bool createSwapchainRtvs();
    bool createGlobalRootSignature();
    bool executeOneShotUpload(const std::function<void(ID3D12GraphicsCommandList*)>& recordFn);

    struct FrameData {
        ComPtr<ID3D12CommandAllocator> allocator;
        D3D12MA::Allocation* uploadAlloc = nullptr;
        ID3D12Resource* uploadBuffer = nullptr;
        uint8_t* uploadCpuPtr = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS uploadGpuBase = 0;
        uint64_t uploadSize = 16 * 1024 * 1024;
        uint64_t uploadOffset = 0;
        uint64_t fenceValue = 0;
    };

    ComPtr<IDXGIFactory6> m_factory;
    ComPtr<ID3D12Device> m_device;
    D3D12MA::Allocator* m_allocator = nullptr;
    ComPtr<ID3D12CommandQueue> m_queue;
    ComPtr<IDXGISwapChain3> m_swapchain;
    ComPtr<ID3D12Resource> m_backbuffers[FRAMES_IN_FLIGHT];
    ComPtr<ID3D12GraphicsCommandList> m_cmdList;

    ComPtr<ID3D12CommandAllocator> m_uploadAllocator;
    ComPtr<ID3D12GraphicsCommandList> m_uploadCmdList;

    ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
    ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
    ComPtr<ID3D12DescriptorHeap> m_srvHeap;
    uint32_t m_rtvInc = 0;
    uint32_t m_dsvInc = 0;
    uint32_t m_srvInc = 0;
    uint32_t m_nextRtv = FRAMES_IN_FLIGHT;
    uint32_t m_nextDsv = 0;
    uint32_t m_nextBindlessSrv = 0;

    ComPtr<ID3D12RootSignature> m_rootSig;
    ComPtr<ID3D12Fence> m_fence;
    HANDLE m_fenceEvent = nullptr;
    uint64_t m_fenceCounter = 0;

    FrameData m_frames[FRAMES_IN_FLIGHT]{};
    uint32_t m_frameIdx = 0;
    uint32_t m_backbufferIdx = 0;
    uint32_t m_swapW = 1280;
    uint32_t m_swapH = 720;
    std::string m_adapterName;
    bool m_imguiReady = false;
};

} // namespace pa
