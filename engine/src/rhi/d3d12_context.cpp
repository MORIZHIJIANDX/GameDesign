#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>
#include <pa/rhi/d3d12_context.h>
#include <pa/core/log.h>
#include <dxcapi.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx12.h>
#include <functional>
#include <cstring>
#include <filesystem>

namespace pa {

void GpuBuffer::release() {
    if (alloc) { alloc->Release(); alloc = nullptr; }
    resource = nullptr;
    size = 0;
    gpuAddr = 0;
}

void GpuTexture::release() {
    if (alloc) { alloc->Release(); alloc = nullptr; }
    resource = nullptr;
    width = height = 0;
}

D3D12Context::~D3D12Context() {
    shutdown();
}

bool D3D12Context::init(HWND hwnd, uint32_t width, uint32_t height, bool enableDebugLayer) {
    m_swapW = std::max(64u, width);
    m_swapH = std::max(64u, height);

    if (enableDebugLayer) {
        ComPtr<ID3D12Debug> dbg;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg)))) {
            dbg->EnableDebugLayer();
            logInfo("D3D12 Debug Layer enabled.");
        }
    }

    UINT factoryFlags = enableDebugLayer ? DXGI_CREATE_FACTORY_DEBUG : 0;
    if (FAILED(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory)))) {
        logError("CreateDXGIFactory2 failed.");
        return false;
    }

    ComPtr<IDXGIAdapter1> chosenAdapter;
    for (UINT i = 0;
         m_factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&chosenAdapter)) != DXGI_ERROR_NOT_FOUND;
         ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        chosenAdapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            chosenAdapter.Reset();
            continue;
        }
        if (SUCCEEDED(D3D12CreateDevice(chosenAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&m_device)))) {
            char nameBuf[256]{};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nameBuf, sizeof(nameBuf), nullptr, nullptr);
            m_adapterName = nameBuf;
            logInfo(std::string("D3D12 Device created on GPU: ") + m_adapterName);
            break;
        }
        chosenAdapter.Reset();
    }

    if (!m_device) {
        logWarn("Hardware D3D12 adapter unavailable, falling back to WARP.");
        if (FAILED(m_factory->EnumWarpAdapter(IID_PPV_ARGS(&chosenAdapter))) ||
            FAILED(D3D12CreateDevice(chosenAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&m_device)))) {
            logError("Failed to create D3D12 device (even WARP).");
            return false;
        }
        m_adapterName = "Microsoft Basic Render Driver (WARP)";
    }

    D3D12MA::ALLOCATOR_DESC allocDesc{};
    allocDesc.pDevice = m_device.Get();
    allocDesc.pAdapter = chosenAdapter.Get();
    if (FAILED(D3D12MA::CreateAllocator(&allocDesc, &m_allocator))) {
        logError("D3D12MA::CreateAllocator failed.");
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC qDesc{};
    qDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(m_device->CreateCommandQueue(&qDesc, IID_PPV_ARGS(&m_queue)))) {
        logError("CreateCommandQueue failed.");
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.BufferCount = FRAMES_IN_FLIGHT;
    scDesc.Width = m_swapW;
    scDesc.Height = m_swapH;
    scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scDesc.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(m_factory->CreateSwapChainForHwnd(m_queue.Get(), hwnd, &scDesc, nullptr, nullptr, &sc1))) {
        logError("CreateSwapChainForHwnd failed.");
        return false;
    }
    m_factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    sc1.As(&m_swapchain);
    m_backbufferIdx = m_swapchain->GetCurrentBackBufferIndex();

    // Descriptor heaps
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.NumDescriptors = 32;
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    m_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&m_rtvHeap));
    m_rtvInc = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    D3D12_DESCRIPTOR_HEAP_DESC dsvDesc{};
    dsvDesc.NumDescriptors = 16;
    dsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    m_device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&m_dsvHeap));
    m_dsvInc = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.NumDescriptors = BINDLESS_HEAP_START + BINDLESS_HEAP_CAPACITY;
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    m_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&m_srvHeap));
    m_srvInc = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    if (!createSwapchainRtvs()) return false;

    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        if (FAILED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_frames[i].allocator)))) {
            return false;
        }
        D3D12_RESOURCE_DESC upDesc{};
        upDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        upDesc.Width = m_frames[i].uploadSize;
        upDesc.Height = 1;
        upDesc.DepthOrArraySize = 1;
        upDesc.MipLevels = 1;
        upDesc.SampleDesc.Count = 1;
        upDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        D3D12MA::ALLOCATION_DESC maDesc{};
        maDesc.HeapType = D3D12_HEAP_TYPE_UPLOAD;
        if (FAILED(m_allocator->CreateResource(&maDesc, &upDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            &m_frames[i].uploadAlloc, IID_PPV_ARGS(&m_frames[i].uploadBuffer)))) {
            return false;
        }
        D3D12_RANGE readRange{0, 0};
        m_frames[i].uploadBuffer->Map(0, &readRange, reinterpret_cast<void**>(&m_frames[i].uploadCpuPtr));
        m_frames[i].uploadGpuBase = m_frames[i].uploadBuffer->GetGPUVirtualAddress();
    }

    if (FAILED(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_frames[0].allocator.Get(), nullptr, IID_PPV_ARGS(&m_cmdList)))) {
        return false;
    }
    m_cmdList->Close();

    if (FAILED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_uploadAllocator))) ||
        FAILED(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_uploadAllocator.Get(), nullptr, IID_PPV_ARGS(&m_uploadCmdList)))) {
        return false;
    }
    m_uploadCmdList->Close();

    if (FAILED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)))) {
        return false;
    }
    m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    if (!createGlobalRootSignature()) return false;
    return true;
}

