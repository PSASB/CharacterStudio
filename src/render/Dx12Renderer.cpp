#include "Dx12Renderer.h"
#include "Shaders.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace cs {

static constexpr uint32_t kSrvHeapTotal = 512;
static constexpr uint32_t kMaxMatDraws = 64;

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
struct alignas(256) BackdropCBData12 {
    float keyColor[4];
    float rimColor[4];
    float params[4];
    float postFx[4];
};

struct alignas(256) FrameCBData12 {
    Mat4 viewProj;
    float camPos[4];
    float lightDir[3][4];
    float lightCol[3][4];
    float matOverrides[4];
    float shading[4];
    float postFx[4];
    float texFlags[4];
    float alphaCutout[4];
};

struct alignas(256) LineCBData12 {
    Mat4 viewProj;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

struct GpuVertex12 {
    float px, py, pz;
    float nx, ny, nz;
    float cr, cg, cb;
    float u, v;
    float rough, metal, matId, weight;
};

static bool CompileShader12(const char* src, const char* entry, const char* profile, ID3DBlob** outBlob) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
    Microsoft::WRL::ComPtr<ID3DBlob> err;
    const HRESULT hr = D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, entry, profile, flags, 0, outBlob, &err);
    if (FAILED(hr)) {
        if (err) OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
        return false;
    }
    return true;
}

static std::string WideToUtf8_12(const wchar_t* ws) {
    if (!ws || !*ws) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), n, nullptr, nullptr);
    return out;
}

static D3D12_RESOURCE_BARRIER MakeTransition(ID3D12Resource* res, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    return b;
}

static bool CreateUploadBuffer(ID3D12Device* dev, size_t bytes, Microsoft::WRL::ComPtr<ID3D12Resource>& outBuf, void** outMap) {
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = bytes;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(outBuf.ReleaseAndGetAddressOf())))) {
        return false;
    }
    D3D12_RANGE readRange{0, 0};
    return SUCCEEDED(outBuf->Map(0, &readRange, outMap));
}

bool Dx12Renderer::Init(HWND hwnd, uint32_t width, uint32_t height) {
    m_width = width > 0 ? width : 1440;
    m_height = height > 0 ? height : 810;

    if (!CreateDeviceAndQueue()) return false;
    if (!CreateSwapChainAndViews(hwnd)) return false;
    m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (FAILED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_fence.GetAddressOf())))) return false;

    if (!CreateDefaultTextures()) return false;
    if (!CreateRootSignatureAndPsos()) return false;
    if (!CreateUploadBuffers()) return false;
    return true;
}

D3D12_CPU_DESCRIPTOR_HANDLE Dx12Renderer::GetCpuSrv(uint32_t idx) const {
    return {m_srvHeap->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(idx) * m_srvInc};
}

D3D12_GPU_DESCRIPTOR_HANDLE Dx12Renderer::GetGpuSrv(uint32_t idx) const {
    return {m_srvHeap->GetGPUDescriptorHandleForHeapStart().ptr + static_cast<UINT64>(idx) * m_srvInc};
}

uint32_t Dx12Renderer::AllocSrvBlock4() {
    if (m_matSrvCursor + 4 > kSrvHeapTotal) {
        return 0; // Fallback to default textures
    }
    const uint32_t base = m_matSrvCursor;
    m_matSrvCursor += 4;
    return base;
}

bool Dx12Renderer::CreateDeviceAndQueue() {
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(m_factory.GetAddressOf())))) return false;

    ComPtr<IDXGIAdapter1> bestAdapter;
    SIZE_T bestVram = 0;
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> ad;
        if (m_factory->EnumAdapters1(i, ad.GetAddressOf()) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 desc{};
        ad->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        if (SUCCEEDED(D3D12CreateDevice(ad.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr))) {
            if (desc.DedicatedVideoMemory > bestVram) {
                bestVram = desc.DedicatedVideoMemory;
                bestAdapter = ad;
                m_adapterName = WideToUtf8_12(desc.Description);
            }
        }
    }

    if (FAILED(D3D12CreateDevice(bestAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(m_device.GetAddressOf())))) {
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(m_cmdQueue.GetAddressOf())))) return false;

    for (uint32_t i = 0; i < kFrameCount; ++i) {
        if (FAILED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(m_frames[i].allocator.GetAddressOf())))) {
            return false;
        }
    }
    if (FAILED(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_frames[0].allocator.Get(), nullptr, IID_PPV_ARGS(m_cmdList.GetAddressOf())))) {
        return false;
    }
    m_cmdList->Close();
    return true;
}

