#!/usr/bin/env bash
# shared ime detection, daemon reload, bundle installation, and app compatibility helpers

read_last_frontend() {
    local f="${XDG_DATA_HOME:-${HOME}/.local/share}/clak/last_frontend"
    if [ -f "$f" ]; then
        tr -d ' \r\n' < "$f" 2>/dev/null || true
    fi
}

record_last_frontend() {
    local fe="$1"
    [ "$fe" = "fcitx5" ] || [ "$fe" = "ibus" ] || return 0
    local dir="${XDG_DATA_HOME:-${HOME}/.local/share}/clak"
    mkdir -p "$dir"
    printf '%s\n' "$fe" > "${dir}/last_frontend"
}

# auto-detect active, last-used, or installed ime framework, defaulting to fcitx5
detect_ime_framework() {
    local pref="${1:-auto}"
    if [ "$pref" = "fcitx5" ] || [ "$pref" = "ibus" ]; then
        echo "$pref"
        return 0
    fi

    local uid fcitx_running=0 ibus_running=0
    uid=$(id -u)
    pgrep -u "$uid" -x fcitx5 >/dev/null 2>&1 && fcitx_running=1
    pgrep -u "$uid" -x ibus-daemon >/dev/null 2>&1 && ibus_running=1

    if [ "$fcitx_running" -eq 1 ] && [ "$ibus_running" -eq 0 ]; then
        echo "fcitx5"
        return 0
    fi
    if [ "$ibus_running" -eq 1 ] && [ "$fcitx_running" -eq 0 ]; then
        echo "ibus"
        return 0
    fi

    local last_fe
    last_fe=$(read_last_frontend)
    if [ "$last_fe" = "fcitx5" ] || [ "$last_fe" = "ibus" ]; then
        echo "$last_fe"
        return 0
    fi

    if command -v fcitx5 >/dev/null 2>&1; then
        echo "fcitx5"
        return 0
    fi
    if command -v ibus-daemon >/dev/null 2>&1; then
        echo "ibus"
        return 0
    fi

    echo "fcitx5"
}

reload_fcitx5() {
    if command -v gdbus >/dev/null 2>&1; then
        gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
            --method org.fcitx.Fcitx.Controller1.Restart >/dev/null 2>&1 || true
    fi
    if command -v systemctl >/dev/null 2>&1 && systemctl --user is-active fcitx5.service >/dev/null 2>&1; then
        systemctl --user restart fcitx5.service >/dev/null 2>&1 || true
    elif command -v fcitx5 >/dev/null 2>&1; then
        fcitx5 -r -d >/dev/null 2>&1 || true
    fi
    if command -v fcitx5-remote >/dev/null 2>&1; then
        fcitx5-remote -s clak >/dev/null 2>&1 || true
    fi
}

reload_ibus() {
    if command -v ibus >/dev/null 2>&1 && pgrep -u "$(id -u)" -x ibus-daemon >/dev/null 2>&1; then
        ibus restart >/dev/null 2>&1 || true
    fi
}

reload_ime_daemons() {
    local uid
    uid=$(id -u)
    if pgrep -u "$uid" -x fcitx5 >/dev/null 2>&1 || command -v fcitx5 >/dev/null 2>&1; then
        reload_fcitx5
    fi
    if pgrep -u "$uid" -x ibus-daemon >/dev/null 2>&1; then
        reload_ibus
    fi
}

# detect which frontend(s) are already installed on the system for updates
detect_installed_clak_scope() {
    local has_fcitx5=0
    local has_ibus=0

    for d in $(get_user_addon_dirs) $(get_system_addon_dirs); do
        [ -f "$d/libclak.so" ] && has_fcitx5=1 && break
    done
    if [ -f "${HOME}/.local/bin/ibus-engine-clak" ] || [ -f "/usr/bin/ibus-engine-clak" ] || \
       [ -f "${HOME}/.local/share/ibus/component/clak.xml" ] || [ -f "/usr/share/ibus/component/clak.xml" ]; then
        has_ibus=1
    fi

    if [ "$has_fcitx5" -eq 1 ] && [ "$has_ibus" -eq 1 ]; then
        echo "both"
    elif [ "$has_ibus" -eq 1 ]; then
        echo "ibus"
    elif [ "$has_fcitx5" -eq 1 ]; then
        echo "fcitx5"
    else
        detect_ime_framework "auto"
    fi
}

