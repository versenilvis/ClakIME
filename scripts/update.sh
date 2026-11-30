#!/usr/bin/env bash
set -euo pipefail

# configuration and defaults
repo="versenilvis/ClakIME"
api_url="${CLAK_API_URL:-https://api.github.com}"
version_file="${HOME}/.local/share/clak/version"
dry_run=0
target_version=""
force_update=0
assume_yes=0
build_from_source=0
do_rollback=0
tmp_dir=""

# load shared helpers (local repo, ~/.local/share/clak/lib, or raw github for curl|bash)
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" 2>/dev/null && pwd || true)"
tmp_lib_dir=""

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
        --source|--build|-s)
            build_from_source=1
            ;;
        --dry-run|--simulate|-d)
            dry_run=1
            ;;
        --force|-f)
            force_update=1
            ;;
        --yes|-y)
            assume_yes=1
            ;;
        --rollback|-r)
            do_rollback=1
            ;;
        --version=*|--tag=*)
            target_version="${arg#*=}"
            ;;
        --help|-h)
            echo "Cách dùng: curl -fsSL https://raw.githubusercontent.com/versenilvis/ClakIME/main/scripts/update.sh | bash [options]"
            echo "Hoặc: bash scripts/update.sh [options]"
            echo ""
            echo "Tùy chọn:"
            echo "  -s, --source, --build      Biên dịch và cập nhật trực tiếp từ mã nguồn GitHub (main)"
            echo "  -d, --dry-run, --simulate  Chạy giả lập kiểm tra quy trình cập nhật"
            echo "  -f, --force                Cập nhật đè phiên bản mới nhất ngay cả khi đang ở bản mới"
            echo "  -y, --yes                  Tự động đồng ý cập nhật qua trình quản lý gói nếu có"
            echo "  -r, --rollback             Khôi phục về phiên bản trước đó"
            echo "      --version=<phiên bản>  Chỉ định phiên bản cụ thể cần update (ví dụ: v0.1.1)"
            echo "  -h, --help                 Hiển thị trợ giúp này"
            exit 0
            ;;
    esac
done

# get current installed version
get_installed_version() {
    if [ -f "$version_file" ]; then
        cat "$version_file" | tr -d ' \n'
        return
    fi

    # check if installed via pacman or aur
    if command -v pacman >/dev/null 2>&1; then
        local p_ver
        for pkg in clak clak-bin clak-git fcitx5-clak; do
            p_ver=$(pacman -Q "$pkg" 2>/dev/null | awk '{print $2}' || true)
            if [ -n "$p_ver" ]; then
                echo "v${p_ver%%-*}"
                return
            fi
        done
    fi

    # check if installed via dpkg
    if command -v dpkg-query >/dev/null 2>&1; then
        local d_ver
        d_ver=$(dpkg-query -W -f='${Version}' clak 2>/dev/null || true)
        if [ -n "$d_ver" ]; then
            echo "v${d_ver%%-*}"
            return
        fi
    fi

    # check if installed via addon conf
    for conf in "${HOME}/.local/share/fcitx5/addon/clak.conf" "/usr/share/fcitx5/addon/clak.conf"; do
        if [ -f "$conf" ]; then
            local c_ver
            c_ver=$(grep -m1 '^Version=' "$conf" 2>/dev/null | cut -d= -f2 || true)
            if [ -n "$c_ver" ]; then
                echo "v${c_ver}"
                return
            fi
        fi
    done

    echo "v0.1.0"
}