bool Dx12Renderer::CreateSwapChainAndViews(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.BufferCount = kFrameCount;
    sd.Width = m_width;
    sd.Height = m_height;
    sd.Format = RtvFormat();
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(m_factory->CreateSwapChainForHwnd(m_cmdQueue.Get(), hwnd, &sd, nullptr, nullptr, sc1.GetAddressOf()))) {
        return false;
    }
    sc1.As(&m_swapChain);
    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.NumDescriptors = kFrameCount;
    if (FAILED(m_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(m_rtvHeap.GetAddressOf())))) return false;
    m_rtvInc = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    D3D12_DESCRIPTOR_HEAP_DESC dsvDesc{};
    dsvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    dsvDesc.NumDescriptors = 1;
    if (FAILED(m_device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(m_dsvHeap.GetAddressOf())))) return false;

    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.NumDescriptors = kSrvHeapTotal;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(m_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(m_srvHeap.GetAddressOf())))) return false;
    m_srvInc = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    // Reserve 0..3 for default fallback textures, 4..15 for ImGui, 16..511 for material textures
    m_srvFreeList.clear();
    for (int i = 15; i >= 4; --i) {
        m_srvFreeList.push_back(static_cast<uint32_t>(i));
    }
    m_matSrvCursor = 16;

    CreateRenderTargets();
    return true;
}

void Dx12Renderer::AllocSrvDescriptor(D3D12_CPU_DESCRIPTOR_HANDLE* outCpu, D3D12_GPU_DESCRIPTOR_HANDLE* outGpu) {
    const uint32_t idx = m_srvFreeList.back();
    m_srvFreeList.pop_back();
    *outCpu = GetCpuSrv(idx);
    *outGpu = GetGpuSrv(idx);
}

void Dx12Renderer::FreeSrvDescriptor(D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE /*gpu*/) {
    const SIZE_T start = m_srvHeap->GetCPUDescriptorHandleForHeapStart().ptr;
    const uint32_t idx = static_cast<uint32_t>((cpu.ptr - start) / m_srvInc);
    m_srvFreeList.push_back(idx);
}

bool Dx12Renderer::CreateRgba8Texture(const uint8_t* rgba, int w, int h,
                                      ComPtr<ID3D12Resource>& outTex,
                                      D3D12_CPU_DESCRIPTOR_HANDLE dstSrv) {
    if (!rgba || w <= 0 || h <= 0) return false;

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = static_cast<UINT64>(w);
    td.Height = static_cast<UINT>(h);
    td.DepthOrArraySize = 1;
    td.MipLevels = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    if (FAILED(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td,
                                                 D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                 IID_PPV_ARGS(outTex.ReleaseAndGetAddressOf())))) {
        return false;
    }

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT numRows = 0;
    UINT64 rowSize = 0, totalBytes = 0;
    m_device->GetCopyableFootprints(&td, 0, 1, 0, &fp, &numRows, &rowSize, &totalBytes);

    ComPtr<ID3D12Resource> upload;
    void* mapped = nullptr;
    if (!CreateUploadBuffer(m_device.Get(), totalBytes, upload, &mapped)) return false;

    for (int y = 0; y < h; ++y) {
        std::memcpy(static_cast<uint8_t*>(mapped) + y * fp.Footprint.RowPitch,
                    rgba + static_cast<size_t>(y) * static_cast<size_t>(w) * 4,
                    static_cast<size_t>(w) * 4);
    }
    upload->Unmap(0, nullptr);

    WaitForGpu();
    m_frames[m_frameIndex].allocator->Reset();
    m_cmdList->Reset(m_frames[m_frameIndex].allocator.Get(), nullptr);

    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = outTex.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = upload.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = fp;
    m_cmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

    const auto barrier = MakeTransition(outTex.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_cmdList->ResourceBarrier(1, &barrier);
    m_cmdList->Close();
    ID3D12CommandList* lists[] = {m_cmdList.Get()};
    m_cmdQueue->ExecuteCommandLists(1, lists);
    WaitForGpu();

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(outTex.Get(), &srv, dstSrv);
    return true;
}

bool Dx12Renderer::CreateDefaultTextures() {
    const uint8_t white[4]  = {255, 255, 255, 255};
    const uint8_t flatN[4]  = {128, 128, 255, 255};
    const uint8_t rough[4]  = {128, 128, 128, 255};
    const uint8_t metal[4]  = {0,   0,   0,   255};
    if (!CreateRgba8Texture(white, 1, 1, m_defaultTex[0], GetCpuSrv(0))) return false;
    if (!CreateRgba8Texture(flatN, 1, 1, m_defaultTex[1], GetCpuSrv(1))) return false;
    if (!CreateRgba8Texture(rough, 1, 1, m_defaultTex[2], GetCpuSrv(2))) return false;
    if (!CreateRgba8Texture(metal, 1, 1, m_defaultTex[3], GetCpuSrv(3))) return false;
    return true;
}

void Dx12Renderer::ClearCustomMaterials() {
    WaitForGpu();
    m_customTextures.clear();
    m_matSrvCursor = 16;
}