# install extracted release bundle (fcitx5/ibus/both + cli, gui, desktop, icons)
install_release_bundle() {
    local src_root="$1"
    local mode="$2"
    local sudo_notice_fn="${3:-}"
    local log_lbl="${4:-$lbl_install}"
    local frontend_scope="${5:-both}"

    local install_fcitx5=0
    local install_ibus=0
    case "$frontend_scope" in
        fcitx5) install_fcitx5=1 ;;
        ibus)   install_ibus=1 ;;
        *)      install_fcitx5=1; install_ibus=1 ;;
    esac

    local lib_src=""
    if [ -f "${src_root}/usr/lib/fcitx5/libclak.so" ]; then
        lib_src="${src_root}/usr/lib/fcitx5/libclak.so"
    elif compgen -G "${src_root}/usr/lib/*/fcitx5/libclak.so" >/dev/null 2>&1; then
        lib_src=$(compgen -G "${src_root}/usr/lib/*/fcitx5/libclak.so" | head -1)
    else
        lib_src=$(find "${src_root}" -name "libclak.so" 2>/dev/null | head -1 || true)
    fi

    local addon_src="${src_root}/usr/share/fcitx5/addon/clak.conf"
    local im_src="${src_root}/usr/share/fcitx5/inputmethod/clak.conf"
    local ibus_bin_src="${src_root}/usr/bin/ibus-engine-clak"
    local ibus_xml_src="${src_root}/usr/share/ibus/component/clak.xml"
    local gui_src="${src_root}/usr/bin/clak-gui"
    local cli_src="${src_root}/usr/bin/clak"
    local desktop_src="${src_root}/usr/share/applications/clak-gui.desktop"
    local icons_src="${src_root}/usr/share/icons"

    if [ "$install_fcitx5" -eq 1 ] && { [ -z "$lib_src" ] || [ ! -f "$lib_src" ]; }; then
        err "Gói cài đặt bị lỗi: không tìm thấy file libclak.so"
    fi
    if [ "$install_ibus" -eq 1 ] && [ ! -f "$ibus_bin_src" ]; then
        err "Gói cài đặt không chứa ibus-engine-clak"
    fi

    local glibc_probe=""
    [ "$install_fcitx5" -eq 1 ] && [ -f "$lib_src" ] && glibc_probe="$lib_src"
    [ -z "$glibc_probe" ] && [ "$install_ibus" -eq 1 ] && [ -f "$ibus_bin_src" ] && glibc_probe="$ibus_bin_src"
    if [ -n "$glibc_probe" ] && command -v ldd >/dev/null 2>&1; then
        local ldd_check
        ldd_check=$(ldd "$glibc_probe" 2>&1 || true)
        if echo "$ldd_check" | grep -q "version \`GLIBC_.*' not found"; then
            local missing_glibc
            missing_glibc=$(echo "$ldd_check" | grep "version \`GLIBC_" | head -1 | sed -e 's/.*version `//' -e 's/'\'' not found.*//')
            log_step "$lbl_warn" "Cảnh báo tương thích: gói nhị phân yêu cầu GLIBC $missing_glibc (hệ thống hiện tại chưa có)"
        fi
    fi

    local lib_dest addon_dest im_dest bin_dest app_dest icon_dest ibus_comp_dest
    if [ "$mode" = "system" ]; then
        lib_dest="/usr/lib/fcitx5"
        addon_dest="/usr/share/fcitx5/addon"
        im_dest="/usr/share/fcitx5/inputmethod"
        bin_dest="/usr/bin"
        app_dest="/usr/share/applications"
        icon_dest="/usr/share/icons"
        ibus_comp_dest="/usr/share/ibus/component"
        [ -n "$sudo_notice_fn" ] && "$sudo_notice_fn"

        if [ "$install_fcitx5" -eq 1 ]; then
            run_sudo install -d -m 755 "$lib_dest" "$addon_dest" "$im_dest"
            run_sudo install -m 755 "$lib_src" "${lib_dest}/libclak.so"
            run_sudo install -m 644 "$addon_src" "${addon_dest}/clak.conf"
            run_sudo install -m 644 "$im_src" "${im_dest}/clak.conf"

            for d in $(get_system_addon_dirs); do
                if [ "$d" != "$lib_dest" ] && [ -d "$(dirname "$d")" ]; then
                    run_sudo install -d -m 755 "$d"
                    run_sudo ln -sf "${lib_dest}/libclak.so" "$d/libclak.so" 2>/dev/null || true
                fi
            done
        fi

        for b in "$cli_src" "$gui_src"; do
            if [ -f "$b" ]; then
                run_sudo install -d -m 755 "$bin_dest"
                run_sudo install -m 755 "$b" "${bin_dest}/$(basename "$b")"
            fi
        done

        if [ "$install_ibus" -eq 1 ]; then
            run_sudo install -d -m 755 "$bin_dest"
            run_sudo install -m 755 "$ibus_bin_src" "${bin_dest}/ibus-engine-clak"
            if [ -f "$ibus_xml_src" ]; then
                run_sudo install -d -m 755 "$ibus_comp_dest"
                run_sudo install -m 644 "$ibus_xml_src" "${ibus_comp_dest}/clak.xml"
            fi
        fi

        if [ -f "$desktop_src" ]; then
            run_sudo install -d -m 755 "$app_dest"
            run_sudo install -m 644 "$desktop_src" "${app_dest}/clak-gui.desktop"
            run_sudo sed -i "s|^Exec=.*|Exec=${bin_dest}/clak-gui|" "${app_dest}/clak-gui.desktop" 2>/dev/null || true
            command -v update-desktop-database >/dev/null 2>&1 && run_sudo update-desktop-database "$app_dest" 2>/dev/null || true
        fi

        if [ -d "$icons_src" ]; then
            run_sudo cp -r "$icons_src"/* "${icon_dest}/" 2>/dev/null || true
            if command -v gtk-update-icon-cache >/dev/null 2>&1; then
                run_sudo gtk-update-icon-cache -f -q -t "${icon_dest}/hicolor" 2>/dev/null || true
            fi
        fi
    else
        lib_dest="${HOME}/.local/lib/fcitx5"
        addon_dest="${HOME}/.local/share/fcitx5/addon"
        im_dest="${HOME}/.local/share/fcitx5/inputmethod"
        bin_dest="${HOME}/.local/bin"
        app_dest="${HOME}/.local/share/applications"
        icon_dest="${HOME}/.local/share/icons"
        ibus_comp_dest="${HOME}/.local/share/ibus/component"

        if [ "$install_fcitx5" -eq 1 ]; then
            install -d -m 755 "$lib_dest" "$addon_dest" "$im_dest"
            install -m 755 "$lib_src" "${lib_dest}/libclak.so"
            install -m 644 "$addon_src" "${addon_dest}/clak.conf"
            install -m 644 "$im_src" "${im_dest}/clak.conf"

            # user-level addon config needs an absolute library path
            sed -i "s|^Library=.*|Library=${lib_dest}/libclak|" "${addon_dest}/clak.conf"

            for d in $(get_user_addon_dirs); do
                if [ "$d" != "$lib_dest" ]; then
                    install -d -m 755 "$d"
                    ln -sf "${lib_dest}/libclak.so" "$d/libclak.so" 2>/dev/null || true
                fi
            done
        fi

        for b in "$cli_src" "$gui_src"; do
            if [ -f "$b" ]; then
                install -d -m 755 "$bin_dest"
                install -m 755 "$b" "${bin_dest}/$(basename "$b")"
            fi
        done

        if [ "$install_ibus" -eq 1 ]; then
            install -d -m 755 "$bin_dest"
            install -m 755 "$ibus_bin_src" "${bin_dest}/ibus-engine-clak"
            if [ -f "$ibus_xml_src" ]; then
                install -d -m 755 "$ibus_comp_dest"
                install -m 644 "$ibus_xml_src" "${ibus_comp_dest}/clak.xml"
                sed -i "s|<exec>.*ibus-engine-clak.*</exec>|<exec>${bin_dest}/ibus-engine-clak</exec>|" "${ibus_comp_dest}/clak.xml" 2>/dev/null || true
            fi
        fi

        if [ -f "$desktop_src" ]; then
            install -d -m 755 "$app_dest"
            install -m 644 "$desktop_src" "${app_dest}/clak-gui.desktop"
            sed -i "s|^Exec=.*|Exec=${bin_dest}/clak-gui|" "${app_dest}/clak-gui.desktop" 2>/dev/null || true
            command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$app_dest" 2>/dev/null || true
        fi

        if [ -d "$icons_src" ]; then
            install -d -m 755 "$icon_dest"
            cp -r "$icons_src"/* "${icon_dest}/" 2>/dev/null || true
            if command -v gtk-update-icon-cache >/dev/null 2>&1; then
                for icondir in "${icon_dest}"/*; do
                    [ -d "$icondir" ] && gtk-update-icon-cache -f -q -t "$icondir" 2>/dev/null || true
                done
            fi
        fi

        if [[ ":$PATH:" != *":${bin_dest}:"* ]]; then
            export PATH="${bin_dest}:${PATH}"
        fi
        command -v systemctl >/dev/null 2>&1 && systemctl --user set-environment PATH="${bin_dest}:${PATH}" 2>/dev/null || true
    fi

    if [ "$install_fcitx5" -eq 1 ]; then
        log_step "$log_lbl" "Đã chép ${c_accent}${lib_dest}/libclak.so${c_reset}"
        log_step "$log_lbl" "Đã chép ${c_accent}${addon_dest}/clak.conf${c_reset}"
        log_step "$log_lbl" "Đã chép ${c_accent}${im_dest}/clak.conf${c_reset}"
    fi
    if [ "$install_ibus" -eq 1 ]; then
        log_step "$log_lbl" "Đã cài engine IBus ${c_accent}${bin_dest}/ibus-engine-clak${c_reset}"
        [ -f "$ibus_xml_src" ] && log_step "$log_lbl" "Đã chép khai báo IBus ${c_accent}${ibus_comp_dest}/clak.xml${c_reset}"
    fi
    [ -f "$cli_src" ] && log_step "$log_lbl" "Đã cài đặt công cụ dòng lệnh clak"
    [ -f "$gui_src" ] && log_step "$log_lbl" "Đã cài đặt giao diện điều khiển cấu hình clak-gui"
}

configure_wps_compatibility() {
    local is_sim="${1:-0}"
    local has_wps=0
    if command -v wps >/dev/null 2>&1 || [ -d /usr/lib/office6 ] || compgen -G "/usr/share/applications/wps-office-*.desktop" >/dev/null; then
        has_wps=1
    fi
    [ "$has_wps" -eq 0 ] && return 0

    log_step "$lbl_wps" "Phát hiện hệ thống có cài đặt WPS Office (ứng dụng Qt5 XWayland)"
    echo -e "  ${c_yellow}• WPS Office sử dụng Qt5 nội bộ, cần biến QT_IM_MODULE=fcitx để nạp bộ gõ${c_reset}"
    echo -e "  ${c_yellow}• Clak tự động whitelist WPS: kích hoạt uinput trực tiếp và lọc Surrounding Text rác ('10')${c_reset}"
    echo -e "  ${c_yellow}• Hoàn toàn không ghi đè file gốc của WPS, không ảnh hưởng gì tới app chính${c_reset}"

    if [ "$is_sim" -eq 1 ]; then
        echo -e "  ${c_yellow}  [Giả lập] Tối ưu shortcut WPS tại ~/.local/share/applications/${c_reset}"
        log_step "$lbl_wps" "Đã tối ưu tương thích WPS Office (${c_green}sử dụng được ngay với mọi launcher${c_reset})"
        return 0
    fi

    mkdir -p "${HOME}/.local/share/applications"
    local patched_count=0
    for df in /usr/share/applications/wps-office-*.desktop; do
        if [ -f "$df" ]; then
            local bname
            bname=$(basename "$df")
            sed 's|^Exec=/usr/bin/|Exec=env QT_IM_MODULE=fcitx /usr/bin/|' "$df" > "${HOME}/.local/share/applications/${bname}"
            patched_count=$((patched_count + 1))
        fi
    done
    if [ "$patched_count" -gt 0 ]; then
        command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "${HOME}/.local/share/applications" 2>/dev/null || true
        log_step "$lbl_wps" "Đã tạo shortcut tương thích tại ${c_accent}~/.local/share/applications/${c_reset} (${c_green}${patched_count} ứng dụng${c_reset})"
    fi

    mkdir -p "${HOME}/.config/environment.d"
    echo "QT_IM_MODULE=fcitx" > "${HOME}/.config/environment.d/99-clak-wps.conf"
    log_step "$lbl_wps" "Đã khai báo biến ${c_accent}QT_IM_MODULE=fcitx${c_reset} trong environment.d"

    mkdir -p "${HOME}/.local/bin"
    local bin_count=0
    for b in wps wpp et wpspdf; do
        if command -v "/usr/bin/$b" >/dev/null 2>&1; then
            cat << 'EOF' > "${HOME}/.local/bin/$b"
#!/bin/sh
exec env QT_IM_MODULE=fcitx "/usr/bin/$(basename "$0")" "$@"
EOF
            chmod +x "${HOME}/.local/bin/$b"
            bin_count=$((bin_count + 1))
        fi
    done
    if [ "$bin_count" -gt 0 ]; then
        log_step "$lbl_wps" "Đã tạo wrapper tương thích tại ${c_accent}~/.local/bin/${c_reset} (${c_green}${bin_count} lệnh${c_reset})"
    fi
}

configure_steam_compatibility() {
    local is_sim="${1:-0}"
    local has_steam=0
    local is_flatpak=0

    if command -v steam >/dev/null 2>&1 || [ -f /usr/share/applications/steam.desktop ]; then
        has_steam=1
    fi
    if command -v flatpak >/dev/null 2>&1 && flatpak list --app 2>/dev/null | grep -q "com.valvesoftware.Steam"; then
        has_steam=1
        is_flatpak=1
    fi
    [ "$has_steam" -eq 0 ] && return 0

    log_step "$lbl_steam" "Phát hiện hệ thống có cài đặt Steam (ứng dụng XWayland trong container)"
    echo -e "  ${c_yellow}• Steamwebhelper chạy bên trong container Pressure-Vessel, cần giao thức XIM để gõ Tiếng Việt${c_reset}"
    echo -e "  ${c_yellow}• Clak tối ưu cục bộ: gán biến XIM riêng cho Steam, hoàn toàn không ảnh hưởng app khác${c_reset}"

    if [ "$is_sim" -eq 1 ]; then
        echo -e "  ${c_yellow}  [Giả lập] Tối ưu shortcut Steam tại ~/.local/share/applications/steam.desktop${c_reset}"
        echo -e "  ${c_yellow}  [Giả lập] Tạo wrapper Steam tại ~/.local/bin/steam${c_reset}"
        if [ "$is_flatpak" -eq 1 ]; then
            echo -e "  ${c_yellow}  [Giả lập] Thiết lập flatpak override cho com.valvesoftware.Steam${c_reset}"
        fi
        log_step "$lbl_steam" "Đã tối ưu tương thích Steam (${c_green}sử dụng được ngay với mọi launcher${c_reset})"
        return 0
    fi

    mkdir -p "${HOME}/.local/share/applications"
    if [ -f /usr/share/applications/steam.desktop ]; then
        sed -E 's#^Exec=(/usr/bin/steam|/usr/games/steam|steam)#Exec=env PRESSURE_VESSEL_ENV_PASSTHROUGH="GTK_IM_MODULE,XMODIFIERS" GTK_IM_MODULE=xim XMODIFIERS=@im=fcitx SDL_VIDEODRIVER=x11 \1#g' \
            /usr/share/applications/steam.desktop > "${HOME}/.local/share/applications/steam.desktop"
        command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "${HOME}/.local/share/applications" 2>/dev/null || true
        log_step "$lbl_steam" "Đã tạo shortcut tương thích tại ${c_accent}~/.local/share/applications/steam.desktop${c_reset}"
    fi

    mkdir -p "${HOME}/.local/bin"
    cat << 'EOF' > "${HOME}/.local/bin/steam"
#!/bin/sh
real_steam=""
for p in /usr/bin/steam /usr/games/steam /usr/local/bin/steam; do
    if [ -x "$p" ]; then
        real_steam="$p"
        break
    fi
done
if [ -z "$real_steam" ]; then
    real_steam="/usr/bin/steam"
fi
exec env PRESSURE_VESSEL_ENV_PASSTHROUGH="GTK_IM_MODULE,XMODIFIERS" GTK_IM_MODULE=xim XMODIFIERS=@im=fcitx SDL_VIDEODRIVER=x11 "$real_steam" "$@"
EOF
    chmod +x "${HOME}/.local/bin/steam"
    log_step "$lbl_steam" "Đã tạo wrapper tương thích tại ${c_accent}~/.local/bin/steam${c_reset}"

    if [ "$is_flatpak" -eq 1 ]; then
        flatpak override --user --env=PRESSURE_VESSEL_ENV_PASSTHROUGH="GTK_IM_MODULE,XMODIFIERS" --env=GTK_IM_MODULE=xim --env=XMODIFIERS=@im=fcitx --env=SDL_VIDEODRIVER=x11 com.valvesoftware.Steam 2>/dev/null || true
        log_step "$lbl_steam" "Đã tối ưu biến môi trường cho Steam Flatpak"
    fi

    local helper_sh="${HOME}/.local/share/Steam/steamrt64/steamwebhelper.sh"
    if [ -f "$helper_sh" ] && ! grep -q "GTK_IM_MODULE=xim" "$helper_sh" 2>/dev/null; then
        sed -i 's|^exec \./steamwebhelper|export GTK_IM_MODULE=xim\nexport XMODIFIERS=@im=fcitx\nexec ./steamwebhelper|' "$helper_sh" 2>/dev/null || true
        log_step "$lbl_steam" "Đã tối ưu tương thích CEF tại ${c_accent}${helper_sh}${c_reset}"
    fi

    local root_steam_sh="${HOME}/.local/share/Steam/steam.sh"
    if [ -f "$root_steam_sh" ] && ! grep -q "PRESSURE_VESSEL_ENV_PASSTHROUGH" "$root_steam_sh" 2>/dev/null; then
        sed -i '/set -u/a export PRESSURE_VESSEL_ENV_PASSTHROUGH="GTK_IM_MODULE,XMODIFIERS,${PRESSURE_VESSEL_ENV_PASSTHROUGH:-}"\nexport GTK_IM_MODULE=xim\nexport XMODIFIERS=@im=fcitx\nexport SDL_VIDEODRIVER=x11' "$root_steam_sh" 2>/dev/null || true
        log_step "$lbl_steam" "Đã tối ưu biến môi trường khởi động tại ${c_accent}${root_steam_sh}${c_reset}"
    fi
}
