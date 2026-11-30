#!/usr/bin/env bash
set -euo pipefail

# configuration and defaults
repo="versenilvis/ClakIME"
api_url="${CLAK_API_URL:-https://api.github.com}"
release_tag="${CLAK_RELEASE_TAG:-}"
dry_run=0
demo_uinput=0
skip_uinput=0
target_mode="user"
ime_preference="auto"
install_both=0
tmp_dir=""
tmp_lib_dir=""

# load shared helpers (local repo, ~/.local/share/clak/lib, or raw github for curl|bash)
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" 2>/dev/null && pwd || true)"

load_clak_libs() {
    local base_url="https://raw.githubusercontent.com/versenilvis/ClakIME/main/scripts/lib"
    local lib
    for lib in paths.sh ui.sh ime.sh; do
        if [ -n "$script_dir" ] && [ -f "${script_dir}/lib/${lib}" ]; then
            source "${script_dir}/lib/${lib}"
        elif [ -f "${HOME}/.local/share/clak/lib/${lib}" ]; then
            source "${HOME}/.local/share/clak/lib/${lib}"
        else
            [ -z "$tmp_lib_dir" ] && tmp_lib_dir=$(mktemp -d)
            if command -v curl >/dev/null 2>&1; then
                curl -fsSL "${base_url}/${lib}" -o "${tmp_lib_dir}/${lib}"
            elif command -v wget >/dev/null 2>&1; then
                wget -qO "${tmp_lib_dir}/${lib}" "${base_url}/${lib}"
            else
                echo "Lỗi: cần curl hoặc wget để tải thư viện hỗ trợ." >&2
                exit 1
            fi
            source "${tmp_lib_dir}/${lib}"
        fi
    done
}
load_clak_libs

cleanup() {
    if [ -n "${tmp_dir:-}" ] && [ -d "$tmp_dir" ]; then
        rm -rf "$tmp_dir"
    fi
    if [ -n "${tmp_lib_dir:-}" ] && [ -d "$tmp_lib_dir" ]; then
        rm -rf "$tmp_lib_dir"
    fi
}
trap cleanup EXIT INT TERM

# parse command-line arguments
for arg in "$@"; do
    case "$arg" in
        --dry-run|--simulate|-d)
            dry_run=1
            demo_uinput=1
            ;;
        --demo-uinput)
            demo_uinput=1
            ;;
        --skip-uinput)
            skip_uinput=1
            demo_uinput=0
            ;;
        --system|-s)
            target_mode="system"
            ;;
        --user|-u)
            target_mode="user"
            ;;
        --fcitx5)
            ime_preference="fcitx5"
            ;;
        --ibus)
            ime_preference="ibus"
            ;;
        --all)
            install_both=1
            ;;
        --tag=*)
            release_tag="${arg#*=}"
            ;;
        --help|-h)
            echo "Cách dùng: curl -fsSL https://raw.githubusercontent.com/versenilvis/ClakIME/main/scripts/install.sh | bash [options]"
            echo "Hoặc: bash scripts/install.sh [options]"
            echo ""
            echo "Tùy chọn:"
            echo "  -d, --dry-run, --simulate  Chạy giả lập kiểm tra giao diện và quy trình (không sửa hệ thống)"
            echo "      --demo-uinput          Giả lập tình huống cần cấu hình quyền /dev/uinput"
            echo "  -u, --user                 Cài vào thư mục người dùng (~/.local) [mặc định, không cần sudo]"
            echo "  -s, --system               Cài vào toàn hệ thống (/usr) [sẽ hỏi sudo khi chép file]"
            echo "      --fcitx5               Ưu tiên cấu hình cho Fcitx5"
            echo "      --ibus                 Ưu tiên cấu hình cho IBus"
            echo "      --all                  Cài đặt file cho cả Fcitx5 và IBus"
            echo "      --tag=<phiên bản>      Chỉ định phiên bản release cần cài (ví dụ: v0.1.0)"
            echo "  -h, --help                 Hiển thị trợ giúp này"
            exit 0
            ;;
    esac
done

# detect architecture
get_arch() {
    local os
    local arch
    os=$(uname -s | tr '[:upper:]' '[:lower:]')
    arch=$(uname -m)

    if [ "$os" != "linux" ]; then
        err "Hệ điều hành không hỗ trợ: $os (Clak chỉ hỗ trợ Linux)"
    fi

    case "$arch" in
        x86_64|amd64)
            echo "linux-x86_64"
            ;;
        *)
            err "Kiến trúc CPU không hỗ trợ: $arch (hiện tại hỗ trợ x86_64)"
            ;;
    esac
}

# ensure fcitx5 is installed or prompt user to install it
ensure_fcitx5() {
    local is_sim="${1:-0}"
    if command -v fcitx5 >/dev/null 2>&1; then
        local f_ver
        f_ver=$(fcitx5 --version 2>/dev/null | head -n1 || echo "fcitx5")
        log_step "$lbl_check" "Đã phát hiện Fcitx5: ${c_cyan}${f_ver}${c_reset}"
        return 0
    fi

    log_step "$lbl_warn" "Chưa tìm thấy Fcitx5 trên hệ thống"

    local pkg_manager=""
    local pkg_hint=""

    if command -v pacman >/dev/null 2>&1; then
        pkg_manager="pacman"
        pkg_hint="sudo pacman -S fcitx5 fcitx5-configtool"
    elif command -v apt-get >/dev/null 2>&1; then
        pkg_manager="apt"
        pkg_hint="sudo apt install fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-frontend-qt5 fcitx5-config-qt"
    elif command -v dnf >/dev/null 2>&1; then
        pkg_manager="dnf"
        pkg_hint="sudo dnf install fcitx5 fcitx5-configtool"
    elif command -v zypper >/dev/null 2>&1; then
        pkg_manager="zypper"
        pkg_hint="sudo zypper install fcitx5"
    fi

    if [ "$is_sim" -eq 1 ]; then
        if [ -n "$pkg_hint" ]; then
            log_step "$lbl_check" "[Giả lập] Sẽ hỏi người dùng có muốn cài đặt Fcitx5 qua ${pkg_manager} không [y/N]"
        else
            log_step "$lbl_warn" "Cần cài đặt Fcitx5 bằng trình quản lý gói của hệ thống trước khi cài Clak"
        fi
        return 0
    fi

    if [ -n "$pkg_manager" ]; then
        echo -e "  ${c_yellow}• Clak là bộ gõ hoạt động trên nền Fcitx5 (framework quản lý input method)${c_reset}"
        echo -e "  ${c_yellow}• Để sử dụng Clak, hệ thống cần được cài đặt Fcitx5 trước${c_reset}"
        if prompt_yn "  Bạn có muốn cài đặt Fcitx5 ngay bây giờ không? [y/N]: " "n"; then
            log_step "$lbl_install" "Đang cài đặt Fcitx5 qua ${pkg_manager}..."
            if [ "$pkg_manager" = "pacman" ]; then
                run_sudo pacman -S --noconfirm fcitx5 fcitx5-configtool || true
            elif [ "$pkg_manager" = "apt" ]; then
                run_sudo apt-get update -y 2>/dev/null || true
                run_sudo apt-get install -y fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-frontend-qt5 fcitx5-config-qt || true
                command -v im-config >/dev/null 2>&1 && im-config -n fcitx5 2>/dev/null || true
            elif [ "$pkg_manager" = "dnf" ]; then
                run_sudo dnf install -y fcitx5 fcitx5-configtool || true
            elif [ "$pkg_manager" = "zypper" ]; then
                run_sudo zypper install -y fcitx5 || true
            fi

            # verify after install
            if command -v fcitx5 >/dev/null 2>&1; then
                local f_ver
                f_ver=$(fcitx5 --version 2>/dev/null | head -n1 || echo "fcitx5")
                log_step "$lbl_check" "Cài đặt Fcitx5 thành công: ${c_cyan}${f_ver}${c_reset}"
                return 0
            else
                err "Cài đặt Fcitx5 không thành công hoặc bị hủy. Vui lòng cài thủ công: ${pkg_hint}"
            fi
        else
            echo -e "  ${c_dim}Bạn đã chọn không cài Fcitx5. Quá trình cài đặt Clak dừng lại tại đây.${c_reset}"
            if [ -n "$pkg_hint" ]; then
                echo -e "  ${c_yellow}Gợi ý cài đặt khi bạn sẵn sàng:${c_reset} ${c_bold}${pkg_hint}${c_reset}"
            fi
            exit 0
        fi
    else
        echo -e "  ${c_yellow}• Clak là bộ gõ hoạt động trên nền Fcitx5, không thể hoạt động độc lập${c_reset}"
        if [ -n "$pkg_hint" ]; then
            echo -e "  ${c_yellow}Vui lòng cài Fcitx5 trước:${c_reset} ${c_bold}${pkg_hint}${c_reset}"
        else
            echo -e "  ${c_yellow}Vui lòng cài gói fcitx5 bằng trình quản lý gói của hệ thống trước khi cài Clak${c_reset}"
        fi
        exit 1
    fi
}

