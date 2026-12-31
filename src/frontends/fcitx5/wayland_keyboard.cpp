#include "wayland_keyboard.h"
#include "clak-vk.h"
#include "platform/log.h"
#include "platform/text_utils.h"
#include <algorithm>
#include <fcitx-utils/event.h>

#include <fcitx-module/wayland/wayland_public.h>
#include <fcitx/addonmanager.h>
#include <fcitx/instance.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>
#include <xkbcommon/xkbcommon.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace clak::vk {
namespace {
// A fixed keymap: the compositor may publish it to other clients. Never put
// typed words or a dynamically selected subset of their characters in it.
constexpr std::u32string_view alphabet =
    U"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
    U"àáảãạăằắẳẵặâầấẩẫậèéẻẽẹêềếểễệìíỉĩịòóỏõọôồốổỗộơờớởỡợùúủũụưừứửữựỳýỷỹỵđ"
    U"ÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬÈÉẺẼẸÊỀẾỂỄỆÌÍỈĨỊÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢÙÚỦŨỤƯỪỨỬỮỰỲÝỶỸỴĐ";
// Hyprland can drop a press whose evdev code is still held on another
// keyboard. Reserve the letter and digit rows for Telex and VNI rollover.
// Use punctuation and keypad keys with two levels per group. Mod3 selects
// the second level without sending Shift, Ctrl, Alt or Super to the client.
constexpr uint32_t slots[] = {12, 13, 26, 27, 39, 40, 41, 43, 51, 52, 53, 55,
                              71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82};
constexpr uint32_t mod3 = 1u << 5;
constexpr size_t groupSize = 2 * std::size(slots);
static_assert(alphabet.size() <= 4 * groupSize);

std::string buildMap() {
    std::string codes = "xkb_keymap { xkb_keycodes \"clak\" {minimum=8; maximum=255; <BKSP>=22;";
    std::string symbols = "xkb_symbols \"clak\" { key <BKSP> { [ BackSpace ] };";
    for (size_t i = 0; i < std::size(slots); ++i) {
        const auto name = "<V" + std::to_string(i) + ">";
        codes += name + "=" + std::to_string(slots[i] + 8) + ";";
        symbols += "key " + name + " { type=\"CLAK\"";
        for (size_t n = i; n < alphabet.size(); n += groupSize) {
            symbols += ",[";
            for (size_t level : {n, n + std::size(slots)}) {
                if (level >= alphabet.size()) break;
                char sym[64];
                if (xkb_keysym_get_name(xkb_utf32_to_keysym(alphabet[level]), sym, sizeof(sym)) <= 0)
                    return {};
                if (level != n) symbols += ",";
                symbols += sym;
            }
            symbols += "]";
        }
        symbols += "};";
    }
    return codes +
           "};xkb_types \"clak\" {type \"ONE_LEVEL\" {modifiers=None;};"
           "type \"CLAK\" {modifiers=Mod3; map[Mod3]=Level2;};};"
           "xkb_compatibility \"clak\" {};" +
           symbols + "};};";
}

struct Connection {
    wl_display* display;
    fcitx::FocusGroup* group;
    wl_registry* registry;
    wl_seat* seat = nullptr;
    zwp_virtual_keyboard_manager_v1* manager = nullptr;
    zwp_virtual_keyboard_v1* keyboard = nullptr;
    wl_callback* sync = nullptr;
    wl_callback* barrier = nullptr;
    std::shared_ptr<bool> receipt;
    uint64_t nextStamp = 0;

    void fence() {
        if (barrier) wl_callback_destroy(barrier);
        *receipt = false;
        barrier = wl_display_sync(display);
        static const wl_callback_listener done = {[](void* data, wl_callback* cb, uint32_t) {
            auto& c = *static_cast<Connection*>(data);
            wl_callback_destroy(cb);
            c.barrier = nullptr;
            *c.receipt = true;
        }};
        if (barrier && wl_callback_add_listener(barrier, &done, this)) {
            wl_callback_destroy(barrier);
            barrier = nullptr;
        }
    }

