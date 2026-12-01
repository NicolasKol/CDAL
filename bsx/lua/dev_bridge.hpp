// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <memory>

namespace bsx::lua {
struct Runtime;

class DevBridge {
public:
    virtual ~DevBridge() = default;
    virtual void drain(Runtime& rt) = 0;
    virtual void stop() = 0;
};

std::unique_ptr<DevBridge> start_dev_bridge(Runtime& rt);
}  // namespace bsx::lua
