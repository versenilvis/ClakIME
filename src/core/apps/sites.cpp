#include "apps/sites.h"
#include "config/config.h"
#include "de/kde.h"
#include <string_view>
#include <strings.h>

namespace clak {
namespace apps {

namespace {

bool matchesHost(std::string_view host, std::string_view domain) {
    if (!host.empty() && host.back() == '.') host.remove_suffix(1);
    if (host.size() < domain.size()) return false;
    const auto offset = host.size() - domain.size();
    if (offset && (host[offset - 1] != '.' || host.front() == '.' ||
                   host.find("..") != std::string_view::npos ||
                   host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") != std::string_view::npos)) {
        return false;
    }
    return strncasecmp(host.data() + offset, domain.data(), domain.size()) == 0;
}

} // namespace

bool isMessengerSite(const std::string& site) {
    return matchesHost(site, "facebook.com") || matchesHost(site, "messenger.com") ||
           strcasecmp(site.c_str(), "facebook") == 0 || strcasecmp(site.c_str(), "messenger") == 0;
}

bool isMetaSite(const std::string& site) {
    return matchesHost(site, "instagram.com") || matchesHost(site, "web.whatsapp.com") ||
           (!de::isKdeSession() && isMessengerSite(site));
}

bool isTikTokSite(const std::string& site) {
    return matchesHost(site, "tiktok.com") || strcasecmp(site.c_str(), "tiktok") == 0;
}

bool isClaudeSite(const std::string& site) {
    return matchesHost(site, "claude.ai");
}

bool isDraftJsSite(const std::string& site) {
    return matchesHost(site, "x.com") || matchesHost(site, "twitter.com") ||
           matchesHost(site, "threads.net") || (de::isKdeSession() && isMessengerSite(site));
}

bool isGoogleDocsSite(const std::string& site) {
    return matchesHost(site, "docs.google.com") || matchesHost(site, "sheets.google.com") ||
           matchesHost(site, "slides.google.com");
}

bool isForceUinputSite(const std::string& site) {
    return isClaudeSite(site) || isGoogleDocsSite(site) || isDraftJsSite(site) || isTikTokSite(site);
}

namespace {

class MetaSiteProfile : public AppProfile {
public:
    std::string name() const override { return "Meta-SurroundingText"; }
    bool allowsSurroundingText() const override { return true; }
    bool preventsUinput() const override { return true; }
    bool allowsAutofillHeuristic() const override { return false; }
};

class TikTokProfile : public AppProfile {
public:
    std::string name() const override { return "TikTok-Uinput"; }
    bool allowsSurroundingText() const override { return true; }
    bool forcesUinput() const override { return true; }
    bool allowsAutofillHeuristic() const override { return false; }
    UinputPacing uinputPacing() const override {
        return {config::kDraftJsPostDelayMs, config::kDraftJsGapMs};
    }
};

class DraftJsProfile : public AppProfile {
public:
    std::string name() const override { return "DraftJS-Uinput"; }
    bool allowsSurroundingText() const override { return true; }
    bool forcesUinput() const override { return true; }
    UinputPacing uinputPacing() const override {
        return {config::kDraftJsPostDelayMs, config::kDraftJsGapMs};
    }
};

// Claude exposes useful caret context even when surrounding deletion fails.
class ClaudeProfile : public AppProfile {
public:
    std::string name() const override { return "Claude-Uinput"; }
    bool forcesUinput() const override { return true; }
    UinputPacing uinputPacing() const override { return {16, 3}; }
};

class GoogleDocsProfile : public AppProfile {
public:
    std::string name() const override { return "Docs-Uinput"; }
    bool allowsSurroundingText() const override { return false; }
    bool forcesUinput() const override { return true; }
    UinputPacing uinputPacing() const override { return {6, 2}; }
};

class AddressBarProfile : public AppProfile {
public:
    std::string name() const override { return "address-bar"; }
    bool allowsSurroundingText() const override { return true; }
    bool forcesUinput() const override { return true; }
    bool allowsAutofillHeuristic() const override { return true; }
    UinputPacing uinputPacing() const override {
        return {config::kAddressBarPostDelayMs, 2};
    }
};

} // namespace

std::unique_ptr<AppProfile> createMetaSiteProfile() {
    return std::make_unique<MetaSiteProfile>();
}

std::unique_ptr<AppProfile> createTikTokProfile() {
    return std::make_unique<TikTokProfile>();
}

std::unique_ptr<AppProfile> createDraftJsProfile() {
    return std::make_unique<DraftJsProfile>();
}

std::unique_ptr<AppProfile> createClaudeProfile() {
    return std::make_unique<ClaudeProfile>();
}

std::unique_ptr<AppProfile> createGoogleDocsProfile() {
    return std::make_unique<GoogleDocsProfile>();
}

std::unique_ptr<AppProfile> createAddressBarProfile() {
    return std::make_unique<AddressBarProfile>();
}

} // namespace apps
} // namespace clak