void D3D12Context::shutdown() {
    if (!m_device) return;
    waitForGPU();
    shutdownImGui();
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        if (m_frames[i].uploadBuffer) {
            m_frames[i].uploadBuffer->Unmap(0, nullptr);
            m_frames[i].uploadBuffer = nullptr;
        }
        if (m_frames[i].uploadAlloc) {
            m_frames[i].uploadAlloc->Release();
            m_frames[i].uploadAlloc = nullptr;
        }
        m_frames[i].allocator.Reset();
        m_backbuffers[i].Reset();
    }
    m_rootSig.Reset();
    m_uploadCmdList.Reset();
    m_uploadAllocator.Reset();
    m_cmdList.Reset();
    m_srvHeap.Reset();
    m_dsvHeap.Reset();
    m_rtvHeap.Reset();
    m_swapchain.Reset();
    m_queue.Reset();
    if (m_fenceEvent) { CloseHandle(m_fenceEvent); m_fenceEvent = nullptr; }
    m_fence.Reset();
    if (m_allocator) { m_allocator->Release(); m_allocator = nullptr; }
    m_device.Reset();
    m_factory.Reset();
}

bool D3D12Context::createSwapchainRtvs() {
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        if (FAILED(m_swapchain->GetBuffer(i, IID_PPV_ARGS(&m_backbuffers[i])))) return false;
        m_device->CreateRenderTargetView(m_backbuffers[i].Get(), nullptr, rtvHandle(i));
    }
    return true;
}

void D3D12Context::resizeSwapchain(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0 || (width == m_swapW && height == m_swapH)) return;
    waitForGPU();
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) m_backbuffers[i].Reset();
    m_swapW = width;
    m_swapH = height;
    if (SUCCEEDED(m_swapchain->ResizeBuffers(FRAMES_IN_FLIGHT, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0))) {
        createSwapchainRtvs();
        m_backbufferIdx = m_swapchain->GetCurrentBackBufferIndex();
    }
}

