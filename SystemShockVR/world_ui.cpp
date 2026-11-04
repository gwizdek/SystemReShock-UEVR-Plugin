#include "uevr/API.hpp"

#include <algorithm>
#include <vector>

#include "SDK/Engine_classes.hpp"
#include "SDK/UMG_classes.hpp"

#include "imgui/imgui.h"

#include "world_ui.hpp"
#include "world_ui_layer.hpp"

using namespace uevr;
using namespace SDK;

namespace {

struct Entry {
    UWidgetComponent* component{ nullptr };
    FLinearColor tint{ 1.f, 1.f, 1.f, 1.f };
};

WorldUiLayer s_layer;
std::vector<Entry> s_entries;
AActor* s_host{ nullptr };
// False keeps every component in the scene, as the game draws it, for comparison.
bool s_enabled{ true };
// Set by begin_frame; the first update of the frame clears it. Both views of a frame see the
// same component positions, so one update per frame is enough.
bool s_frame_pending{ true };

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

Entry* find_entry(UWidgetComponent* component) {
    for (Entry& entry : s_entries) {
        if (entry.component == component) return &entry;
    }
    return nullptr;
}

bool ensure_layer(AActor* host) {
    if (s_layer.is_created() && s_layer.host() != host) {
        s_layer.destroy();
    }
    return s_layer.is_created() || s_layer.create(host);
}

bool add_to_layer(const Entry& entry) {
    const int slot = s_layer.add(entry.component);
    if (slot < 0) return false;
    s_layer.set_tint(slot, entry.tint);
    return true;
}

void drop_missing_components() {
    std::erase_if(s_entries, [](const Entry& entry) { return !exists(entry.component); });
}

// Puts every remembered component into the layer again, after the checkbox switched it back on.
void rebuild() {
    drop_missing_components();
    if (s_entries.empty() || !exists(s_host) || !ensure_layer(s_host)) {
        return;
    }
    for (const Entry& entry : s_entries) {
        add_to_layer(entry);
    }
}

}

bool WorldUi::add(UWidgetComponent* component, AActor* host) {
    if (component == nullptr || host == nullptr) {
        API::get()->log_error("[world_ui][add] Missing component or host (component=0x%p host=0x%p)", component, host);
        return false;
    }
    if (find_entry(component) == nullptr) {
        s_entries.push_back({ component });
    }
    s_host = host;
    if (!s_enabled || !ensure_layer(host)) {
        return false;
    }
    return add_to_layer(*find_entry(component));
}

void WorldUi::remove(UWidgetComponent* component) {
    s_layer.remove(s_layer.find(component));
    std::erase_if(s_entries, [component](const Entry& entry) { return entry.component == component; });
}

void WorldUi::set_tint(UWidgetComponent* component, const FLinearColor& tint) {
    Entry* entry = find_entry(component);
    if (entry == nullptr) {
        return;
    }
    entry->tint = tint;
    s_layer.set_tint(s_layer.find(component), tint);
}

void WorldUi::begin_frame() {
    s_frame_pending = true;
}

void WorldUi::update() {
    if (!s_frame_pending) {
        return;
    }
    s_frame_pending = false;
    s_layer.update();
}

void WorldUi::reset() {
    s_layer.forget();
    s_entries.clear();
    s_host = nullptr;
}

void WorldUi::draw_debug() {
    if (!ImGui::Checkbox("World UI after DLSS (post-process layer)", &s_enabled)) {
        return;
    }
    if (s_enabled) {
        rebuild();
    }
    else {
        s_layer.destroy();
    }
}
