// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// The included upstream backend retains its own licence and notices.
#include "dx12_safety.hpp"
#define IM_ASSERT(expression) ::bsx::overlay::backend_check(!!(expression), "ImGui DX12: " #expression)
// Expand an upstream ::WaitForSingleObject call to ::bsx::overlay::backend_wait.
#define WaitForSingleObject bsx::overlay::backend_wait
#define CreateDXGIFactory1 bsx::overlay::backend_create_factory
#include <imgui_impl_dx12.cpp>
#undef CreateDXGIFactory1
#undef WaitForSingleObject
#undef IM_ASSERT