bool Dx12Renderer::UploadMaterialTextures(const std::string& albedoPath,
                                          const std::string& normalPath,
                                          const std::string& roughnessPath,
                                          const std::string& metallicPath,
                                          const std::vector<uint8_t>& albedoBytes,
                                          const std::vector<uint8_t>& normalBytes,
                                          const std::vector<uint8_t>& roughnessBytes,
                                          const std::vector<uint8_t>& metallicBytes,
                                          float alphaCutoff,
                                          GpuMaterialTextures& outMat) {
    outMat = {};
    outMat.alphaCutoff = alphaCutoff;
    const uint32_t base = AllocSrvBlock4();
    if (base == 0) return false;
    outMat.srvBaseIdx = base;

    auto uploadSlot = [&](uint32_t slotOffset, const std::string& path, const std::vector<uint8_t>& bytes, uint32_t fallbackIdx) -> bool {
        int w = 0, h = 0, ch = 0;
        stbi_uc* px = nullptr;
        if (!bytes.empty()) {
            px = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &ch, 4);
        } else if (!path.empty()) {
            px = stbi_load(path.c_str(), &w, &h, &ch, 4);
        }
        if (px) {
            ComPtr<ID3D12Resource> tex;
            const bool ok = CreateRgba8Texture(px, w, h, tex, GetCpuSrv(base + slotOffset));
            stbi_image_free(px);
            if (ok) {
                m_customTextures.push_back(tex);
                return true;
            }
        }
        // Copy default fallback SRV into this slot so t0..t3 are always valid
        m_device->CopyDescriptorsSimple(1, GetCpuSrv(base + slotOffset), GetCpuSrv(fallbackIdx), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        return false;
    };

    outMat.hasAlbedo = uploadSlot(0, albedoPath, albedoBytes, 0);
    outMat.hasNormal = uploadSlot(1, normalPath, normalBytes, 1);
    outMat.hasRoughness = uploadSlot(2, roughnessPath, roughnessBytes, 2);
    outMat.hasMetallic = uploadSlot(3, metallicPath, metallicBytes, 3);
    return true;
}

void Dx12Renderer::ReleaseRenderTargets() {
    for (uint32_t i = 0; i < kFrameCount; ++i) {
        m_backBuffers[i].Reset();
    }
    m_depthBuffer.Reset();
}

void Dx12Renderer::CreateRenderTargets() {
    D3D12_CPU_DESCRIPTOR_HANDLE rtvH = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (uint32_t i = 0; i < kFrameCount; ++i) {
        m_swapChain->GetBuffer(i, IID_PPV_ARGS(m_backBuffers[i].ReleaseAndGetAddressOf()));
        m_device->CreateRenderTargetView(m_backBuffers[i].Get(), nullptr, rtvH);
        rtvH.ptr += m_rtvInc;
    }

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC dd{};
    dd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    dd.Width = m_width;
    dd.Height = m_height;
    dd.DepthOrArraySize = 1;
    dd.MipLevels = 1;
    dd.Format = DsvFormat();
    dd.SampleDesc.Count = 1;
    dd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE cv{};
    cv.Format = DsvFormat();
    cv.DepthStencil.Depth = 1.0f;
    m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &cv, IID_PPV_ARGS(m_depthBuffer.ReleaseAndGetAddressOf()));
    m_device->CreateDepthStencilView(m_depthBuffer.Get(), nullptr, m_dsvHeap->GetCPUDescriptorHandleForHeapStart());
}

