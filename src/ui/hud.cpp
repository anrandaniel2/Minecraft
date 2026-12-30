#include "hud.hpp"

#include <cmath>
#include <sstream>

namespace obsidian {
namespace {
std::unique_ptr<Widget> sized(std::unique_ptr<Widget> w, float width, float height) {
    w->size_w = SizeSpec::px(width);
    w->size_h = SizeSpec::px(height);
    return w;
}
} // namespace

std::unique_ptr<Widget> build_hud(const Inventory& inventory, const HudState& state) {
    auto root = make_panel("hud");
    root->size_w = SizeSpec::fill();
    root->size_h = SizeSpec::fill();

    // Crosshair.
    auto crosshair = make_label("crosshair", "+");
    crosshair->anchor_from = AnchorPoint::Center;
    crosshair->anchor_to = AnchorPoint::Center;
    crosshair->size_w = SizeSpec::px(24);
    crosshair->size_h = SizeSpec::px(24);
    root->add_child(std::move(crosshair));

    // Hotbar: horizontal stack anchored bottom-center with 9 slots.
    auto hotbar = std::make_unique<Widget>();
    hotbar->id = "hotbar";
    hotbar->type = WidgetType::StackPanel;
    hotbar->type_name = "stack_panel";
    hotbar->stack_horizontal = true;
    hotbar->stack_spacing = 2.0f;
    hotbar->anchor_from = AnchorPoint::BottomMiddle;
    hotbar->anchor_to = AnchorPoint::BottomMiddle;
    hotbar->offset = {0.0f, -8.0f};
    hotbar->size_w = SizeSpec::px(9 * 48 + 8 * 2);
    hotbar->size_h = SizeSpec::px(48);
    for (size_t i = 0; i < Inventory::kHotbarSlots; ++i) {
        auto slot = make_panel("hotbar_" + std::to_string(i));
        slot->size_w = SizeSpec::px(48);
        slot->size_h = SizeSpec::px(48);
        slot->style = oreui_default_theme().panel;
        slot->styled = true;
        if (i == inventory.selected()) {
            slot->style.border = rgba(255, 255, 255, 255);
            slot->style.border.a = 255;
        }
        const ItemStack& stack = inventory.slot(i);
        if (!stack.empty()) {
            auto icon = make_label("icon", std::to_string(static_cast<int>(stack.count)));
            icon->anchor_from = AnchorPoint::BottomRight;
            icon->anchor_to = AnchorPoint::BottomRight;
            icon->offset = {-4.0f, -4.0f};
            icon->size_w = SizeSpec::px(32);
            icon->size_h = SizeSpec::px(16);
            slot->add_child(std::move(icon));
        }
        hotbar->add_child(std::move(slot));
    }
    root->add_child(std::move(hotbar));

    // Health / food line above the hotbar.
    std::ostringstream vitals;
    vitals << "HP " << static_cast<int>(std::lround(state.health)) << "/" 
           << static_cast<int>(std::lround(state.max_health)) << "  Food " << state.food;
    auto vitals_label = make_label("vitals", vitals.str());
    vitals_label->anchor_from = AnchorPoint::BottomMiddle;
    vitals_label->anchor_to = AnchorPoint::BottomMiddle;
    vitals_label->offset = {0.0f, -64.0f};
    vitals_label->size_w = SizeSpec::px(320);
    vitals_label->size_h = SizeSpec::px(20);
    root->add_child(std::move(vitals_label));

    if (state.debug_overlay) {
        std::ostringstream dbg;
        dbg << "Obsidian  XYZ: " << state.x << " / " << state.y << " / " << state.z
            << "  FPS: " << static_cast<int>(std::lround(state.fps));
        auto debug = make_label("debug", dbg.str());
        debug->anchor_from = AnchorPoint::TopLeft;
        debug->anchor_to = AnchorPoint::TopLeft;
        debug->offset = {8.0f, 8.0f};
        debug->size_w = SizeSpec::px(480);
        debug->size_h = SizeSpec::px(20);
        root->add_child(std::move(debug));
    }
    return root;
}

} // namespace obsidian