# explain why sudo is required for uinput
print_uinput_sudo_notice() {
    echo ""
    echo -e "  ${c_red}╭─ CẦN QUYỀN SUDO: CẤU HÌNH /dev/uinput ─────────────────────╮${c_reset}"
    echo -e "  ${c_red}│${c_reset}  Clak dùng thiết bị ảo ${c_bold}/dev/uinput${c_reset} để gửi phím trực tiếp,  ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}  giúp ${c_green}chống nuốt chữ và mất dấu${c_reset} trên các ứng dụng:         ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}   • Terminal: Kitty, Ghostty, Alacritty                    ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}   • Trình duyệt: Zen Browser, Firefox Gecko, Chromium      ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}   • Họ VSCode: Antigravity IDE, Cursor, VSCode, Windsurf   ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}   • Và nhiều thứ khác nữa                                  ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}                                                            ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}  Thao tác: Tạo file ${c_cyan}/etc/udev/rules.d/99-uinput.rules${c_reset}      ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}  Hệ thống sẽ yêu cầu mật khẩu sudo bên dưới để kích hoạt.  ${c_red}│${c_reset}"
    echo -e "  ${c_red}╰────────────────────────────────────────────────────────────╯${c_reset}"
    echo ""
}

# explain why sudo is required for system install
print_system_sudo_notice() {
    echo ""
    echo -e "  ${c_red}╭─ CẦN QUYỀN SUDO: CÀI VÀO THƯ MỤC HỆ THỐNG ─────────────────╮${c_reset}"
    echo -e "  ${c_red}│${c_reset}  Bạn đã chọn cài đặt Clak vào thư mục: ${c_bold}/usr/lib/fcitx5${c_reset}     ${c_red}│${c_reset}"
    echo -e "  ${c_red}│${c_reset}  Cần sudo ở bước này để sao chép file addon vào hệ thống.  ${c_red}│${c_reset}"
    echo -e "  ${c_red}╰────────────────────────────────────────────────────────────╯${c_reset}"
    echo ""
}

# configure uinput and input device permissions for mouse tracking and instant keystrokes
configure_uinput_permissions() {
    local is_sim="${1:-0}"
    if [ "$skip_uinput" -eq 1 ]; then
        log_step "$lbl_uinput" "Đã bỏ qua cấu hình uinput (--skip-uinput)"
        return
    fi

    local uinput_ok=0
    local mouse_ok=0
    [ -w /dev/uinput ] 2>/dev/null && uinput_ok=1
    for dev in /dev/input/event*; do
        if [ -r "$dev" ] 2>/dev/null; then
            mouse_ok=1
            break
        fi
    done

    if [ "$uinput_ok" -eq 1 ] && [ "$mouse_ok" -eq 1 ] && [ -f /etc/udev/rules.d/99-uinput.rules ]; then
        log_step "$lbl_uinput" "Quyền truy cập /dev/uinput và thiết bị input đã sẵn sàng (${c_green}OK${c_reset})"
        return
    fi

    if [ "$is_sim" -eq 1 ]; then
        log_step "$lbl_warn" "Hệ thống cần phân quyền /dev/uinput và thiết bị chuột"
        print_uinput_sudo_notice
        echo -e "  ${c_dim}[Giả lập] Bạn chỉ cần nhập mật khẩu sudo tại đây khi chạy thật${c_reset}"
        spin_step "Đang áp dụng rule udev cho /dev/uinput và input..." 0.5
        log_step "$lbl_uinput" "Đã cấu hình quyền uinput và input thành công"
        return
    fi

    log_step "$lbl_warn" "Người dùng chưa có đầy đủ quyền /dev/uinput hoặc thiết bị input"
    print_uinput_sudo_notice
    local cur_user="${USER:-$(id -un)}"
    local uinput_done=0
    if command -v sudo >/dev/null 2>&1; then
        local udev_rules="KERNEL==\"uinput\", SUBSYSTEM==\"misc\", OPTIONS+=\"static_node=uinput\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"
SUBSYSTEM==\"input\", ENV{ID_INPUT_MOUSE}==\"1\", TAG+=\"uaccess\"
SUBSYSTEM==\"input\", ENV{ID_INPUT_TOUCHPAD}==\"1\", TAG+=\"uaccess\""

        if run_sudo sh -c "mkdir -p /etc/udev/rules.d /etc/modules-load.d && printf '%s\n' '$udev_rules' > /etc/udev/rules.d/99-uinput.rules && echo 'uinput' > /etc/modules-load.d/uinput.conf"; then
            run_sudo usermod -aG input "$cur_user" 2>/dev/null || true
            run_sudo modprobe uinput 2>/dev/null || true
            run_sudo udevadm control --reload-rules 2>/dev/null || true
            run_sudo udevadm trigger --name-match=uinput 2>/dev/null || run_sudo udevadm trigger /dev/uinput 2>/dev/null || true
            run_sudo udevadm trigger --subsystem-match=input 2>/dev/null || true
            if command -v setfacl >/dev/null 2>&1; then
                run_sudo setfacl -m "u:${cur_user}:rw" /dev/uinput 2>/dev/null || true
            fi
            uinput_done=1
        fi
    fi

    if [ "$uinput_done" -eq 1 ]; then
        log_step "$lbl_uinput" "Đã cấu hình tự động /dev/uinput và thiết bị input thành công"
    else
        log_step "$lbl_warn" "Chưa thể cấp quyền sudo cho uinput, Clak sẽ hoạt động ở chế độ Wayland mặc định"
    fi
}

