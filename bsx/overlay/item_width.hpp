// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <algorithm>
#include <cmath>

namespace bsx::overlay {
// Keep a right-labeled ImGui widget's frame width small enough that its visible
// right-side label fits inside avail_x without clipping past the panel, child,
// or table column border. Returns planned_w unchanged when no overflow occurs,
// and keeps a usable minimum frame width on very narrow panes.
inline float fit_labeled_width(float planned_w, float avail_x, float label_w, float inner_spacing) noexcept {
    if (!std::isfinite(planned_w) || !std::isfinite(avail_x) ||
        !std::isfinite(label_w) || !std::isfinite(inner_spacing)) {
        return planned_w;
    }
    if (label_w <= 0.0f || avail_x <= 0.0f) return planned_w;
    const float spacing = inner_spacing > 0.0f ? inner_spacing : 0.0f;
    const float max_w = std::floor(avail_x - label_w - spacing);
    if (planned_w <= max_w) return planned_w;
    const float min_frame = std::floor((std::max)(1.0f, (std::min)(96.0f, avail_x * 0.35f)));
    const float fitted = (std::max)(max_w, min_frame);
    return (std::min)(planned_w, fitted);
}
}