bool Dx12Renderer::CreateRootSignatureAndPsos() {
    D3D12_DESCRIPTOR_RANGE srvRange{};
    srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    srvRange.NumDescriptors = 4; // t0..t3
    srvRange.BaseShaderRegister = 0;

    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[0].Descriptor.ShaderRegister = 0;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[1].DescriptorTable.NumDescriptorRanges = 1;
    params[1].DescriptorTable.pDescriptorRanges = &srvRange;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_ANISOTROPIC;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.MaxAnisotropy = 8;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 2;
    rsd.pParameters = params;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &sampler;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> sigBlob, errBlob;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, sigBlob.GetAddressOf(), errBlob.GetAddressOf()))) {
        return false;
    }
    if (FAILED(m_device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(m_rootSig.GetAddressOf())))) {
        return false;
    }

    auto makeBlend = [](bool alpha) {
        D3D12_BLEND_DESC b{};
        auto& rt = b.RenderTarget[0];
        rt.BlendEnable = alpha ? TRUE : FALSE;
        rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        return b;
    };
    auto makeRast = [](bool wire) {
        D3D12_RASTERIZER_DESC r{};
        r.FillMode = wire ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
        r.CullMode = D3D12_CULL_MODE_NONE; // Double-sided for hair cards & clothing
        r.DepthClipEnable = TRUE;
        r.AntialiasedLineEnable = TRUE;
        return r;
    };
    auto makeDepth = [](bool test, bool write) {
        D3D12_DEPTH_STENCIL_DESC d{};
        d.DepthEnable = test ? TRUE : FALSE;
        d.DepthWriteMask = write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        return d;
    };

    ComPtr<ID3DBlob> vs, ps;

    if (!CompileShader12(shaders::kBackdropHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader12(shaders::kBackdropHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = m_rootSig.Get();
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.BlendState = makeBlend(false);
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState = makeRast(false);
    pso.DepthStencilState = makeDepth(false, false);
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = RtvFormat();
    pso.SampleDesc.Count = 1;
    if (FAILED(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(m_psoBackdrop.GetAddressOf())))) return false;

    if (!CompileShader12(shaders::kPbrHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader12(shaders::kPbrHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    const D3D12_INPUT_ELEMENT_DESC pbrLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 44, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    pso.InputLayout = {pbrLayout, 5};
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.DepthStencilState = makeDepth(true, true);
    pso.DSVFormat = DsvFormat();
    if (FAILED(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(m_psoPbrSolid.GetAddressOf())))) return false;

    pso.RasterizerState = makeRast(true);
    if (FAILED(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(m_psoPbrWire.GetAddressOf())))) return false;

    pso.RasterizerState = makeRast(false);
    pso.BlendState = makeBlend(true);
    pso.DepthStencilState = makeDepth(false, false);
    if (FAILED(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(m_psoShadow.GetAddressOf())))) return false;

    if (!CompileShader12(shaders::kLineHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader12(shaders::kLineHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    const D3D12_INPUT_ELEMENT_DESC lineLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    pso.InputLayout = {lineLayout, 2};
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
    pso.BlendState = makeBlend(true);
    pso.DepthStencilState = makeDepth(false, false);
    if (FAILED(m_device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(m_psoLine.GetAddressOf())))) return false;
    return true;
}

bool Dx12Renderer::CreateUploadBuffers() {
    for (uint32_t i = 0; i < kFrameCount; ++i) {
        auto& f = m_frames[i];
        if (!CreateUploadBuffer(m_device.Get(), sizeof(BackdropCBData12), f.cbBackdrop, &f.cbBackdropMap)) return false;
        if (!CreateUploadBuffer(m_device.Get(), sizeof(LineCBData12), f.cbLine, &f.cbLineMap)) return false;
        if (!CreateUploadBuffer(m_device.Get(), sizeof(FrameCBData12) * kMaxMatDraws, f.cbFramePool, &f.cbFramePoolMap)) return false;
    }
    return true;
}

void Dx12Renderer::EnsureDynamicBuffer(ComPtr<ID3D12Resource>& buf, void*& mapped, size_t& capBytes, size_t neededBytes) {
    if (neededBytes == 0) return;
    if (!buf || neededBytes > capBytes) {
        capBytes = neededBytes + 64 * 1024;
        CreateUploadBuffer(m_device.Get(), capBytes, buf, &mapped);
    }
}

void Dx12Renderer::WaitForGpu() {
    if (!m_cmdQueue || !m_fence) return;
    const uint64_t val = m_nextFenceValue++;
    m_cmdQueue->Signal(m_fence.Get(), val);
    if (m_fence->GetCompletedValue() < val) {
        m_fence->SetEventOnCompletion(val, m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
}

void Dx12Renderer::Shutdown() {
    WaitForGpu();
    ReleaseRenderTargets();
    m_customTextures.clear();
    for (auto& t : m_defaultTex) t.Reset();
    if (m_fenceEvent) { CloseHandle(m_fenceEvent); m_fenceEvent = nullptr; }
    for (auto& f : m_frames) {
        f.allocator.Reset();
        f.cbBackdrop.Reset(); f.cbLine.Reset(); f.cbFramePool.Reset();
        f.charVB.Reset(); f.charIB.Reset();
        f.shadowVB.Reset(); f.shadowIB.Reset();
        f.lineVB.Reset();
    }
    m_psoBackdrop.Reset(); m_psoPbrSolid.Reset(); m_psoPbrWire.Reset(); m_psoShadow.Reset(); m_psoLine.Reset();
    m_rootSig.Reset();
    m_cmdList.Reset();
    m_srvHeap.Reset(); m_dsvHeap.Reset(); m_rtvHeap.Reset();
    m_swapChain.Reset();
    m_cmdQueue.Reset();
    m_device.Reset();
    m_factory.Reset();
}

void Dx12Renderer::Resize(uint32_t width, uint32_t height) {
    if (!m_swapChain || width == 0 || height == 0) return;
    WaitForGpu();
    ReleaseRenderTargets();
    m_width = width;
    m_height = height;
    m_swapChain->ResizeBuffers(kFrameCount, m_width, m_height, RtvFormat(), 0);
    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    CreateRenderTargets();
}

void Dx12Renderer::BeginFrame() {
    auto& f = m_frames[m_frameIndex];
    if (m_fence->GetCompletedValue() < f.fenceValue) {
        m_fence->SetEventOnCompletion(f.fenceValue, m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }

    f.allocator->Reset();
    m_cmdList->Reset(f.allocator.Get(), nullptr);

    const auto toRT = MakeTransition(m_backBuffers[m_frameIndex].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_cmdList->ResourceBarrier(1, &toRT);

    D3D12_CPU_DESCRIPTOR_HANDLE rtvH = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtvH.ptr += static_cast<SIZE_T>(m_frameIndex) * m_rtvInc;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvH = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();

    m_cmdList->OMSetRenderTargets(1, &rtvH, FALSE, &dsvH);
    const float clear[4] = {0.070f, 0.082f, 0.106f, 1.0f};
    m_cmdList->ClearRenderTargetView(rtvH, clear, 0, nullptr);
    m_cmdList->ClearDepthStencilView(dsvH, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
}

void Dx12Renderer::RenderScene(const StudioState& state,
                               const MeshData& character,
                               const MeshData& shadowDisc,
                               const std::vector<LineVertex>& lines,
                               float vpX, float vpY, float vpW, float vpH,
                               const std::vector<RenderSubMeshBatch>* texturedBatches,
                               const std::vector<GpuMaterialTextures>* materials) {
    auto& f = m_frames[m_frameIndex];
    const float rw = (vpW > 10.0f) ? vpW : static_cast<float>(m_width);
    const float rh = (vpH > 10.0f) ? vpH : static_cast<float>(m_height);

    D3D12_VIEWPORT viewport{vpX, vpY, rw, rh, 0.0f, 1.0f};
    D3D12_RECT scissor{static_cast<LONG>(vpX), static_cast<LONG>(vpY), static_cast<LONG>(vpX + rw), static_cast<LONG>(vpY + rh)};
    m_cmdList->RSSetViewports(1, &viewport);
    m_cmdList->RSSetScissorRects(1, &scissor);
    m_cmdList->SetGraphicsRootSignature(m_rootSig.Get());

    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
    m_cmdList->SetDescriptorHeaps(1, heaps);

    const float aspect = rw / (rh > 1.0f ? rh : 1.0f);
    const Vec3 target{0.0f, state.camTargetY, 0.0f};
    const float cp = std::cos(state.camPitch);
    const Vec3 eye{
        target.x + std::sin(state.camYaw) * cp * state.camDist,
        target.y + std::sin(state.camPitch) * state.camDist,
        target.z + std::cos(state.camYaw) * cp * state.camDist
    };
    const Mat4 view = Mat4::LookAtRH(eye, target, {0.0f, 1.0f, 0.0f});
    const Mat4 proj = Mat4::PerspectiveRH(state.VerticalFovRadians(), aspect, 0.1f, 80.0f);
    const Mat4 vp = Mat4::Mul(proj, view);

    const float ptProg = (state.renderMode == RenderMode::PathTrace)
        ? Clamp(static_cast<float>(state.ptAccumSamples) / 256.0f, 0.0f, 1.0f)
        : 0.0f;

    // 1. Backdrop
    BackdropCBData12 bcb{};
    bcb.keyColor[0] = state.lights[0].color.x; bcb.keyColor[1] = state.lights[0].color.y; bcb.keyColor[2] = state.lights[0].color.z;
    bcb.rimColor[0] = state.lights[1].color.x; bcb.rimColor[1] = state.lights[1].color.y; bcb.rimColor[2] = state.lights[1].color.z;
    bcb.params[0] = static_cast<float>(state.lightingPreset);
    bcb.params[1] = state.vignette;
    bcb.params[2] = ptProg;
    bcb.params[3] = std::pow(2.0f, state.exposureEv);
    bcb.postFx[0] = state.ssaoEnabled ? 1.0f : 0.0f;
    bcb.postFx[1] = state.ssrEnabled ? 1.0f : 0.0f;
    bcb.postFx[2] = state.bloomEnabled ? 1.0f : 0.0f;
    bcb.postFx[3] = state.dofEnabled ? 1.0f : 0.0f;
    std::memcpy(f.cbBackdropMap, &bcb, sizeof(bcb));

    m_cmdList->SetPipelineState(m_psoBackdrop.Get());
    m_cmdList->SetGraphicsRootConstantBufferView(0, f.cbBackdrop->GetGPUVirtualAddress());
    m_cmdList->SetGraphicsRootDescriptorTable(1, GetGpuSrv(0));
    m_cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_cmdList->DrawInstanced(3, 1, 0, 0);

    // Base frame constants
    FrameCBData12 baseFcb{};
    baseFcb.viewProj = vp;
    baseFcb.camPos[0] = eye.x; baseFcb.camPos[1] = eye.y; baseFcb.camPos[2] = eye.z;
    baseFcb.camPos[3] = std::pow(2.0f, state.exposureEv);
    const float rotRad = state.skyRotationDeg * 3.14159265f / 180.0f;
    for (int i = 0; i < 3; ++i) {
        const auto& L = state.lights[i];
        const float az = L.u * 6.2831853f + rotRad;
        const float el = (0.52f - L.v) * 2.8f;
        const Vec3 dir = Normalize({std::cos(el) * std::sin(az), std::max(0.08f, std::sin(el)), std::cos(el) * std::cos(az)});
        baseFcb.lightDir[i][0] = dir.x; baseFcb.lightDir[i][1] = dir.y; baseFcb.lightDir[i][2] = dir.z; baseFcb.lightDir[i][3] = L.intensity;
        baseFcb.lightCol[i][0] = L.color.x; baseFcb.lightCol[i][1] = L.color.y; baseFcb.lightCol[i][2] = L.color.z; baseFcb.lightCol[i][3] = 1.0f;
    }
    baseFcb.matOverrides[0] = state.matMetallic;
    baseFcb.matOverrides[1] = state.matRoughness;
    baseFcb.matOverrides[2] = state.matClearcoat;
    baseFcb.matOverrides[3] = state.matSheen;
    baseFcb.shading[0] = static_cast<float>(state.shadingMode);
    baseFcb.shading[1] = static_cast<float>(state.toneMapper);
    baseFcb.shading[2] = state.matSkinSSS;
    baseFcb.shading[3] = ptProg;
    baseFcb.postFx[0] = state.ssaoEnabled ? 1.0f : 0.0f;
    baseFcb.postFx[1] = state.ssrEnabled ? 1.0f : 0.0f;
    baseFcb.postFx[2] = state.bloomEnabled ? 1.0f : 0.0f;
    baseFcb.postFx[3] = state.matAnisotropy;

    uint32_t cbCursor = 0;
    auto pushCbv = [&](const FrameCBData12& data) -> D3D12_GPU_VIRTUAL_ADDRESS {
        const uint32_t slot = std::min(cbCursor++, kMaxMatDraws - 1);
        std::memcpy(static_cast<uint8_t*>(f.cbFramePoolMap) + slot * sizeof(FrameCBData12), &data, sizeof(FrameCBData12));
        return f.cbFramePool->GetGPUVirtualAddress() + static_cast<UINT64>(slot) * sizeof(FrameCBData12);
    };

    auto uploadGpuVerts = [](void* dstRaw, const MeshData& mesh) {
        auto* dst = static_cast<GpuVertex12*>(dstRaw);
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            const auto& v = mesh.vertices[i];
            dst[i] = {v.pos.x, v.pos.y, v.pos.z, v.normal.x, v.normal.y, v.normal.z,
                      v.color.x, v.color.y, v.color.z, v.uv.x, v.uv.y,
                      v.roughness, v.metallic, v.materialId, v.weight};
        }
    };

    // 2. Ground contact shadow disc
    if (!shadowDisc.Empty()) {
        const size_t vBytes = shadowDisc.vertices.size() * sizeof(GpuVertex12);
        const size_t iBytes = shadowDisc.indices.size() * sizeof(uint32_t);
        EnsureDynamicBuffer(f.shadowVB, f.shadowVBMap, f.shadowVBCap, vBytes);
        EnsureDynamicBuffer(f.shadowIB, f.shadowIBMap, f.shadowIBCap, iBytes);
        uploadGpuVerts(f.shadowVBMap, shadowDisc);
        std::memcpy(f.shadowIBMap, shadowDisc.indices.data(), iBytes);

        D3D12_VERTEX_BUFFER_VIEW vbv{f.shadowVB->GetGPUVirtualAddress(), static_cast<UINT>(vBytes), sizeof(GpuVertex12)};
        D3D12_INDEX_BUFFER_VIEW ibv{f.shadowIB->GetGPUVirtualAddress(), static_cast<UINT>(iBytes), DXGI_FORMAT_R32_UINT};
        m_cmdList->SetPipelineState(m_psoShadow.Get());
        m_cmdList->SetGraphicsRootConstantBufferView(0, pushCbv(baseFcb));
        m_cmdList->SetGraphicsRootDescriptorTable(1, GetGpuSrv(0));
        m_cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_cmdList->IASetVertexBuffers(0, 1, &vbv);
        m_cmdList->IASetIndexBuffer(&ibv);
        m_cmdList->DrawIndexedInstanced(static_cast<UINT>(shadowDisc.indices.size()), 1, 0, 0, 0);
    }

    // 3. Character PBR draw: multi-material textured batches when imported, else single procedural mesh
    ID3D12PipelineState* charPso = (state.shadingMode == ShadingMode::Wireframe) ? m_psoPbrWire.Get() : m_psoPbrSolid.Get();
    m_cmdList->SetPipelineState(charPso);
    m_cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    if (texturedBatches && !texturedBatches->empty()) {
        size_t totalV = 0, totalI = 0;
        for (const auto& b : *texturedBatches) { totalV += b.mesh.vertices.size(); totalI += b.mesh.indices.size(); }
        EnsureDynamicBuffer(f.charVB, f.charVBMap, f.charVBCap, totalV * sizeof(GpuVertex12));
        EnsureDynamicBuffer(f.charIB, f.charIBMap, f.charIBCap, totalI * sizeof(uint32_t));

        size_t vOff = 0, iOff = 0;
        for (const auto& b : *texturedBatches) {
            if (b.mesh.Empty()) continue;
            uploadGpuVerts(static_cast<uint8_t*>(f.charVBMap) + vOff * sizeof(GpuVertex12), b.mesh);
            std::memcpy(static_cast<uint8_t*>(f.charIBMap) + iOff * sizeof(uint32_t), b.mesh.indices.data(), b.mesh.indices.size() * sizeof(uint32_t));

            FrameCBData12 cb = baseFcb;
            uint32_t srvBase = 0;
            if (materials && b.materialIndex >= 0 && static_cast<size_t>(b.materialIndex) < materials->size()) {
                const auto& m = (*materials)[static_cast<size_t>(b.materialIndex)];
                srvBase = m.srvBaseIdx;
                cb.texFlags[0] = m.hasAlbedo ? 1.0f : 0.0f;
                cb.texFlags[1] = m.hasNormal ? 1.0f : 0.0f;
                cb.texFlags[2] = m.hasRoughness ? 1.0f : 0.0f;
                cb.texFlags[3] = m.hasMetallic ? 1.0f : 0.0f;
                cb.alphaCutout[0] = m.alphaCutoff;
            }
            m_cmdList->SetGraphicsRootConstantBufferView(0, pushCbv(cb));
            m_cmdList->SetGraphicsRootDescriptorTable(1, GetGpuSrv(srvBase));

            D3D12_VERTEX_BUFFER_VIEW vbv{f.charVB->GetGPUVirtualAddress() + vOff * sizeof(GpuVertex12),
                                         static_cast<UINT>(b.mesh.vertices.size() * sizeof(GpuVertex12)), sizeof(GpuVertex12)};
            D3D12_INDEX_BUFFER_VIEW ibv{f.charIB->GetGPUVirtualAddress() + iOff * sizeof(uint32_t),
                                        static_cast<UINT>(b.mesh.indices.size() * sizeof(uint32_t)), DXGI_FORMAT_R32_UINT};
            m_cmdList->IASetVertexBuffers(0, 1, &vbv);
            m_cmdList->IASetIndexBuffer(&ibv);
            m_cmdList->DrawIndexedInstanced(static_cast<UINT>(b.mesh.indices.size()), 1, 0, 0, 0);

            vOff += b.mesh.vertices.size();
            iOff += b.mesh.indices.size();
        }
    } else if (!character.Empty()) {
        const size_t vBytes = character.vertices.size() * sizeof(GpuVertex12);
        const size_t iBytes = character.indices.size() * sizeof(uint32_t);
        EnsureDynamicBuffer(f.charVB, f.charVBMap, f.charVBCap, vBytes);
        EnsureDynamicBuffer(f.charIB, f.charIBMap, f.charIBCap, iBytes);
        uploadGpuVerts(f.charVBMap, character);
        std::memcpy(f.charIBMap, character.indices.data(), iBytes);

        m_cmdList->SetGraphicsRootConstantBufferView(0, pushCbv(baseFcb));
        m_cmdList->SetGraphicsRootDescriptorTable(1, GetGpuSrv(0));
        D3D12_VERTEX_BUFFER_VIEW vbv{f.charVB->GetGPUVirtualAddress(), static_cast<UINT>(vBytes), sizeof(GpuVertex12)};
        D3D12_INDEX_BUFFER_VIEW ibv{f.charIB->GetGPUVirtualAddress(), static_cast<UINT>(iBytes), DXGI_FORMAT_R32_UINT};
        m_cmdList->IASetVertexBuffers(0, 1, &vbv);
        m_cmdList->IASetIndexBuffer(&ibv);
        m_cmdList->DrawIndexedInstanced(static_cast<UINT>(character.indices.size()), 1, 0, 0, 0);
    }

    // 4. Overlay lines
    if (!lines.empty()) {
        LineCBData12 lcb{vp};
        std::memcpy(f.cbLineMap, &lcb, sizeof(lcb));
        const size_t lBytes = lines.size() * sizeof(LineVertex);
        EnsureDynamicBuffer(f.lineVB, f.lineVBMap, f.lineVBCap, lBytes);
        std::memcpy(f.lineVBMap, lines.data(), lBytes);

        D3D12_VERTEX_BUFFER_VIEW vbv{f.lineVB->GetGPUVirtualAddress(), static_cast<UINT>(lBytes), sizeof(LineVertex)};
        m_cmdList->SetPipelineState(m_psoLine.Get());
        m_cmdList->SetGraphicsRootConstantBufferView(0, f.cbLine->GetGPUVirtualAddress());
        m_cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
        m_cmdList->IASetVertexBuffers(0, 1, &vbv);
        m_cmdList->DrawInstanced(static_cast<UINT>(lines.size()), 1, 0, 0);
    }
}

void Dx12Renderer::PrepareForImGui() {
    D3D12_VIEWPORT fullVp{0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f};
    D3D12_RECT fullSc{0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height)};
    m_cmdList->RSSetViewports(1, &fullVp);
    m_cmdList->RSSetScissorRects(1, &fullSc);
    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};
    m_cmdList->SetDescriptorHeaps(1, heaps);
}

void Dx12Renderer::EndFrame(bool vsync) {
    const auto toPresent = MakeTransition(m_backBuffers[m_frameIndex].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    m_cmdList->ResourceBarrier(1, &toPresent);
    m_cmdList->Close();

    ID3D12CommandList* lists[] = {m_cmdList.Get()};
    m_cmdQueue->ExecuteCommandLists(1, lists);
    m_swapChain->Present(vsync ? 1 : 0, 0);

    const uint64_t val = m_nextFenceValue++;
    m_cmdQueue->Signal(m_fence.Get(), val);
    m_frames[m_frameIndex].fenceValue = val;
    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
}

bool Dx12Renderer::CaptureBackbufferImage(const std::string& path) {
    ID3D12Resource* bb = m_backBuffers[m_frameIndex].Get();
    D3D12_RESOURCE_DESC desc = bb->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT numRows = 0;
    UINT64 rowSizeInBytes = 0, totalBytes = 0;
    m_device->GetCopyableFootprints(&desc, 0, 1, 0, &fp, &numRows, &rowSizeInBytes, &totalBytes);

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rbd{};
    rbd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rbd.Width = totalBytes;
    rbd.Height = 1;
    rbd.DepthOrArraySize = 1;
    rbd.MipLevels = 1;
    rbd.SampleDesc.Count = 1;
    rbd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> readback;
    if (FAILED(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rbd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(readback.GetAddressOf())))) {
        return false;
    }

    const auto toCopy = MakeTransition(bb, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    m_cmdList->ResourceBarrier(1, &toCopy);

    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = readback.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = bb;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    m_cmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

    const auto toRT = MakeTransition(bb, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_cmdList->ResourceBarrier(1, &toRT);

    m_cmdList->Close();
    ID3D12CommandList* lists[] = {m_cmdList.Get()};
    m_cmdQueue->ExecuteCommandLists(1, lists);
    WaitForGpu();

    m_frames[m_frameIndex].allocator->Reset();
    m_cmdList->Reset(m_frames[m_frameIndex].allocator.Get(), nullptr);

    void* ptr = nullptr;
    D3D12_RANGE range{0, static_cast<SIZE_T>(totalBytes)};
    if (FAILED(readback->Map(0, &range, &ptr))) return false;

    const int w = static_cast<int>(desc.Width);
    const int h = static_cast<int>(desc.Height);

    const bool isPng = (path.size() >= 4 &&
                        (path.substr(path.size() - 4) == ".png" || path.substr(path.size() - 4) == ".PNG"));
    if (isPng) {
        std::vector<uint8_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        for (int y = 0; y < h; ++y) {
            const auto* s = static_cast<const uint8_t*>(ptr) + y * fp.Footprint.RowPitch;
            uint8_t* d = rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
            std::memcpy(d, s, static_cast<size_t>(w) * 4);
            for (int x = 0; x < w; ++x) d[x * 4 + 3] = 255;
        }
        readback->Unmap(0, nullptr);
        return stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4) != 0;
    }

    const uint32_t rowBytes = static_cast<uint32_t>(w * 3);
    const uint32_t pad = (4 - (rowBytes % 4)) % 4;
    const uint32_t dataBytes = (rowBytes + pad) * static_cast<uint32_t>(h);

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) { readback->Unmap(0, nullptr); return false; }

    uint8_t hdr[54] = {};
    hdr[0] = 'B'; hdr[1] = 'M';
    const uint32_t fileSize = 54 + dataBytes, off = 54, infoSize = 40;
    const uint16_t planes = 1, bpp = 24;
    std::memcpy(hdr + 2, &fileSize, 4);
    std::memcpy(hdr + 10, &off, 4);
    std::memcpy(hdr + 14, &infoSize, 4);
    std::memcpy(hdr + 18, &w, 4);
    std::memcpy(hdr + 22, &h, 4);
    std::memcpy(hdr + 26, &planes, 2);
    std::memcpy(hdr + 28, &bpp, 2);
    std::memcpy(hdr + 34, &dataBytes, 4);
    f.write(reinterpret_cast<const char*>(hdr), 54);

    std::vector<uint8_t> row(rowBytes + pad, 0);
    for (int y = h - 1; y >= 0; --y) {
        const auto* s = static_cast<const uint8_t*>(ptr) + y * fp.Footprint.RowPitch;
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = s[x * 4 + 2];
            row[x * 3 + 1] = s[x * 4 + 1];
            row[x * 3 + 2] = s[x * 4 + 0];
        }
        f.write(reinterpret_cast<const char*>(row.data()), row.size());
    }
    readback->Unmap(0, nullptr);
    return true;
}

} // namespace cs
