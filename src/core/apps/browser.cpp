#include "apps/browser.h"
#include "apps/ide.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <mutex>
#include <string_view>
#include <sys/stat.h>
#include <unordered_map>
#include <vector>

namespace clak {
namespace apps {

namespace {

enum class BrowserFamily {
    None,
    Chromium,
    Gecko,
    OtherBrowser,
};

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool dirExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static bool hasAppToken(std::string_view app, std::string_view token) {
    auto boundary = [](unsigned char c) { return !std::isalnum(c); };
    for (auto pos = app.find(token); pos != std::string_view::npos; pos = app.find(token, pos + 1)) {
        const auto end = pos + token.size();
        if ((pos == 0 || boundary(app[pos - 1])) && (end == app.size() || boundary(app[end])))
            return true;
    }
    return false;
}

bool isKnownGecko(const std::string& lower_app) {
    static const std::vector<std::string> gecko = {
        "firefox", "zen", "librewolf", "floorp", "waterfox", "zenbrowser"
    };
    for (const auto& g : gecko) {
        if (hasAppToken(lower_app, g)) return true;
    }
    return false;
}

bool isKnownChromium(const std::string& lower_app) {
    if (lower_app == "ardia") return true;
    static const std::vector<std::string> chromium = {
        "chromium", "chrome", "google-chrome", "brave", "helium", "thorium",
        "vivaldi", "opera", "microsoft-edge", "edge", "msedge", "cavalry"
    };
    for (const auto& c : chromium) {
        if (hasAppToken(lower_app, c)) return true;
    }
    return false;
}

bool isKnownOtherBrowser(const std::string& lower_app) {
    static const std::vector<std::string> others = { "qutebrowser" };
    for (const auto& b : others) {
        if (hasAppToken(lower_app, b)) return true;
    }
    return false;
}

BrowserFamily classifyDesktopEntry(const std::string& exec_val, const std::string& name_val) {
    std::string combined = toLowerAscii(exec_val + " " + name_val);
    if (isKnownGecko(combined) || combined.find("gecko") != std::string::npos) {
        return BrowserFamily::Gecko;
    }
    if (isKnownChromium(combined) || combined.find("blink") != std::string::npos) {
        return BrowserFamily::Chromium;
    }
    return BrowserFamily::OtherBrowser;
}

std::string extractExecBinary(const std::string& exec_val) {
    std::string trimmed = exec_val;
    size_t first = trimmed.find_first_not_of(" \t\"'");
    if (first == std::string::npos) return "";
    trimmed = trimmed.substr(first);
    size_t end = trimmed.find_first_of(" \t\"'");
    std::string token = (end == std::string::npos) ? trimmed : trimmed.substr(0, end);
    if (token == "env" && end != std::string::npos) {
        return extractExecBinary(trimmed.substr(end + 1));
    }
    size_t slash = token.rfind('/');
    if (slash != std::string::npos) {
        token = token.substr(slash + 1);
    }
    return toLowerAscii(token);
}

const std::unordered_map<std::string, BrowserFamily>& getDesktopBrowsers() {
    static std::unordered_map<std::string, BrowserFamily> desktop_map;
    static std::once_flag once;
    std::call_once(once, []() {
        std::vector<std::string> dirs = { "/usr/share/applications", "/usr/local/share/applications" };
        if (const char* home = getenv("HOME")) {
            dirs.push_back(std::string(home) + "/.local/share/applications");
        }
        for (const auto& dir : dirs) {
            DIR* d = opendir(dir.c_str());
            if (!d) continue;
            struct dirent* ent;
            while ((ent = readdir(d)) != nullptr) {
                std::string fname = ent->d_name;
                if (fname.size() <= 8 || fname.compare(fname.size() - 8, 8, ".desktop") != 0) continue;
                std::ifstream in(dir + "/" + fname);
                if (!in) continue;
                std::string line, categories, exec_val, wm_class, name_val;
                bool in_entry = false;
                while (std::getline(in, line)) {
                    if (!line.empty() && line.front() == '[') {
                        in_entry = (line == "[Desktop Entry]");
                        continue;
                    }
                    if (!in_entry) continue;
                    if (line.rfind("Categories=", 0) == 0) categories = line.substr(11);
                    else if (line.rfind("Exec=", 0) == 0) exec_val = line.substr(5);
                    else if (line.rfind("StartupWMClass=", 0) == 0) wm_class = line.substr(15);
                    else if (line.rfind("Name=", 0) == 0) name_val = line.substr(5);
                }
                if (categories.find("WebBrowser") == std::string::npos) continue;
                BrowserFamily fam = classifyDesktopEntry(exec_val, name_val);
                std::string stem = toLowerAscii(fname.substr(0, fname.size() - 8));
                if (!stem.empty()) desktop_map.emplace(stem, fam);
                std::string bin = extractExecBinary(exec_val);
                if (!bin.empty()) desktop_map.emplace(bin, fam);
                std::string wm = toLowerAscii(wm_class);
                if (!wm.empty()) desktop_map.emplace(wm, fam);
            }
            closedir(d);
        }
    });
    return desktop_map;
}

BrowserFamily detectBrowserFamily(const std::string& app) {
    if (app.empty()) return BrowserFamily::None;
    std::string lower_app = toLowerAscii(app);
    if (isVSCodeApp(lower_app) || isJetBrainsApp(lower_app)) {
        return BrowserFamily::None;
    }
    if (isKnownGecko(lower_app)) return BrowserFamily::Gecko;
    if (isKnownChromium(lower_app)) return BrowserFamily::Chromium;
    if (isKnownOtherBrowser(lower_app)) return BrowserFamily::OtherBrowser;

    static std::mutex cache_mu;
    static std::unordered_map<std::string, BrowserFamily> cache;
    {
        std::lock_guard<std::mutex> lock(cache_mu);
        auto it = cache.find(lower_app);
        if (it != cache.end()) {
            return it->second;
        }
    }

    BrowserFamily detected = BrowserFamily::None;
    if (const char* home = getenv("HOME")) {
        if (dirExists(std::string(home) + "/.config/" + lower_app + "/Default/Sessions") ||
            dirExists(std::string(home) + "/.config/" + app + "/Default/Sessions")) {
            detected = BrowserFamily::Chromium;
        }
    }
    if (detected == BrowserFamily::None) {
        const auto& desktop_map = getDesktopBrowsers();
        auto it = desktop_map.find(lower_app);
        if (it != desktop_map.end()) {
            detected = it->second;
        }
    }
    // Electron apps also spawn Chromium renderers. Process arguments cannot
    // establish that the focused application is a web browser.

    std::lock_guard<std::mutex> lock(cache_mu);
    cache[lower_app] = detected;
    return detected;
}

} // namespace

bool isBrowserApp(const std::string& app) {
    return detectBrowserFamily(app) != BrowserFamily::None;
}

// gecko family: firefox, zen, librewolf, floorp, waterfox
bool isGeckoApp(const std::string& app) {
    return detectBrowserFamily(app) == BrowserFamily::Gecko;
}

// chromium family: chrome, brave, helium, edge, vivaldi, opera, thorium, and auto-detected chromium forks
bool isChromiumApp(const std::string& app) {
    return detectBrowserFamily(app) == BrowserFamily::Chromium;
}

std::string detectRunningBrowserApp() {
    static int64_t s_last_browser_check_ms = 0;
    static std::string s_last_browser_app;

    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now_ms - s_last_browser_check_ms < 2000 && !s_last_browser_app.empty()) {
        return s_last_browser_app;
    }
    s_last_browser_check_ms = now_ms;

