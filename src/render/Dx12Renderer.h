#pragma once

#include "../core/Types.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <vector>

namespace cs {

class Dx12Renderer {
public:
    static constexpr uint32_t kFrameCount = 3;

    bool Init(HWND hwnd, uint32_t width, uint32_t height);
    void Shutdown();
    void Resize(uint32_t width, uint32_t height);
    void WaitForGpu();

    void BeginFrame();
    void RenderScene(const StudioState& state,
                     const MeshData& character,
                     const MeshData& shadowDisc,
                     const std::vector<LineVertex>& lines,
                     float vpX = 0.0f, float vpY = 0.0f, float vpW = 0.0f, float vpH = 0.0f);
    void PrepareForImGui();
    void EndFrame(bool vsync = true);

    bool CaptureBackbufferImage(const std::string& path);
    bool CaptureBackbufferBmp(const std::string& path) { return CaptureBackbufferImage(path); }

    ID3D12Device* Device() const { return m_device.Get(); }
    ID3D12CommandQueue* CommandQueue() const { return m_cmdQueue.Get(); }
    ID3D12GraphicsCommandList* CommandList() const { return m_cmdList.Get(); }
    ID3D12DescriptorHeap* SrvHeap() const { return m_srvHeap.Get(); }
    DXGI_FORMAT RtvFormat() const { return DXGI_FORMAT_R8G8B8A8_UNORM; }
    DXGI_FORMAT DsvFormat() const { return DXGI_FORMAT_D24_UNORM_S8_UINT; }
    uint32_t Width() const { return m_width; }
    uint32_t Height() const { return m_height; }
    const std::string& AdapterName() const { return m_adapterName; }

    // Simple freelist descriptor allocator for ImGui DX12 1.92+
    void AllocSrvDescriptor(D3D12_CPU_DESCRIPTOR_HANDLE* outCpu, D3D12_GPU_DESCRIPTOR_HANDLE* outGpu);
    void FreeSrvDescriptor(D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE gpu);

private:
    bool CreateDeviceAndQueue();
    bool CreateSwapChainAndViews(HWND hwnd);
    bool CreateRootSignatureAndPsos();
    bool CreateUploadBuffers();
    void ReleaseRenderTargets();
    void CreateRenderTargets();
    void EnsureDynamicBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& buf,
                             void*& mapped,
                             size_t& capBytes,
                             size_t neededBytes);

    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    struct FrameResources {
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12Resource> cbBackdrop;
        ComPtr<ID3D12Resource> cbFrame;
        ComPtr<ID3D12Resource> cbLine;
        void* cbBackdropMap = nullptr;
        void* cbFrameMap = nullptr;
        void* cbLineMap = nullptr;

        ComPtr<ID3D12Resource> charVB;
        ComPtr<ID3D12Resource> charIB;
        void* charVBMap = nullptr;
        void* charIBMap = nullptr;
        size_t charVBCap = 0;
        size_t charIBCap = 0;

        ComPtr<ID3D12Resource> shadowVB;
        ComPtr<ID3D12Resource> shadowIB;
        void* shadowVBMap = nullptr;
        void* shadowIBMap = nullptr;
        size_t shadowVBCap = 0;
        size_t shadowIBCap = 0;

        ComPtr<ID3D12Resource> lineVB;
        void* lineVBMap = nullptr;
        size_t lineVBCap = 0;

        uint64_t fenceValue = 0;
    };

    ComPtr<IDXGIFactory4> m_factory;
    ComPtr<ID3D12Device> m_device;
    ComPtr<ID3D12CommandQueue> m_cmdQueue;
    ComPtr<IDXGISwapChain3> m_swapChain;
    ComPtr<ID3D12GraphicsCommandList> m_cmdList;

    ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
    ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
    ComPtr<ID3D12DescriptorHeap> m_srvHeap;
    UINT m_rtvInc = 0;
    UINT m_srvInc = 0;
    std::vector<uint32_t> m_srvFreeList;

    ComPtr<ID3D12Resource> m_backBuffers[kFrameCount];
    ComPtr<ID3D12Resource> m_depthBuffer;
    FrameResources m_frames[kFrameCount];

    ComPtr<ID3D12RootSignature> m_rootSig;
    ComPtr<ID3D12PipelineState> m_psoBackdrop;
    ComPtr<ID3D12PipelineState> m_psoPbrSolid;
    ComPtr<ID3D12PipelineState> m_psoPbrWire;
    ComPtr<ID3D12PipelineState> m_psoShadow;
    ComPtr<ID3D12PipelineState> m_psoLine;

    ComPtr<ID3D12Fence> m_fence;
    uint64_t m_nextFenceValue = 1;
    HANDLE m_fenceEvent = nullptr;

    uint32_t m_frameIndex = 0;
    uint32_t m_width = 1440;
    uint32_t m_height = 810;
    std::string m_adapterName = "DX12 GPU";
};

} // namespace cs