void D3D12Context::waitForGPU() {
    if (!m_queue || !m_fence) return;
    uint64_t val = ++m_fenceCounter;
    m_queue->Signal(m_fence.Get(), val);
    if (m_fence->GetCompletedValue() < val) {
        m_fence->SetEventOnCompletion(val, m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
}

bool D3D12Context::createGlobalRootSignature() {
    // 7 Root Params:
    // 0: 8 DWORD Root Constants (b0, space0)
    // 1: Root CBV FrameCB (b1, space0)
    // 2: Root SRV gDraws (t0, space0)
    // 3: Root SRV gVfx (t1, space0)
    // 4: Root SRV gBones (t2, space0)
    // 5: Bindless Texture2D<float4> gTex2D[] (t0, space1)
    // 6: Bindless Texture2D<uint>   gTexUInt[] (t0, space2)
    D3D12_DESCRIPTOR_RANGE1 rangeFloat{};
    rangeFloat.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeFloat.NumDescriptors = UINT_MAX;
    rangeFloat.BaseShaderRegister = 0;
    rangeFloat.RegisterSpace = 1;
    rangeFloat.Flags = D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE;
    rangeFloat.OffsetInDescriptorsFromTableStart = 0;

    D3D12_DESCRIPTOR_RANGE1 rangeUInt{};
    rangeUInt.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    rangeUInt.NumDescriptors = UINT_MAX;
    rangeUInt.BaseShaderRegister = 0;
    rangeUInt.RegisterSpace = 2;
    rangeUInt.Flags = D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE;
    rangeUInt.OffsetInDescriptorsFromTableStart = 0;

    D3D12_ROOT_PARAMETER1 params[7]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[0].Constants = {0, 0, sizeof(DrawRootConstants) / 4};
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[1].Descriptor = {1, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[2].Descriptor = {0, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[3].Descriptor = {1, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[4].Descriptor = {2, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[5].DescriptorTable = {1, &rangeFloat};
    params[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    params[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[6].DescriptorTable = {1, &rangeUInt};
    params[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samplers[3]{};
    // s0: PointClamp
    samplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    samplers[0].AddressU = samplers[0].AddressV = samplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    samplers[0].ShaderRegister = 0;
    samplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    // s1: PointWrap
    samplers[1].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    samplers[1].AddressU = samplers[1].AddressV = samplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    samplers[1].ShaderRegister = 1;
    samplers[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    // s2: LinearClamp
    samplers[2].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    samplers[2].AddressU = samplers[2].AddressV = samplers[2].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    samplers[2].ShaderRegister = 2;
    samplers[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_VERSIONED_ROOT_SIGNATURE_DESC rsDesc{};
    rsDesc.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    rsDesc.Desc_1_1.NumParameters = 7;
    rsDesc.Desc_1_1.pParameters = params;
    rsDesc.Desc_1_1.NumStaticSamplers = 3;
    rsDesc.Desc_1_1.pStaticSamplers = samplers;
    rsDesc.Desc_1_1.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> sigBlob, errBlob;
    if (FAILED(D3D12SerializeVersionedRootSignature(&rsDesc, &sigBlob, &errBlob))) {
        if (errBlob) logError(static_cast<const char*>(errBlob->GetBufferPointer()));
        return false;
    }
    if (FAILED(m_device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&m_rootSig)))) {
        logError("CreateRootSignature failed.");
        return false;
    }
    return true;
}

void D3D12Context::bindGlobalDescriptors(ID3D12GraphicsCommandList* cmd) {
    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootSignature(m_rootSig.Get());
    D3D12_GPU_DESCRIPTOR_HANDLE bindlessBase = srvGpuHandle(0);
    cmd->SetGraphicsRootDescriptorTable(5, bindlessBase);
    cmd->SetGraphicsRootDescriptorTable(6, bindlessBase);
}

ID3D12GraphicsCommandList* D3D12Context::beginFrame() {
    auto& f = m_frames[m_frameIdx];
    if (f.fenceValue != 0 && m_fence->GetCompletedValue() < f.fenceValue) {
        m_fence->SetEventOnCompletion(f.fenceValue, m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
    f.allocator->Reset();
    f.uploadOffset = 0;
    m_cmdList->Reset(f.allocator.Get(), nullptr);
    return m_cmdList.Get();
}

void D3D12Context::endFrameAndPresent(bool vsync) {
    m_cmdList->Close();
    ID3D12CommandList* lists[] = {m_cmdList.Get()};
    m_queue->ExecuteCommandLists(1, lists);
    m_swapchain->Present(vsync ? 1 : 0, 0);

    auto& f = m_frames[m_frameIdx];
    f.fenceValue = ++m_fenceCounter;
    m_queue->Signal(m_fence.Get(), f.fenceValue);

    m_frameIdx = (m_frameIdx + 1) % FRAMES_IN_FLIGHT;
    m_backbufferIdx = m_swapchain->GetCurrentBackBufferIndex();
}

UploadAllocation D3D12Context::allocateUpload(uint64_t size, uint64_t alignment) {
    auto& f = m_frames[m_frameIdx];
    uint64_t aligned = (f.uploadOffset + alignment - 1) & ~(alignment - 1);
    if (aligned + size > f.uploadSize) {
        logError("Frame ring upload buffer overflow!");
        return {};
    }
    f.uploadOffset = aligned + size;
    return {f.uploadCpuPtr + aligned, f.uploadGpuBase + aligned, size};
}

bool D3D12Context::executeOneShotUpload(const std::function<void(ID3D12GraphicsCommandList*)>& recordFn) {
    waitForGPU();
    m_uploadAllocator->Reset();
    m_uploadCmdList->Reset(m_uploadAllocator.Get(), nullptr);
    recordFn(m_uploadCmdList.Get());
    m_uploadCmdList->Close();
    ID3D12CommandList* lists[] = {m_uploadCmdList.Get()};
    m_queue->ExecuteCommandLists(1, lists);
    waitForGPU();
    return true;
}

GpuBuffer D3D12Context::createStaticBuffer(const void* data, uint64_t size, D3D12_RESOURCE_STATES finalState) {
    GpuBuffer out{};
    if (size == 0) return out;
    out.size = size;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12MA::ALLOCATION_DESC maDef{};
    maDef.HeapType = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_allocator->CreateResource(&maDef, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, &out.alloc, IID_PPV_ARGS(&out.resource)))) {
        return {};
    }
    out.gpuAddr = out.resource->GetGPUVirtualAddress();

    D3D12MA::Allocation* stageAlloc = nullptr;
    ID3D12Resource* stageRes = nullptr;
    D3D12MA::ALLOCATION_DESC maUp{};
    maUp.HeapType = D3D12_HEAP_TYPE_UPLOAD;
    if (FAILED(m_allocator->CreateResource(&maUp, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, &stageAlloc, IID_PPV_ARGS(&stageRes)))) {
        out.release();
        return {};
    }

    void* mapped = nullptr;
    stageRes->Map(0, nullptr, &mapped);
    std::memcpy(mapped, data, size);
    stageRes->Unmap(0, nullptr);

    executeOneShotUpload([&](ID3D12GraphicsCommandList* cmd) {
        cmd->CopyBufferRegion(out.resource, 0, stageRes, 0, size);
        transitionResource(cmd, out.resource, D3D12_RESOURCE_STATE_COPY_DEST, finalState);
    });
    stageAlloc->Release();
    return out;
}

GpuTexture D3D12Context::createTexture2DFromRGBA(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t reuseSrvIndex) {
    GpuTexture tex{};
    tex.width = w;
    tex.height = h;
    tex.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    tex.srvIndex = (reuseSrvIndex != INVALID_TEX_IDX) ? reuseSrvIndex : allocBindlessSrvIndex();

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = w;
    desc.Height = h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = tex.format;
    desc.SampleDesc.Count = 1;

    D3D12MA::ALLOCATION_DESC maDef{};
    maDef.HeapType = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_allocator->CreateResource(&maDef, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, &tex.alloc, IID_PPV_ARGS(&tex.resource)))) {
        return {};
    }

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT numRows = 0;
    UINT64 rowSizeBytes = 0, totalBytes = 0;
    m_device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &numRows, &rowSizeBytes, &totalBytes);

    D3D12_RESOURCE_DESC stageDesc{};
    stageDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    stageDesc.Width = totalBytes;
    stageDesc.Height = 1;
    stageDesc.DepthOrArraySize = 1;
    stageDesc.MipLevels = 1;
    stageDesc.SampleDesc.Count = 1;
    stageDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12MA::Allocation* stageAlloc = nullptr;
    ID3D12Resource* stageRes = nullptr;
    D3D12MA::ALLOCATION_DESC maUp{};
    maUp.HeapType = D3D12_HEAP_TYPE_UPLOAD;
    m_allocator->CreateResource(&maUp, &stageDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, &stageAlloc, IID_PPV_ARGS(&stageRes));

    uint8_t* mapped = nullptr;
    stageRes->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
    for (uint32_t y = 0; y < h; ++y) {
        std::memcpy(mapped + footprint.Offset + y * footprint.Footprint.RowPitch, rgba + y * w * 4, w * 4);
    }
    stageRes->Unmap(0, nullptr);

    executeOneShotUpload([&](ID3D12GraphicsCommandList* cmd) {
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = tex.resource;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = stageRes;
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = footprint;
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        transitionResource(cmd, tex.resource, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    });
    stageAlloc->Release();

    tex.currentState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = tex.format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(tex.resource, &srv, srvCpuHandle(tex.srvIndex));
    return tex;
}

GpuTexture D3D12Context::loadTextureFromPNG(const std::string& path, uint32_t reuseSrvIndex) {
    int w = 0, h = 0, c = 0;
    stbi_uc* data = stbi_load(path.c_str(), &w, &h, &c, 4);
    if (!data) {
        logWarn("Failed to load texture: " + path);
        return {};
    }
    GpuTexture tex = createTexture2DFromRGBA(data, static_cast<uint32_t>(w), static_cast<uint32_t>(h), reuseSrvIndex);
    tex.sourcePath = path;
    stbi_image_free(data);
    return tex;
}

GpuTexture D3D12Context::createRenderTarget(uint32_t w, uint32_t h, DXGI_FORMAT fmt, uint32_t reuseSrvIndex, uint32_t reuseRtvIndex, bool /*isUIntSrv*/) {
    GpuTexture tex{};
    tex.width = w;
    tex.height = h;
    tex.format = fmt;
    tex.srvIndex = (reuseSrvIndex != INVALID_TEX_IDX) ? reuseSrvIndex : allocBindlessSrvIndex();
    tex.rtvIndex = (reuseRtvIndex != 0xFFFFFFFFu) ? reuseRtvIndex : allocRtvIndex();
    tex.currentState = D3D12_RESOURCE_STATE_RENDER_TARGET;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = w;
    desc.Height = h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = fmt;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    D3D12_CLEAR_VALUE clearVal{};
    clearVal.Format = fmt;

    D3D12MA::ALLOCATION_DESC maDef{};
    maDef.HeapType = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_allocator->CreateResource(&maDef, &desc, D3D12_RESOURCE_STATE_RENDER_TARGET, &clearVal, &tex.alloc, IID_PPV_ARGS(&tex.resource)))) {
        return {};
    }

    m_device->CreateRenderTargetView(tex.resource, nullptr, rtvHandle(tex.rtvIndex));

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = fmt;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(tex.resource, &srv, srvCpuHandle(tex.srvIndex));
    return tex;
}

GpuTexture D3D12Context::createDepthTarget(uint32_t w, uint32_t h, uint32_t reuseSrvIndex, uint32_t reuseDsvIndex) {
    GpuTexture tex{};
    tex.width = w;
    tex.height = h;
    tex.format = DXGI_FORMAT_D32_FLOAT;
    tex.srvIndex = (reuseSrvIndex != INVALID_TEX_IDX) ? reuseSrvIndex : allocBindlessSrvIndex();
    tex.dsvIndex = (reuseDsvIndex != 0xFFFFFFFFu) ? reuseDsvIndex : allocDsvIndex();
    tex.currentState = D3D12_RESOURCE_STATE_DEPTH_WRITE;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = w;
    desc.Height = h;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R32_TYPELESS;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE clearVal{};
    clearVal.Format = DXGI_FORMAT_D32_FLOAT;
    clearVal.DepthStencil.Depth = 1.0f;

    D3D12MA::ALLOCATION_DESC maDef{};
    maDef.HeapType = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_allocator->CreateResource(&maDef, &desc, D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearVal, &tex.alloc, IID_PPV_ARGS(&tex.resource)))) {
        return {};
    }

    D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    m_device->CreateDepthStencilView(tex.resource, &dsv, dsvHandle(tex.dsvIndex));

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(tex.resource, &srv, srvCpuHandle(tex.srvIndex));
    return tex;
}

void D3D12Context::transition(ID3D12GraphicsCommandList* cmd, GpuTexture& tex, D3D12_RESOURCE_STATES targetState) {
    if (!tex.resource || tex.currentState == targetState) return;
    transitionResource(cmd, tex.resource, tex.currentState, targetState);
    tex.currentState = targetState;
}

void D3D12Context::transitionResource(ID3D12GraphicsCommandList* cmd, ID3D12Resource* res, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    if (!res || before == after) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = res;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    cmd->ResourceBarrier(1, &b);
}

CompiledShader D3D12Context::compileShader(const std::string& hlslPath, const std::string& entryPoint, const std::string& targetProfile, const std::string& includeDir, std::string* outErrors) {
    CompiledShader result{};
    ComPtr<IDxcUtils> utils;
    ComPtr<IDxcCompiler3> compiler;
    if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) ||
        FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)))) {
        if (outErrors) *outErrors = "DxcCreateInstance failed (check dxcompiler.dll).";
        return result;
    }

    ComPtr<IDxcIncludeHandler> incHandler;
    utils->CreateDefaultIncludeHandler(&incHandler);

    std::wstring wPath(hlslPath.begin(), hlslPath.end());
    std::wstring wEntry(entryPoint.begin(), entryPoint.end());
    std::wstring wTarget(targetProfile.begin(), targetProfile.end());
    std::wstring wInc(includeDir.begin(), includeDir.end());

    ComPtr<IDxcBlobEncoding> srcBlob;
    if (FAILED(utils->LoadFile(wPath.c_str(), nullptr, &srcBlob))) {
        if (outErrors) *outErrors = "Failed to load HLSL file: " + hlslPath;
        return result;
    }

    DxcBuffer srcBuf{};
    srcBuf.Ptr = srcBlob->GetBufferPointer();
    srcBuf.Size = srcBlob->GetBufferSize();
    srcBuf.Encoding = DXC_CP_UTF8;

    std::vector<LPCWSTR> args = {
        wPath.c_str(),
        L"-E", wEntry.c_str(),
        L"-T", wTarget.c_str(),
        L"-I", wInc.c_str(),
        L"-O3"
    };

    ComPtr<IDxcResult> res;
    if (FAILED(compiler->Compile(&srcBuf, args.data(), static_cast<UINT32>(args.size()), incHandler.Get(), IID_PPV_ARGS(&res)))) {
        if (outErrors) *outErrors = "DXC Compile call failed for " + hlslPath;
        return result;
    }

    ComPtr<IDxcBlobUtf8> errors;
    res->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
    if (errors && errors->GetStringLength() > 0 && outErrors) {
        *outErrors = errors->GetStringPointer();
    }

    HRESULT hrStatus = E_FAIL;
    res->GetStatus(&hrStatus);
    if (FAILED(hrStatus)) {
        logError("Shader compile failed (" + hlslPath + " " + entryPoint + "): " + (outErrors ? *outErrors : ""));
        return result;
    }

    ComPtr<IDxcBlob> obj;
    res->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&obj), nullptr);
    if (obj && obj->GetBufferSize() > 0) {
        result.bytecode.resize(obj->GetBufferSize());
        std::memcpy(result.bytecode.data(), obj->GetBufferPointer(), obj->GetBufferSize());
    }
    return result;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12Context::rtvHandle(uint32_t idx) const {
    auto h = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(idx) * m_rtvInc;
    return h;
}
D3D12_CPU_DESCRIPTOR_HANDLE D3D12Context::dsvHandle(uint32_t idx) const {
    auto h = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(idx) * m_dsvInc;
    return h;
}
D3D12_CPU_DESCRIPTOR_HANDLE D3D12Context::srvCpuHandle(uint32_t bindlessIdx) const {
    auto h = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(BINDLESS_HEAP_START + bindlessIdx) * m_srvInc;
    return h;
}
D3D12_GPU_DESCRIPTOR_HANDLE D3D12Context::srvGpuHandle(uint32_t bindlessIdx) const {
    auto h = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<UINT64>(BINDLESS_HEAP_START + bindlessIdx) * m_srvInc;
    return h;
}
uint32_t D3D12Context::allocBindlessSrvIndex() { return m_nextBindlessSrv++; }
uint32_t D3D12Context::allocRtvIndex() { return m_nextRtv++; }
uint32_t D3D12Context::allocDsvIndex() { return m_nextDsv++; }