    static const char* const kBrowsers[] = {
        "helium", "zen", "zen-bin", "firefox", "google-chrome", "chrome",
        "chromium", "brave", "vivaldi", "opera", "microsoft-edge", "edge",
        "waterfox", "librewolf", "thorium", "floorp"
    };

    DIR* proc_dir = opendir("/proc");
    if (!proc_dir) return s_last_browser_app;

    struct dirent* ent;
    std::string found;
    while ((ent = readdir(proc_dir)) != nullptr) {
        if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
        char comm_path[64];
        snprintf(comm_path, sizeof(comm_path), "/proc/%s/comm", ent->d_name);
        FILE* f = fopen(comm_path, "r");
        if (!f) continue;
        char comm[64];
        if (fgets(comm, sizeof(comm), f)) {
            size_t len = strlen(comm);
            while (len > 0 && (comm[len - 1] == '\n' || comm[len - 1] == ' ' || comm[len - 1] == '\r')) {
                comm[--len] = '\0';
            }
            if (strstr(comm, "crashpad") != nullptr) {
                fclose(f);
                continue;
            }
            for (const char* b : kBrowsers) {
                if (strcmp(comm, b) == 0) {
                    found = comm;
                    fclose(f);
                    closedir(proc_dir);
                    s_last_browser_app = found;
                    return found;
                }
            }
        }
        fclose(f);
    }
    closedir(proc_dir);
    s_last_browser_app = found;
    return found;
}

std::string extractDomain(const std::string& app, const std::string& title) {
    const auto lower_app = toLowerAscii(app);
    // Session files contain unrelated tabs and cannot identify the focused editor.
    if (!isBrowserApp(lower_app) || title.empty()) return app.empty() ? "unknown" : app;

    std::string clean_title = title;
    static const std::vector<std::string> browser_suffixes = {
        " - Ardia", " - Helium", " - Google Chrome", " - Chromium", " - Brave",
        " - Mozilla Firefox", " - Firefox", " - Vivaldi", " - Opera",
        " - Microsoft Edge", " - Zen Browser", " - Thorium", " - Floorp",
        " - Arc", " - Waterfox", " - Librewolf",
        " \xe2\x80\x94 Zen Browser", " \xe2\x80\x94 Mozilla Firefox",
        " \xe2\x80\x94 Firefox", " \xe2\x80\x94 Floorp", " \xe2\x80\x94 Waterfox",
        " \xe2\x80\x94 Librewolf"
    };
    bool stripped_suffix = false;
    for (const auto& suffix : browser_suffixes) {
        if (clean_title.size() >= suffix.size() &&
            clean_title.compare(clean_title.size() - suffix.size(), suffix.size(), suffix) == 0) {
            clean_title = clean_title.substr(0, clean_title.size() - suffix.size());
            stripped_suffix = true;
            break;
        }
    }
    if (!stripped_suffix && !lower_app.empty()) {
        size_t sep = clean_title.rfind(" - ");
        if (sep != std::string::npos && toLowerAscii(clean_title.substr(sep + 3)) == lower_app) {
            clean_title = clean_title.substr(0, sep);
        }
    }

    const auto lower = toLowerAscii(clean_title);
    std::string_view label(lower);
    // A notification count is not part of the product name.
    if (label.size() > 3 && label.front() == '(') {
        const auto end = label.find_first_not_of("0123456789", 1);
        if (end != std::string_view::npos && end > 1 && label.substr(end, 2) == ") ")
            label.remove_prefix(end + 2);
    }

    // A URL supplies its own host. Never match a domain inside its path or query.
    const auto scheme = label.find("://");
    const bool url = scheme != std::string_view::npos &&
                     scheme < label.find_first_of("/?# ") && label.find(' ') == std::string_view::npos;
    auto host = url ? label.substr(scheme + 3) : label;
    host = host.substr(0, host.find_first_of("/?# "));
    const auto at = host.rfind('@');
    if (url && at != std::string_view::npos) host.remove_prefix(at + 1);
    if (host.find(':') != std::string_view::npos && host.front() != '[')
        host = host.substr(0, host.find(':'));
    if (!host.empty() && host.back() == '.') host.remove_suffix(1);
    if (host.substr(0, 4) == "www.") host.remove_prefix(4);
    if (url) return host.empty() ? app : std::string(host);
    if (label.find(' ') == std::string_view::npos && host.find('.') != std::string_view::npos)
        return std::string(host);

    // Some X post titles omit the final " / X". Require a named author
    // and a quoted post, so articles and searches mentioning X stay generic.
    for (std::string_view marker : {" on x:", " on x：", " trên x:", " trên x："}) {
        const auto pos = label.find(marker);
        if (pos == std::string_view::npos || pos == 0) continue;
        auto post = label.substr(pos + marker.size());
        while (!post.empty() && post.front() == ' ') post.remove_prefix(1);
        if ((post.size() >= 2 && post.front() == '"' && post.back() == '"') ||
            (post.size() >= 6 && post.substr(0, 3) == "“" && post.substr(post.size() - 3) == "”"))
            return "x.com";
    }

    // Prefer the product suffix over a topic such as "Messenger - Google Search".
    static const std::unordered_map<std::string_view, std::string> products = {
        {"x", "x.com"},
        {"twitter", "x.com"},
        {"messenger", "messenger.com"},
        {"facebook", "facebook.com"},
        {"instagram", "instagram.com"},
        {"threads", "threads.net"},
        {"whatsapp", "web.whatsapp.com"},
        {"claude", "claude.ai"},
        {"chatgpt", "chatgpt.com"},
        {"openai", "chatgpt.com"},
        {"gemini", "gemini.google.com"},
        {"perplexity", "perplexity.ai"},
        {"deepseek", "chat.deepseek.com"},
        {"copilot", "copilot.microsoft.com"},
        {"grok", "grok.com"},
        {"youtube", "youtube.com"},
        {"google docs", "docs.google.com"},
        {"google tài liệu", "docs.google.com"},
        {"tài liệu không có tiêu đề", "docs.google.com"},
        {"google sheets", "sheets.google.com"},
        {"google trang tính", "sheets.google.com"},
        {"bảng tính không có tiêu đề", "sheets.google.com"},
        {"google slides", "slides.google.com"},
        {"google trang trình bày", "slides.google.com"},
        {"bản trình bày không có tiêu đề", "slides.google.com"},
        {"google drive", "drive.google.com"},
        {"gmail", "mail.google.com"},
        {"google search", "google.com"},
        {"google", "google.com"},
        {"github", "github.com"},
        {"gitlab", "gitlab.com"},
        {"stackoverflow", "stackoverflow.com"},
        {"stack overflow", "stackoverflow.com"},
        {"hacker news", "news.ycombinator.com"},
        {"leetcode", "leetcode.com"},
        {"vercel", "vercel.com"},
        {"supabase", "supabase.com"},
        {"monkeytype", "monkeytype.com"},
        {"discord", "discord.com"},
        {"telegram", "web.telegram.org"},
        {"zalo", "chat.zalo.me"},
        {"slack", "slack.com"},
        {"notion", "notion.so"},
        {"figma", "figma.com"},
        {"reddit", "reddit.com"},
        {"linkedin", "linkedin.com"},
        {"tiktok", "tiktok.com"},
        {"twitch", "twitch.tv"},
        {"wikipedia", "wikipedia.org"},
        {"medium", "medium.com"},
        {"substack", "substack.com"},
    };
    std::string_view first = label, last = label;
    for (std::string_view sep : {" - ", " | ", " / ", " — "}) {
        const auto start = label.find(sep);
        if (start == std::string_view::npos) continue;
        if (start < first.size()) first = label.substr(0, start);
        const auto suffix = label.substr(label.rfind(sep) + sep.size());
        if (suffix.size() < last.size()) last = suffix;
    }
    if (auto it = products.find(last); it != products.end()) return it->second;
    if (first != "x") {
        if (auto it = products.find(first); it != products.end()) return it->second;
    }

    if (!last.empty() && last != label) return std::string(last);
    return clean_title;
}

namespace {

class GeckoProfile : public AppProfile {
public:
    std::string name() const override { return "Gecko-Uinput"; }
    bool allowsSurroundingText() const override { return false; }
    bool forcesUinput() const override { return true; }
    UinputPacing uinputPacing() const override { return {6, 2}; }
};

class DefaultProfile : public AppProfile {
public:
    std::string name() const override { return "Chromium-SurroundingText"; }
    bool allowsSurroundingText() const override { return true; }
    UinputPacing uinputPacing() const override { return {6, 2}; }
};

} // namespace

std::unique_ptr<AppProfile> createGeckoProfile() {
    return std::make_unique<GeckoProfile>();
}

std::unique_ptr<AppProfile> createDefaultProfile() {
    return std::make_unique<DefaultProfile>();
}

} // namespace apps
} // namespace clak
