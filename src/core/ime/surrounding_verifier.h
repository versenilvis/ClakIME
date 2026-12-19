#ifndef CLAK_IME_SURROUNDING_VERIFIER_H
#define CLAK_IME_SURROUNDING_VERIFIER_H

#include "platform/types.h"
#include <bitset>
#include <string>
#include <cstddef>

namespace clak {
namespace ime {

struct PendingVerify {
  bool pending{false};
  std::string preWord;
  size_t del{0};
  std::string added;
  std::string expectWord;
};

class SurroundingVerifier {
public:
  SurroundingVerifier() = default;

  void setExpectation(const std::string& wordBefore, size_t delChars, const std::string& added);
  void verify(const platform::SurroundingSnapshot& surr);
  void reset(bool hard_reset = false);

  bool isPending() const { return verify_.pending; }
  void clearPending() { verify_.pending = false; }
  const std::string& preWord() const { return verify_.preWord; }
  const std::string& expectWord() const { return verify_.expectWord; }
  int mismatchCount() const { return static_cast<int>(mismatches_.count()); }
  void clearMismatches() {
    mismatches_.reset();
    trailing_extras_.reset();
    ignored_deletes_.reset();
  }

  bool isCanvasEditor() const { return is_canvas_editor_; }
  void setCanvasEditor(bool val) { is_canvas_editor_ = val; }

  bool isRichTextEditor() const { return is_rich_text_editor_; }
  void setRichTextEditor(bool val) { is_rich_text_editor_ = val; }

  bool isDraftJsEditor(const std::string& site) const;
  bool isDraftJsEditorDirect() const { return is_draftjs_editor_; }
  void setDraftJsEditor(bool val) { is_draftjs_editor_ = val; }

  static bool looksLikeMessengerComposer(const platform::SurroundingSnapshot& surr);
  static bool looksLikeFacebookComposer(const platform::SurroundingSnapshot& surr);
  static bool isFirstWordOfMessage(const platform::SurroundingSnapshot& surr);

private:
  PendingVerify verify_;
  // Only completed verifications advance the window. No typed text is retained.
  static constexpr size_t kWindow = 8;
  std::bitset<kWindow> mismatches_;
  std::bitset<kWindow> trailing_extras_;
  std::bitset<kWindow> ignored_deletes_;
  bool is_canvas_editor_{false};
  bool is_rich_text_editor_{false};
  bool is_draftjs_editor_{false};
};

} // namespace ime
} // namespace clak

#endif
