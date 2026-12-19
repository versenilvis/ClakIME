#include "surrounding_verifier.h"
#include "config/config.h"
#include "config/sites.h"
#include "platform/log.h"
#include "platform/text_utils.h"

namespace clak {
namespace ime {

void SurroundingVerifier::reset(bool hard_reset) {
    verify_.pending = false;
    if (hard_reset) {
        clearMismatches();
        is_canvas_editor_ = false;
        is_rich_text_editor_ = false;
        is_draftjs_editor_ = false;
    }
}

bool SurroundingVerifier::isDraftJsEditor(const std::string& site) const {
    return is_draftjs_editor_ || config::isDraftJsSite(site);
}

bool SurroundingVerifier::looksLikeMessengerComposer(const platform::SurroundingSnapshot& s) {
    if (!s.isValid()) return false;
    const std::string& t = s.text;
    if (t == "\n") return true;
    if (t.empty() || t.back() != '\n') return false;
    const size_t cursor = utils::utf8ByteOffset(t, s.cursor);
    return t.size() - cursor == 1 || (t.size() - cursor == 2 && t[cursor] == '\n');
}

bool SurroundingVerifier::looksLikeFacebookComposer(const platform::SurroundingSnapshot& s) {
    if (!s.isValid()) return false;
    const std::string& t = s.text;
    return t == "\n" || (t.size() >= 2 && t.compare(t.size() - 2, 2, "\n\n") == 0);
}

bool SurroundingVerifier::isFirstWordOfMessage(const platform::SurroundingSnapshot& s) {
    if (!s.isValid() || s.cursor == 0) return true;
    const std::string& t = s.text;
    const size_t firstBreak = t.find_first_of(" \t\n");
    return firstBreak == std::string::npos || firstBreak >= utils::utf8ByteOffset(t, s.cursor);
}

void SurroundingVerifier::setExpectation(const std::string& wordBefore, size_t delChars, const std::string& added) {
    if (added.find(' ') != std::string::npos || added.find('\n') != std::string::npos || added.find('\t') != std::string::npos) {
        verify_.pending = false;
        return;
    }
    verify_.pending = true;
    verify_.preWord = wordBefore;
    verify_.del = delChars;
    verify_.added = added;

    std::string base = wordBefore;
    utils::popUtf8Chars(base, delChars);
    verify_.expectWord = base + added;
}

void SurroundingVerifier::verify(const platform::SurroundingSnapshot& surr) {
    if (!verify_.pending || !surr.isValid() || surr.cursor != surr.anchor) return;

    const std::string actual = utils::extractWordBeforeCursor(surr.text, surr.cursor);
    const bool matched = actual == verify_.expectWord;
    // The old snapshot can be returned repeatedly before Wayland delivers the edit.
    if (!matched && actual == verify_.preWord) return;

    verify_.pending = false;
    mismatches_ <<= 1;
    trailing_extras_ <<= 1;
    ignored_deletes_ <<= 1;
    if (matched) return;

    mismatches_.set(0);
    ignored_deletes_[0] = !verify_.preWord.empty() && !verify_.added.empty() &&
        actual.size() > verify_.preWord.size() &&
        actual.find(verify_.preWord) != std::string::npos &&
        actual.find(verify_.added) != std::string::npos;
    trailing_extras_[0] = verify_.del > 0 && !verify_.expectWord.empty() &&
        actual.compare(0, verify_.expectWord.size(), verify_.expectWord) == 0 &&
        utils::utf8CharCount(actual.substr(verify_.expectWord.size())) == 1;

    utils::clakLog("verifySurrounding mismatch: recent=" + std::to_string(mismatchCount()) +
                   " trailing_extras=" + std::to_string(trailing_extras_.count()));
    if (mismatchCount() >= config::kMismatchThreshold || trailing_extras_.count() >= 2) {
        is_rich_text_editor_ = true;
        if (ignored_deletes_.any()) is_draftjs_editor_ = true;
        utils::clakLog("verifySurrounding: switched to uinput after repeated mismatches");
    }
}

} // namespace ime
} // namespace clak
