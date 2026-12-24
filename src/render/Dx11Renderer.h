#pragma once

#include "../core/Types.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace cs {

class Dx11Renderer {
public:
    bool Init(HWND hwnd, uint32_t width, uint32_t height);
    void Shutdown();
    void Resize(uint32_t width, uint32_t height);

    void BeginFrame();
    void RenderScene(const StudioState& state, const MeshData& character, const MeshData& shadowDisc, const std::vector<LineVertex>& lines,
                     float vpX = 0.0f, float vpY = 0.0f, float vpW = 0.0f, float vpH = 0.0f);
    void PrepareFrostedGlassBackdrop();
    void EndFrame(bool vsync = true);

    bool CaptureBackbufferBmp(const std::string& path) const;

    ID3D11Device* Device() const { return m_device.Get(); }
    ID3D11DeviceContext* Context() const { return m_context.Get(); }
    ID3D11ShaderResourceView* BlurredSceneSRV() const { return m_blurSRV[1].Get(); }
    uint32_t Width() const { return m_width; }
    uint32_t Height() const { return m_height; }

private:
    bool CreateRenderTargets();
    bool CreatePipelines();
    void EnsureMeshBuffers(ID3D11Buffer*& vb, uint32_t& vbCap, ID3D11Buffer*& ib, uint32_t& ibCap, const MeshData& mesh);
    void EnsureLineBuffer(size_t count);

    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGISwapChain> m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_rtv;
    ComPtr<ID3D11DepthStencilView> m_dsv;

    // Offscreen resolved scene + half-res ping-pong blur for real frosted-glass UI
    ComPtr<ID3D11Texture2D> m_sceneTex;
    ComPtr<ID3D11ShaderResourceView> m_sceneSRV;
    ComPtr<ID3D11Texture2D> m_blurTex[2];
    ComPtr<ID3D11RenderTargetView> m_blurRTV[2];
    ComPtr<ID3D11ShaderResourceView> m_blurSRV[2];
    ComPtr<ID3D11VertexShader> m_blurVS;
    ComPtr<ID3D11PixelShader> m_blurPS;
    ComPtr<ID3D11Buffer> m_blurCB;
    ComPtr<ID3D11SamplerState> m_linearClamp;
    uint32_t m_blurW = 640;
    uint32_t m_blurH = 360;

    ComPtr<ID3D11VertexShader> m_backdropVS;
    ComPtr<ID3D11PixelShader> m_backdropPS;
    ComPtr<ID3D11Buffer> m_backdropCB;

    ComPtr<ID3D11VertexShader> m_pbrVS;
    ComPtr<ID3D11PixelShader> m_pbrPS;
    ComPtr<ID3D11InputLayout> m_pbrLayout;
    ComPtr<ID3D11Buffer> m_pbrCB;

    ComPtr<ID3D11VertexShader> m_lineVS;
    ComPtr<ID3D11PixelShader> m_linePS;
    ComPtr<ID3D11InputLayout> m_lineLayout;
    ComPtr<ID3D11Buffer> m_lineCB;

    ComPtr<ID3D11RasterizerState> m_rsSolid;
    ComPtr<ID3D11RasterizerState> m_rsWire;
    ComPtr<ID3D11DepthStencilState> m_dsWrite;
    ComPtr<ID3D11DepthStencilState> m_dsNoDepth;
    ComPtr<ID3D11DepthStencilState> m_dsOverlay;
    ComPtr<ID3D11BlendState> m_blendAlpha;

    ID3D11Buffer* m_charVB = nullptr;
    ID3D11Buffer* m_charIB = nullptr;
    uint32_t m_charVBCap = 0, m_charIBCap = 0;

    ID3D11Buffer* m_shadowVB = nullptr;
    ID3D11Buffer* m_shadowIB = nullptr;
    uint32_t m_shadowVBCap = 0, m_shadowIBCap = 0;

    ComPtr<ID3D11Buffer> m_lineVB;
    size_t m_lineVBCap = 0;

    uint32_t m_width = 1280;
    uint32_t m_height = 720;
};

} // namespace cs