    void send(Delivery& d, size_t end, uint64_t now) {
        nextStamp = std::max(nextStamp, now / 1000);
        uint32_t group = 0, mods = 0;
        zwp_virtual_keyboard_v1_modifiers(keyboard, mods, 0, 0, group);
        while (d.next < end) {
            const auto key = d.keys[d.next++];
            if (group != key.group || mods != key.mods) {
                group = key.group;
                mods = key.mods;
                zwp_virtual_keyboard_v1_modifiers(keyboard, mods, 0, 0, group);
            }
            zwp_virtual_keyboard_v1_key(keyboard, nextStamp++, key.code, WL_KEYBOARD_KEY_STATE_PRESSED);
            zwp_virtual_keyboard_v1_key(keyboard, nextStamp++, key.code, WL_KEYBOARD_KEY_STATE_RELEASED);
        }
        if (group || mods) zwp_virtual_keyboard_v1_modifiers(keyboard, 0, 0, 0, 0);
    }

    uint32_t seatId = 0, managerId = 0, inputMethodId = 0;
    bool disabled = false;

    Connection(wl_display* d, fcitx::FocusGroup* g)
        : display(d), group(g), registry(wl_display_get_registry(d)) {
        static const wl_registry_listener listener = {
            [](void* data, wl_registry* reg, uint32_t id, const char* name, uint32_t) {
                auto& c = *static_cast<Connection*>(data);
                if (!strcmp(name, "wl_seat")) {
                    if (c.seat) {
                        c.disabled = true;
                        return;
                    }
                    c.seatId = id;
                    c.seat = static_cast<wl_seat*>(wl_registry_bind(reg, id, &wl_seat_interface, 1));
                    static const wl_seat_listener seatListener = {[](void*, wl_seat*, uint32_t) {}, nullptr};
                    if (c.seat)
                        wl_seat_add_listener(c.seat, &seatListener, nullptr);
                } else if (!strcmp(name, "zwp_input_method_manager_v2")) {
                    c.inputMethodId = id;
                } else if (!strcmp(name, "zwp_virtual_keyboard_manager_v1")) {
                    c.managerId = id;
                    c.manager = static_cast<zwp_virtual_keyboard_manager_v1*>(
                        wl_registry_bind(reg, id, &zwp_virtual_keyboard_manager_v1_interface, 1));
                }
                if (c.inputMethodId && c.manager && c.seat && !c.keyboard)
                    c.ready();
            },
            [](void* data, wl_registry*, uint32_t id) {
                auto& c = *static_cast<Connection*>(data);
                if (id == c.seatId || id == c.managerId || id == c.inputMethodId)
                    c.disabled = true;
            }};
        if (registry)
            wl_registry_add_listener(registry, &listener, this);
    }

    ~Connection() {
        if (barrier) wl_callback_destroy(barrier);
        if (sync)
            wl_callback_destroy(sync);
        if (keyboard)
            zwp_virtual_keyboard_v1_destroy(keyboard);
        if (manager)
            zwp_virtual_keyboard_manager_v1_destroy(manager);
        if (seat)
            wl_seat_destroy(seat);
        if (registry)
            wl_registry_destroy(registry);
    }

    bool ready() {
        if (disabled || !inputMethodId || !seat || !manager || wl_display_get_error(display))
            return false;
        if (keyboard)
            return !sync;
        const auto& map = keymap();
        if (map.empty())
            return false;
        const int fd = memfd_create("clak-vk", MFD_CLOEXEC);
        if (fd < 0)
            return false;
        const size_t len = map.size() + 1;
        if (write(fd, map.c_str(), len) == static_cast<ssize_t>(len)) {
            keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(manager, seat);
            if (keyboard) {
                zwp_virtual_keyboard_v1_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, len);
                sync = wl_display_sync(display);
                static const wl_callback_listener done = {[](void* data, wl_callback* cb, uint32_t) {
                    wl_callback_destroy(cb);
                    static_cast<Connection*>(data)->sync = nullptr;
                    utils::clakLog("[VK] keymap dispatched");
                }};
                if (!sync || wl_callback_add_listener(sync, &done, this))
                    disabled = true;
            }
        }
        close(fd);
        // Let Fcitx dispatch the sync callback. Never nest a Wayland roundtrip.
        return false;
    }
};
} // namespace

const std::string& keymap() {
    static const auto map = buildMap();
    return map;
}

std::vector<Stroke> plan(size_t erased, const std::string& text) {
    if (!erased || erased > 16 || text.empty() || text.size() > 64 || !fcitx::utf8::validate(text))
        return {};
    std::vector<Stroke> keys(erased, Stroke{14, 0});
    auto it = text.begin();
    while (it != text.end()) {
        uint32_t cp;
        it = fcitx::utf8::getNextChar(it, text.end(), &cp);
        const auto index = alphabet.find(cp);
        if (index == alphabet.npos || keys.size() >= 32)
            return {};
        keys.push_back({slots[index % std::size(slots)], static_cast<uint32_t>(index / groupSize),
                        index % groupSize >= std::size(slots) ? mod3 : 0u});
    }
    return keys;
}

