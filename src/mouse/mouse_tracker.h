#pragma once

#include "platform/types.h"
#include <functional>
#include <memory>

struct libinput;
struct udev;

namespace clak {
namespace mouse {

// theo doi su kien click chuot qua libinput de reset composition
class MouseTracker {
public:
    using ClickCallback = std::function<void()>;

    explicit MouseTracker(const platform::IoWatchSchedulerFn& schedule_io, ClickCallback callback);
    ~MouseTracker();

    bool isAvailable() const { return available_; }

private:
    ClickCallback callback_;
    struct udev* udev_{nullptr};
    struct libinput* li_{nullptr};
    int li_fd_{-1};
    std::unique_ptr<platform::TimerHandle> io_event_;
    bool available_{false};

    void processEvents();
};

} // namespace mouse
} // namespace clak