bool D3D12Context::captureTextureToPNG(GpuTexture& tex, const std::string& pngPath) {
    if (!tex.resource) return false;
    std::filesystem::path outP(pngPath);
    if (outP.has_parent_path()) {
        std::filesystem::create_directories(outP.parent_path());
    }

    D3D12_RESOURCE_DESC desc = tex.resource->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT numRows = 0;
    UINT64 rowBytes = 0, totalBytes = 0;
    m_device->GetCopyableFootprints(&desc, 0, 1, 0, &fp, &numRows, &rowBytes, &totalBytes);

    D3D12_RESOURCE_DESC rbDesc{};
    rbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rbDesc.Width = totalBytes;
    rbDesc.Height = 1;
    rbDesc.DepthOrArraySize = 1;
    rbDesc.MipLevels = 1;
    rbDesc.SampleDesc.Count = 1;
    rbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12MA::Allocation* rbAlloc = nullptr;
    ID3D12Resource* rbRes = nullptr;
    D3D12MA::ALLOCATION_DESC maRB{};
    maRB.HeapType = D3D12_HEAP_TYPE_READBACK;
    if (FAILED(m_allocator->CreateResource(&maRB, &rbDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, &rbAlloc, IID_PPV_ARGS(&rbRes)))) {
        return false;
    }

    D3D12_RESOURCE_STATES prevState = tex.currentState;
    executeOneShotUpload([&](ID3D12GraphicsCommandList* cmd) {
        transitionResource(cmd, tex.resource, prevState, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = tex.resource;
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = rbRes;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint = fp;
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        transitionResource(cmd, tex.resource, D3D12_RESOURCE_STATE_COPY_SOURCE, prevState);
    });

    uint8_t* mapped = nullptr;
    rbRes->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
    std::vector<uint8_t> tight(tex.width * tex.height * 4);
    for (uint32_t y = 0; y < tex.height; ++y) {
        std::memcpy(tight.data() + y * tex.width * 4, mapped + fp.Offset + y * fp.Footprint.RowPitch, tex.width * 4);
        // Ensure opaque alpha for PNG viewing
        for (uint32_t x = 0; x < tex.width; ++x) tight[(y * tex.width + x) * 4 + 3] = 255;
    }
    rbRes->Unmap(0, nullptr);
    rbAlloc->Release();

    int ok = stbi_write_png(pngPath.c_str(), static_cast<int>(tex.width), static_cast<int>(tex.height), 4, tight.data(), static_cast<int>(tex.width * 4));
    if (ok) logInfo("Saved GPU screenshot: " + pngPath);
    return ok != 0;
}

bool D3D12Context::captureBackbufferToPNG(const std::string& pngPath) {
    // Capture the most recently presented backbuffer
    uint32_t idx = (m_backbufferIdx + FRAMES_IN_FLIGHT - 1) % FRAMES_IN_FLIGHT;
    GpuTexture proxy{};
    proxy.resource = m_backbuffers[idx].Get();
    proxy.width = m_swapW;
    proxy.height = m_swapH;
    proxy.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    proxy.currentState = D3D12_RESOURCE_STATE_PRESENT;
    return captureTextureToPNG(proxy, pngPath);
}

bool D3D12Context::initImGui(HWND hwnd) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 5.0f;
    s.FrameRounding = 3.0f;

    if (!ImGui_ImplWin32_Init(hwnd)) return false;
    D3D12_CPU_DESCRIPTOR_HANDLE fontCpu = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE fontGpu = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    if (!ImGui_ImplDX12_Init(m_device.Get(), FRAMES_IN_FLIGHT, DXGI_FORMAT_R8G8B8A8_UNORM, m_srvHeap.Get(), fontCpu, fontGpu)) {
        return false;
    }
    m_imguiReady = true;
    return true;
}

void D3D12Context::shutdownImGui() {
    if (!m_imguiReady) return;
    ImGui_ImplDX12_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    m_imguiReady = false;
}

} // namespace pa
