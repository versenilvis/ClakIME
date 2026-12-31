#ifndef CLAK_IBUS_ENGINE_H
#define CLAK_IBUS_ENGINE_H

#include "ibus_runtime.h"
#include "apps/app_profile.h"
#include "ime/adaptive_pacing.h"
#include "ime/caret_tracker.h"
#include "ime/editor_context.h"
#include "ime/key_buffer.h"
#include "ime/modal_handler.h"
#include "ime/repeat_handler.h"
#include "ime/surrounding_verifier.h"
#include "platform/toggle_hotkey.h"
#include "core.h"

#include <ibus.h>
#include <cstdint>
#include <memory>
#include <string>

namespace clak {
namespace ibus_fe {

class ClakIbusSession {
public:
    explicit ClakIbusSession(IBusEngine* engine);
    ~ClakIbusSession();

    gboolean processKeyEvent(guint keyval, guint keycode, guint state);
    void focusIn();
    void focusOut();
    void reset(bool force = false);
    void enable();
    void disable();
    void setCapabilities(guint caps);
    void setSurroundingText(IBusText* text, guint cursor_pos, guint anchor_pos);
    void propertyActivate(const gchar* prop_name, guint prop_state);

    void syncProperties(bool push_update = true);

private:
    void syncConfig();
    bool handleKey(const platform::KeyEventInfo& key);
    void executeSessionCommands(const ClakSessionCommandList& list);
    void finishUinputDeletion(uint64_t rtt_us = 0);
    void handleSafetyTimeout(uint64_t deadline_us);
    void abortUinputDeletion(bool replay_keys);
    void replayBufferedKeys(const std::string& initial_batch = "");
    void doCommitDirect(const std::string& text);
    void forwardBackspacePressRelease(size_t count);
    bool scheduleForwardBackspaceFallback(size_t count, const std::string& commit_str);
    bool shouldDirectCommitPrintableKey(uint32_t sym, bool has_ctrl_alt, uint64_t now_us);
    apps::AppProfile* currentProfile();
    platform::SurroundingSnapshot currentSurrounding() const;
    void syncRuntimeQuirks(const std::string& app, const std::string& site);
    void persistRuntimeQuirks(const std::string& app, const std::string& site);

    bool isDeleting() const { return rust_session_ ? clak_session_is_deleting(rust_session_) : false; }
    size_t expectedBackspaces() const { return rust_session_ ? clak_session_expected_backspaces(rust_session_) : 0; }
    size_t currentBackspaceCount() const { return rust_session_ ? clak_session_current_backspace_count(rust_session_) : 0; }

    IBusEngine* engine_{nullptr};
    ClakSession* rust_session_{nullptr};
    uint64_t applied_config_version_{0};

    guint capabilities_{0};
    platform::SurroundingSnapshot cached_surr_;
    uint64_t last_commit_time_us_{0};
    uint64_t last_uinput_finish_time_us_{0};
    uint64_t sentinel_grace_until_us_{0};
    size_t in_flight_sentinel_count_{0};
    size_t surr_lag_retries_{0};
    bool is_surr_lag_replaying_{false};
    bool committed_letter_{false};
    bool uinput_active_{false};
    pacing::PacingGroup uinput_group_{pacing::PacingGroup::Default};
    bool word_used_uinput_{false};

    ime::SurroundingVerifier verifier_;
    ime::CaretTracker caret_tracker_;
    ime::EditorContextDetector editor_context_;
    ime::ModalHandler modal_handler_;
    ime::KeyBuffer key_buffer_;
    ime::RepeatHandler repeat_handler_;
    platform::ToggleHotkeyTracker toggle_hotkey_;
    pacing::AdaptivePacingEngine pacing_engine_;

    std::unique_ptr<apps::AppProfile> profile_;
    std::string profile_app_;
    std::string profile_site_;
    bool profile_is_autofill_{false};
    bool profile_is_draftjs_{false};
    bool profile_is_terminal_{false};
    int profile_app_mode_{0};

    std::unique_ptr<platform::TimerHandle> safety_timer_;
    std::unique_ptr<platform::TimerHandle> commit_timer_;
    std::unique_ptr<platform::TimerHandle> surr_lag_timer_;

    IBusPropList* prop_list_{nullptr};
    IBusProperty* prop_vi_{nullptr};
    IBusProperty* prop_method_{nullptr};
    IBusProperty* prop_spelling_{nullptr};
    IBusProperty* prop_autocorrect_{nullptr};
    IBusProperty* prop_settings_{nullptr};
};

} // namespace ibus_fe
} // namespace clak

G_BEGIN_DECLS
#define CLAK_TYPE_IBUS_ENGINE (clak_ibus_engine_get_type())
GType clak_ibus_engine_get_type(void);
G_END_DECLS

#endif
