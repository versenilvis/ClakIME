#pragma once
#include "core.h"

namespace clak::ime {

// The Rust session prepares a cancellable key edit for both keyboard backends.
// Only the selected backend may send it. Uinput is the fallback if the entire
// replacement cannot be represented by the virtual keymap.
enum class EditRoute { Keyboard, Surrounding, Uinput, Forward, Custom, CommittedDel };

struct EditField {
    bool keyboardReady = false;
    bool selected = false;
    bool completion = false;
    bool modified = false;
    bool sensitive = false;
    bool browserBackspace = false;
    bool committedDel = false;
    bool custom = false;
    bool surrounding = false;
    bool requireKeys = false;

    bool ordinaryKeyboard() const {
        return keyboardReady && !selected && !completion && !modified && !sensitive &&
               !custom && !committedDel && !browserBackspace;
    }

    EditRoute route() const {
        if (committedDel) return EditRoute::CommittedDel;
        if (browserBackspace) return EditRoute::Forward;
        if (ordinaryKeyboard())
            return EditRoute::Keyboard;
        if (requireKeys) return EditRoute::Uinput;
        if (surrounding) return EditRoute::Surrounding;
        return custom ? EditRoute::Custom : EditRoute::Forward;
    }
};

inline int32_t sessionMode(EditRoute route) {
    switch (route) {
    case EditRoute::Keyboard:
    case EditRoute::Uinput: return CLAK_DELETION_UINPUT;
    case EditRoute::Forward: return CLAK_DELETION_FORWARD_BS;
    case EditRoute::Custom: return CLAK_DELETION_CUSTOM;
    case EditRoute::CommittedDel: return CLAK_DELETION_COMMITTED_DEL;
    case EditRoute::Surrounding: return CLAK_DELETION_SURROUNDING;
    }
    return CLAK_DELETION_FORWARD_BS;
}
} // namespace clak::ime
