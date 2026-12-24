#include "Dx11Renderer.h"
#include "Shaders.h"

#include <d3dcompiler.h>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace cs {

struct alignas(16) BackdropCBData {
    float keyColor[4];
    float rimColor[4];
    float params[4];
};

struct alignas(16) FrameCBData {
    Mat4 viewProj;
    float camPos[4];
    float lightDir[3][4];
    float lightCol[3][4];
    float matOverrides[4];
    float shading[4];
};

struct alignas(16) LineCBData {
    Mat4 viewProj;
};

struct alignas(16) BlurCBData {
    float dirAndTexel[4];
};

struct GpuVertex {
    float px, py, pz;
    float nx, ny, nz;
    float cr, cg, cb;
    float rough, metal, matId, weight;
};

static bool CompileShader(const char* src, const char* entry, const char* profile, ID3DBlob** outBlob) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
    Microsoft::WRL::ComPtr<ID3DBlob> err;
    const HRESULT hr = D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, entry, profile, flags, 0, outBlob, &err);
    if (FAILED(hr)) {
        if (err) OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
        return false;
    }
    return true;
}

bool Dx11Renderer::Init(HWND hwnd, uint32_t width, uint32_t height) {
    m_width = width > 0 ? width : 1280;
    m_height = height > 0 ? height : 720;

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = m_width;
    sd.BufferDesc.Height = m_height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 4; // Crisp MSAA 4x anti-aliased edges
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL level{};
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 1, D3D11_SDK_VERSION, &sd,
        m_swapChain.GetAddressOf(), m_device.GetAddressOf(),
        &level, m_context.GetAddressOf());

    if (FAILED(hr)) {
        // Fallback without MSAA if driver rejects 4x
        sd.SampleDesc.Count = 1;
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 1, D3D11_SDK_VERSION, &sd,
            m_swapChain.GetAddressOf(), m_device.GetAddressOf(),
            &level, m_context.GetAddressOf());
        if (FAILED(hr)) return false;
    }

    if (!CreateRenderTargets()) return false;
    if (!CreatePipelines()) return false;
    return true;
}

void Dx11Renderer::Shutdown() {
    if (m_charVB) { m_charVB->Release(); m_charVB = nullptr; }
    if (m_charIB) { m_charIB->Release(); m_charIB = nullptr; }
    if (m_shadowVB) { m_shadowVB->Release(); m_shadowVB = nullptr; }
    if (m_shadowIB) { m_shadowIB->Release(); m_shadowIB = nullptr; }
    m_lineVB.Reset();
    m_sceneSRV.Reset();
    m_sceneTex.Reset();
    for (int i = 0; i < 2; ++i) {
        m_blurSRV[i].Reset();
        m_blurRTV[i].Reset();
        m_blurTex[i].Reset();
    }
    m_rtv.Reset();
    m_dsv.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();
}

bool Dx11Renderer::CreateRenderTargets() {
    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())))) return false;
    if (FAILED(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_rtv.GetAddressOf()))) return false;

    D3D11_TEXTURE2D_DESC bbDesc{};
    backBuffer->GetDesc(&bbDesc);

    D3D11_TEXTURE2D_DESC dsDesc{};
    dsDesc.Width = bbDesc.Width;
    dsDesc.Height = bbDesc.Height;
    dsDesc.MipLevels = 1;
    dsDesc.ArraySize = 1;
    dsDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsDesc.SampleDesc = bbDesc.SampleDesc;
    dsDesc.Usage = D3D11_USAGE_DEFAULT;
    dsDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    ComPtr<ID3D11Texture2D> depthTex;
    if (FAILED(m_device->CreateTexture2D(&dsDesc, nullptr, depthTex.GetAddressOf()))) return false;
    if (FAILED(m_device->CreateDepthStencilView(depthTex.Get(), nullptr, m_dsv.GetAddressOf()))) return false;

    // Resolved scene texture + half-res ping-pong targets for real frosted-glass blur
    m_sceneSRV.Reset();
    m_sceneTex.Reset();
    D3D11_TEXTURE2D_DESC scDesc = bbDesc;
    scDesc.SampleDesc.Count = 1;
    scDesc.SampleDesc.Quality = 0;
    scDesc.Usage = D3D11_USAGE_DEFAULT;
    scDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(m_device->CreateTexture2D(&scDesc, nullptr, m_sceneTex.GetAddressOf()))) return false;
    if (FAILED(m_device->CreateShaderResourceView(m_sceneTex.Get(), nullptr, m_sceneSRV.GetAddressOf()))) return false;

    m_blurW = bbDesc.Width > 2 ? bbDesc.Width / 2 : 1;
    m_blurH = bbDesc.Height > 2 ? bbDesc.Height / 2 : 1;
    for (int i = 0; i < 2; ++i) {
        m_blurSRV[i].Reset();
        m_blurRTV[i].Reset();
        m_blurTex[i].Reset();
        D3D11_TEXTURE2D_DESC bt{};
        bt.Width = m_blurW;
        bt.Height = m_blurH;
        bt.MipLevels = 1;
        bt.ArraySize = 1;
        bt.Format = bbDesc.Format;
        bt.SampleDesc.Count = 1;
        bt.Usage = D3D11_USAGE_DEFAULT;
        bt.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(m_device->CreateTexture2D(&bt, nullptr, m_blurTex[i].GetAddressOf()))) return false;
        if (FAILED(m_device->CreateRenderTargetView(m_blurTex[i].Get(), nullptr, m_blurRTV[i].GetAddressOf()))) return false;
        if (FAILED(m_device->CreateShaderResourceView(m_blurTex[i].Get(), nullptr, m_blurSRV[i].GetAddressOf()))) return false;
    }
    return true;
}

