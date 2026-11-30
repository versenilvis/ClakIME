#!/usr/bin/env bash
# shared terminal formatting, logging, spinners, and sudo helpers for clak scripts

c_reset="\033[0m"
c_dim="\033[38;5;244m"
c_bold="\033[1m"
c_cyan="\033[1;36m"
c_blue="\033[1;34m"
c_green="\033[1;32m"
c_yellow="\033[1;33m"
c_purple="\033[1;35m"
c_red="\033[1;31m"
c_gray="\033[38;5;240m"
c_accent="\033[38;5;75m"

sep="${c_gray}│${c_reset}"
lbl_check="${c_blue}KIỂM TRA${c_reset}"
lbl_fetch="${c_yellow}TẢI VỀ  ${c_reset}"
lbl_install="${c_green}CÀI ĐẶT ${c_reset}"
lbl_update="${c_green}CẬP NHẬT${c_reset}"
lbl_remove="${c_red}GỠ BỎ   ${c_reset}"
lbl_clean="${c_yellow}DỌN DẸP ${c_reset}"
lbl_uinput="${c_purple}UINPUT  ${c_reset}"
lbl_fcitx="${c_cyan}FCITX5  ${c_reset}"
lbl_ibus="${c_cyan}IBUS    ${c_reset}"
lbl_de="${c_purple}MÔI TRƯỜNG${c_reset}"
lbl_jb="${c_cyan}JETBRAINS ${c_reset}"
lbl_aur="${c_purple}AUR     ${c_reset}"
lbl_nix="${c_cyan}NIX     ${c_reset}"
lbl_wps="${c_yellow}WPS     ${c_reset}"
lbl_steam="${c_blue}STEAM   ${c_reset}"
lbl_warn="${c_yellow}LƯU Ý   ${c_reset}"
lbl_err="${c_red}LỖI     ${c_reset}"

get_ts() {
    printf "%b[%s]%b" "$c_dim" "$(date +%T)" "$c_reset"
}

log_step() {
    local lbl="$1"
    local msg="$2"
    printf "%s %b %b %b\n" "$(get_ts)" "$lbl" "$sep" "$msg"
}

err() {
    log_step "$lbl_err" "$1"
    exit 1
}

spin_step() {
    local text="$1"
    if [ ! -t 1 ]; then
        return
    fi
    local frames=("⠋" "⠙" "⠹" "⠸" "⠼" "⠴" "⠦" "⠧" "⠇" "⠏")
    for ((pct=0; pct<=100; pct+=10)); do
        local f=${frames[(pct / 10) % 10]}
        printf "\r\033[38;5;75m%s\033[0m \033[1;36m%3d%%\033[0m \033[38;5;244m%s\033[0m\033[K" "$f" "$pct" "$text"
        sleep 0.04
    done
    printf "\r\033[K"
}

