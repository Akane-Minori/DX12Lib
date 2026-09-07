#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cstdio>

// ダブルバッファリング
const UINT FrameCount = 2;

// Init前に設定を変えられるようにする変数
static int g_WindowWidth = 1280;
static int g_WindowHeight = 720;

// デバイスたち
static GLFWwindow* g_pWindow = nullptr;
Microsoft::WRL::ComPtr<ID3D12Device> g_pDevice;
Microsoft::WRL::ComPtr<ID3D12CommandQueue> g_pQueue;
Microsoft::WRL::ComPtr<IDXGISwapChain3> g_pSwapChain;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapRTV;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pColorBuffer[FrameCount];
Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pCmdAllocator[FrameCount]; // フレームごとに1つ
Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pCmdList;
Microsoft::WRL::ComPtr<ID3D12Fence> g_pFence;
UINT64 g_FenceCounter[FrameCount] = {}; // フレームごとの完了目標値
HANDLE g_FenceEvent = nullptr;


// ------------------------------------------------------------------------------------------------
// ウィンドウサイズの事前設定
// ------------------------------------------------------------------------------------------------
int SetGraphMode(int ScreenSizeX, int ScreenSizeY, int ColorBitDepth, int RefreshRate = 60)
{
    g_WindowWidth = ScreenSizeX;
    g_WindowHeight = ScreenSizeY;
    // ColorBitDepthとRefreshRateは今のところ未使用(将来のフルスクリーン対応時に使用予定)
    return 0;
}


// ------------------------------------------------------------------------------------------------
// DX12Libの初期化
// ------------------------------------------------------------------------------------------------
int DX12Lib_Init()
{
    // ウィンドウ作成
    if (!glfwInit())
    {
        return -1;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    g_pWindow = glfwCreateWindow(g_WindowWidth, g_WindowHeight, "DX12Lib", nullptr, nullptr);
    if (!g_pWindow)
    {
        glfwTerminate();
        return -1;
    }
    HWND hWnd = glfwGetWin32Window(g_pWindow);

    // デバイス作成
    HRESULT hr = D3D12CreateDevice(
        nullptr,
        D3D_FEATURE_LEVEL_11_0,
        IID_PPV_ARGS(&g_pDevice)
    );
    if (FAILED(hr))
    {
        return -1;
    }

    // コマンドキュー作成
    {
        D3D12_COMMAND_QUEUE_DESC desc = {};
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        desc.NodeMask = 0;

        hr = g_pDevice->CreateCommandQueue(&desc, IID_PPV_ARGS(&g_pQueue));
        if (FAILED(hr)) return -1;
    }

    // スワップチェーン作成
    {
        Microsoft::WRL::ComPtr<IDXGIFactory4> pFactory;
        hr = CreateDXGIFactory1(IID_PPV_ARGS(&pFactory));
        if (FAILED(hr)) return -1;

        DXGI_SWAP_CHAIN_DESC1 desc = {};
        desc.Width = g_WindowWidth;
        desc.Height = g_WindowHeight;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = FrameCount;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

        Microsoft::WRL::ComPtr<IDXGISwapChain1> pSwapChain1;
        hr = pFactory->CreateSwapChainForHwnd(
            g_pQueue.Get(),   // スワップチェーンはコマンドキューに紐付ける
            hWnd,
            &desc,
            nullptr,
            nullptr,
            &pSwapChain1
        );
        if (FAILED(hr)) return -1;

        // IDXGISwapChain3(拡張インターフェース)にキャストしておく
        hr = pSwapChain1.As(&g_pSwapChain);
        if (FAILED(hr)) return -1;
    }

    // RTV用ディスクリプタヒープ作成
    {
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        desc.NumDescriptors = FrameCount;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

        hr = g_pDevice->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_pHeapRTV));
        if (FAILED(hr)) return -1;
    }

    // 各バッファをRTVとして登録
    {
        UINT incrementSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_CPU_DESCRIPTOR_HANDLE handle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();

        for (UINT i = 0; i < FrameCount; ++i) {
            hr = g_pSwapChain->GetBuffer(i, IID_PPV_ARGS(&g_pColorBuffer[i]));
            if (FAILED(hr)) return -1;

            g_pDevice->CreateRenderTargetView(g_pColorBuffer[i].Get(), nullptr, handle);
            handle.ptr += incrementSize;
        }
    }

    // コマンドアロケータ作成（フレームごとに1つ）
    {
        for (UINT i = 0; i < FrameCount; ++i) {
            hr = g_pDevice->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                IID_PPV_ARGS(&g_pCmdAllocator[i])
            );
            if (FAILED(hr)) return -1;
        }
    }

    // コマンドリスト作成
    {
        hr = g_pDevice->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            g_pCmdAllocator[0].Get(),
            nullptr,                  // 初期PSO(まだ無いのでnullptr)
            IID_PPV_ARGS(&g_pCmdList)
        );
        if (FAILED(hr)) return -1;

        g_pCmdList->Close();
    }

    // フェンス作成
    {
        hr = g_pDevice->CreateFence(
            0,
            D3D12_FENCE_FLAG_NONE,
            IID_PPV_ARGS(&g_pFence)
        );
        if (FAILED(hr)) return -1;

        // フェンスの値変化をCPUに通知するためのWindowsイベントオブジェクト
        g_FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        if (g_FenceEvent == nullptr) return -1;
    }

    // 成功したら0を返す
    return 0;
}