bool Dx11Renderer::CreatePipelines() {
    ComPtr<ID3DBlob> vs, ps;

    // Backdrop
    if (!CompileShader(shaders::kBackdropHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader(shaders::kBackdropHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, m_backdropVS.GetAddressOf());
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, m_backdropPS.GetAddressOf());

    // PBR
    if (!CompileShader(shaders::kPbrHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader(shaders::kPbrHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, m_pbrVS.GetAddressOf());
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, m_pbrPS.GetAddressOf());
    const D3D11_INPUT_ELEMENT_DESC pbrDesc[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    m_device->CreateInputLayout(pbrDesc, 4, vs->GetBufferPointer(), vs->GetBufferSize(), m_pbrLayout.GetAddressOf());

    // Line overlays
    if (!CompileShader(shaders::kLineHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader(shaders::kLineHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, m_lineVS.GetAddressOf());
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, m_linePS.GetAddressOf());
    const D3D11_INPUT_ELEMENT_DESC lineDesc[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    m_device->CreateInputLayout(lineDesc, 2, vs->GetBufferPointer(), vs->GetBufferSize(), m_lineLayout.GetAddressOf());

    // Constant buffers
    auto makeCB = [&](UINT bytes, ComPtr<ID3D11Buffer>& cb) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = bytes;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        m_device->CreateBuffer(&bd, nullptr, cb.GetAddressOf());
    };
    makeCB(sizeof(BackdropCBData), m_backdropCB);
    makeCB(sizeof(FrameCBData), m_pbrCB);
    makeCB(sizeof(LineCBData), m_lineCB);
    makeCB(sizeof(BlurCBData), m_blurCB);

    // Frosted-glass separable Gaussian blur pipeline
    if (!CompileShader(shaders::kBlurHLSL, "VSMain", "vs_5_0", vs.ReleaseAndGetAddressOf())) return false;
    if (!CompileShader(shaders::kBlurHLSL, "PSMain", "ps_5_0", ps.ReleaseAndGetAddressOf())) return false;
    m_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, m_blurVS.GetAddressOf());
    m_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, m_blurPS.GetAddressOf());

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    m_device->CreateSamplerState(&samp, m_linearClamp.GetAddressOf());

    // Rasterizer states
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_NONE;
    rs.DepthClipEnable = TRUE;
    rs.MultisampleEnable = TRUE;
    rs.AntialiasedLineEnable = TRUE;
    m_device->CreateRasterizerState(&rs, m_rsSolid.GetAddressOf());
    rs.FillMode = D3D11_FILL_WIREFRAME;
    m_device->CreateRasterizerState(&rs, m_rsWire.GetAddressOf());

    // Depth states
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    m_device->CreateDepthStencilState(&ds, m_dsWrite.GetAddressOf());

    ds.DepthEnable = FALSE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    m_device->CreateDepthStencilState(&ds, m_dsNoDepth.GetAddressOf());

    ds.DepthEnable = FALSE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    m_device->CreateDepthStencilState(&ds, m_dsOverlay.GetAddressOf());

    // Alpha blend
    D3D11_BLEND_DESC bl{};
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    m_device->CreateBlendState(&bl, m_blendAlpha.GetAddressOf());

    return true;
}

void Dx11Renderer::Resize(uint32_t width, uint32_t height) {
    if (!m_swapChain || width == 0 || height == 0) return;
    m_width = width;
    m_height = height;
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_sceneSRV.Reset();
    m_sceneTex.Reset();
    for (int i = 0; i < 2; ++i) {
        m_blurSRV[i].Reset();
        m_blurRTV[i].Reset();
        m_blurTex[i].Reset();
    }
    m_rtv.Reset();
    m_dsv.Reset();
    m_swapChain->ResizeBuffers(0, m_width, m_height, DXGI_FORMAT_UNKNOWN, 0);
    CreateRenderTargets();
}

void Dx11Renderer::EnsureMeshBuffers(ID3D11Buffer*& vb, uint32_t& vbCap, ID3D11Buffer*& ib, uint32_t& ibCap, const MeshData& mesh) {
    if (mesh.Empty()) return;
    const uint32_t vCount = static_cast<uint32_t>(mesh.vertices.size());
    const uint32_t iCount = static_cast<uint32_t>(mesh.indices.size());

    if (!vb || vCount > vbCap) {
        if (vb) vb->Release();
        vbCap = vCount + 1024;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = vbCap * sizeof(GpuVertex);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        m_device->CreateBuffer(&bd, nullptr, &vb);
    }
    if (!ib || iCount > ibCap) {
        if (ib) ib->Release();
        ibCap = iCount + 2048;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = ibCap * sizeof(uint32_t);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        m_device->CreateBuffer(&bd, nullptr, &ib);
    }

    D3D11_MAPPED_SUBRESOURCE mv{};
    if (SUCCEEDED(m_context->Map(vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mv))) {
        auto* dst = static_cast<GpuVertex*>(mv.pData);
        for (uint32_t i = 0; i < vCount; ++i) {
            const auto& v = mesh.vertices[i];
            dst[i] = {v.pos.x, v.pos.y, v.pos.z, v.normal.x, v.normal.y, v.normal.z,
                      v.color.x, v.color.y, v.color.z, v.roughness, v.metallic, v.materialId, v.weight};
        }
        m_context->Unmap(vb, 0);
    }
    D3D11_MAPPED_SUBRESOURCE mi{};
    if (SUCCEEDED(m_context->Map(ib, 0, D3D11_MAP_WRITE_DISCARD, 0, &mi))) {
        std::memcpy(mi.pData, mesh.indices.data(), iCount * sizeof(uint32_t));
        m_context->Unmap(ib, 0);
    }
}

void Dx11Renderer::EnsureLineBuffer(size_t count) {
    if (count == 0) return;
    if (!m_lineVB || count > m_lineVBCap) {
        m_lineVBCap = count + 512;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = static_cast<UINT>(m_lineVBCap * sizeof(LineVertex));
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        m_device->CreateBuffer(&bd, nullptr, m_lineVB.ReleaseAndGetAddressOf());
    }
}

void Dx11Renderer::BeginFrame() {
    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(m_width);
    vp.Height = static_cast<float>(m_height);
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &vp);
    m_context->OMSetRenderTargets(1, m_rtv.GetAddressOf(), m_dsv.Get());
    const float clear[4] = {0.078f, 0.074f, 0.070f, 1.0f};
    m_context->ClearRenderTargetView(m_rtv.Get(), clear);
    m_context->ClearDepthStencilView(m_dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void Dx11Renderer::RenderScene(const StudioState& state, const MeshData& character, const MeshData& shadowDisc, const std::vector<LineVertex>& lines,
                               float vpX, float vpY, float vpW, float vpH) {
    const float rw = (vpW > 10.0f) ? vpW : static_cast<float>(m_width);
    const float rh = (vpH > 10.0f) ? vpH : static_cast<float>(m_height);
    D3D11_VIEWPORT sceneVp{};
    sceneVp.TopLeftX = vpX;
    sceneVp.TopLeftY = vpY;
    sceneVp.Width = rw;
    sceneVp.Height = rh;
    sceneVp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &sceneVp);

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

    // 1. Studio cyclorama backdrop
    const float ptProg = (state.renderMode == RenderMode::PathTrace)
        ? Clamp(static_cast<float>(state.ptAccumSamples) / 256.0f, 0.0f, 1.0f)
        : 0.0f;
    BackdropCBData bcb{};
    bcb.keyColor[0] = state.lights[0].color.x; bcb.keyColor[1] = state.lights[0].color.y; bcb.keyColor[2] = state.lights[0].color.z;
    bcb.rimColor[0] = state.lights[1].color.x; bcb.rimColor[1] = state.lights[1].color.y; bcb.rimColor[2] = state.lights[1].color.z;
    bcb.params[0] = static_cast<float>(state.lightingPreset);
    bcb.params[1] = state.vignette + (state.dofEnabled ? 0.14f : 0.0f);
    bcb.params[2] = ptProg;
    bcb.params[3] = std::pow(2.0f, state.exposureEv);
    m_context->UpdateSubresource(m_backdropCB.Get(), 0, nullptr, &bcb, 0, 0);

    m_context->OMSetDepthStencilState(m_dsNoDepth.Get(), 0);
    m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    m_context->RSSetState(m_rsSolid.Get());
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_backdropVS.Get(), nullptr, 0);
    m_context->PSSetShader(m_backdropPS.Get(), nullptr, 0);
    m_context->PSSetConstantBuffers(0, 1, m_backdropCB.GetAddressOf());
    m_context->Draw(3, 0);

    // 2. Shared PBR camera/light constants
    FrameCBData fcb{};
    fcb.viewProj = vp;
    fcb.camPos[0] = eye.x; fcb.camPos[1] = eye.y; fcb.camPos[2] = eye.z;
    fcb.camPos[3] = std::pow(2.0f, state.exposureEv);

    const float rotRad = state.skyRotationDeg * 3.14159265f / 180.0f;
    for (int i = 0; i < 3; ++i) {
        const auto& L = state.lights[i];
        const float az = L.u * 6.2831853f + rotRad;
        const float el = (0.52f - L.v) * 2.8f;
        const Vec3 dir = Normalize({std::cos(el) * std::sin(az), std::max(0.08f, std::sin(el)), std::cos(el) * std::cos(az)});
        fcb.lightDir[i][0] = dir.x; fcb.lightDir[i][1] = dir.y; fcb.lightDir[i][2] = dir.z; fcb.lightDir[i][3] = L.intensity;
        fcb.lightCol[i][0] = L.color.x; fcb.lightCol[i][1] = L.color.y; fcb.lightCol[i][2] = L.color.z; fcb.lightCol[i][3] = 1.0f;
    }
    fcb.matOverrides[0] = state.matMetallic;
    fcb.matOverrides[1] = state.matRoughness;
    fcb.matOverrides[2] = state.matClearcoat;
    fcb.matOverrides[3] = state.matSheen;
    fcb.shading[0] = static_cast<float>(state.shadingMode);
    fcb.shading[1] = static_cast<float>(state.toneMapper);
    fcb.shading[2] = state.matSkinSSS;
    fcb.shading[3] = ptProg;
    m_context->UpdateSubresource(m_pbrCB.Get(), 0, nullptr, &fcb, 0, 0);

    // 3. Draw ground contact shadow disc + floor overlays beneath character
    m_context->OMSetDepthStencilState(m_dsWrite.Get(), 0);
    m_context->VSSetShader(m_pbrVS.Get(), nullptr, 0);
    m_context->PSSetShader(m_pbrPS.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_pbrCB.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_pbrCB.GetAddressOf());
    m_context->IASetInputLayout(m_pbrLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    if (!shadowDisc.Empty()) {
        const float blendFactor[4] = {0, 0, 0, 0};
        m_context->OMSetBlendState(m_blendAlpha.Get(), blendFactor, 0xFFFFFFFF);
        m_context->OMSetDepthStencilState(m_dsNoDepth.Get(), 0);
        EnsureMeshBuffers(m_shadowVB, m_shadowVBCap, m_shadowIB, m_shadowIBCap, shadowDisc);
        const UINT stride = sizeof(GpuVertex), offset = 0;
        m_context->IASetVertexBuffers(0, 1, &m_shadowVB, &stride, &offset);
        m_context->IASetIndexBuffer(m_shadowIB, DXGI_FORMAT_R32_UINT, 0);
        m_context->DrawIndexed(static_cast<UINT>(shadowDisc.indices.size()), 0, 0);
        m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        m_context->OMSetDepthStencilState(m_dsWrite.Get(), 0);
    }

    // 4. Draw floor grid + trajectory arcs before character? Draw grid lines with depth test, then character, then skeleton X-ray!
    if (!lines.empty()) {
        LineCBData lcb{vp};
        m_context->UpdateSubresource(m_lineCB.Get(), 0, nullptr, &lcb, 0, 0);
        EnsureLineBuffer(lines.size());
        D3D11_MAPPED_SUBRESOURCE ml{};
        if (SUCCEEDED(m_context->Map(m_lineVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ml))) {
            std::memcpy(ml.pData, lines.data(), lines.size() * sizeof(LineVertex));
            m_context->Unmap(m_lineVB.Get(), 0);
        }
    }

    // Character PBR pass
    m_context->RSSetState(state.shadingMode == ShadingMode::Wireframe ? m_rsWire.Get() : m_rsSolid.Get());
    m_context->VSSetShader(m_pbrVS.Get(), nullptr, 0);
    m_context->PSSetShader(m_pbrPS.Get(), nullptr, 0);
    m_context->IASetInputLayout(m_pbrLayout.Get());
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (!character.Empty()) {
        EnsureMeshBuffers(m_charVB, m_charVBCap, m_charIB, m_charIBCap, character);
        const UINT stride = sizeof(GpuVertex), offset = 0;
        m_context->IASetVertexBuffers(0, 1, &m_charVB, &stride, &offset);
        m_context->IASetIndexBuffer(m_charIB, DXGI_FORMAT_R32_UINT, 0);
        m_context->DrawIndexed(static_cast<UINT>(character.indices.size()), 0, 0);
    }

    // 5. Crisp alpha-blended hairline overlays (skeleton / gizmo / grid / trajectory)
    if (!lines.empty()) {
        m_context->RSSetState(m_rsSolid.Get());
        m_context->OMSetDepthStencilState(m_dsOverlay.Get(), 0);
        const float blendFactor[4] = {0, 0, 0, 0};
        m_context->OMSetBlendState(m_blendAlpha.Get(), blendFactor, 0xFFFFFFFF);
        m_context->VSSetShader(m_lineVS.Get(), nullptr, 0);
        m_context->PSSetShader(m_linePS.Get(), nullptr, 0);
        m_context->VSSetConstantBuffers(0, 1, m_lineCB.GetAddressOf());
        m_context->IASetInputLayout(m_lineLayout.Get());
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        const UINT stride = sizeof(LineVertex), offset = 0;
        m_context->IASetVertexBuffers(0, 1, m_lineVB.GetAddressOf(), &stride, &offset);
        m_context->Draw(static_cast<UINT>(lines.size()), 0);
    }

    // Restore full window viewport for ImGui chrome
    D3D11_VIEWPORT fullVp{};
    fullVp.Width = static_cast<float>(m_width);
    fullVp.Height = static_cast<float>(m_height);
    fullVp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &fullVp);
}

void Dx11Renderer::PrepareFrostedGlassBackdrop() {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return;

    D3D11_TEXTURE2D_DESC bbDesc{};
    back->GetDesc(&bbDesc);
    if (bbDesc.SampleDesc.Count > 1) {
        m_context->ResolveSubresource(m_sceneTex.Get(), 0, back.Get(), 0, bbDesc.Format);
    } else {
        m_context->CopyResource(m_sceneTex.Get(), back.Get());
    }

    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(m_blurW);
    vp.Height = static_cast<float>(m_blurH);
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &vp);
    m_context->RSSetState(m_rsSolid.Get());
    m_context->OMSetDepthStencilState(m_dsNoDepth.Get(), 0);
    m_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    m_context->IASetInputLayout(nullptr);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_blurVS.Get(), nullptr, 0);
    m_context->PSSetShader(m_blurPS.Get(), nullptr, 0);
    m_context->PSSetSamplers(0, 1, m_linearClamp.GetAddressOf());
    m_context->PSSetConstantBuffers(0, 1, m_blurCB.GetAddressOf());

    ID3D11ShaderResourceView* nullSRV = nullptr;
    // Pass 1: Horizontal blur (full resolved scene -> blurTex[0])
    BlurCBData cb{{1.0f, 0.0f, 1.0f / static_cast<float>(m_blurW), 1.0f / static_cast<float>(m_blurH)}};
    m_context->UpdateSubresource(m_blurCB.Get(), 0, nullptr, &cb, 0, 0);
    m_context->OMSetRenderTargets(1, m_blurRTV[0].GetAddressOf(), nullptr);
    m_context->PSSetShaderResources(0, 1, m_sceneSRV.GetAddressOf());
    m_context->Draw(3, 0);
    m_context->PSSetShaderResources(0, 1, &nullSRV);

    // Pass 2: Vertical blur (blurTex[0] -> blurTex[1])
    cb = {{0.0f, 1.0f, 1.0f / static_cast<float>(m_blurW), 1.0f / static_cast<float>(m_blurH)}};
    m_context->UpdateSubresource(m_blurCB.Get(), 0, nullptr, &cb, 0, 0);
    m_context->OMSetRenderTargets(1, m_blurRTV[1].GetAddressOf(), nullptr);
    m_context->PSSetShaderResources(0, 1, m_blurSRV[0].GetAddressOf());
    m_context->Draw(3, 0);
    m_context->PSSetShaderResources(0, 1, &nullSRV);

    // Restore full backbuffer target for ImGui frosted-glass compositing
    D3D11_VIEWPORT fullVp{};
    fullVp.Width = static_cast<float>(m_width);
    fullVp.Height = static_cast<float>(m_height);
    fullVp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &fullVp);
    m_context->OMSetRenderTargets(1, m_rtv.GetAddressOf(), nullptr);
}