# detect installation method across services
detect_install_source() {
    # 1. arch linux pacman or aur
    if command -v pacman >/dev/null 2>&1; then
        for pkg in clak clak-bin clak-git fcitx5-clak; do
            if pacman -Qi "$pkg" >/dev/null 2>&1; then
                echo "aur"
                return
            fi
        done
        for d in $(get_system_addon_dirs); do
            if [ -f "$d/libclak.so" ] && pacman -Qo "$d/libclak.so" >/dev/null 2>&1; then
                echo "aur"
                return
            fi
        done
    fi

    # debian or ubuntu dpkg package
    if command -v dpkg-query >/dev/null 2>&1; then
        if dpkg-query -W clak >/dev/null 2>&1; then
            echo "dpkg"
            return
        fi
        for d in $(get_system_addon_dirs); do
            if [ -f "$d/libclak.so" ] && dpkg -S "$d/libclak.so" >/dev/null 2>&1; then
                echo "dpkg"
                return
            fi
        done
    fi

    # 2. nix package manager or flake
    if command -v nix >/dev/null 2>&1; then
        if nix profile list 2>/dev/null | grep -q "clak" || [ -L "/run/current-system/sw/lib/fcitx5/libclak.so" ]; then
            echo "nix"
            return
        fi
    fi

    # 3. git repository source build
    if [ -f "./CMakeLists.txt" ] && [ -d "./.git" ] && grep -q "project(clak" ./CMakeLists.txt 2>/dev/null; then
        echo "git"
        return
    fi

    # 4. user local directory
    for d in $(get_user_addon_dirs); do
        if [ -f "$d/libclak.so" ]; then
            echo "script-user"
            return
        fi
    done

    # 5. system wide directory
    for d in $(get_system_addon_dirs); do
        if [ -f "$d/libclak.so" ]; then
            echo "script-system"
            return
        fi
    done

    echo "unknown"
}

# create atomic backup before updating
create_backup() {
    local cur_v="$1"
    local next_v="$2"
    local src_type="$3"

    case "$src_type" in
        aur|dpkg|nix)
            return 0
            ;;
    esac

    if [ -n "$cur_v" ] && [ -n "$next_v" ] && [ "$cur_v" = "$next_v" ]; then
        return 0
    fi

    local cur_lib=""
    if [ "$src_type" = "script-system" ] || [ "$src_type" = "system" ]; then
        for d in $(get_system_addon_dirs); do
            if [ -f "$d/libclak.so" ]; then
                cur_lib="$d/libclak.so"
                break
            fi
        done
    else
        for d in $(get_user_addon_dirs); do
            if [ -f "$d/libclak.so" ]; then
                cur_lib="$d/libclak.so"
                break
            fi
        done
    fi

    [ -z "$cur_lib" ] || [ ! -f "$cur_lib" ] && return 0

    local b_dir="${HOME}/.local/share/clak/backup"
    local b_tmp="${HOME}/.local/share/clak/backup.tmp"

    rm -rf "$b_tmp"
    mkdir -p "$b_tmp"

    install -m 755 "$cur_lib" "${b_tmp}/libclak.so"

    for bin_path in "/usr/bin/clak" "${HOME}/.local/bin/clak"; do
        if [ -f "$bin_path" ]; then
            install -m 755 "$bin_path" "${b_tmp}/clak" 2>/dev/null || true
            break
        fi
    done

    for bin_path in "/usr/bin/clak-gui" "${HOME}/.local/bin/clak-gui"; do
        if [ -f "$bin_path" ]; then
            install -m 755 "$bin_path" "${b_tmp}/clak-gui" 2>/dev/null || true
            break
        fi
    done

    for bin_path in "/usr/bin/ibus-engine-clak" "${HOME}/.local/bin/ibus-engine-clak"; do
        if [ -f "$bin_path" ]; then
            install -m 755 "$bin_path" "${b_tmp}/ibus-engine-clak" 2>/dev/null || true
            break
        fi
    done

    for xml_path in "/usr/share/ibus/component/clak.xml" "${HOME}/.local/share/ibus/component/clak.xml"; do
        if [ -f "$xml_path" ]; then
            install -m 644 "$xml_path" "${b_tmp}/clak.xml" 2>/dev/null || true
            break
        fi
    done

    echo "$cur_v" > "${b_tmp}/version_prev"
    echo "$src_type" > "${b_tmp}/install_source"
    echo "$cur_v" > "${HOME}/.local/share/clak/version_prev"

    rm -rf "$b_dir"
    mv "$b_tmp" "$b_dir"
}

