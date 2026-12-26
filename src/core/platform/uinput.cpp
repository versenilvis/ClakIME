#include "uinput.h"
#include "platform/log.h"
#include <sys/ioctl.h>
#include <linux/uinput.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <thread>
#include <chrono>
#include <vector>
#include <memory>
#include <xcb/xcb.h>

namespace clak {
namespace uinput {

namespace {

using ConnectFn = xcb_connection_t* (*)(const char*, int*);
using HasErrorFn = int (*)(xcb_connection_t*);
using FlushFn = int (*)(xcb_connection_t*);
using DisconnectFn = void (*)(xcb_connection_t*);
using FakeInputFn = xcb_void_cookie_t (*)(xcb_connection_t*, uint8_t, uint8_t, uint32_t, uint32_t, int16_t, int16_t, uint8_t);

constexpr uint8_t kXcbKeyPress = 2;
constexpr uint8_t kXcbKeyRelease = 3;
constexpr uint8_t kXcbBackSpaceCode = 22;
constexpr uint8_t kXcbLeftShiftCode = 50;
constexpr uint8_t kXcbLeftCode = 113;
constexpr uint8_t kXcbDeleteCode = 119;

} // namespace

UinputTool& UinputTool::instance() {
    static UinputTool inst;
    return inst;
}

UinputTool::UinputTool() {
    init_direct_uinput();
}

UinputTool::~UinputTool() {
    cancel_pending();
    {
        std::lock_guard<std::mutex> lock(uinput_mutex_);
        if (direct_fd_ >= 0) {
            ioctl(direct_fd_, UI_DEV_DESTROY);
            close(direct_fd_);
            direct_fd_ = -1;
        }
    }
    {
        std::lock_guard<std::mutex> lock(xtest_mutex_);
        if (xcb_conn_ && xcb_lib_) {
            auto disconnect_fn = reinterpret_cast<DisconnectFn>(dlsym(xcb_lib_, "xcb_disconnect"));
            if (disconnect_fn) {
                disconnect_fn(reinterpret_cast<xcb_connection_t*>(xcb_conn_));
            }
            xcb_conn_ = nullptr;
        }
        if (xtest_lib_) {
            dlclose(xtest_lib_);
            xtest_lib_ = nullptr;
        }
        if (xcb_lib_) {
            dlclose(xcb_lib_);
            xcb_lib_ = nullptr;
        }
    }
}

bool UinputTool::init_direct_uinput() {
    if (direct_fd_ >= 0) return true;
    int fd = open("/dev/uinput", O_WRONLY | O_CLOEXEC);
    int open_err = (fd < 0) ? errno : 0;
    utils::clakLog("uinput direct open(/dev/uinput): ret=" + std::to_string(fd) +
                   (fd < 0 ? (" errno=" + std::to_string(open_err) + " (" + strerror(open_err) + ")") : " (ok)"));
    if (fd < 0) return false;

    int ret1 = ioctl(fd, UI_SET_EVBIT, EV_KEY);
    int ret2 = ioctl(fd, UI_SET_KEYBIT, KEY_BACKSPACE);
    ioctl(fd, UI_SET_KEYBIT, KEY_LEFTSHIFT);
    ioctl(fd, UI_SET_KEYBIT, KEY_LEFT);
    ioctl(fd, UI_SET_KEYBIT, KEY_DELETE);
    utils::clakLog("uinput direct ioctl UI_SET_KEYBIT: evbit_ret=" + std::to_string(ret1) +
                   " keybit_ret=" + std::to_string(ret2));

    struct uinput_setup usetup{};
    usetup.id.bustype = BUS_USB;
    // 0x0FAC is ignored by keyd so virtual backspaces are not re-grabbed
    usetup.id.vendor = 0x0FAC;
    usetup.id.product = 0x5678;
    strncpy(usetup.name, "Clak-Uinput", UINPUT_MAX_NAME_SIZE - 1);

    int setup_ret = ioctl(fd, UI_DEV_SETUP, &usetup);
    int create_ret = ioctl(fd, UI_DEV_CREATE);
    int create_err = (create_ret < 0) ? errno : 0;
    utils::clakLog("uinput direct ioctl UI_DEV_CREATE: setup_ret=" + std::to_string(setup_ret) +
                   " create_ret=" + std::to_string(create_ret) +
                   (create_ret < 0 ? (" errno=" + std::to_string(create_err) + " (" + strerror(create_err) + ")") : " (ok)"));

    if (create_ret < 0) {
        close(fd);
        return false;
    }
    direct_fd_ = fd;
    return true;
}

bool UinputTool::send_backspace_direct(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms, uint32_t hold_us) {
    if (direct_fd_ < 0 || count == 0) {
        return false;
    }

    // synchronous fast path when zero pre-delay and single backspace, or zero delays
    if (pre_delay_ms == 0 && (count == 1 || (!window_ && post_delay_ms == 0 && gap_ms == 0))) {
        std::lock_guard<std::mutex> lock(uinput_mutex_);
        if (direct_fd_ < 0) return false;

        auto emit_one_bs = [this, hold_us]() {
            if (hold_us > 0) {
                struct input_event down[2]{};
                down[0] = { {}, EV_KEY, KEY_BACKSPACE, 1 };
                down[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                if (write(direct_fd_, down, sizeof(down)) >= static_cast<ssize_t>(sizeof(down[0]))) {
                    ++emitted_in_batch_;
                }

                struct timespec ts = {0, static_cast<long>(hold_us * 1000)};
                nanosleep(&ts, nullptr);

                struct input_event up[2]{};
                up[0] = { {}, EV_KEY, KEY_BACKSPACE, 0 };
                up[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                (void)write(direct_fd_, up, sizeof(up));
            } else {
                struct input_event evs[4]{};
                evs[0] = { {}, EV_KEY, KEY_BACKSPACE, 1 };
                evs[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                evs[2] = { {}, EV_KEY, KEY_BACKSPACE, 0 };
                evs[3] = { {}, EV_SYN, SYN_REPORT, 0 };
                if (write(direct_fd_, evs, sizeof(evs)) >= static_cast<ssize_t>(sizeof(evs[0]))) {
                    ++emitted_in_batch_;
                }
            }
        };

        for (size_t i = 0; i < count - 1; ++i) {
            emit_one_bs();
            if (hold_us > 0) {
                struct timespec ts = {0, static_cast<long>(hold_us * 1000)};
                nanosleep(&ts, nullptr);
            }
        }

        sentinel_emit_time_us_.store(monotonic_now_us(), std::memory_order_release);
        emit_one_bs();
        return true;
    }

    // paced uinput worker thread prevents blocking fcitx event loop
    const uint64_t batch_id = active_batch_id_;
    uint64_t dispatch_start_us = monotonic_now_us();

    std::thread([this, count, post_delay_ms, pre_delay_ms, gap_ms, hold_us, batch_id, dispatch_start_us, window = window_]() {
        auto is_cancelled = [this, batch_id, dispatch_start_us]() -> bool {
            if (active_batch_id_ != batch_id) {
                return true;
            }
            if (monotonic_now_us() - dispatch_start_us > 800000ULL) {
                return true;
            }
            return false;
        };

        if (pre_delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(pre_delay_ms));
        }

        auto emit_bs = [this, hold_us, &is_cancelled](bool sentinel) {
            std::lock_guard<std::mutex> batch_lock(backspace_batch_mutex_);
            if (is_cancelled()) return false;
            std::lock_guard<std::mutex> lock(uinput_mutex_);
            if (direct_fd_ < 0) return false;
            if (sentinel) {
                sentinel_emit_time_us_.store(monotonic_now_us(), std::memory_order_release);
            }
            if (hold_us > 0) {
                struct input_event down[2]{};
                down[0] = { {}, EV_KEY, KEY_BACKSPACE, 1 };
                down[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                if (write(direct_fd_, down, sizeof(down)) >= static_cast<ssize_t>(sizeof(down[0]))) {
                    ++emitted_in_batch_;
                }

                struct timespec ts = {0, static_cast<long>(hold_us * 1000)};
                nanosleep(&ts, nullptr);

                struct input_event up[2]{};
                up[0] = { {}, EV_KEY, KEY_BACKSPACE, 0 };
                up[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                (void)write(direct_fd_, up, sizeof(up));
            } else {
                struct input_event evs[4]{};
                evs[0] = { {}, EV_KEY, KEY_BACKSPACE, 1 };
                evs[1] = { {}, EV_SYN, SYN_REPORT, 0 };
                evs[2] = { {}, EV_KEY, KEY_BACKSPACE, 0 };
                evs[3] = { {}, EV_SYN, SYN_REPORT, 0 };
                ssize_t written = write(direct_fd_, evs, sizeof(evs));
                if (written < 0) {
                    int err = errno;
                    utils::clakLog("ERROR: uinput write failed: errno=" + std::to_string(err) + " (" + strerror(err) + ")");
                }
                if (written >= static_cast<ssize_t>(sizeof(evs[0]))) {
                    ++emitted_in_batch_;
                }
            }
            return true;
        };

        // send deletion backspaces before the sentinel
        if (!window && gap_ms == 0 && hold_us == 0 && count > 1) {
            std::lock_guard<std::mutex> batch_lock(backspace_batch_mutex_);
            if (is_cancelled()) return;
            std::lock_guard<std::mutex> lock(uinput_mutex_);
            if (direct_fd_ >= 0) {
                std::vector<struct input_event> evs;
                evs.reserve((count - 1) * 4);
                for (size_t i = 0; i < count - 1; ++i) {
                    evs.push_back({ {}, EV_KEY, KEY_BACKSPACE, 1 });
                    evs.push_back({ {}, EV_SYN, SYN_REPORT, 0 });
                    evs.push_back({ {}, EV_KEY, KEY_BACKSPACE, 0 });
                    evs.push_back({ {}, EV_SYN, SYN_REPORT, 0 });
                }
                const auto written = write(direct_fd_, evs.data(), evs.size() * sizeof(struct input_event));
                if (written > 0) {
                    const auto events = static_cast<size_t>(written) / sizeof(struct input_event);
                    emitted_in_batch_ += (events + 3) / 4;
                }
            }
        } else {
            for (size_t i = 0; i < count - 1; ++i) {
                if (window && !window->waitForSlot(i, false)) return;
                if (!emit_bs(false)) return;
                if (gap_ms > 0 && i + 1 < count - 1) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
                }
            }
        }

        // wait for target app to finish deletion before dispatching sentinel
        if (count > 1 && post_delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(post_delay_ms));
        }

        if (window && !window->waitForSlot(count - 1, true)) return;
        emit_bs(true);
    }).detach();

    return true;
}

bool UinputTool::send_select_direct(size_t count) {
    if (direct_fd_ < 0 || count == 0) return false;

    // run in a background thread so fcitx event loop stays non-blocking
    std::thread([this, count]() {
        std::lock_guard<std::mutex> lock(uinput_mutex_);
        if (direct_fd_ < 0) return;

        // shift down
        struct input_event shift_down[2]{};
        shift_down[0] = { {}, EV_KEY, KEY_LEFTSHIFT, 1 };
        shift_down[1] = { {}, EV_SYN, SYN_REPORT, 0 };
        (void)write(direct_fd_, shift_down, sizeof(shift_down));

        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // count times left arrow down and up under shift
        for (size_t i = 0; i < count; ++i) {
            struct input_event left_ev[4]{};
            left_ev[0] = { {}, EV_KEY, KEY_LEFT, 1 };
            left_ev[1] = { {}, EV_SYN, SYN_REPORT, 0 };
            left_ev[2] = { {}, EV_KEY, KEY_LEFT, 0 };
            left_ev[3] = { {}, EV_SYN, SYN_REPORT, 0 };
            (void)write(direct_fd_, left_ev, sizeof(left_ev));
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // shift up
        struct input_event shift_up[2]{};
        shift_up[0] = { {}, EV_KEY, KEY_LEFTSHIFT, 0 };
        shift_up[1] = { {}, EV_SYN, SYN_REPORT, 0 };
        (void)write(direct_fd_, shift_up, sizeof(shift_up));

        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // delete to erase selected text
        struct input_event del_ev[4]{};
        del_ev[0] = { {}, EV_KEY, KEY_DELETE, 1 };
        del_ev[1] = { {}, EV_SYN, SYN_REPORT, 0 };
        del_ev[2] = { {}, EV_KEY, KEY_DELETE, 0 };
        del_ev[3] = { {}, EV_SYN, SYN_REPORT, 0 };
        (void)write(direct_fd_, del_ev, sizeof(del_ev));

        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // sentinel left arrow for fcitx completion
        struct input_event sentinel_ev[4]{};
        sentinel_ev[0] = { {}, EV_KEY, KEY_LEFT, 1 };
        sentinel_ev[1] = { {}, EV_SYN, SYN_REPORT, 0 };
        sentinel_ev[2] = { {}, EV_KEY, KEY_LEFT, 0 };
        sentinel_ev[3] = { {}, EV_SYN, SYN_REPORT, 0 };
        (void)write(direct_fd_, sentinel_ev, sizeof(sentinel_ev));
    }).detach();

    return true;
}

bool UinputTool::init_xtest() {
    if (xcb_conn_ != nullptr) return true;
    const char* display = std::getenv("DISPLAY");
    if (!display || *display == '\0') {
        return false;
    }

    void* xcb = dlopen("libxcb.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!xcb) xcb = dlopen("libxcb.so", RTLD_NOW | RTLD_LOCAL);
    void* xtest = dlopen("libxcb-xtest.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!xtest) xtest = dlopen("libxcb-xtest.so", RTLD_NOW | RTLD_LOCAL);

    if (!xcb || !xtest) {
        if (xcb) dlclose(xcb);
        if (xtest) dlclose(xtest);
        utils::clakLog("uinput xtest: cannot load libxcb or libxcb-xtest");
        return false;
    }

    auto connect_fn = reinterpret_cast<ConnectFn>(dlsym(xcb, "xcb_connect"));
    auto has_error_fn = reinterpret_cast<HasErrorFn>(dlsym(xcb, "xcb_connection_has_error"));
    auto flush_fn = reinterpret_cast<FlushFn>(dlsym(xcb, "xcb_flush"));
    auto disconnect_fn = reinterpret_cast<DisconnectFn>(dlsym(xcb, "xcb_disconnect"));
    auto fake_fn = reinterpret_cast<FakeInputFn>(dlsym(xtest, "xcb_test_fake_input"));

    if (!connect_fn || !has_error_fn || !flush_fn || !disconnect_fn || !fake_fn) {
        dlclose(xcb);
        dlclose(xtest);
        utils::clakLog("uinput xtest: missing symbols in xcb / xtest libraries");
        return false;
    }

    xcb_connection_t* conn = connect_fn(nullptr, nullptr);
    if (!conn || has_error_fn(conn) != 0) {
        if (conn) disconnect_fn(conn);
        dlclose(xcb);
        dlclose(xtest);
        utils::clakLog("uinput xtest: cannot connect to X display " + std::string(display));
        return false;
    }

    xcb_lib_ = xcb;
    xtest_lib_ = xtest;
    xcb_conn_ = conn;
    utils::clakLog("uinput xtest: successfully connected to X display " + std::string(display));
    return true;
}

bool UinputTool::send_backspace_xtest(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms) {
    if (!xcb_conn_ && !init_xtest()) {
        return false;
    }
    if (!xcb_conn_ || count == 0) return false;

    auto fake_fn = reinterpret_cast<FakeInputFn>(dlsym(xtest_lib_, "xcb_test_fake_input"));
    auto flush_fn = reinterpret_cast<FlushFn>(dlsym(xcb_lib_, "xcb_flush"));
    if (!fake_fn || !flush_fn) return false;

    auto* conn = reinterpret_cast<xcb_connection_t*>(xcb_conn_);

    // synchronous fast path when zero pre-delay and single backspace, or zero delays
    if (pre_delay_ms == 0 && (count == 1 || (!window_ && post_delay_ms == 0 && gap_ms == 0))) {
        std::lock_guard<std::mutex> lock(xtest_mutex_);
        for (size_t i = 0; i < count; ++i) {
            if (i + 1 == count) {
                sentinel_emit_time_us_.store(monotonic_now_us(), std::memory_order_release);
            }
            fake_fn(conn, kXcbKeyPress, kXcbBackSpaceCode, 0, 0, 0, 0, 0);
            fake_fn(conn, kXcbKeyRelease, kXcbBackSpaceCode, 0, 0, 0, 0, 0);
        }
        flush_fn(conn);
        emitted_in_batch_ = count;
        return true;
    }

    // paced xtest worker thread prevents blocking fcitx event loop
    const uint64_t batch_id = active_batch_id_;
    const uint64_t dispatch_start_us = monotonic_now_us();
    std::thread([this, count, post_delay_ms, pre_delay_ms, gap_ms, fake_fn, flush_fn, conn,
                 batch_id, dispatch_start_us, window = window_]() {
        if (pre_delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(pre_delay_ms));
        }

        auto emit_bs = [&](bool sentinel) {
            std::lock_guard<std::mutex> batch_lock(backspace_batch_mutex_);
            if (active_batch_id_ != batch_id || monotonic_now_us() - dispatch_start_us > 800000ULL) {
                return false;
            }
            std::lock_guard<std::mutex> lock(xtest_mutex_);
            if (!xcb_conn_) return false;
            if (sentinel) {
                sentinel_emit_time_us_.store(monotonic_now_us(), std::memory_order_release);
            }
            fake_fn(conn, kXcbKeyPress, kXcbBackSpaceCode, 0, 0, 0, 0, 0);
            fake_fn(conn, kXcbKeyRelease, kXcbBackSpaceCode, 0, 0, 0, 0, 0);
            flush_fn(conn);
            ++emitted_in_batch_;
            return true;
        };

        for (size_t i = 0; i < count - 1; ++i) {
            if (window && !window->waitForSlot(i, false)) return;
            if (!emit_bs(false)) return;
            if (gap_ms > 0 && i + 1 < count - 1) {
                std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
            }
        }

        if (count > 1 && post_delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(post_delay_ms));
        }

        if (window && !window->waitForSlot(count - 1, true)) return;
        emit_bs(true);
    }).detach();

    return true;
}

bool UinputTool::send_select_xtest(size_t count) {
    if (!xcb_conn_ && !init_xtest()) {
        return false;
    }
    if (!xcb_conn_ || count == 0) return false;

    auto fake_fn = reinterpret_cast<FakeInputFn>(dlsym(xtest_lib_, "xcb_test_fake_input"));
    auto flush_fn = reinterpret_cast<FlushFn>(dlsym(xcb_lib_, "xcb_flush"));
    if (!fake_fn || !flush_fn) return false;

    auto* conn = reinterpret_cast<xcb_connection_t*>(xcb_conn_);

    std::thread([this, count, fake_fn, flush_fn, conn]() {
        std::lock_guard<std::mutex> lock(xtest_mutex_);
        if (!xcb_conn_) return;

        // shift down
        fake_fn(conn, kXcbKeyPress, kXcbLeftShiftCode, 0, 0, 0, 0, 0);
        flush_fn(conn);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        for (size_t i = 0; i < count; ++i) {
            fake_fn(conn, kXcbKeyPress, kXcbLeftCode, 0, 0, 0, 0, 0);
            fake_fn(conn, kXcbKeyRelease, kXcbLeftCode, 0, 0, 0, 0, 0);
            flush_fn(conn);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // shift up
        fake_fn(conn, kXcbKeyRelease, kXcbLeftShiftCode, 0, 0, 0, 0, 0);
        flush_fn(conn);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // delete to erase selected text
        fake_fn(conn, kXcbKeyPress, kXcbDeleteCode, 0, 0, 0, 0, 0);
        fake_fn(conn, kXcbKeyRelease, kXcbDeleteCode, 0, 0, 0, 0, 0);
        flush_fn(conn);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));

        // sentinel left arrow for fcitx completion
        fake_fn(conn, kXcbKeyPress, kXcbLeftCode, 0, 0, 0, 0, 0);
        fake_fn(conn, kXcbKeyRelease, kXcbLeftCode, 0, 0, 0, 0, 0);
        flush_fn(conn);
    }).detach();

    return true;
}

UinputTool::ShiftModifierState UinputTool::getShiftModifierState() const {
    if (mock_shift_hook_) {
        auto val = mock_shift_hook_();
        if (!val.has_value()) {
            return ShiftModifierState::Unknown;
        }
        return *val ? ShiftModifierState::Pressed : ShiftModifierState::Released;
    }

    DIR* dir = opendir("/dev/input");
    bool any_accessible = false;
    if (dir) {
        struct dirent* ent;
        constexpr size_t kKeyBytes = (KEY_MAX / 8) + 1;
        while ((ent = readdir(dir)) != nullptr) {
            if (strncmp(ent->d_name, "event", 5) != 0) continue;
            std::string path = std::string("/dev/input/") + ent->d_name;
            int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;

            char dev_name[128]{};
            if (ioctl(fd, EVIOCGNAME(sizeof(dev_name)), dev_name) >= 0 &&
                strstr(dev_name, "Clak-Uinput") != nullptr) {
                close(fd);
                continue;
            }

            unsigned char key_cap[kKeyBytes]{};
            auto has_bit = [](const unsigned char* bits, size_t code) {
                return (bits[code / 8] & (1u << (code % 8))) != 0;
            };
            if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_cap)), key_cap) >= 0 &&
                (has_bit(key_cap, KEY_LEFTSHIFT) || has_bit(key_cap, KEY_RIGHTSHIFT))) {
                any_accessible = true;
                unsigned char key_state[kKeyBytes]{};
                if (ioctl(fd, EVIOCGKEY(sizeof(key_state)), key_state) >= 0 &&
                    (has_bit(key_state, KEY_LEFTSHIFT) || has_bit(key_state, KEY_RIGHTSHIFT))) {
                    close(fd);
                    closedir(dir);
                    return ShiftModifierState::Pressed;
                }
            }
            close(fd);
        }
        closedir(dir);
    }
    if (any_accessible) {
        return ShiftModifierState::Released;
    }

