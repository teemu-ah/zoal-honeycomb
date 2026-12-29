#include "configui.h"
#include "skyscript_c.h"
#include "test_logger.h"
#include "xplm.h"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

namespace {

struct Browser {
    int initializes = 0;
    int creates = 0;
    int shutdowns = 0;
    int registers = 0;
    int unregisters = 0;
    int shows = 0;
    int posts = 0;
    bool visible = false;
    bool fail_create = false;
    struct Handler {
        SkyScriptMessageCallback callback;
        void* user;
    };
    std::map<std::string, Handler> handlers;
} browser;

struct Fixture {
    zoal_test::CapturingLogger logger;
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("zoal-configui-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    Fixture() {
        browser = Browser{};
        std::filesystem::create_directories(root / "ui");
        std::filesystem::create_directories(root / "profiles");
        std::ofstream(root / "ui" / "index.html") << "<div id=\"root\"></div>";
        std::ofstream(root / "profiles" / "default.yaml") << "metadata:\n  name: Default\n";
    }
    ~Fixture() { std::filesystem::remove_all(root); }
    std::unique_ptr<zoal::ConfigUi> start() {
        return zoal::ConfigUi::Start(logger, root.string(), {}, {});
    }
};

void test_lazy_creation_and_cached_profile() {
    Fixture fx;
    auto ui = fx.start();
    assert(ui && browser.initializes == 0 && browser.creates == 0 && browser.registers == 0);
    ui->set_active_profile("C172.yaml", "Cessna");
    assert(browser.posts == 0);
    ui->toggle();
    assert(browser.initializes == 1 && browser.creates == 1 && browser.registers == 1);
    assert(browser.shows == 1 && browser.visible);
    const auto handler = browser.handlers.at("GetActiveProfile");
    char* response = nullptr;
    char* error = nullptr;
    handler.callback("GetActiveProfile", "[]", &response, &error, handler.user);
    assert(!error && response);
    assert(std::string(response) == R"({"file":"C172.yaml","name":"Cessna"})");
    std::free(response);
    ui->toggle();
    assert(!browser.visible);
    ui->toggle();
    assert(browser.visible && browser.creates == 1 && browser.initializes == 1);
    ui->stop();
    ui->stop();
    ui->toggle();
    ui.reset();
    assert(browser.shutdowns == 1 && browser.unregisters == 1 && browser.shows == 2);
}

void test_stop_without_browser() {
    Fixture fx;
    auto ui = fx.start();
    ui->stop();
    ui->toggle();
    ui.reset();
    assert(browser.initializes == 0 && browser.shutdowns == 0 && browser.unregisters == 0);
}

void test_failed_creation_can_retry() {
    Fixture fx;
    auto ui = fx.start();
    browser.fail_create = true;
    ui->toggle();
    assert(browser.initializes == 1 && browser.shutdowns == 1);
    assert(browser.registers == 0 && browser.shows == 0);
    bool logged = false;
    for (const auto& message : fx.logger.snapshot()) {
        if (message.find("could not create a window") != std::string::npos) logged = true;
    }
    assert(logged);
    browser.fail_create = false;
    ui->toggle();
    assert(browser.initializes == 2 && browser.creates == 2 && browser.shows == 1);
    ui.reset();
    assert(browser.shutdowns == 2 && browser.unregisters == 1);
}

}  // namespace

extern "C" {
void skyscript_set_log_prefix(const char*) {}
void skyscript_initialize() { ++browser.initializes; }
void skyscript_shutdown() { ++browser.shutdowns; browser.handlers.clear(); }
void skyscript_set_plugin_path(const char*) {}
void skyscript_set_assets_path(const char*) {}
SkyScriptAppConfig skyscript_default_config() { return {}; }
SkyScriptApp skyscript_create_app_window(const char*, const char*, const SkyScriptAppConfig*) {
    ++browser.creates;
    return browser.fail_create ? nullptr : &browser;
}
void skyscript_app_on_message(SkyScriptApp app, const char* channel,
                             SkyScriptMessageCallback callback, void* user) {
    assert(app == &browser);
    browser.handlers.emplace(channel, Browser::Handler{callback, user});
}
int skyscript_app_is_visible(SkyScriptApp app) { assert(app == &browser); return browser.visible; }
void skyscript_app_hide(SkyScriptApp app) { assert(app == &browser); browser.visible = false; }
void skyscript_app_show(SkyScriptApp app, const char*) {
    assert(app == &browser);
    ++browser.shows;
    browser.visible = true;
}
void skyscript_app_post_message(SkyScriptApp app, const char*, const char*) {
    assert(app == &browser);
    ++browser.posts;
}
char* skyscript_strdup(const char* value) {
    const auto length = std::strlen(value) + 1;
    char* result = static_cast<char*>(std::malloc(length));
    assert(result);
    std::memcpy(result, value, length);
    return result;
}
int skyscript_app_get_geometry(SkyScriptApp, int*, int*, int*, int*) { return 0; }
void skyscript_app_set_geometry(SkyScriptApp, int, int, int, int) {}
void XPLMGetScreenSize(int* width, int* height) { *width = 1920; *height = 1080; }
void XPLMRegisterFlightLoopCallback(XPLMFlightLoop_f, float, void*) { ++browser.registers; }
void XPLMUnregisterFlightLoopCallback(XPLMFlightLoop_f, void*) { ++browser.unregisters; }
}

int main() {
    test_lazy_creation_and_cached_profile();
    test_stop_without_browser();
    test_failed_creation_can_retry();
    std::puts("configui_test: OK");
}
