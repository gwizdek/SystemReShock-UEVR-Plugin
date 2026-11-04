#include "uevr/API.hpp"

#include "SDK/Engine_classes.hpp"

#include "world_ui.hpp"
#include "world_ui_layer.hpp"

using namespace uevr;
using namespace SDK;

namespace {

WorldUiLayer s_layer;
// Set by begin_frame; the first update of the frame clears it. Both views of a frame see the
// same component positions, so one update per frame is enough.
bool s_frame_pending{ true };

}

int WorldUi::add(UWidgetComponent* component, AActor* host) {
    if (host == nullptr) {
        API::get()->log_error("[world_ui][add] No host for the layer");
        return -1;
    }
    if (s_layer.is_created() && s_layer.host() != host) {
        s_layer.destroy();
    }
    if (!s_layer.is_created() && !s_layer.create(host)) {
        return -1;
    }
    return s_layer.add(component);
}

void WorldUi::remove(int slot) {
    s_layer.remove(slot);
}

void WorldUi::set_tint(int slot, const FLinearColor& tint) {
    s_layer.set_tint(slot, tint);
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
}