# configure autostart with system
configure_autostart() {
    local is_sim="${1:-0}"
    if [ "$is_sim" -eq 1 ]; then
        log_step "$lbl_install" "[Giả lập] Tự động bật khởi động Clak Tiếng Việt cùng hệ thống"
        return
    fi

    local autostart_dir="${HOME}/.config/autostart"
    mkdir -p "$autostart_dir"
    cat << 'EOF' > "${autostart_dir}/clak-autostart.desktop"
[Desktop Entry]
Type=Application
Name=Clak Vietnamese Input Method
Comment=Autostart Fcitx5 with Clak input method
Exec=fcitx5 -d
Icon=org.fcitx.Fcitx5
Terminal=false
Categories=System;Utility;
StartupNotify=false
X-GNOME-Autostart-Phase=Applications
X-GNOME-AutoRestart=true
X-GNOME-Autostart-Notify=false
X-KDE-autostart-after=panel
EOF

    local env_dir="${HOME}/.config/environment.d"
    mkdir -p "$env_dir"
    cat << 'EOF' > "${env_dir}/99-clak-im.conf"
QT_IM_MODULE=fcitx
XMODIFIERS=@im=fcitx
INPUT_METHOD=fcitx5
SDL_IM_MODULE=fcitx
EOF

    # stop running fcitx5 before writing profile to prevent in-memory profile overwrite
    if command -v fcitx5 >/dev/null 2>&1 && pidof fcitx5 >/dev/null 2>&1; then
        pkill -u "$(id -u)" fcitx5 2>/dev/null || true
        sleep 0.2
    fi

    local profile_file="${HOME}/.config/fcitx5/profile"
    mkdir -p "${HOME}/.config/fcitx5"
    if [ ! -f "$profile_file" ]; then
        cat << 'EOF' > "$profile_file"
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=clak

[Groups/0/Items/0]
Name=keyboard-us

[Groups/0/Items/1]
Name=clak

[GroupOrder]
0=Default
EOF
    else
        if ! grep -q "Name=clak" "$profile_file" 2>/dev/null; then
            local count
            count=$(grep -c "\[Groups/0/Items/" "$profile_file" 2>/dev/null || echo "1")
            if grep -q "\[GroupOrder\]" "$profile_file" 2>/dev/null; then
                sed -i "/\[GroupOrder\]/i \\\n[Groups/0/Items/${count}]\nName=clak\n" "$profile_file" 2>/dev/null || true
            else
                printf "\n[Groups/0/Items/%s]\nName=clak\n" "$count" >> "$profile_file" 2>/dev/null || true
            fi
        fi
        if grep -q "^DefaultIM=" "$profile_file" 2>/dev/null; then
            sed -i 's/^DefaultIM=.*/DefaultIM=clak/' "$profile_file" 2>/dev/null || true
        else
            sed -i '/^\[Groups\/0\]/a DefaultIM=clak' "$profile_file" 2>/dev/null || true
        fi
        # ensure base layout is us (not vn or vn-us, which map dead keys and break telex/vni)
        sed -i 's/^Default Layout=vn.*/Default Layout=us/' "$profile_file" 2>/dev/null || true
    fi

    # configure gtk im module for gnome and wayland compatibility
    for gtk_ver in "gtk-3.0" "gtk-4.0"; do
        local gtk_dir="${HOME}/.config/${gtk_ver}"
        local gtk_ini="${gtk_dir}/settings.ini"
        mkdir -p "$gtk_dir"
        if [ ! -f "$gtk_ini" ]; then
            cat << 'EOF' > "$gtk_ini"
[Settings]
gtk-im-module=fcitx
EOF
        elif ! grep -q "gtk-im-module" "$gtk_ini" 2>/dev/null; then
            if grep -q '^\[Settings\]' "$gtk_ini" 2>/dev/null; then
                sed -i '/^\[Settings\]/a gtk-im-module=fcitx' "$gtk_ini" 2>/dev/null || true
            else
                printf "\n[Settings]\ngtk-im-module=fcitx\n" >> "$gtk_ini" 2>/dev/null || true
            fi
        fi
    done

    log_step "$lbl_install" "Đã kích hoạt tự động chạy Clak Tiếng Việt cùng hệ thống"
}

# detect conflicting ibus and ask user before making changes
disable_ibus_conflict() {
    local is_sim="${1:-0}"
    local has_ibus=0
    if pidof ibus-daemon >/dev/null 2>&1 || [ -f "${HOME}/.config/autostart/ibus-daemon.desktop" ]; then
        has_ibus=1
    fi

    if [ "$has_ibus" -eq 1 ]; then
        if [ "$is_sim" -eq 1 ]; then
            log_step "$lbl_check" "Phát hiện IBus đang hoạt động (khi cài thật sẽ hỏi trước khi chuyển sang Fcitx5)"
            return
        fi

        log_step "$lbl_warn" "Phát hiện IBus đang chạy trên hệ thống"
        echo -e "  ${c_yellow}• Cả IBus và Fcitx5 cùng chạy có thể gây xung đột bộ gõ${c_reset}"
        echo -e "  ${c_yellow}• Nếu bạn đang dùng IBus cho bộ gõ khác (như ibus-mozc, ibus-hangul), bạn có thể giữ lại${c_reset}"
        if prompt_yn "  Bạn có muốn chuyển sang Fcitx5 và tạm dừng IBus không? [y/N]: " "n"; then
            if pidof ibus-daemon >/dev/null 2>&1; then
                ibus exit 2>/dev/null || true
                pkill -u "$(id -u)" ibus-daemon 2>/dev/null || true
            fi

            if command -v systemctl >/dev/null 2>&1 && systemctl --user is-active ibus-daemon.service >/dev/null 2>&1; then
                systemctl --user stop ibus-daemon.service 2>/dev/null || true
                systemctl --user disable ibus-daemon.service 2>/dev/null || true
            fi

            for f in "${HOME}/.config/autostart/ibus-daemon.desktop" "${HOME}/.config/autostart/ibus-ui-gtk3.desktop"; do
                if [ -f "$f" ]; then
                    mv "$f" "${f}.disabled-by-clak" 2>/dev/null || true
                fi
            done

            if command -v im-config >/dev/null 2>&1; then
                im-config -n fcitx5 2>/dev/null || true
            fi
            log_step "$lbl_install" "Đã ưu tiên Fcitx5 và tạm dừng xung đột IBus"
        else
            log_step "$lbl_check" "Giữ nguyên cấu hình IBus hiện tại theo lựa chọn của bạn"
            echo -e "  ${c_dim}Gợi ý: Nếu sau này muốn chuyển sang Fcitx5, bạn có thể chạy: im-config -n fcitx5${c_reset}"
        fi
    fi
}

# configure fcitx5 active by default and share input state
configure_fcitx5_behavior() {
    local is_sim="${1:-0}"
    if [ "$is_sim" -eq 1 ]; then
        return
    fi

    local cfg_dir="${HOME}/.config/fcitx5"
    local cfg_file="${cfg_dir}/config"
    mkdir -p "$cfg_dir"

    if [ -f "$cfg_file" ]; then
        # backup existing config before modifying
        [ ! -f "${cfg_file}.bak-clak" ] && cp "$cfg_file" "${cfg_file}.bak-clak" 2>/dev/null || true

        if grep -q '^\[Behavior\]' "$cfg_file" 2>/dev/null; then
            if ! grep -q '^ActiveByDefault=' "$cfg_file" 2>/dev/null; then
                sed -i '/^\[Behavior\]/a ActiveByDefault=True' "$cfg_file" 2>/dev/null || true
            fi
            if ! grep -q '^ShareInputState=' "$cfg_file" 2>/dev/null; then
                sed -i '/^\[Behavior\]/a ShareInputState=All' "$cfg_file" 2>/dev/null || true
            fi
        else
            cat << 'EOF' >> "$cfg_file"

[Behavior]
ActiveByDefault=True
ShareInputState=All
EOF
        fi
    else
        cat << 'EOF' > "$cfg_file"
[Behavior]
ActiveByDefault=True
ShareInputState=All
EOF
    fi
}

# apply im environment variables to live session
apply_live_environment() {
    local is_sim="${1:-0}"
    if [ "$is_sim" -eq 1 ]; then
        return
    fi

    export QT_IM_MODULE=fcitx
    export XMODIFIERS=@im=fcitx
    export SDL_IM_MODULE=fcitx

    if command -v systemctl >/dev/null 2>&1 && systemctl --user show-environment >/dev/null 2>&1; then
        systemctl --user set-environment \
            QT_IM_MODULE=fcitx \
            XMODIFIERS=@im=fcitx \
            SDL_IM_MODULE=fcitx 2>/dev/null || true
    fi

    if command -v dbus-update-activation-environment >/dev/null 2>&1; then
        dbus-update-activation-environment --systemd \
            QT_IM_MODULE=fcitx \
            XMODIFIERS=@im=fcitx \
            SDL_IM_MODULE=fcitx 2>/dev/null || true
    fi
}

