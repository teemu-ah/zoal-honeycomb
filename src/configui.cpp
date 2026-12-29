#include "configui.h"

#include <filesystem>
#include <utility>

#include "skyscript_c.h"
#include "xplm.h"

namespace zoal {
namespace {

// The window opens at this share of X-Plane's screen height.
constexpr double k_height_share = 0.75;
// Room kept free above the page, in boxels: X-Plane's menu bar plus the
// window's own title bar, which X-Plane draws above the page rectangle.
// Dragging the window higher hides the title bar under the menu, leaving
// nothing to drag it back by.
constexpr int k_top_reserve = 60;
// How often, in seconds, the window position is checked.
constexpr float k_clamp_interval = 0.25f;

}  // namespace

std::unique_ptr<ConfigUi> ConfigUi::Start(Logger& logger, const std::string& plugin_path,
                                          const DatarefAccessors& accessors,
                                          std::function<void()> on_profiles_changed) {
    const std::filesystem::path root(plugin_path);
    const std::string index = (root / "ui" / "index.html").string();
    std::error_code ec;
    if (!std::filesystem::exists(index, ec)) {
        logger.Warningf("In-sim configurator disabled: %s not found", index.c_str());
        return nullptr;
    }

    std::unique_ptr<ConfigUi> ui(
        new ConfigUi(logger, plugin_path, accessors, std::move(on_profiles_changed)));
    logger.Info("In-sim configurator available; browser initialization deferred until first opening");
    return ui;
}

ConfigUi::ConfigUi(Logger& logger, const std::string& plugin_path, const DatarefAccessors& accessors,
                   std::function<void()> on_profiles_changed)
    : logger_(logger), plugin_path_(plugin_path),
      api_(logger, plugin_path, accessors, std::move(on_profiles_changed)) {
    api_.reload();
}

ConfigUi::~ConfigUi() { stop(); }

bool ConfigUi::create_window() {
    const std::filesystem::path root(plugin_path_);
    logger_.Info("In-sim configurator: initializing browser on first opening");
    skyscript_set_log_prefix("[zoal-honeycomb skyscript]");
    skyscript_initialize();
    // Native separators: backslashes on Windows.
    skyscript_set_plugin_path(std::filesystem::path(root).make_preferred().string().c_str());
    skyscript_set_assets_path((root / "assets").make_preferred().string().c_str());

    const std::string homepage = file_url((root / "ui" / "index.html").generic_string());
    SkyScriptAppConfig config = skyscript_default_config();
    config.homepage = homepage.c_str();
    config.hide_addressbar = 1;
    config.width = 1200;
    config.height = 1200;
    const int screen_height = xplane::ScreenSize().second;
    if (screen_height > 0) config.height = static_cast<unsigned short>(screen_height * k_height_share);
    config.minimum_width = 900;

    app_ = skyscript_create_app_window("ZOAL Honeycomb", "app-zoal-honeycomb", &config);
    if (app_ == nullptr) {
        logger_.Error("In-sim configurator: SkyScript could not create a window; reopen Configurator to retry");
        skyscript_shutdown();
        return false;
    }

    for (const std::string& method : ConfigApi::methods()) {
        skyscript_app_on_message(app_, method.c_str(), &ConfigUi::OnMessage, this);
    }
    XPLMRegisterFlightLoopCallback(&ConfigUi::ClampLoop, k_clamp_interval, this);
    logger_.Infof("In-sim configurator: browser window created (%s)", homepage.c_str());
    return true;
}

void ConfigUi::stop() {
    if (stopped_) return;
    stopped_ = true;
    if (!app_) return;
    logger_.Info("In-sim configurator: shutting down browser");
    XPLMUnregisterFlightLoopCallback(&ConfigUi::ClampLoop, this);
    skyscript_shutdown();
    app_ = nullptr;
}

void ConfigUi::toggle() {
    if (stopped_) return;
    if (app_ && skyscript_app_is_visible(app_)) {
        skyscript_app_hide(app_);
        return;
    }
    // Pick up edits made on disk since the window was last open, and tell an
    // already-loaded page to refetch.
    api_.reload();
    if (!app_ && !create_window()) return;
    skyscript_app_show(app_, "");
    skyscript_app_post_message(app_, "profilesChanged", "{}");
}

void ConfigUi::set_active_profile(const std::string& file, const std::string& name) {
    const std::string payload = api_.set_active_profile(file, name);
    if (!stopped_ && app_) skyscript_app_post_message(app_, "activeProfileChanged", payload.c_str());
}

void ConfigUi::OnMessage(const char* channel, const char* payload, char** out_response, char** out_error,
                         void* user_data) {
    const ConfigApi::Reply reply =
        static_cast<ConfigUi*>(user_data)->api_.handle(channel, payload != nullptr ? payload : "");
    // SkyScript frees the reply, so it must come from its own heap.
    *(reply.ok ? out_response : out_error) = skyscript_strdup(reply.body.c_str());
}

float ConfigUi::ClampLoop(float, float, int, void* refcon) {
    static_cast<ConfigUi*>(refcon)->clamp();
    return k_clamp_interval;
}

// Keeps the window's title bar below X-Plane's menu bar.
void ConfigUi::clamp() {
    if (stopped_ || !app_ || !skyscript_app_is_visible(app_)) return;
    int left = 0, top = 0, right = 0, bottom = 0;
    if (!skyscript_app_get_geometry(app_, &left, &top, &right, &bottom)) return;
    const std::array<int, 4> current{left, top, right, bottom};
    const bool settled = current == last_geometry_;
    last_geometry_ = current;
    if (!settled) return;

    // The menu bar runs along the top of X-Plane's main window, whose global
    // coordinates span 0..width, 0..height. A window entirely on another
    // monitor is left alone.
    const auto [screen_width, screen_height] = xplane::ScreenSize();
    if (screen_height <= 0 || right <= 0 || left >= screen_width) return;
    const int max_top = screen_height - k_top_reserve;
    if (top > max_top) {
        const int shifted_bottom = bottom - (top - max_top);
        skyscript_app_set_geometry(app_, left, max_top, right, shifted_bottom);
        last_geometry_ = {left, max_top, right, shifted_bottom};
    }
}

}  // namespace zoal
