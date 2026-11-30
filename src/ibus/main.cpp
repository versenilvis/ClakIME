#include "ibus/ibus_engine.h"
#include "utils/log.h"
#include <ibus.h>
#include <cstdio>
#include <cstring>

namespace {

void onIbusDisconnected(IBusBus*, gpointer) {
    clak::utils::clakLog("ibus: disconnected from ibus-daemon, quitting");
    ibus_quit();
}

} // namespace

int main(int argc, char* argv[]) {
    bool ibus_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--ibus") == 0) {
            ibus_mode = true;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::printf("Usage: ibus-engine-clak [--ibus]\n");
            return 0;
        }
    }

    ibus_init();
    IBusBus* bus = ibus_bus_new();
    if (!bus || !ibus_bus_is_connected(bus)) {
        std::fprintf(stderr, "ibus-engine-clak: failed to connect to ibus-daemon\n");
        return 1;
    }

    g_signal_connect(bus, "disconnected", G_CALLBACK(onIbusDisconnected), nullptr);

    clak::ibus_fe::ClakIbusRuntime::instance().init();

    IBusFactory* factory = ibus_factory_new(ibus_bus_get_connection(bus));
    ibus_factory_add_engine(factory, "clak", CLAK_TYPE_IBUS_ENGINE);

    if (ibus_mode) {
        ibus_bus_request_name(bus, "org.freedesktop.IBus.Clak", 0);
    } else {
        IBusComponent* component = ibus_component_new(
            "org.freedesktop.IBus.Clak",
            "Vietnamese input method Clak",
            "0.9.4",
            "GPL-3.0-or-later",
            "Clak Contributors",
            "https://github.com/versenilvis/ClakIME",
            "",
            "clak");
        ibus_component_add_engine(
            component,
            ibus_engine_desc_new(
                "clak",
                "Clak Vietnamese",
                "Fast and stable Vietnamese input method for Linux",
                "vi",
                "GPL-3.0-or-later",
                "Clak Contributors",
                "org.fcitx.Fcitx5.clak",
                "us"));
        ibus_bus_register_component(bus, component);
        g_object_unref(component);
    }

    ibus_main();

    clak::ibus_fe::ClakIbusRuntime::instance().shutdown();
    g_object_unref(factory);
    g_object_unref(bus);
    return 0;
}