// 初回描画用
UINT g_FrameIndex = 0;
// ------------------------------------------------------------------------------------------------
// スクリーンをきれいに
// ------------------------------------------------------------------------------------------------
int ClearDrawScreen(const RECT* ClearRect = NULL)
{
    g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();

    g_pCmdAllocator[g_FrameIndex]->Reset();
    g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);

    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = g_pColorBuffer[g_FrameIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    g_pCmdList->ResourceBarrier(1, &barrier);

    UINT incrementSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE handle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += incrementSize * g_FrameIndex;

    g_pCmdList->OMSetRenderTargets(1, &handle, FALSE, nullptr);

    const float clearColor[4] = { 0.2f, 0.4f, 0.8f, 1.0f };
    g_pCmdList->ClearRenderTargetView(handle, clearColor, 0, nullptr);
    // ClearRectが指定された場合の部分クリアは、後で対応予定

    return 0;
}

int ScreenFlip(void)
{
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = g_pColorBuffer[g_FrameIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    g_pCmdList->ResourceBarrier(1, &barrier);

    g_pCmdList->Close();
    ID3D12CommandList* lists[] = { g_pCmdList.Get() };
    g_pQueue->ExecuteCommandLists(1, lists);

    g_pSwapChain->Present(1, 0);

    const UINT64 fenceValue = ++g_FenceCounter[g_FrameIndex];
    g_pQueue->Signal(g_pFence.Get(), fenceValue);
    if (g_pFence->GetCompletedValue() < fenceValue)
    {
        g_pFence->SetEventOnCompletion(fenceValue, g_FenceEvent);
        WaitForSingleObject(g_FenceEvent, INFINITE);
    }

    return 0;
}

// ------------------------------------------------------------------------------------------------
// メッセージ処理
// ------------------------------------------------------------------------------------------------
int ProcessMessage(void)
{
    glfwPollEvents();
    if (glfwWindowShouldClose(g_pWindow))
    {
        return -1;
    }
    else
    {
        return 0;
    }
}


// ------------------------------------------------------------------------------------------------
// 終了処理（DxLibのDxLib_End相当）
// ------------------------------------------------------------------------------------------------
void DX12Lib_End()
{
    glfwDestroyWindow(g_pWindow);
    glfwTerminate();
}


int main()
{
    // 必要ならInitより前にサイズ変更できる(呼ばなければ既定値1280x720)
    // DX12Lib_SetGraphMode(1920, 1080);

    if (DX12Lib_Init() != 0)
    {
        MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
        return -1;
    }
    MessageBoxW(nullptr, L"初期化に成功しました", L"DX12Lib", MB_OK);

    while (ProcessMessage() == 0)
    {
        ClearDrawScreen();
        // ここに毎フレームの処理(将来、DrawBox等の描画命令もここに挟める)

        ScreenFlip();
    }

    DX12Lib_End();
    return 0;
}