# execute rollback
run_rollback() {
    local source_type
    source_type=$(detect_install_source)

    log_step "$lbl_check" "Kiểm tra phương thức cài đặt: ${c_cyan}${source_type}${c_reset}"

    if [ "$source_type" = "aur" ]; then
        log_step "$lbl_aur" "Clak được quản lý bởi ${c_purple}Arch Linux (AUR / Pacman)${c_reset}"

        local cache_dirs=(
            "/var/cache/pacman/pkg"
            "${HOME}/.cache/yay/clak"
            "${HOME}/.cache/yay/clak-bin"
            "${HOME}/.cache/paru/clone/clak"
            "${HOME}/.cache/paru/clone/clak-bin"
        )
        local cur_ver
        cur_ver=$(get_installed_version)

        local candidate_pkg=""
        for cd in "${cache_dirs[@]}"; do
            if [ -d "$cd" ]; then
                while IFS= read -r pkg_file; do
                    if [ -n "$pkg_file" ] && [ -f "$pkg_file" ]; then
                        local fname
                        fname=$(basename "$pkg_file")
                        if [[ "$fname" =~ ^clak(-bin|-git)?-([0-9]+\.[0-9]+\.[0-9]+) ]]; then
                            local p_ver="v${BASH_REMATCH[2]}"
                            if [ "$p_ver" != "$cur_ver" ]; then
                                candidate_pkg="$pkg_file"
                                break 2
                            fi
                        fi
                    fi
                done < <(find "$cd" -maxdepth 1 \( -name "clak-*.pkg.tar.*" -o -name "clak-bin-*.pkg.tar.*" \) 2>/dev/null | sort -V -r)
            fi
        done

        if [ -n "$candidate_pkg" ]; then
            echo ""
            log_step "$lbl_check" "Tìm thấy gói bản cũ trong cache: ${c_green}$(basename "$candidate_pkg")${c_reset}"
            echo -e "  ${c_yellow}• Chuẩn bị hạ cấp an toàn qua pacman${c_reset}"
            echo -e "  ${c_yellow}• Lưu ý: Để tránh yay -Syu tự động nâng lại bản mới, bạn có thể thêm 'IgnorePkg = clak' vào /etc/pacman.conf${c_reset}"
            echo ""
            local aur_reply="y"
            if [ "$assume_yes" -eq 0 ]; then
                read -r -p "Bạn có muốn chạy 'sudo pacman -U ${candidate_pkg}' ngay bây giờ? [Y/n] " aur_reply < /dev/tty || aur_reply="y"
            fi
            case "$aur_reply" in
                [yY][eE][sS]|[yY]|"")
                    run_sudo pacman -U "$candidate_pkg"
                    spin_step "Đang nạp lại daemon Fcitx5..." 0.6
                    reload_fcitx5
                    printf "\r\033[K\n"
                    echo -e "${c_green}Đã hạ cấp Clak thành công!${c_reset}"
                    echo ""
                    exit 0
                    ;;
                *)
                    echo "Đã hủy thao tác rollback"
                    exit 0
                    ;;
            esac
        else
            echo ""
            log_step "$lbl_warn" "Không tìm thấy gói phiên bản cũ trong cache pacman/AUR"
            echo -e "  ${c_yellow}Vì Clak được quản lý qua AUR, để đảm bảo tính toàn vẹn của pacman database:${c_reset}"
            echo -e "  ${c_bold}  1. Khuyên dùng lệnh: ${c_cyan}downgrade clak${c_reset}"
            echo -e "  ${c_bold}  2. Hoặc checkout commit cũ trên AUR và chạy: ${c_cyan}makepkg -si${c_reset}"
            echo -e "  ${c_dim}Lưu ý: Không tự ý dùng curl ghi đè file trong /usr để tránh xung đột pacman database.${c_reset}"
            echo ""
            exit 0
        fi
    fi

    if [ "$source_type" = "dpkg" ] || [ "$source_type" = "nix" ]; then
        log_step "$lbl_warn" "Clak được quản lý bởi ${source_type}. Vui lòng dùng trình quản lý gói tương ứng để rollback"
        exit 0
    fi

    # check local backup
    local backup_dir="${HOME}/.local/share/clak/backup"
    if [ -f "${backup_dir}/libclak.so" ] && [ -f "${backup_dir}/version_prev" ]; then
        local prev_ver
        prev_ver=$(cat "${backup_dir}/version_prev" | tr -d ' \n')
        local orig_source="script-user"
        [ -f "${backup_dir}/install_source" ] && orig_source=$(cat "${backup_dir}/install_source" | tr -d ' \n')

        log_step "$lbl_check" "Tìm thấy bản sao lưu cục bộ: ${c_green}${prev_ver}${c_reset}"

        if [ "$orig_source" = "script-system" ] || [ "$orig_source" = "system" ]; then
            echo "Yêu cầu quyền sudo để khôi phục file hệ thống (/usr)..."
            run_sudo install -d -m 755 "/usr/lib/fcitx5"
            run_sudo install -m 755 "${backup_dir}/libclak.so" "/usr/lib/fcitx5/libclak.so"
            if [ -f "${backup_dir}/clak" ]; then
                run_sudo install -d -m 755 "/usr/bin"
                run_sudo install -m 755 "${backup_dir}/clak" "/usr/bin/clak"
            fi
            if [ -f "${backup_dir}/clak-gui" ]; then
                run_sudo install -d -m 755 "/usr/bin"
                run_sudo install -m 755 "${backup_dir}/clak-gui" "/usr/bin/clak-gui"
            fi
            if [ -f "${backup_dir}/ibus-engine-clak" ]; then
                run_sudo install -d -m 755 "/usr/bin"
                run_sudo install -m 755 "${backup_dir}/ibus-engine-clak" "/usr/bin/ibus-engine-clak"
            fi
            if [ -f "${backup_dir}/clak.xml" ]; then
                run_sudo install -d -m 755 "/usr/share/ibus/component"
                run_sudo install -m 644 "${backup_dir}/clak.xml" "/usr/share/ibus/component/clak.xml"
            fi
        else
            install -d -m 755 "${HOME}/.local/lib/fcitx5"
            install -m 755 "${backup_dir}/libclak.so" "${HOME}/.local/lib/fcitx5/libclak.so"
            if [ -f "${backup_dir}/clak" ]; then
                install -d -m 755 "${HOME}/.local/bin"
                install -m 755 "${backup_dir}/clak" "${HOME}/.local/bin/clak"
            fi
            if [ -f "${backup_dir}/clak-gui" ]; then
                install -d -m 755 "${HOME}/.local/bin"
                install -m 755 "${backup_dir}/clak-gui" "${HOME}/.local/bin/clak-gui"
            fi
            if [ -f "${backup_dir}/ibus-engine-clak" ]; then
                install -d -m 755 "${HOME}/.local/bin"
                install -m 755 "${backup_dir}/ibus-engine-clak" "${HOME}/.local/bin/ibus-engine-clak"
            fi
            if [ -f "${backup_dir}/clak.xml" ]; then
                install -d -m 755 "${HOME}/.local/share/ibus/component"
                install -m 644 "${backup_dir}/clak.xml" "${HOME}/.local/share/ibus/component/clak.xml"
            fi
        fi

        mkdir -p "${HOME}/.local/share/clak"
        echo "$prev_ver" > "$version_file"
        rm -rf "$backup_dir"
        rm -f "${HOME}/.local/share/clak/version_prev"

        spin_step "Đang nạp lại daemon bộ gõ..." 0.6
        reload_ime_daemons
        printf "\r\033[K\n"
        echo -e "${c_green}Đã khôi phục thành công về phiên bản ${prev_ver}!${c_reset}"
        echo ""
        exit 0
    fi

    # fallback to previous version tag
    local version_prev_file="${HOME}/.local/share/clak/version_prev"
    if [ -f "$version_prev_file" ]; then
        local target_v
        target_v=$(cat "$version_prev_file" | tr -d ' \n')
        if [ -n "$target_v" ]; then
            log_step "$lbl_fetch" "Không có backup local, tải lại phiên bản trước đó: ${c_cyan}${target_v}${c_reset}"
            target_version="$target_v"
            rm -f "$version_prev_file"
            run_update
            exit 0
        fi
    fi

    log_step "$lbl_err" "Không tìm thấy bản sao lưu hoặc thông tin phiên bản trước đó để rollback"
    exit 1
}

