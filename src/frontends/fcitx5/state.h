#ifndef CLAK_IME_STATE_H
#define CLAK_IME_STATE_H

#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx-utils/event.h>
#include <string>
#include <memory>
#include "core.h"
#include <deque>
#include "ime/repeat_handler.h"
#include "ime/modal_handler.h"
#include "ime/surrounding_verifier.h"
#include "edit_wait.h"
#ifdef CLAK_HAVE_WAYLAND_VK
#include "wayland_keyboard.h"
#endif
#include "ime/adaptive_pacing.h"
#include "ime/caret_tracker.h"
#include "ime/editor_context.h"
#include "hotkey_handler.h"
#include "fcitx_bridge.h"
#include "apps/app_profile.h"

namespace clak {

class ClakEngine;

namespace ime {

class ClakState : public fcitx::InputContextProperty {
public:
  ClakState(ClakEngine* engine, fcitx::InputContext* ic);
  ~ClakState() override;

  void keyEvent(fcitx::KeyEvent& keyEvent);
  void reset(bool force = false);
  void resetHard();
  bool isBrowser() const { return editor_context_.isBrowser(); }
  bool isGecko() const { return editor_context_.isGecko(); }
  bool isSteam() const { return editor_context_.isSteam(); }
  std::string appKey() { return editor_context_.appKey(); }
  void syncConfig();
  bool shouldUseUinput(bool use_surrounding, uint32_t action_type, const fcitx::SurroundingText& surr);
  bool isAutofillCertain(const fcitx::SurroundingText& surr);
  static bool looksLikeUrlAutofill(const fcitx::SurroundingText& surr) { return EditorContextDetector::looksLikeUrlAutofill(toSnapshot(surr)); }

  bool isDeleting() const { return rust_session_ ? clak_session_is_deleting(rust_session_) : false; }
  bool isSelectionDeletion() const { return is_selection_deletion_; }
  uint64_t safetyTimerTime() const { return safety_timer_ ? safety_timer_->time() : 0; }
  bool isRichTextEditor() const { return verifier_.isRichTextEditor(); }
  bool isDraftJsEditor() const { return const_cast<EditorContextDetector&>(editor_context_).isDraftJsEditor(); }
  int mismatchCount() const { return verifier_.mismatchCount(); }
  size_t expectedBackspaces() const { return rust_session_ ? clak_session_expected_backspaces(rust_session_) : 0; }
  size_t bufferedKeysCount() const {
    size_t count = rust_session_ ? clak_session_buffered_keys_count(rust_session_) : 0;
    count += deferred_keys_.size();
    return count;
  }
  size_t currentBackspaceCount() const { return rust_session_ ? clak_session_current_backspace_count(rust_session_) : 0; }
  bool allRealBackspacesReceived() const {
    size_t exp = expectedBackspaces();
    return isDeleting() && exp > 0 && currentBackspaceCount() >= (exp - 1);
  }
  void finishUinputDeletion(uint64_t rtt_us = 0);
  std::string pendingCommitString() const {
    const char* s = rust_session_ ? clak_session_pending_commit(rust_session_) : "";
    return s ? s : "";
  }
  uint64_t adaptiveExtraWaitUs() const { return adaptive_extra_us_; }
  void observeTransactionLatency(uint64_t elapsed_us);
  void onRepeatTimer() { repeat_handler_.onTimer(); }
  bool isRepeating() const { return repeat_handler_.isRepeating(); }
  fcitx::Key heldKey() const { return toFcitxKey(repeat_handler_.heldKey()); }
  void cancelRepeat() { repeat_handler_.cancel(); }
  void flushCollisionStats();
  void onDeactivate();
  void onFocusChanged();
  void setEnableRepeatForMock(bool enable) { repeat_handler_.setEnableRepeatForMock(enable); }
  apps::AppProfile* currentProfile();
  pacing::AdaptivePacingEngine& pacingEngine() { return pacing_engine_; }
  const pacing::AdaptivePacingEngine& pacingEngine() const { return pacing_engine_; }