void Dx11Renderer::EndFrame(bool vsync) {
    m_swapChain->Present(vsync ? 1 : 0, 0);
}

bool Dx11Renderer::CaptureBackbufferBmp(const std::string& path) const {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return false;

    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);

    ComPtr<ID3D11Texture2D> resolved = back;
    if (desc.SampleDesc.Count > 1) {
        D3D11_TEXTURE2D_DESC rdesc = desc;
        rdesc.SampleDesc.Count = 1;
        rdesc.SampleDesc.Quality = 0;
        rdesc.Usage = D3D11_USAGE_DEFAULT;
        rdesc.BindFlags = 0;
        if (FAILED(m_device->CreateTexture2D(&rdesc, nullptr, resolved.ReleaseAndGetAddressOf()))) return false;
        m_context->ResolveSubresource(resolved.Get(), 0, back.Get(), 0, desc.Format);
    }

    D3D11_TEXTURE2D_DESC sdesc = desc;
    sdesc.SampleDesc.Count = 1;
    sdesc.SampleDesc.Quality = 0;
    sdesc.Usage = D3D11_USAGE_STAGING;
    sdesc.BindFlags = 0;
    sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(m_device->CreateTexture2D(&sdesc, nullptr, staging.GetAddressOf()))) return false;
    m_context->CopyResource(staging.Get(), resolved.Get());

    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(m_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;

    const int w = static_cast<int>(desc.Width);
    const int h = static_cast<int>(desc.Height);
    const uint32_t rowBytes = static_cast<uint32_t>(w * 3);
    const uint32_t pad = (4 - (rowBytes % 4)) % 4;
    const uint32_t dataBytes = (rowBytes + pad) * static_cast<uint32_t>(h);

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) {
        m_context->Unmap(staging.Get(), 0);
        return false;
    }

    uint8_t bmpHeader[54] = {};
    bmpHeader[0] = 'B'; bmpHeader[1] = 'M';
    const uint32_t fileSize = 54 + dataBytes;
    std::memcpy(bmpHeader + 2, &fileSize, 4);
    const uint32_t offset = 54;
    std::memcpy(bmpHeader + 10, &offset, 4);
    const uint32_t infoSize = 40;
    std::memcpy(bmpHeader + 14, &infoSize, 4);
    std::memcpy(bmpHeader + 18, &w, 4);
    std::memcpy(bmpHeader + 22, &h, 4);
    const uint16_t planes = 1, bpp = 24;
    std::memcpy(bmpHeader + 26, &planes, 2);
    std::memcpy(bmpHeader + 28, &bpp, 2);
    std::memcpy(bmpHeader + 34, &dataBytes, 4);
    f.write(reinterpret_cast<const char*>(bmpHeader), 54);

    std::vector<uint8_t> row(rowBytes + pad, 0);
    for (int y = h - 1; y >= 0; --y) {
        const auto* src = static_cast<const uint8_t*>(map.pData) + y * map.RowPitch;
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = src[x * 4 + 2]; // B
            row[x * 3 + 1] = src[x * 4 + 1]; // G
            row[x * 3 + 2] = src[x * 4 + 0]; // R
        }
        f.write(reinterpret_cast<const char*>(row.data()), row.size());
    }
    m_context->Unmap(staging.Get(), 0);
    return true;
}

} // namespace cs