# simulation flow
run_simulation() {
    local cur_ver
    cur_ver=$(get_installed_version)
    local new_ver="${target_version:-v0.1.1}"

    # 1. detect installation source instantly
    local source_type
    source_type=$(detect_install_source)
    case "$source_type" in
        aur)
            log_step "$lbl_aur" "Phát hiện Clak được quản lý bởi ${c_purple}Arch Linux (AUR / Pacman)${c_reset}"
            ;;
        nix)
            log_step "$lbl_nix" "Phát hiện Clak được quản lý bởi ${c_cyan}Nix Flake${c_reset}"
            ;;
        git)
            log_step "$lbl_check" "Phát hiện mã nguồn Clak từ ${c_accent}Git repository${c_reset}"
            ;;
        system|script-system)
            log_step "$lbl_check" "Phát hiện Clak cài đặt toàn hệ thống: ${c_accent}/usr/lib/fcitx5${c_reset}"
            ;;
        *)
            log_step "$lbl_check" "Phát hiện Clak cài đặt người dùng: ${c_accent}~/.local/lib/fcitx5${c_reset}"
            ;;
    esac

    log_step "$lbl_check" "Phiên bản hiện tại: ${c_cyan}${cur_ver}${c_reset}"

    # 2. check update result
    log_step "$lbl_fetch" "Đã tìm thấy bản phát hành mới: ${c_green}${new_ver}${c_reset}"

    # 3. download package with spinner
    local arch
    arch=$(uname -m)
    local bundle_name="clak-${new_ver#v}-linux-${arch}.tar.gz"
    spin_download "Đang tải ${bundle_name} (~1.8 MB)" 1843
    log_step "$lbl_fetch" "Tải về thành công · Mã băm ${c_green}SHA256${c_reset} chính xác"

    # 4. update files instantly
    log_step "$lbl_update" "Đã cập nhật ${c_accent}~/.local/lib/fcitx5/libclak.so${c_reset}"
    log_step "$lbl_update" "Đã cập nhật ${c_accent}~/.local/share/fcitx5/addon/clak.conf${c_reset}"

    # 5. configure wps office compatibility
    configure_wps_compatibility 1
    configure_steam_compatibility 1

    # 6. reload fcitx5 daemon with final spinner
    spin_step "Đang nạp lại daemon Fcitx5..." 0.6

    # final line directly after spin completes
    printf "\r\033[K\n"
    echo -e "${c_green}Đã update Clak lên phiên bản ${new_ver}${c_reset}"
    echo ""
}

