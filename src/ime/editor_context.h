#ifndef CLAK_IME_EDITOR_CONTEXT_H
#define CLAK_IME_EDITOR_CONTEXT_H

#include "platform/types.h"
#include <functional>
#include <string>
#include <cstdint>
#include "surrounding_verifier.h"

namespace clak {
namespace ime {

struct InputContextMeta {
    std::string program;
    bool is_terminal{false};
    bool is_multiline{false};
    platform::SurroundingSnapshot surrounding;
};

class EditorContextDetector {
public:
    using QueryMetaFn = std::function<InputContextMeta()>;

    EditorContextDetector(QueryMetaFn query_meta, SurroundingVerifier& verifier);

    std::string appKey() const;
    std::string activeSite();
    bool isBrowser() const;
    bool isGecko() const;
    bool isSteam() const;
    bool isDraftJsEditor();
    static bool looksLikeUrlAutofill(const platform::SurroundingSnapshot& surr);

    void reset();

private:
    QueryMetaFn query_meta_;
    SurroundingVerifier& verifier_;

    uint64_t last_site_check_us_{0};
    std::string cached_site_;
};

} // namespace ime
} // namespace clak

#endif