    // fallback to accessible x11 modifier state query when event nodes are inaccessible
    const char* display = std::getenv("DISPLAY");
    if (display && *display != '\0') {
        xcb_connection_t* conn = xcb_connect(nullptr, nullptr);
        if (conn && xcb_connection_has_error(conn) == 0) {
            const xcb_setup_t* setup = xcb_get_setup(conn);
            xcb_screen_iterator_t iter = xcb_setup_roots_iterator(setup);
            if (iter.data) {
                auto cookie = xcb_query_pointer(conn, iter.data->root);
                std::unique_ptr<xcb_query_pointer_reply_t, decltype(&free)> reply(
                    xcb_query_pointer_reply(conn, cookie, nullptr), &free);
                if (reply) {
                    bool shift = (reply->mask & XCB_KEY_BUT_MASK_SHIFT) != 0;
                    xcb_disconnect(conn);
                    return shift ? ShiftModifierState::Pressed : ShiftModifierState::Released;
                }
            }
            xcb_disconnect(conn);
        } else if (conn) {
            xcb_disconnect(conn);
        }
    }

    return ShiftModifierState::Unknown;
}

bool UinputTool::isPhysicalShiftPressed() const {
    return getShiftModifierState() == ShiftModifierState::Pressed;
}

bool UinputTool::send_select(size_t count) {
    ShiftModifierState shift_state = getShiftModifierState();
    if (shift_state != ShiftModifierState::Released) {
        if (shift_state == ShiftModifierState::Pressed) {
            utils::clakLog("send_select aborted: physical shift key currently pressed");
        } else {
            utils::clakLog("send_select aborted: physical shift key state unknown");
        }
        return false;
    }
    if (direct_fd_ < 0) {
        init_direct_uinput();
    }
    if (direct_fd_ >= 0) {
        return send_select_direct(count);
    }
    // fallback to xtest when direct uinput is unavailable
    return send_select_xtest(count);
}

bool UinputTool::send_backspace(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms, uint32_t hold_us, size_t window) {
    std::lock_guard<std::mutex> batch_lock(backspace_batch_mutex_);
    if (window_) window_->cancel();
    window_ = window && count > 1 ? std::make_shared<EchoWindow>(window) : nullptr;
    ++active_batch_id_;
    emitted_in_batch_ = 0;
    sentinel_emit_time_us_.store(0, std::memory_order_relaxed);
    if (mock_handler_) {
        window_.reset();
        return mock_handler_(count, post_delay_ms, pre_delay_ms, gap_ms, hold_us);
    }
    if (direct_fd_ < 0) {
        init_direct_uinput();
    }
    if (direct_fd_ >= 0) {
        return send_backspace_direct(count, post_delay_ms, pre_delay_ms, gap_ms, hold_us);
    }
    // fallback to xtest when direct uinput is unavailable
    return send_backspace_xtest(count, post_delay_ms, pre_delay_ms, gap_ms);
}

} // namespace uinput
} // namespace clak