# actual update flow
run_update() {
    local cur_ver
    cur_ver=$(get_installed_version)

    # 1. detect installation method instantly
    local source_type
    source_type=$(detect_install_source)

    log_step "$lbl_check" "Phiên bản hiện tại: ${c_cyan}${cur_ver}${c_reset}"

    # if installed via aur or pacman, handle through aur helper
    if [ "$source_type" = "aur" ]; then
        log_step "$lbl_aur" "Clak được quản lý bởi ${c_purple}Arch Linux (AUR / Pacman)${c_reset}"
        local helper=""
        if command -v yay >/dev/null 2>&1; then
            helper="yay"
        elif command -v paru >/dev/null 2>&1; then
            helper="paru"
        fi

        if [ -n "$helper" ]; then
            local aur_pkg="clak"
            for pkg in clak-bin clak-git fcitx5-clak clak; do
                if pacman -Qi "$pkg" >/dev/null 2>&1; then
                    aur_pkg="$pkg"
                    break
                fi
            done

            echo ""
            echo -e "  ${c_purple}╭─ CẬP NHẬT QUA AUR ─────────────────────────────────────────╮${c_reset}"
            echo -e "  ${c_purple}│${c_reset}  Khuyên dùng công cụ AUR để cập nhật đồng bộ package:      ${c_purple}│${c_reset}"
            echo -e "  ${c_purple}│${c_reset}    ${c_bold}${helper} -S ${aur_pkg}${c_reset}"
            echo -e "  ${c_purple}╰────────────────────────────────────────────────────────────╯${c_reset}"
            echo ""

            local aur_reply="y"
            if [ "$assume_yes" -eq 0 ]; then
                read -r -p "Bạn có muốn chạy '${helper} -S ${aur_pkg}' để cập nhật ngay bây giờ? [Y/n] " aur_reply < /dev/tty || aur_reply="y"
            fi

            case "$aur_reply" in
                [yY][eE][sS]|[yY]|"")
                    $helper -S "$aur_pkg" < /dev/tty
                    spin_step "Đang nạp lại daemon Fcitx5..." 0.6
                    reload_fcitx5
                    local updated_ver
                    updated_ver=$(get_installed_version)
                    printf "\r\033[K\n"
                    echo -e "${c_green}Đã update Clak lên phiên bản ${updated_ver}${c_reset}"
                    echo ""
                    exit 0
                    ;;
                *)
                    log_step "$lbl_warn" "Bỏ qua cập nhật AUR, chuyển sang tải bản phát hành trực tiếp"
                    ;;
            esac
        fi
    fi

    # if installed via nix flake
    if [ "$source_type" = "nix" ]; then
        log_step "$lbl_nix" "Clak được quản lý bởi ${c_cyan}Nix Flake${c_reset}"
        echo ""
        echo -e "  ${c_cyan}╭─ CẬP NHẬT QUA NIX ─────────────────────────────────────────╮${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}  Khuyên dùng Nix để cập nhật flake hoặc profile:           ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}│${c_reset}    ${c_bold}nix profile upgrade clak${c_reset}                                ${c_cyan}│${c_reset}"
        echo -e "  ${c_cyan}╰────────────────────────────────────────────────────────────╯${c_reset}"
        echo ""

        local nix_reply="y"
        if [ "$assume_yes" -eq 0 ]; then
            read -r -p "Bạn có muốn chạy 'nix profile upgrade clak'? [Y/n] " nix_reply < /dev/tty || nix_reply="y"
        fi

        case "$nix_reply" in
            [yY][eE][sS]|[yY]|"")
                nix profile upgrade clak < /dev/tty
                spin_step "Đang nạp lại daemon Fcitx5..." 0.6
                reload_fcitx5
                local updated_ver
                updated_ver=$(get_installed_version)
                printf "\r\033[K\n"
                echo -e "${c_green}Đã update Clak lên phiên bản ${updated_ver}${c_reset}"
                echo ""
                exit 0
                ;;
            *)
                log_step "$lbl_warn" "Bỏ qua cập nhật Nix, chuyển sang tải bản phát hành trực tiếp"
                ;;
        esac
    fi

    # build from source if requested
    if [ "$build_from_source" -eq 1 ] && [ "$source_type" != "git" ]; then
        log_step "$lbl_fetch" "Tải mã nguồn Clak từ GitHub..."
        if ! command -v git >/dev/null 2>&1; then
            err "Cần git để clone mã nguồn"
        fi
        local tmp_src
        tmp_src=$(mktemp -d)
        git clone --depth 1 "https://github.com/${repo}.git" "${tmp_src}/clak"
        (
            cd "${tmp_src}/clak"
            if command -v just >/dev/null 2>&1; then
                just build-release
                just install-user
            else
                log_step "$lbl_update" "Biên dịch bằng CMake & Cargo..."
                cmake -B build -DCMAKE_BUILD_TYPE=Release
                cmake --build build --target install-user
            fi
        )
        rm -rf "$tmp_src"
        configure_wps_compatibility 0
        configure_steam_compatibility 0
        spin_step "Đang nạp lại daemon bộ gõ..." 0.6
        reload_ime_daemons
        local updated_ver
        updated_ver=$(get_installed_version)
        printf "\r\033[K\n"
        echo -e "${c_green}Đã biên dịch và update Clak lên phiên bản ${updated_ver}${c_reset}"
        echo ""
        exit 0
    fi

    # if running from local git source tree
    if [ "$source_type" = "git" ]; then
        log_step "$lbl_check" "Phát hiện mã nguồn trong Git repository"
        local git_reply="y"
        if [ "$assume_yes" -eq 0 ]; then
            read -r -p "Bạn có muốn git pull và build lại từ source? [Y/n] " git_reply < /dev/tty || git_reply="y"
        fi
        case "$git_reply" in
            [yY][eE][sS]|[yY]|"")
                git pull
                if command -v just >/dev/null 2>&1; then
                    just build-release
                    just install-user
                else
                    log_step "$lbl_update" "Biên dịch bằng CMake & Cargo..."
                    cmake -B build -DCMAKE_BUILD_TYPE=Release
                    cmake --build build --target install-user
                fi
                configure_wps_compatibility 0
                configure_steam_compatibility 0
                spin_step "Đang nạp lại daemon Fcitx5..." 0.6
                reload_fcitx5
                local updated_ver
                updated_ver=$(get_installed_version)
                printf "\r\033[K\n"
                echo -e "${c_green}Đã update Clak lên phiên bản ${updated_ver}${c_reset}"
                echo ""
                exit 0
                ;;
            *)
                log_step "$lbl_warn" "Bỏ qua build từ source, tiếp tục tải bản phát hành"
                ;;
        esac
    fi

    # 2. query latest release from github api
    local release_path="/releases/latest"
    if [ -n "$target_version" ]; then
        release_path="/releases/tags/${target_version}"
    fi

    local tmp_response
    tmp_response=$(mktemp)

    (
        curl -sL -w "\n%{http_code}" \
            ${GITHUB_TOKEN:+-H "Authorization: Bearer ${GITHUB_TOKEN}"} \
            "${api_url}/repos/${repo}${release_path}" > "$tmp_response"
    ) &
    spin_pid $! "Đang kiểm tra phiên bản mới nhất từ GitHub..." 1

    local http_code
    http_code=$(tail -n1 "$tmp_response" 2>/dev/null || echo "200")
    local releases_json
    releases_json=$(sed '$d' "$tmp_response" 2>/dev/null || cat "$tmp_response")
    rm -f "$tmp_response"

    if [ "$http_code" = "404" ]; then
        err "Không tìm thấy bản phát hành nào trên GitHub"
    fi

    local latest_tag
    latest_tag=$(echo "$releases_json" | grep '"tag_name":' | head -1 | cut -d '"' -f 4 || echo "")

    if [ -z "$latest_tag" ]; then
        err "Không đọc được thông tin phiên bản phát hành từ GitHub"
    fi

    if [ "$latest_tag" = "$cur_ver" ] && [ "$force_update" -eq 0 ]; then
        log_step "$lbl_check" "Clak đã ở phiên bản mới nhất (${c_green}${cur_ver}${c_reset})"
        echo ""
        echo "Không cần cập nhật. (Dùng cờ -f hoặc --force để cập nhật đè)"
        exit 0
    fi

    log_step "$lbl_fetch" "Cập nhật từ ${c_cyan}${cur_ver}${c_reset} -> ${c_green}${latest_tag}${c_reset}"

    # 3. download release archive
    local arch
    arch=$(uname -m)
    local download_url=""
    local archive_pat="linux-${arch}.tar.xz"

    if [ "$source_type" = "dpkg" ]; then
        download_url=$(echo "$releases_json" | grep "browser_download_url" | grep "amd64\.deb" | head -1 | cut -d '"' -f 4 || true)
        if [ -n "$download_url" ]; then
            archive_pat="amd64.deb"
        fi
    fi

    if [ -z "$download_url" ]; then
        download_url=$(echo "$releases_json" | grep "browser_download_url" | grep "linux-${arch}\.tar\.xz" | head -1 | cut -d '"' -f 4 || true)
    fi
    if [ -z "$download_url" ]; then
        download_url=$(echo "$releases_json" | grep "browser_download_url" | grep "linux-${arch}\.tar\.gz" | head -1 | cut -d '"' -f 4 || true)
        archive_pat="linux-${arch}.tar.gz"
    fi

    if [ -z "$download_url" ]; then
        err "Không tìm thấy file nén cho kiến trúc linux-${arch}"
    fi

    local archive_size_bytes=0
    archive_size_bytes=$(echo "$releases_json" | awk -v pat="${archive_pat}" 'index($0, pat) {flag=1} flag && /"size":/ {gsub(/[^0-9]/, "", $0); print; exit}' || echo 0)
    local archive_kb=0
    if [ -n "$archive_size_bytes" ] && [ "$archive_size_bytes" -gt 0 ] 2>/dev/null; then
        archive_kb=$((archive_size_bytes / 1024))
    fi

    tmp_dir=$(mktemp -d)

    local archive_name
    archive_name=$(basename "$download_url")

    (
        cd "$tmp_dir"
        curl -sLO "$download_url"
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
            curl -sLO "$checksums_url"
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

    # install deb package directly if dpkg managed
    if [ "$source_type" = "dpkg" ] && [[ "$archive_name" == *.deb ]]; then
        log_step "$lbl_update" "Cập nhật gói qua dpkg..."
        run_sudo dpkg -i "${tmp_dir}/${archive_name}"
        configure_wps_compatibility 0
        configure_steam_compatibility 0
        spin_step "Đang nạp lại daemon bộ gõ..." 0.6
        reload_ime_daemons
        printf "\r\033[K\n"
        echo -e "${c_green}Đã update Clak lên phiên bản ${latest_tag}${c_reset}"
        echo ""
        exit 0
    fi

    # 4. extract archive
    tar -xf "${tmp_dir}/${archive_name}" -C "$tmp_dir"

    # create atomic backup of current files before installing new ones
    create_backup "$cur_ver" "$latest_tag" "$source_type"

    # 5. install files
    local install_mode="user"
    if [ "$source_type" = "system" ] || [ "$source_type" = "script-system" ]; then
        install_mode="system"
        echo "Yêu cầu quyền sudo để ghi đè file hệ thống (/usr)..."
    fi
    install_release_bundle "$tmp_dir" "$install_mode" "" "$lbl_update" "$(detect_installed_clak_scope)"

    install -d -m 755 "${HOME}/.local/share/clak/lib"
    echo "$latest_tag" > "$version_file"
    if [ -f "${script_dir}/update.sh" ]; then
        install -m 755 "${script_dir}/update.sh" "${HOME}/.local/share/clak/update.sh" 2>/dev/null || true
    fi
    for lib_f in "${script_dir}/lib/"*.sh "${tmp_lib_dir:-/nonexistent}/"*.sh; do
        [ -f "$lib_f" ] && install -m 644 "$lib_f" "${HOME}/.local/share/clak/lib/$(basename "$lib_f")" 2>/dev/null || true
    done

    # clean up temporary archive directory
    if [ -n "${tmp_dir:-}" ] && [ -d "$tmp_dir" ]; then
        rm -rf "$tmp_dir"
        tmp_dir=""
    fi

    # 6. check and configure wps office compatibility
    configure_wps_compatibility 0
    configure_steam_compatibility 0

    # 7. reload active ime daemons with final spinner
    spin_step "Đang nạp lại daemon bộ gõ..." 0.6
    reload_ime_daemons

    # final line directly after spin completes
    printf "\r\033[K\n"
    echo -e "${c_green}Đã update Clak lên phiên bản ${latest_tag}${c_reset}"
    echo ""
}

# main router
if [ "$do_rollback" -eq 1 ]; then
    run_rollback
elif [ "$dry_run" -eq 1 ]; then
    run_simulation
else
    run_update
fi
