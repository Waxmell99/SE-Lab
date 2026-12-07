// Copyright 2026 SE-Lab Second-Hand Trading System
#define NOMINMAX
#include <d3d11.h>
#include <tchar.h>
#include <windows.h>

#include <cstdio>
#include <string>

#include "imgui/backends/imgui_impl_dx11.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/imgui.h"
#include "secondhand/gui/app_gui.h"
#include "secondhand/service/app_context.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd,
                                                             UINT msg,
                                                             WPARAM wParam,
                                                             LPARAM lParam);

namespace {

ID3D11Device* g_pd3d_device = nullptr;
ID3D11DeviceContext* g_pd3d_device_context = nullptr;
IDXGISwapChain* g_pswap_chain = nullptr;
ID3D11RenderTargetView* g_main_render_target_view = nullptr;
UINT g_resize_width = 0;
UINT g_resize_height = 0;

void CreateRenderTarget() {
  ID3D11Texture2D* back_buffer = nullptr;
  g_pswap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer));
  if (back_buffer != nullptr) {
    g_pd3d_device->CreateRenderTargetView(back_buffer, nullptr,
                                          &g_main_render_target_view);
    back_buffer->Release();
  }
}

void CleanupRenderTarget() {
  if (g_main_render_target_view != nullptr) {
    g_main_render_target_view->Release();
    g_main_render_target_view = nullptr;
  }
}

bool CreateDeviceD3D(HWND hwnd) {
  DXGI_SWAP_CHAIN_DESC sd{};
  sd.BufferCount = 2;
  sd.BufferDesc.Width = 0;
  sd.BufferDesc.Height = 0;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferDesc.RefreshRate.Numerator = 60;
  sd.BufferDesc.RefreshRate.Denominator = 1;
  sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow = hwnd;
  sd.SampleDesc.Count = 1;
  sd.SampleDesc.Quality = 0;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

  UINT create_device_flags = 0;
  D3D_FEATURE_LEVEL feature_level;
  const D3D_FEATURE_LEVEL feature_level_array[2] = {
      D3D_FEATURE_LEVEL_11_0,
      D3D_FEATURE_LEVEL_10_0,
  };
  HRESULT res = D3D11CreateDeviceAndSwapChain(
      nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, create_device_flags,
      feature_level_array, 2, D3D11_SDK_VERSION, &sd, &g_pswap_chain,
      &g_pd3d_device, &feature_level, &g_pd3d_device_context);
  if (res == DXGI_ERROR_UNSUPPORTED) {
    res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_WARP, nullptr, create_device_flags,
        feature_level_array, 2, D3D11_SDK_VERSION, &sd, &g_pswap_chain,
        &g_pd3d_device, &feature_level, &g_pd3d_device_context);
  }
  if (res != S_OK) {
    return false;
  }
  CreateRenderTarget();
  return true;
}

void CleanupDeviceD3D() {
  CleanupRenderTarget();
  if (g_pswap_chain != nullptr) {
    g_pswap_chain->Release();
    g_pswap_chain = nullptr;
  }
  if (g_pd3d_device_context != nullptr) {
    g_pd3d_device_context->Release();
    g_pd3d_device_context = nullptr;
  }
  if (g_pd3d_device != nullptr) {
    g_pd3d_device->Release();
    g_pd3d_device = nullptr;
  }
}

LRESULT WINAPI WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
    return true;
  }
  switch (msg) {
    case WM_SIZE:
      if (wparam == SIZE_MINIMIZED) return 0;
      g_resize_width = static_cast<UINT>(LOWORD(lparam));
      g_resize_height = static_cast<UINT>(HIWORD(lparam));
      return 0;
    case WM_SYSCOMMAND:
      if ((wparam & 0xfff0) == SC_KEYMENU) return 0;
      break;
    case WM_DESTROY:
      ::PostQuitMessage(0);
      return 0;
  }
  return ::DefWindowProcW(hwnd, msg, wparam, lparam);
}

}  // namespace

int main() {
  secondhand::AppContext app_ctx("secondhand.db", "backups");
  std::string db_err;
  if (!app_ctx.Initialize(&db_err)) {
    std::fprintf(stderr, "Failed to initialize database: %s\n", db_err.c_str());
    return 1;
  }
  app_ctx.SeedDemoDataIfEmpty();

  WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L,
                    GetModuleHandle(nullptr), nullptr, nullptr, nullptr,
                    nullptr, L"SecondHandTradingSystemWnd", nullptr};
  ::RegisterClassExW(&wc);
  HWND hwnd = ::CreateWindowW(
      wc.lpszClassName, L"拾物集 - 校园二手交易系统 (SE-Lab 3)",
      WS_OVERLAPPEDWINDOW, 100, 60, 1280, 820, nullptr, nullptr, wc.hInstance,
      nullptr);

  if (!CreateDeviceD3D(hwnd)) {
    CleanupDeviceD3D();
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 1;
  }

  ::ShowWindow(hwnd, SW_SHOWDEFAULT);
  ::UpdateWindow(hwnd);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  // Load Windows Microsoft YaHei for crisp Chinese UI rendering.
  const char* font_candidates[] = {
      "C:\\Windows\\Fonts\\msyh.ttc",
      "C:\\Windows\\Fonts\\simhei.ttf",
      "C:\\Windows\\Fonts\\simsun.ttc",
  };
  for (const char* font_path : font_candidates) {
    FILE* fp = std::fopen(font_path, "rb");
    if (fp != nullptr) {
      std::fclose(fp);
      io.Fonts->AddFontFromFileTTF(font_path, 18.0f, nullptr,
                                   io.Fonts->GetGlyphRangesChineseFull());
      break;
    }
  }

  secondhand::ui::ApplyBrandTheme();
  ImGui_ImplWin32_Init(hwnd);
  ImGui_ImplDX11_Init(g_pd3d_device, g_pd3d_device_context);

  secondhand::SecondHandGuiApp gui_app(&app_ctx);

  bool done = false;
  const float clear_color[4] = {0.957f, 0.965f, 0.973f, 1.0f};
  while (!done) {
    MSG msg;
    while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
      ::TranslateMessage(&msg);
      ::DispatchMessage(&msg);
      if (msg.message == WM_QUIT) {
        done = true;
      }
    }
    if (done) break;

    if (g_resize_width != 0 && g_resize_height != 0) {
      CleanupRenderTarget();
      g_pswap_chain->ResizeBuffers(0, g_resize_width, g_resize_height,
                                   DXGI_FORMAT_UNKNOWN, 0);
      g_resize_width = 0;
      g_resize_height = 0;
      CreateRenderTarget();
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    gui_app.RenderFrame();

    ImGui::Render();
    g_pd3d_device_context->OMSetRenderTargets(1, &g_main_render_target_view,
                                              nullptr);
    g_pd3d_device_context->ClearRenderTargetView(g_main_render_target_view,
                                                 clear_color);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    g_pswap_chain->Present(1, 0);
  }

  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  CleanupDeviceD3D();
  ::DestroyWindow(hwnd);
  ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
  return 0;
}
