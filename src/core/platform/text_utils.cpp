#include "text_utils.h"
#include <algorithm>
#include <string_view>

namespace clak {
namespace utils {

void popUtf8Chars(std::string& s, size_t count) {
    while (count > 0 && !s.empty()) {
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) {
            s.pop_back();
        }
        if (!s.empty()) {
            s.pop_back();
        }
        --count;
    }
}

// Fcitx and IBus report character offsets. Clamp stale offsets to the end.
size_t utf8ByteOffset(const std::string& text, size_t charOffset) {
    size_t byte = 0;
    while (byte < text.size() && charOffset > 0) {
        ++byte;
        while (byte < text.size() && (static_cast<unsigned char>(text[byte]) & 0xc0) == 0x80) {
            ++byte;
        }
        --charOffset;
    }
    return byte;
}

std::string extractWordBeforeCursor(const std::string& text, size_t cursor_chars) {
    const size_t end = utf8ByteOffset(text, cursor_chars);
    size_t start = end;
    while (start > 0) {
        size_t prev = start - 1;
        while (prev > 0 && (static_cast<unsigned char>(text[prev]) & 0xc0) == 0x80) {
            --prev;
        }
        const std::string_view ch(text.data() + prev, start - prev);
        if (ch.size() == 1) {
            char c = ch[0];
            if (static_cast<unsigned char>(c) <= 32 || c == '.' || c == ',' || c == ';' || c == ':' ||
                c == '?' || c == '!' || c == '/' || c == '\\' || c == '(' ||
                c == ')' || c == '[' || c == ']' || c == '{' || c == '}' ||
                c == '<' || c == '>' || c == '"' || c == '\'' || c == '`' ||
                c == '~' || c == '@' || c == '#' || c == '$' || c == '%' ||
                c == '^' || c == '&' || c == '*' || c == '-' || c == '+' ||
                c == '=' || c == '|') {
                break;
            }
        } else if (ch == "\u200b" || ch == "\u200c" || ch == "\u200d" || ch == "\ufeff") {
            break;
        }
        start = prev;
    }
    return text.substr(start, end - start);
}

size_t utf8CharCount(const std::string& s) {
    size_t count = 0;
    for (char c : s) {
        if ((static_cast<unsigned char>(c) & 0xc0) != 0x80) {
            count++;
        }
    }
    return count;
}

std::string extractSelection(const std::string& text, size_t cursor_chars, size_t anchor_chars) {
    if (text.empty() || cursor_chars == anchor_chars) {
        return "";
    }
    const size_t start = utf8ByteOffset(text, std::min(cursor_chars, anchor_chars));
    const size_t end = utf8ByteOffset(text, std::max(cursor_chars, anchor_chars));
    return text.substr(start, end - start);
}

} // namespace utils
} // namespace clak
