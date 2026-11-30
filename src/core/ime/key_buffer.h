#ifndef CLAK_IME_KEY_BUFFER_H
#define CLAK_IME_KEY_BUFFER_H

#include "platform/types.h"
#include <vector>
#include <functional>
#include <string>
#include <cstddef>

namespace clak {
namespace ime {

class KeyBuffer {
public:
  KeyBuffer() = default;

  bool push(const platform::KeyEventInfo& key);
  void replay(const std::string& initial_batch,
              const std::function<bool(const platform::KeyEventInfo&)>& handle_key_fn,
              const std::function<void(const std::string&)>& commit_fn,
              const std::function<void(const platform::KeyEventInfo&)>& forward_fn,
              const std::function<bool()>& is_deleting_fn,
              const std::function<void(std::function<void()>)>& set_flush_hook = nullptr);

  size_t size() const { return keys_.size(); }
  bool empty() const { return keys_.empty(); }
  void clear() { keys_.clear(); }
  size_t peak_depth() const { return peak_depth_; }
  size_t overflow_count() const { return overflow_count_; }
  void reset_metrics() { peak_depth_ = keys_.size(); overflow_count_ = 0; }
  const std::vector<platform::KeyEventInfo>& keys() const { return keys_; }
  std::vector<platform::KeyEventInfo> take_keys() {
    auto ret = std::move(keys_);
    keys_.clear();
    return ret;
  }

private:
  std::vector<platform::KeyEventInfo> keys_;
  size_t peak_depth_{0};
  size_t overflow_count_{0};
};

} // namespace ime
} // namespace clak

#endif