  void reportSurrounding(const fcitx::SurroundingText& text) {
      edit_wait_.report(text);
      edit_probe_.report(text, fcitx::now(CLOCK_MONOTONIC));
  }
  EditWait& editWait() { return edit_wait_; }

private:
  void resetComposition(bool force);
  void dispatchKey(fcitx::KeyEvent& event);
  struct DeferredKey {
    fcitx::Key raw;
    int time;
    bool released = false;
  };
  EditWait edit_wait_;
  EditProbe edit_probe_;
#ifdef CLAK_HAVE_WAYLAND_VK
  vk::Delivery delivery_;
#endif
  void armEditTimer(uint64_t delay);
  std::deque<DeferredKey> deferred_keys_;
  std::unique_ptr<fcitx::EventSourceTime> edit_timer_;
  bool deferKey(fcitx::KeyEvent& event);
  void drainDeferredKeys(bool flush);
  void cancelDeferredKeys();
  struct KeyTiming {
    apps::UinputPacing pacing;
    uint32_t pre_delay;
  };
  KeyTiming prepareUinput(uint64_t now_us, size_t count, bool readable, bool completion, bool clear_completion);
  void executeSessionCommands(const ClakSessionCommandList& list, const KeyTiming* timing = nullptr, bool fallback = false);
  void handleSafetyTimeout(uint64_t deadline_us);
  void abortUinputDeletion(bool replay_keys);
  bool handleKey(const fcitx::Key& key);
  bool triggerShiftAutoFix() { return hotkey_handler_.triggerShiftAutoFix(); }
  std::string activeSite() { return editor_context_.activeSite(); }
  void doCommitString(const std::string& text);
  void doCommitDirect(const std::string& text);
  bool shouldDirectCommitPrintableKey(uint32_t sym, bool has_ctrl_alt, uint64_t now_us);
  void forwardBackspacePressRelease(size_t count);
  bool scheduleForwardBackspaceFallback(size_t count, const std::string& commit_str, const std::string& app);
  void syncRuntimeQuirks(const std::string& app, const std::string& site);
  void persistRuntimeQuirks(const std::string& app, const std::string& site);
  void logLatency(const std::string& group, uint64_t start_us, const std::string& action_type, const std::string& layer = "");
  void logCsv(uint64_t rtt_us, const std::string& action);

  ClakEngine* engine_;
  fcitx::InputContext* ic_;
  ClakSession* rust_session_{nullptr};
  uint64_t applied_config_version_{0};
  uint64_t last_commit_time_us_{0};
  size_t uncommitted_forward_count_{0};

  struct CollisionStats {
    uint32_t total_replaces{0};
    uint32_t total_collisions{0};
    uint32_t missing_rtt_count{0};
    uint32_t buffered_key_interruptions{0};
    uint32_t batch_absorbed_ops{0};
  } collision_stats_;

  uint32_t surr_cursor_underflow_count_{0};

  bool is_address_bar_fix_{false};
  bool is_selection_deletion_{false};
  bool uinput_active_{false};
  pacing::PacingGroup uinput_group_{pacing::PacingGroup::Default};
  uint64_t adaptive_extra_us_{0};
  uint32_t stable_transactions_count_{0};
  size_t in_flight_sentinel_count_{0};
  uint64_t sentinel_grace_until_us_{0};
  size_t last_text_len_{0};
  size_t last_surr_cursor_{0};
  size_t last_surr_text_len_{0};
  uint32_t surr_keystroke_count_{0};
  size_t vscode_invalid_surr_count_{0};
  bool word_used_uinput_{false};
  std::string last_vscode_uinput_commit_;
  uint64_t op_start_us_{0};
  std::string op_group_;

  std::unique_ptr<fcitx::EventSourceTime> safety_timer_;
  std::unique_ptr<fcitx::EventSourceTime> commit_timer_;
  std::unique_ptr<fcitx::EventSourceTime> retired_commit_timer_;
  uint64_t fallback_seq_{0};
  uint64_t last_key_time_us_{0};
  uint64_t last_key_interval_us_{0};
  uint64_t last_uinput_finish_time_us_{0};
  uint64_t last_selection_time_us_{0};
  bool address_bar_hint_{false};
  struct ArdiaSnapshot {
    uint64_t since_us{0};
    size_t cursor{0};
    size_t fingerprint{0};
  } ardia_snapshot_;

  RepeatHandler repeat_handler_;
  ModalHandler modal_handler_;
  SurroundingVerifier verifier_;
  pacing::AdaptivePacingEngine pacing_engine_;
  CaretTracker caret_tracker_;
  EditorContextDetector editor_context_;
  HotkeyHandler hotkey_handler_;

  std::unique_ptr<apps::AppProfile> profile_;
  std::string profile_app_;
  std::string profile_site_;
  std::string applied_quirk_key_;
  bool profile_keyboard_{false};
  bool profile_autofill_{false};
  bool profile_draftjs_{false};
  bool profile_terminal_{false};
  int profile_app_mode_{0};
};

} // namespace ime
} // namespace clak

#endif