# detect and configure desktop environments and window managers
configure_desktop_environment() {
    local is_sim="${1:-0}"
    local de="${XDG_CURRENT_DESKTOP:-}"
    local session_type="${XDG_SESSION_TYPE:-}"

    # 1. Hyprland
    if [ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] || [ "$de" = "Hyprland" ] || [ -d "${HOME}/.config/hypr" ]; then
        log_step "$lbl_de" "Phát hiện môi trường ${c_cyan}Hyprland${c_reset}"
        local hypr_cfg=""
        local is_lua=0
        if [ -f "${HOME}/.config/hypr/hyprland.lua" ]; then
            hypr_cfg="${HOME}/.config/hypr/hyprland.lua"
            is_lua=1
        elif [ -f "${HOME}/.config/hypr/hyprland.conf" ]; then
            hypr_cfg="${HOME}/.config/hypr/hyprland.conf"
        fi

        local need_env=1
        if [ -n "$hypr_cfg" ] && grep -q "XMODIFIERS" "$hypr_cfg" 2>/dev/null; then
            need_env=0
        fi

        if [ "$need_env" -eq 0 ]; then
            log_step "$lbl_de" "Cấu hình biến môi trường Hyprland đã có sẵn (${c_green}OK${c_reset})"
        else
            echo -e "  ${c_yellow}• Hyprland cần khai báo biến môi trường (XMODIFIERS, QT_IM_MODULE...)${c_reset}"
            echo -e "  ${c_yellow}• Giúp các ứng dụng XWayland, Java, game nhận diện đúng bộ gõ Fcitx5${c_reset}"
            if [ -n "$hypr_cfg" ]; then
                echo -e "  ${c_yellow}• File cấu hình: ${c_accent}${hypr_cfg}${c_reset}"
                if [ "$is_sim" -eq 1 ]; then
                    echo -e "  ${c_dim}[Giả lập] Sẽ hỏi người dùng có muốn tự động cấu hình Hyprland không [y/N]${c_reset}"
                elif prompt_yn "  Bạn có muốn Clak tự động thêm biến môi trường vào ${hypr_cfg} không? [y/N]: " "y"; then
                    if [ "$is_lua" -eq 1 ]; then
                        cat << 'EOF' >> "$hypr_cfg"

-- clak input method environment
hl.env("XMODIFIERS", "@im=fcitx")
hl.env("INPUT_METHOD", "fcitx5")
hl.env("SDL_IM_MODULE", "fcitx")
hl.env("QT_IM_MODULE", "fcitx")
EOF
                    else
                        cat << 'EOF' >> "$hypr_cfg"

# clak input method environment
env = XMODIFIERS,@im=fcitx
env = INPUT_METHOD,fcitx5
env = SDL_IM_MODULE,fcitx
env = QT_IM_MODULE,fcitx
exec-once = fcitx5 -d
EOF
                    fi
                    command -v hyprctl >/dev/null 2>&1 && hyprctl reload >/dev/null 2>&1 || true
                    log_step "$lbl_de" "Đã cập nhật cấu hình Hyprland thành công"
                else
                    echo ""
                    echo -e "  ${c_cyan}╭─ CẤU HÌNH THỦ CÔNG CHO HYPRLAND ───────────────────────────╮${c_reset}"
                    if [ "$is_lua" -eq 1 ]; then
                        echo -e "  ${c_cyan}│${c_reset}  Thêm các dòng sau vào file ${c_accent}${hypr_cfg}${c_reset}:"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}hl.env(\"XMODIFIERS\", \"@im=fcitx\")${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}hl.env(\"INPUT_METHOD\", \"fcitx5\")${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}hl.env(\"SDL_IM_MODULE\", \"fcitx\")${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}hl.env(\"QT_IM_MODULE\", \"fcitx\")${c_reset}"
                    else
                        echo -e "  ${c_cyan}│${c_reset}  Thêm các dòng sau vào file ${c_accent}${hypr_cfg}${c_reset}:"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}env = XMODIFIERS,@im=fcitx${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}env = INPUT_METHOD,fcitx5${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}env = SDL_IM_MODULE,fcitx${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}env = QT_IM_MODULE,fcitx${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}exec-once = fcitx5 -d${c_reset}"
                    fi
                    echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
                    echo ""
                fi
            fi
        fi
        return
    fi

    # 2. KDE Plasma
    if echo "$de" | grep -qi "kde\|plasma"; then
        log_step "$lbl_de" "Phát hiện môi trường ${c_cyan}KDE Plasma${c_reset}"
        if [ "$session_type" = "wayland" ]; then
            local kwinrc="${HOME}/.config/kwinrc"
            local cur_im=""
            if command -v kreadconfig6 >/dev/null 2>&1; then
                cur_im=$(kreadconfig6 --file kwinrc --group Wayland --key InputMethod 2>/dev/null || true)
            elif command -v kreadconfig5 >/dev/null 2>&1; then
                cur_im=$(kreadconfig5 --file kwinrc --group Wayland --key InputMethod 2>/dev/null || true)
            elif [ -f "$kwinrc" ]; then
                cur_im=$(grep -i "InputMethod=" "$kwinrc" 2>/dev/null | cut -d= -f2 || true)
            fi

            if echo "$cur_im" | grep -qi "fcitx"; then
                log_step "$lbl_de" "VirtualKeyboard trên KDE Plasma đã đặt Fcitx5 (${c_green}OK${c_reset})"
            else
                echo -e "  ${c_yellow}• Trên KDE Plasma Wayland, KWin cần đặt VirtualKeyboard thành Fcitx5${c_reset}"
                echo -e "  ${c_yellow}• Giúp bộ gõ tích hợp mượt mà và hiển thị candidate popup đúng vị trí${c_reset}"
                if [ "$is_sim" -eq 1 ]; then
                    echo -e "  ${c_dim}[Giả lập] Sẽ hỏi người dùng có muốn cấu hình VirtualKeyboard không [y/N]${c_reset}"
                elif prompt_yn "  Bạn có muốn Clak tự động cấu hình VirtualKeyboard cho KDE Plasma không? [y/N]: " "y"; then
                    local set_ok=0
                    local target_desktop="/usr/share/applications/fcitx5-wayland-launcher.desktop"
                    [ ! -f "$target_desktop" ] && target_desktop="/usr/share/applications/org.fcitx.Fcitx5.desktop"
                    if command -v kwriteconfig6 >/dev/null 2>&1; then
                        kwriteconfig6 --file kwinrc --group Wayland --key InputMethod "$target_desktop" 2>/dev/null || true
                        kwriteconfig6 --file kwinrc --group Wayland --key VirtualKeyboardEnabled true 2>/dev/null && set_ok=1 || true
                    elif command -v kwriteconfig5 >/dev/null 2>&1; then
                        kwriteconfig5 --file kwinrc --group Wayland --key InputMethod "$target_desktop" 2>/dev/null || true
                        kwriteconfig5 --file kwinrc --group Wayland --key VirtualKeyboardEnabled true 2>/dev/null && set_ok=1 || true
                    fi
                    if [ "$set_ok" -eq 1 ]; then
                        log_step "$lbl_de" "Đã cấu hình VirtualKeyboard thành Fcitx5 cho KDE Plasma"
                        echo -e "  ${c_yellow}• Lưu ý: KWin Wayland chỉ nạp VirtualKeyboard khi khởi động, cần đăng xuất (Logout) để có hiệu lực${c_reset}"
                    else
                        log_step "$lbl_warn" "Chưa tự động cấu hình được kwinrc, vui lòng chọn thủ công"
                        echo ""
                        echo -e "  ${c_cyan}╭─ CẤU HÌNH THỦ CÔNG CHO KDE PLASMA ─────────────────────────╮${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}  Mở ${c_bold}System Settings${c_reset} -> ${c_bold}Keyboard${c_reset} -> ${c_bold}Virtual Keyboard${c_reset}       ${c_cyan}│${c_reset}"
                        echo -e "  ${c_cyan}│${c_reset}  Chọn: ${c_green}Fcitx 5 Wayland Launcher${c_reset} rồi bấm Apply             ${c_cyan}│${c_reset}"
                        echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
                        echo ""
                    fi
                else
                    echo ""
                    echo -e "  ${c_cyan}╭─ CẤU HÌNH THỦ CÔNG CHO KDE PLASMA ─────────────────────────╮${c_reset}"
                    echo -e "  ${c_cyan}│${c_reset}  Mở ${c_bold}System Settings${c_reset} -> ${c_bold}Keyboard${c_reset} -> ${c_bold}Virtual Keyboard${c_reset}       ${c_cyan}│${c_reset}"
                    echo -e "  ${c_cyan}│${c_reset}  Chọn: ${c_green}Fcitx 5 Wayland Launcher${c_reset} rồi bấm Apply             ${c_cyan}│${c_reset}"
                    echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
                    echo ""
                fi
            fi
        fi
        return
    fi

    # 3. GNOME
    if echo "$de" | grep -qi "gnome"; then
        log_step "$lbl_de" "Phát hiện môi trường ${c_cyan}GNOME${c_reset}"
        if command -v gsettings >/dev/null 2>&1; then
            local cur_src
            cur_src=$(gsettings get org.gnome.desktop.input-sources sources 2>/dev/null || true)
            if echo "$cur_src" | grep -q "vn"; then
                echo -e "  ${c_yellow}• GNOME đang kích hoạt layout bàn phím Tiếng Việt của hệ điều hành${c_reset}"
                echo -e "  ${c_yellow}• Bàn phím này có phím chết (dead keys) sẽ xung đột với Fcitx5 và Clak${c_reset}"
                if [ "$is_sim" -eq 1 ]; then
                    echo -e "  ${c_dim}[Giả lập] Sẽ hỏi người dùng có muốn chuyển layout về chuẩn 'us' không [y/N]${c_reset}"
                elif prompt_yn "  Bạn có muốn Clak chuyển layout GNOME về chuẩn 'us' (tiếng Anh) để gõ qua Clak không? [y/N]: " "y"; then
                    local new_src
                    new_src=$(echo "$cur_src" | sed -e "s/'vn+us'/'us'/g" -e "s/'vn'/'us'/g")
                    gsettings set org.gnome.desktop.input-sources sources "$new_src" 2>/dev/null || true
                    log_step "$lbl_de" "Đã chuyển layout GNOME sang chuẩn 'us' thành công"
                else
                    echo ""
                    echo -e "  ${c_cyan}╭─ LƯU Ý CHO GNOME ──────────────────────────────────────────╮${c_reset}"
                    echo -e "  ${c_cyan}│${c_reset}  Mở ${c_bold}Settings${c_reset} -> ${c_bold}Keyboard${c_reset} -> mục ${c_bold}Input Sources${c_reset}                ${c_cyan}│${c_reset}"
                    echo -e "  ${c_cyan}│${c_reset}  Chỉ giữ lại ${c_green}English (US)${c_reset} và xóa bỏ bộ gõ Tiếng Việt mặc định ${c_cyan}│${c_reset}"
                    echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
                    echo ""
                fi
            fi
        fi
        return
    fi

    # 4. Sway / Niri / River / i3
    local wm_file=""
    local wm_name=""
    local wm_cmd=""
    if [ -n "${SWAYSOCK:-}" ] || [ "$de" = "sway" ] || [ -f "${HOME}/.config/sway/config" ]; then
        wm_file="${HOME}/.config/sway/config"
        wm_name="Sway"
        wm_cmd="exec --no-startup-id fcitx5 -d"
    elif [ -n "${NIRI_SOCKET:-}" ] || [ -f "${HOME}/.config/niri/config.kdl" ]; then
        wm_file="${HOME}/.config/niri/config.kdl"
        wm_name="Niri"
        wm_cmd='spawn-at-startup "fcitx5" "-d"'
    elif [ -f "${HOME}/.config/river/init" ]; then
        wm_file="${HOME}/.config/river/init"
        wm_name="River"
        wm_cmd="riverctl spawn 'fcitx5 -d'"
    elif [ -f "${HOME}/.config/i3/config" ] || [ "$de" = "i3" ]; then
        wm_file="${HOME}/.config/i3/config"
        wm_name="i3"
        wm_cmd="exec --no-startup-id fcitx5 -d"
    fi

    if [ -n "$wm_name" ]; then
        log_step "$lbl_de" "Phát hiện Window Manager: ${c_cyan}${wm_name}${c_reset}"
        if [ -f "$wm_file" ] && grep -q "fcitx5" "$wm_file" 2>/dev/null; then
            log_step "$lbl_de" "Lệnh khởi động fcitx5 đã có trong ${wm_name} (${c_green}OK${c_reset})"
        else
            echo -e "  ${c_yellow}• ${wm_name} không tự động chạy các ứng dụng trong ~/.config/autostart${c_reset}"
            echo -e "  ${c_yellow}• Cần thêm lệnh khởi động Fcitx5 vào file cấu hình: ${c_accent}${wm_file}${c_reset}"
            if [ "$is_sim" -eq 1 ]; then
                echo -e "  ${c_dim}[Giả lập] Sẽ hỏi người dùng có muốn thêm lệnh khởi động vào ${wm_name} không [y/N]${c_reset}"
            elif [ -f "$wm_file" ] && prompt_yn "  Bạn có muốn Clak tự động thêm dòng khởi động vào ${wm_file} không? [y/N]: " "y"; then
                printf "\n# clak autostart\n%s\n" "$wm_cmd" >> "$wm_file"
                log_step "$lbl_de" "Đã thêm lệnh khởi động fcitx5 vào ${wm_name}"
            else
                echo ""
                echo -e "  ${c_cyan}╭─ CẤU HÌNH KHỞI ĐỘNG CHO ${wm_name} ────────────────────────╮${c_reset}"
                echo -e "  ${c_cyan}│${c_reset}  Thêm dòng sau vào file cấu hình ${c_accent}${wm_file}${c_reset}:"
                echo -e "  ${c_cyan}│${c_reset}    ${c_bold}${wm_cmd}${c_reset}"
                echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
                echo ""
            fi
        fi
    fi
}

