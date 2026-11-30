#include "key_buffer.h"
#include "config/config.h"
#include "platform/log.h"

namespace clak {
namespace ime {

bool KeyBuffer::push(const platform::KeyEventInfo& key) {
    if (keys_.size() < config::kMaxBufferedKeys) {
        keys_.push_back(key);
        if (keys_.size() > peak_depth_) {
            peak_depth_ = keys_.size();
        }
        return true;
    }
    ++overflow_count_;
    utils::clakLog("key_buffer overflow: reached capacity " + std::to_string(config::kMaxBufferedKeys) + ", dropped key");
    return false;
}

void KeyBuffer::replay(const std::string& initial_batch,
                       const std::function<bool(const platform::KeyEventInfo&)>& handle_key_fn,
                       const std::function<void(const std::string&)>& commit_fn,
                       const std::function<void(const platform::KeyEventInfo&)>& forward_fn,
                       const std::function<bool()>& is_deleting_fn,
                       const std::function<void(std::function<void()>)>& set_flush_hook) {
    std::string batch_commit = initial_batch;
    auto flush_batch = [&batch_commit, &commit_fn]() {
        if (!batch_commit.empty()) {
            utils::clakLog("replay batch commit: '" + batch_commit + "'");
            if (commit_fn) {
                commit_fn(batch_commit);
            }
            batch_commit.clear();
        }
    };

    if (set_flush_hook) {
        set_flush_hook([&flush_batch]() { flush_batch(); });
    }

    if (keys_.empty()) {
        flush_batch();
        if (set_flush_hook) set_flush_hook(nullptr);
        return;
    }
    auto pending = std::move(keys_);
    keys_.clear();
    utils::clakLog("replayBufferedKeys: " + std::to_string(pending.size()) + " keys");

    for (size_t i = 0; i < pending.size(); ++i) {
        const auto& k = pending[i];
        if (is_deleting_fn && is_deleting_fn()) {
            flush_batch();
            keys_.push_back(k);
            continue;
        }

        if (!handle_key_fn(k)) {
            bool has_ctrl_alt = k.hasCtrlAlt();
            const std::string& str = k.utf8;
            if (!has_ctrl_alt && !str.empty() && k.sym < 0xff00) {
                // batch consecutive raw printable characters to minimize wayland round-trips
                batch_commit += str;
            } else {
                flush_batch();
                utils::clakLog("replay forward raw: sym=" + std::to_string(k.sym));
                if (forward_fn) {
                    forward_fn(k);
                }
            }
        } else {
            flush_batch();
        }
    }
    flush_batch();
    if (set_flush_hook) set_flush_hook(nullptr);
}

} // namespace ime
} // namespace clak
