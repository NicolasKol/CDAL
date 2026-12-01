// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/ui.h>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace bsx::overlay {
struct NativeUiWidget {
    uint64_t widget_id = 0;
    uint32_t kind = BSX_OVERLAY_UI_TEXT;
    bool bool_value = false;
    float float_value = 0.0f, min_value = 0.0f, max_value = 1.0f;
    int32_t int_value = 0, item_count = 0;
    char label[BSX_OVERLAY_UI_MAX_TEXT]{};
    char text_value[BSX_OVERLAY_UI_MAX_TEXT]{};
    char items_nul[BSX_OVERLAY_UI_MAX_ITEMS]{};
};

struct NativeUiPanel {
    uint64_t panel_id = 0;
    char owner[BSX_OVERLAY_UI_MAX_TEXT]{};
    char title[BSX_OVERLAY_UI_MAX_TEXT]{};
    std::vector<NativeUiWidget> widgets;
};

struct NativeUiAction {
    uint64_t panel_id = 0, widget_id = 0;
    uint32_t kind = 0;
    bool bool_value = false;
    float float_value = 0.0f;
    int32_t int_value = 0;
    std::string text_value;
};

class NativeUiStore {
public:
    using DeferFn = bool (*)(void* user) noexcept;

    NativeUiStore();
    bsx_overlay_ui_service_v1* service() noexcept { return &api_; }
    void set_defer(DeferFn fn, void* user) noexcept;

    bsx_result create_panel(const char* owner, const char* title, uint64_t* out_panel_id);
    bsx_result remove_panel(uint64_t panel_id);
    bsx_result clear_panel(uint64_t panel_id);
    bsx_result add_widget(uint64_t panel_id, uint32_t kind, const char* label,
                          const char* text_value, const char* items_nul,
                          bool bool_value, float float_value, float min_value, float max_value,
                          int32_t int_value, bsx_overlay_ui_action_fn callback, void* user,
                          uint64_t* out_widget_id);
    bsx_result set_text(uint64_t panel_id, uint64_t widget_id, const char* text);
    bsx_result set_value(uint64_t panel_id, uint64_t widget_id, uint8_t bool_value,
                         float float_value, int32_t int_value);

    std::vector<NativeUiPanel> snapshot();
    void enqueue_action(const NativeUiAction& action);
    bool has_pending() const;
    void dispatch_pending();

private:
    struct WidgetRecord {
        NativeUiWidget data;
        bsx_overlay_ui_action_fn callback = nullptr;
        void* user = nullptr;
    };
    struct PanelRecord {
        uint64_t panel_id = 0;
        char owner[BSX_OVERLAY_UI_MAX_TEXT]{};
        char title[BSX_OVERLAY_UI_MAX_TEXT]{};
        std::vector<WidgetRecord> widgets;
    };

    PanelRecord* find_panel(uint64_t panel_id);
    WidgetRecord* find_widget(PanelRecord& panel, uint64_t widget_id);

    mutable std::mutex mutex_;
    std::vector<PanelRecord> panels_;
    std::vector<NativeUiAction> pending_;
    uint64_t next_id_ = 1;
    DeferFn defer_fn_ = nullptr;
    void* defer_user_ = nullptr;
    std::atomic<bool> defer_queued_{false};
    bsx_overlay_ui_service_v1 api_{};
};
} // namespace bsx::overlay