struct Keyboard::Impl {
    Connection* forContext(fcitx::InputContext& ic) const {
        if (!ic.frontend() || !ic.hasFocus() || !ic.focusGroup() ||
            std::string_view(ic.frontend()) != "wayland_v2")
            return nullptr;
        for (const auto& item : connections) {
            auto& c = *item.second;
            if (c.group == ic.focusGroup() && c.ready()) return &c;
        }
        return nullptr;
    }

    std::unordered_map<wl_display*, std::unique_ptr<Connection>> connections;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::WaylandConnectionCreated>> created;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::WaylandConnectionClosed>> closed;
};

Keyboard::Keyboard(fcitx::Instance* instance) {
    const char* mode = getenv("CLAK_WAYLAND_VK");
    if (mode && strcmp(mode, "1"))
        return;
    auto* wayland = instance->addonManager().addon("wayland", false);
    if (!wayland)
        return;
    impl_ = std::make_unique<Impl>();
    impl_->created = wayland->call<fcitx::IWaylandModule::addConnectionCreatedCallback>(
        [this](const std::string&, wl_display* display, fcitx::FocusGroup* group) {
            impl_->connections[display] = std::make_unique<Connection>(display, group);
        });
    impl_->closed = wayland->call<fcitx::IWaylandModule::addConnectionClosedCallback>(
        [this](const std::string&, wl_display* display) { impl_->connections.erase(display); });
}
Keyboard::~Keyboard() = default;

bool Keyboard::available(fcitx::InputContext& ic) const {
    return impl_ && impl_->forContext(ic);
}

bool Keyboard::replace(fcitx::InputContext& ic, ClakSession* session, uint64_t now, ime::EditWait& wait,
                       Delivery& delivery) {
    auto* connection = impl_ ? impl_->forContext(ic) : nullptr;
    if (!connection || delivery.pending()) return false;
    const auto count = clak_session_expected_backspaces(session);
    if (count < 2) return false;
    const std::string replacement = clak_session_pending_commit(session);
    auto keys = plan(count - 1, replacement);
    const auto& before = ic.surroundingText();
    const bool trusted = before.isValid() && before.cursor() == before.anchor() &&
        clak_session_matches_keyboard_suffix(session,
            before.text().substr(0, utils::utf8ByteOffset(before.text(), before.cursor())).c_str());
    if (keys.empty() || !clak_session_take_keyboard_edit(session, count - 1)) return false;

    wait.startKeyboard(before, count - 1, replacement, now, trusted);
    if (connection->barrier) {
        wl_callback_destroy(connection->barrier);
        connection->barrier = nullptr;
    }
    delivery.keys = std::move(keys);
    delivery.synced = connection->receipt = std::make_shared<bool>(true);
    advance(ic, wait, delivery, now, false);
    return true;
}

uint64_t Keyboard::advance(fcitx::InputContext& ic, ime::EditWait& wait, Delivery& d, uint64_t now, bool flush) {
    if (!d.pending()) return 0;
    auto* c = impl_->forContext(ic);
    if (!c || c->receipt != d.synced) {
        d = {};
        wait.cancel();
        wait.syncFailed();
        return 0;
    }
    // Leave Fcitx in charge of dispatching Wayland. A late callback can
    // acknowledge only its own batch, never a replacement in a new field.
    if (!flush && !*d.synced) {
        if (now < d.timeout && c->barrier) return std::min<uint64_t>(1000, d.timeout - now);
        if (c->barrier) wait.syncLate();
        else wait.syncFailed();
        flush = true;
    }
    if (!flush && now < d.resume) return d.resume - now;
    if (d.next == d.keys.size()) {
        d = {};
        return 0;
    }
    // Coalesce adjacent strokes unless the field has shown a specific
    // failure at their boundary. Only the final batch needs a sync callback.
    size_t end = d.keys.size();
    uint32_t gap = 0;
    if (!flush) {
        for (size_t i = d.next + 1; i < end; ++i) {
            gap = wait.gapAfter(i, end);
            if (gap) {
                end = i;
                break;
            }
        }
    }
    c->send(d, end, now);
    const bool last = d.next == d.keys.size();
    if (last) wait.sent(now);
    if (flush) {
        d = {};
        return 0;
    }
    if (last) {
        c->fence();
        d.timeout = now + 20000;
    }
    d.resume = now + gap;
    return last ? 1000 : d.resume - now;
}
} // namespace clak::vk
