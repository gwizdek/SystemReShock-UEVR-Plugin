#include "dev_assets.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

#include <vector>

using namespace uevr;

namespace {

// Object paths to load; see dev_assets.hpp. Empty in commits.
const std::vector<const wchar_t*> kDevAssets = {
};

bool g_loaded = false;

} // anonymous namespace

void DevAssets::load() {
    if (g_loaded) return;
    g_loaded = true;
    for (const wchar_t* path : kDevAssets) {
        SDK::UObject* asset = PluginUtils::load_object(path);
        if (asset != nullptr && !PluginUtils::add_to_root(asset)) {
            API::get()->log_error("[dev_assets][load] Could not root %ls", path);
        }
    }
}