# detect and configure jetbrains ides for wayland/xwayland stability
configure_jetbrains_compatibility() {
    local is_sim="${1:-0}"
    local jb_root="${HOME}/.config/JetBrains"

    # only run if jetbrains is detected on the system
    local jb_dirs=()
    if [ -d "$jb_root" ]; then
        for d in "$jb_root"/*; do
            if [ -d "$d" ]; then
                local bname
                bname=$(basename "$d")
                case "$bname" in
                    Idea*|IntelliJ*|PyCharm*|CLion*|WebStorm*|Rider*|DataGrip*|RustRover*|GoLand*|PhpStorm*|RubyMine*|Aqua*|Fleet*|DataSpell*|Gateway*|JetBrainsGateway*|MPS*|AndroidStudio*|*Studio*)
                        jb_dirs+=("$d")
                        ;;
                esac
            fi
        done
    fi

    # also check android studio config path
    if [ -d "${HOME}/.config/Google" ]; then
        for d in "${HOME}/.config/Google"/AndroidStudio*; do
            [ -d "$d" ] && jb_dirs+=("$d")
        done
    fi

    # if no jetbrains product is installed, exit silently
    if [ ${#jb_dirs[@]} -eq 0 ]; then
        return 0
    fi

    # check which ides still need the xwayland vmoptions fix
    local unconfigured=()
    for d in "${jb_dirs[@]}"; do
        local has_fix=0
        for vmo in "$d"/*64.vmoptions; do
            if [ -f "$vmo" ] && grep -q "sun\.awt\.X11\.XToolkit" "$vmo" 2>/dev/null && grep -q "idea\.input\.method\.disabler\.notification\.muted=true" "$vmo" 2>/dev/null; then
                has_fix=1
                break
            fi
        done
        if [ "$has_fix" -eq 0 ]; then
            unconfigured+=("$d")
        fi
    done

    log_step "$lbl_jb" "Phát hiện hệ thống có cài đặt JetBrains IDE (${c_cyan}${#jb_dirs[@]} phiên bản${c_reset})"

    if [ ${#unconfigured[@]} -eq 0 ]; then
        log_step "$lbl_jb" "Tất cả IDE JetBrains đã được tối ưu sẵn cho Wayland (${c_green}OK${c_reset})"
        return 0
    fi

    echo -e "  ${c_yellow}• Trên Wayland, JetBrains Runtime có lỗi mất focus bộ gõ khi chuyển tab (JBR-5672)${c_reset}"
    echo -e "  ${c_yellow}• Giải pháp: Ép JetBrains qua XWayland và tắt cơ chế disabler thông báo tắt bộ gõ${c_reset}"
    echo -e "  ${c_yellow}• Màn hình hiển thị sắc nét 1:1, không mất focus và gõ tiếng Việt ổn định tuyệt đối${c_reset}"

    if [ "$is_sim" -eq 1 ]; then
        echo -e "  ${c_dim}[Giả lập] Sẽ hỏi người dùng có muốn cấu hình vmoptions cho ${#unconfigured[@]} IDE JetBrains không [y/N]${c_reset}"
        return 0
    fi

    if prompt_yn "  Bạn có muốn Clak tự động cấu hình vmoptions cho ${#unconfigured[@]} IDE này không? [y/N]: " "y"; then
        local patched_count=0
        for d in "${unconfigured[@]}"; do
            local dir_name
            dir_name=$(basename "$d")
            local vmo_target=""

            local existing_vmo
            existing_vmo=$(compgen -G "$d/*64.vmoptions" | head -1 || true)
            if [ -n "$existing_vmo" ] && [ -f "$existing_vmo" ]; then
                vmo_target="$existing_vmo"
            else
                local prefix="idea"
                case "$dir_name" in
                    Idea*|IntelliJ*) prefix="idea" ;;
                    PyCharm*) prefix="pycharm" ;;
                    CLion*) prefix="clion" ;;
                    WebStorm*) prefix="webstorm" ;;
                    Rider*) prefix="rider" ;;
                    DataGrip*) prefix="datagrip" ;;
                    RustRover*) prefix="rustrover" ;;
                    GoLand*) prefix="goland" ;;
                    PhpStorm*) prefix="phpstorm" ;;
                    RubyMine*) prefix="rubymine" ;;
                    Aqua*) prefix="aqua" ;;
                    DataSpell*) prefix="dataspell" ;;
                    Gateway*|JetBrainsGateway*) prefix="gateway" ;;
                    MPS*) prefix="mps" ;;
                    *Studio*) prefix="studio" ;;
                esac
                vmo_target="${d}/${prefix}64.vmoptions"
            fi

            local patched=0
            if [ -f "$vmo_target" ]; then
                if ! grep -q "sun\.awt\.X11\.XToolkit" "$vmo_target" 2>/dev/null; then
                    printf "\n-Dawt.toolkit.name=sun.awt.X11.XToolkit\n" >> "$vmo_target"
                    patched=1
                fi
                if ! grep -q "idea\.input\.method\.disabler\.notification\.muted=true" "$vmo_target" 2>/dev/null; then
                    printf -- "-Didea.input.method.disabler.notification.muted=true\n" >> "$vmo_target"
                    patched=1
                fi
            else
                cat << 'EOF' > "$vmo_target"
-Dawt.toolkit.name=sun.awt.X11.XToolkit
-Didea.input.method.disabler.notification.muted=true
EOF
                patched=1
            fi
            if [ "$patched" -eq 1 ]; then
                patched_count=$((patched_count + 1))
            fi
        done
        log_step "$lbl_jb" "Đã tối ưu cấu hình vmoptions cho ${c_green}${patched_count} IDE JetBrains${c_reset}"
    else
        echo ""
        echo -e "  ${c_cyan}╭─ CẤU HÌNH THỦ CÔNG CHO JETBRAINS ──────────────────────────╮${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}  Mở IDE JetBrains -> Menu ${c_bold}Help${c_reset} -> ${c_bold}Edit Custom VM Options...${c_reset}    ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}  Thêm 2 dòng sau vào cuối file rồi khởi động lại IDE:         ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}                                                               ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}-Dawt.toolkit.name=sun.awt.X11.XToolkit${c_reset}                    ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}-Didea.input.method.disabler.notification.muted=true${c_reset}       ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
        echo ""
    fi
}

# activate clak input method and reconnect wayland compositor
activate_clak_and_reconnect_compositor() {
    local is_sim="${1:-0}"
    if [ "$is_sim" -eq 1 ]; then
        return
    fi

    # best-effort compositor virtual keyboard reset
    if [ "${XDG_SESSION_TYPE:-}" = "wayland" ]; then
        case "${XDG_CURRENT_DESKTOP:-}" in
            KDE|kde|KDE-Plasma|plasma)
                local qdbus_cmd=""
                if command -v qdbus6 >/dev/null 2>&1; then
                    qdbus_cmd="qdbus6"
                elif command -v qdbus >/dev/null 2>&1; then
                    qdbus_cmd="qdbus"
                fi
                if [ -n "$qdbus_cmd" ]; then
                    $qdbus_cmd org.kde.KWin /VirtualKeyboard org.freedesktop.DBus.Properties.Set \
                        org.kde.kwin.VirtualKeyboard enabled false 2>/dev/null || true
                    sleep 0.1
                    $qdbus_cmd org.kde.KWin /VirtualKeyboard org.freedesktop.DBus.Properties.Set \
                        org.kde.kwin.VirtualKeyboard enabled true 2>/dev/null || true
                fi
                ;;
            GNOME|gnome|GNOME-Classic|X-Cinnamon|Cinnamon|cinnamon)
                if command -v gsettings >/dev/null 2>&1; then
                    local cur_src
                    cur_src=$(gsettings get org.gnome.desktop.input-sources sources 2>/dev/null || true)
                    if [ -n "$cur_src" ] && [ "$cur_src" != "@as []" ]; then
                        # If current GNOME layout is vn or vn+us, switch to us to avoid dead key conflicts with IME
                        if echo "$cur_src" | grep -q "vn"; then
                            cur_src=$(echo "$cur_src" | sed -e "s/'vn+us'/'us'/g" -e "s/'vn'/'us'/g")
                        fi
                        gsettings set org.gnome.desktop.input-sources sources "[]" 2>/dev/null || true
                        sleep 0.1
                        gsettings set org.gnome.desktop.input-sources sources "$cur_src" 2>/dev/null || true
                    fi
                fi
                ;;
        esac
    fi

    # retry loop to wait for fcitx5 dbus interface to become ready
    local retry=0
    while [ "$retry" -lt 15 ]; do
        if command -v gdbus >/dev/null 2>&1; then
            local cur_grp
            cur_grp=$(gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller --method org.fcitx.Fcitx.Controller1.CurrentInputMethodGroup 2>/dev/null | tr -d "()', " || echo "")
            if [ -n "$cur_grp" ]; then
                gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
                    --method org.fcitx.Fcitx.Controller1.SetInputMethodGroupInfo "$cur_grp" "us" "[('clak', '')]" >/dev/null 2>&1 || true
            fi
            if gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
                --method org.fcitx.Fcitx.Controller1.SetCurrentIM "clak" >/dev/null 2>&1; then
                gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
                    --method org.fcitx.Fcitx.Controller1.Save >/dev/null 2>&1 || true
                break
            fi
        elif command -v qdbus6 >/dev/null 2>&1; then
            if qdbus6 org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1.SetCurrentIM "clak" >/dev/null 2>&1; then
                qdbus6 org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1.Save >/dev/null 2>&1 || true
                break
            fi
        elif command -v qdbus >/dev/null 2>&1; then
            if qdbus org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1.SetCurrentIM "clak" >/dev/null 2>&1; then
                qdbus org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1.Save >/dev/null 2>&1 || true
                break
            fi
        elif command -v busctl >/dev/null 2>&1; then
            if busctl --user call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 SetCurrentIM s "clak" >/dev/null 2>&1; then
                busctl --user call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 Save >/dev/null 2>&1 || true
                break
            fi
        fi
        sleep 0.2
        retry=$((retry + 1))
    done
}

# simulation flow
run_simulation() {
    # 1. detect os and arch
    local arch
    arch=$(uname -m)
    log_step "$lbl_check" "Hệ thống hợp lệ: ${c_purple}linux-${arch}${c_reset}"

    # 2. detect ime framework (auto-detect active/installed, fallback to fcitx5)
    local ime_framework
    ime_framework=$(detect_ime_framework "$ime_preference")
    log_step "$lbl_check" "Bộ gõ nền được chọn: ${c_cyan}${ime_framework}${c_reset}"

    if [ "$ime_framework" = "fcitx5" ]; then
        ensure_fcitx5 1
        disable_ibus_conflict 1
    else
        log_step "$lbl_ibus" "Phát hiện đang dùng IBus, giữ nguyên daemon IBus hiện tại"
    fi

    # 3. simulated version tag
    local sim_tag="${release_tag:-v0.1.0}"
    log_step "$lbl_fetch" "Phiên bản cài đặt: ${c_cyan}${sim_tag}${c_reset}"

    # 4. simulated download
    local bundle_name="clak-${sim_tag#v}-linux-${arch}.tar.gz"
    spin_download "Đang tải ${bundle_name} (~1.8 MB)" 1843
    log_step "$lbl_fetch" "Tải về thành công · Mã băm ${c_green}SHA256${c_reset} chính xác"

    # 5. simulated install destination
    local install_scope="$ime_framework"
    [ "$install_both" -eq 1 ] && install_scope="both"

    local dest_dir="${HOME}/.local/lib/fcitx5"
    local prefix_dir="${HOME}/.local"
    if [ "$target_mode" = "system" ]; then
        dest_dir="/usr/lib/fcitx5"
        prefix_dir="/usr"
        print_system_sudo_notice
        echo -e "  ${c_dim}[Giả lập] Sẽ hỏi mật khẩu sudo tại đây để sao chép file${c_reset}"
    fi
    if [ "$install_scope" = "fcitx5" ] || [ "$install_scope" = "both" ]; then
        log_step "$lbl_install" "Đã cài ${c_accent}${dest_dir}/libclak.so${c_reset}"
        log_step "$lbl_install" "Đã cài ${c_accent}${prefix_dir}/share/fcitx5/addon/clak.conf${c_reset}"
        log_step "$lbl_install" "Đã cài ${c_accent}${prefix_dir}/share/fcitx5/inputmethod/clak.conf${c_reset}"
    fi
    if [ "$install_scope" = "ibus" ] || [ "$install_scope" = "both" ]; then
        log_step "$lbl_install" "Đã cài ${c_accent}${prefix_dir}/bin/ibus-engine-clak${c_reset}"
        log_step "$lbl_install" "Đã cài ${c_accent}${prefix_dir}/share/ibus/component/clak.xml${c_reset}"
    fi

    # 6. check uinput and input permissions
    configure_uinput_permissions 1

    # 7. configure ime-specific integrations
    if [ "$ime_framework" = "fcitx5" ]; then
        configure_wps_compatibility 1
        configure_steam_compatibility 1
        configure_desktop_environment 1
        configure_jetbrains_compatibility 1
        configure_autostart 1
        spin_step "Đang nạp lại daemon Fcitx5..." 0.6
        printf "\r\033[K\n"
        echo -e "${c_green}✔ Cài đặt Clak thành công vào hệ thống Fcitx5!${c_reset}"
        echo -e "  ${c_cyan}::${c_reset} Vào cấu hình Fcitx5 (${c_cyan}fcitx5-configtool${c_reset}) để thêm Clak vào danh sách bộ gõ"
        echo -e "  ${c_yellow}:: Lưu ý:${c_reset} ${c_bold}Hãy tắt hết các bàn phím khác và chỉ thêm mỗi Clak. Nó đã hỗ trợ sẵn gõ cả tiếng Anh và tiếng Việt${c_reset}"
        if echo "${XDG_CURRENT_DESKTOP:-}" | grep -qi "kde\|plasma"; then
            echo -e "  ${c_cyan}:: Riêng người dùng KDE Plasma Wayland:${c_reset}"
            echo -e "     ${c_yellow}• Vui lòng Đăng xuất (Logout) và Đăng nhập lại để KWin nạp giao thức bộ gõ Wayland${c_reset}"
            echo -e "     ${c_yellow}• Sau khi đăng nhập lại, bộ gõ sẽ tự động kích hoạt trên toàn bộ ứng dụng${c_reset}"
        fi
    else
        spin_step "Đang nạp lại daemon IBus..." 0.6
        printf "\r\033[K\n"
        echo -e "${c_green}✔ Cài đặt Clak thành công vào hệ thống IBus!${c_reset}"
        echo -e "  ${c_cyan}::${c_reset} Chạy ${c_cyan}clak doctor --fix${c_reset} hoặc mở Cài đặt bàn phím (GNOME Settings / ibus-setup) để thêm Clak"
        echo -e "  ${c_yellow}:: Lưu ý:${c_reset} ${c_bold}Clak đã hỗ trợ sẵn gõ cả tiếng Anh và tiếng Việt${c_reset}"
    fi
    echo ""
}

# actual installation flow
run_install() {
    # 1. detect architecture
    local arch
    arch=$(get_arch)
    log_step "$lbl_check" "Kiến trúc phần cứng: ${c_purple}${arch}${c_reset}"

    # 2. detect ime framework (auto-detect active/installed, fallback to fcitx5)
    local ime_framework
    ime_framework=$(detect_ime_framework "$ime_preference")
    log_step "$lbl_check" "Bộ gõ nền được chọn: ${c_cyan}${ime_framework}${c_reset}"

    if [ "$ime_framework" = "fcitx5" ]; then
        ensure_fcitx5 0
        disable_ibus_conflict 0
    else
        log_step "$lbl_ibus" "Phát hiện đang dùng IBus, giữ nguyên daemon IBus hiện tại"
    fi

    # 3. check curl or wget
    local has_curl=0
    local has_wget=0
    if command -v curl >/dev/null 2>&1; then
        has_curl=1
    elif command -v wget >/dev/null 2>&1; then
        has_wget=1
    else
        err "Cần có curl hoặc wget để tải bộ cài Clak"
    fi

    # 3. get download url from github
    local release_path="/releases/latest"
    if [ -n "$release_tag" ]; then
        release_path="/releases/tags/${release_tag}"
    fi

    local tmp_response
    tmp_response=$(mktemp)

    (
        if [ "$has_curl" -eq 1 ]; then
            curl -sL -w "\n%{http_code}" \
                ${GITHUB_TOKEN:+-H "Authorization: Bearer ${GITHUB_TOKEN}"} \
                "${api_url}/repos/${repo}${release_path}" > "$tmp_response"
        else
            wget -q -O "$tmp_response" \
                ${GITHUB_TOKEN:+--header "Authorization: Bearer ${GITHUB_TOKEN}"} \
                "${api_url}/repos/${repo}${release_path}"
            echo "200" >> "$tmp_response"
        fi
    ) &
    spin_pid $! "Đang truy vấn phiên bản phát hành từ GitHub..." 1

    local http_code
    http_code=$(tail -n1 "$tmp_response" 2>/dev/null || echo "200")
    local releases_json
    releases_json=$(sed '$d' "$tmp_response" 2>/dev/null || cat "$tmp_response")
    rm -f "$tmp_response"

    if [ "$http_code" = "404" ]; then
        err "Không tìm thấy bản phát hành nào trên GitHub. Có thể dự án chưa công bố release."
    fi

    local tag_name
    tag_name=$(echo "$releases_json" | grep '"tag_name":' | head -1 | cut -d '"' -f 4 || echo "$release_tag")
    local download_url=""
    local archive_pat="${arch}.tar.xz"
    download_url=$(echo "$releases_json" | grep "browser_download_url" | grep "${arch}\.tar\.xz" | head -1 | cut -d '"' -f 4 || true)
    if [ -z "$download_url" ]; then
        download_url=$(echo "$releases_json" | grep "browser_download_url" | grep "${arch}\.tar\.gz" | head -1 | cut -d '"' -f 4 || true)
        archive_pat="${arch}.tar.gz"
    fi

    if [ -z "$download_url" ]; then
        err "Không tìm thấy file nén '${arch}.tar.xz' hoặc '${arch}.tar.gz' trong bản phát hành ${tag_name}"
    fi

    local archive_size_bytes=0
    archive_size_bytes=$(echo "$releases_json" | awk -v pat="${archive_pat}" 'index($0, pat) {flag=1} flag && /"size":/ {gsub(/[^0-9]/, "", $0); print; exit}' || echo 0)
    local archive_kb=0
    if [ -n "$archive_size_bytes" ] && [ "$archive_size_bytes" -gt 0 ] 2>/dev/null; then
        archive_kb=$((archive_size_bytes / 1024))
    fi

    log_step "$lbl_fetch" "Phiên bản chỉ định: ${c_cyan}${tag_name}${c_reset}"

    # 4. download release archive
    tmp_dir=$(mktemp -d)

    local archive_name
    archive_name=$(basename "$download_url")

    (
        cd "$tmp_dir"
        if [ "$has_curl" -eq 1 ]; then
            curl -sLO "$download_url"
        else
            wget -q "$download_url"
        fi
    ) &
    local dl_pid=$!
    spin_download "Đang tải ${archive_name}" "$archive_kb" "$dl_pid" "${tmp_dir}/${archive_name}"
    wait "$dl_pid" 2>/dev/null || true

    log_step "$lbl_fetch" "Tải về thành công"

    # verify checksum if checksums.txt exists in release
    local checksums_url
    checksums_url=$(echo "$releases_json" | grep "browser_download_url" | grep "checksums\.txt" | head -1 | cut -d '"' -f 4 || true)
    if [ -n "$checksums_url" ]; then
        (
            cd "$tmp_dir"
            if [ "$has_curl" -eq 1 ]; then
                curl -sLO "$checksums_url"
            else
                wget -q "$checksums_url"
            fi
        )
        if [ -f "${tmp_dir}/checksums.txt" ] && command -v sha256sum >/dev/null 2>&1; then
            local expected_hash
            expected_hash=$(grep "${archive_name}" "${tmp_dir}/checksums.txt" | awk '{print $1}')
            if [ -n "$expected_hash" ]; then
                local actual_hash
                actual_hash=$(sha256sum "${tmp_dir}/${archive_name}" | awk '{print $1}')
                if [ "$expected_hash" != "$actual_hash" ]; then
                    err "Xác thực mã băm SHA256 thất bại! File tải về có thể đã bị can thiệp."
                fi
                log_step "$lbl_check" "Xác thực SHA256 thành công (${actual_hash:0:16}...)"
            fi
        fi
    fi

    # 5. extract archive and install bundle for active frontend (or both with --all)
    tar -xf "${tmp_dir}/${archive_name}" -C "$tmp_dir"
    local install_scope="$ime_framework"
    [ "$install_both" -eq 1 ] && install_scope="both"
    install_release_bundle "$tmp_dir" "$target_mode" "print_system_sudo_notice" "$lbl_install" "$install_scope"

    # save installed version and scripts for offline update/uninstall
    install -d -m 755 "${HOME}/.local/share/clak/lib"
    echo "$tag_name" > "${HOME}/.local/share/clak/version"
    record_last_frontend "$ime_framework"
    if [ -f "${script_dir}/update.sh" ]; then
        install -m 755 "${script_dir}/update.sh" "${HOME}/.local/share/clak/update.sh" 2>/dev/null || true
    fi
    if [ -f "${script_dir}/uninstall.sh" ]; then
        install -m 755 "${script_dir}/uninstall.sh" "${HOME}/.local/share/clak/uninstall.sh" 2>/dev/null || true
    fi
    for lib_f in "${script_dir}/lib/"*.sh "${tmp_lib_dir:-/nonexistent}/"*.sh; do
        [ -f "$lib_f" ] && install -m 644 "$lib_f" "${HOME}/.local/share/clak/lib/$(basename "$lib_f")" 2>/dev/null || true
    done

    # clean up temporary archive directory
    if [ -n "${tmp_dir:-}" ] && [ -d "$tmp_dir" ]; then
        rm -rf "$tmp_dir"
        tmp_dir=""
    fi

    # 7. check and configure uinput and input permission automatically
    configure_uinput_permissions 0

    if [ "$ime_framework" = "fcitx5" ]; then
        configure_wps_compatibility 0
        configure_steam_compatibility 0
        configure_desktop_environment 0
        configure_jetbrains_compatibility 0
        configure_autostart 0
        configure_fcitx5_behavior 0
        apply_live_environment 0

        if command -v fcitx5 >/dev/null 2>&1; then
            (
                fcitx5 -r -d >/dev/null 2>&1 || true
                sleep 0.4
            ) &
            local reload_pid=$!
            spin_pid "$reload_pid" "Đang khởi động lại daemon Fcitx5..." 1
            wait "$reload_pid" 2>/dev/null || true
            activate_clak_and_reconnect_compositor 0
        fi

        printf "\r\033[K\n"
        echo -e "${c_green}✔ Cài đặt Clak thành công vào hệ thống Fcitx5!${c_reset}"
        echo -e "  ${c_cyan}::${c_reset} Vào cấu hình Fcitx5 (${c_cyan}fcitx5-configtool${c_reset}) để thêm Clak vào danh sách bộ gõ để sử dụng"
        echo -e "  ${c_yellow}:: Lưu ý:${c_reset} ${c_bold}Hãy tắt hết các bàn phím khác và chỉ thêm mỗi Clak. Nó hỗ trợ gõ cả tiếng Anh và tiếng Việt${c_reset}"
        if echo "${XDG_CURRENT_DESKTOP:-}" | grep -qi "kde\|plasma"; then
            echo -e "  ${c_cyan}:: Riêng người dùng KDE Plasma Wayland:${c_reset}"
            echo -e "     ${c_yellow}• Vui lòng Đăng xuất (Logout) và Đăng nhập lại để KWin nạp giao thức bộ gõ Wayland${c_reset}"
            echo -e "     ${c_yellow}• Sau khi đăng nhập lại, bộ gõ sẽ tự động kích hoạt trên toàn bộ ứng dụng${c_reset}"
        fi
    else
        (
            reload_ibus
            sleep 0.4
        ) &
        local reload_pid=$!
        spin_pid "$reload_pid" "Đang khởi động lại daemon IBus..." 1
        wait "$reload_pid" 2>/dev/null || true

        printf "\r\033[K\n"
        echo -e "${c_green}✔ Cài đặt Clak thành công vào hệ thống IBus!${c_reset}"
        echo -e "  ${c_cyan}::${c_reset} Chạy ${c_cyan}clak doctor --fix${c_reset} để tự động thêm Clak vào IBus/GNOME, hoặc mở Cài đặt bàn phím để chọn Clak"
        echo -e "  ${c_yellow}:: Lưu ý:${c_reset} ${c_bold}Clak đã hỗ trợ sẵn gõ cả tiếng Anh và tiếng Việt${c_reset}"
    fi
    echo ""
    if command -v notify-send >/dev/null 2>&1; then
        notify-send -i org.fcitx.Fcitx5.clak "Clak" "Cài đặt thành công! Clak đã hỗ trợ gõ cả tiếng Anh và tiếng Việt" 2>/dev/null || true
    fi
}

# main router
if [ "$dry_run" -eq 1 ]; then
    run_simulation
else
    run_install
fi