spin_download() {
    local text="$1"
    local total_kb="${2:-0}"
    local track_pid="${3:-}"
    local track_file="${4:-}"

    if [ ! -t 1 ]; then
        if [ -n "$track_pid" ]; then
            wait "$track_pid" 2>/dev/null || true
        fi
        return
    fi

    local frames=("⠋" "⠙" "⠹" "⠸" "⠼" "⠴" "⠦" "⠧" "⠇" "⠏")

    if [ -n "$track_pid" ] && [ -n "$track_file" ]; then
        local i=0
        while kill -0 "$track_pid" 2>/dev/null; do
            local f=${frames[i % 10]}
            local cur_bytes=0
            if [ -f "$track_file" ]; then
                cur_bytes=$(wc -c < "$track_file" 2>/dev/null || echo 0)
            fi
            local cur_kb=$((cur_bytes / 1024))
            if [ "$total_kb" -gt 0 ]; then
                local pct=$((cur_kb * 100 / total_kb))
                [ $pct -gt 99 ] && pct=99
                printf "\r\033[38;5;75m%s\033[0m \033[1;36m%3d%%\033[0m \033[38;5;244m%s (%d/%d KB)\033[0m\033[K" \
                    "$f" "$pct" "$text" "$cur_kb" "$total_kb"
            else
                printf "\r\033[38;5;75m%s\033[0m \033[38;5;244m%s (%d KB)\033[0m\033[K" \
                    "$f" "$text" "$cur_kb"
            fi
            i=$((i + 1))
            sleep 0.08
        done
        wait "$track_pid" 2>/dev/null || true
        local cur_bytes=0
        if [ -f "$track_file" ]; then
            cur_bytes=$(wc -c < "$track_file" 2>/dev/null || echo 0)
        fi
        local final_kb=$((cur_bytes / 1024))
        local f=${frames[i % 10]}
        if [ "$total_kb" -gt 0 ]; then
            printf "\r\033[38;5;75m%s\033[0m \033[1;36m100%%\033[0m \033[38;5;244m%s (%d/%d KB)\033[0m\033[K" \
                "$f" "$text" "$final_kb" "$final_kb"
        else
            printf "\r\033[38;5;75m%s\033[0m \033[1;36m100%%\033[0m \033[38;5;244m%s (%d KB)\033[0m\033[K" \
                "$f" "$text" "$final_kb"
        fi
        sleep 0.04
    else
        for ((pct=0; pct<=100; pct+=4)); do
            local f=${frames[(pct / 4) % 10]}
            if [ "$total_kb" -gt 0 ]; then
                local cur_kb=$((total_kb * pct / 100))
                printf "\r\033[38;5;75m%s\033[0m \033[1;36m%3d%%\033[0m \033[38;5;244m%s (%d/%d KB)\033[0m\033[K" \
                    "$f" "$pct" "$text" "$cur_kb" "$total_kb"
            else
                printf "\r\033[38;5;75m%s\033[0m \033[1;36m%3d%%\033[0m \033[38;5;244m%s\033[0m\033[K" \
                    "$f" "$pct" "$text"
            fi
            sleep 0.04
        done
    fi
    printf "\r\033[K"
}

spin_pid() {
    local pid=$1
    local text=$2
    local expected_sec="${3:-1}"
    if [ ! -t 1 ]; then
        wait "$pid" 2>/dev/null || true
        return
    fi
    local frames=("⠋" "⠙" "⠹" "⠸" "⠼" "⠴" "⠦" "⠧" "⠇" "⠏")
    local i=0
    local pct=0
    while kill -0 "$pid" 2>/dev/null; do
        local f=${frames[i % 10]}
        pct=$((i * 100 / (expected_sec * 12)))
        [ $pct -gt 95 ] && pct=95
        printf "\r\033[38;5;75m%s\033[0m \033[1;36m%3d%%\033[0m \033[38;5;244m%s\033[0m\033[K" "$f" "$pct" "$text"
        i=$((i + 1))
        sleep 0.08
    done
    wait "$pid" 2>/dev/null || true
    local f=${frames[i % 10]}
    printf "\r\033[38;5;75m%s\033[0m \033[1;36m100%%\033[0m \033[38;5;244m%s\033[0m\033[K" "$f" "$text"
    sleep 0.04
    printf "\r\033[K"
}

prompt_yn() {
    local prompt_msg="$1"
    local default_ans="${2:-n}"

    if [ "${dry_run:-0}" -eq 1 ]; then
        echo -e "  ${c_dim}[Giả lập] Mặc định chọn: [${default_ans}]${c_reset}"
        [ "$default_ans" = "y" ] && return 0 || return 1
    fi

    local can_prompt=0
    local prompt_from_tty=0
    if [ -t 0 ]; then
        can_prompt=1
    elif [ -e /dev/tty ] && [ -r /dev/tty ]; then
        can_prompt=1
        prompt_from_tty=1
    fi

    if [ "$can_prompt" -eq 0 ]; then
        [ "$default_ans" = "y" ] && return 0 || return 1
    fi

    local ans="$default_ans"
    if [ "$prompt_from_tty" -eq 1 ]; then
        read -r -p "$prompt_msg" ans < /dev/tty || ans="$default_ans"
    else
        read -r -p "$prompt_msg" ans || ans="$default_ans"
    fi

    case "$ans" in
        [yY][eE][sS]|[yY])
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

run_sudo() {
    if [ "$EUID" -eq 0 ]; then
        "$@"
        return $?
    fi

    if ! command -v sudo >/dev/null 2>&1; then
        return 1
    fi

    if ! sudo -n true 2>/dev/null; then
        if [ -e /dev/tty ] && [ -r /dev/tty ]; then
            sudo -v < /dev/tty || return 1
        else
            sudo -v || return 1
        fi
    fi

    sudo "$@"
}
