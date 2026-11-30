use crate::DiagnosticReport;

pub fn sanitize_path(path: &str) -> String {
    if let Ok(home) = std::env::var("HOME") {
        if !home.is_empty() && path.starts_with(&home) {
            return format!("~{}", &path[home.len()..]);
        }
    }
    if let Some(rest) = path.strip_prefix("/home/") {
        if let Some(slash_idx) = rest.find('/') {
            return format!("~{}", &rest[slash_idx..]);
        }
    }
    path.to_string()
}

pub fn sanitize_privacy(text: &str) -> String {
    let mut out = text.to_string();
    if let Ok(home) = std::env::var("HOME") {
        if !home.is_empty() {
            out = out.replace(&home, "~");
        }
    }
    let mut cursor = 0;
    while let Some(pos) = out[cursor..].find("/home/") {
        let actual_pos = cursor + pos;
        let rest = &out[actual_pos + 6..];
        let end_idx = rest
            .find(['/', ' ', '\'', '"', '`', '\n', '\t', ':', ';', ')', ']'])
            .unwrap_or(rest.len());
        let username_part = &rest[..end_idx];
        if !username_part.is_empty() {
            let full_home = format!("/home/{}", username_part);
            out = out.replace(&full_home, "~");
        }
        cursor = actual_pos + 1;
        if cursor >= out.len() {
            break;
        }
    }

    if let Ok(user) = std::env::var("USER") {
        if !user.is_empty()
            && user.len() >= 3
            && user != "root"
            && user != "arch"
            && user != "linux"
        {
            out = out.replace(&format!("/{}", user), "/~");
            out = out.replace(&format!("u:{}", user), "u:$USER");
            out = out.replace(&format!("\"{}\"", user), "\"$USER\"");
            out = out.replace(&format!("'{}'", user), "'$USER'");
        }
    }

    if let Ok(output) = std::process::Command::new("hostname").output() {
        if output.status.success() {
            let host = String::from_utf8_lossy(&output.stdout).trim().to_string();
            if !host.is_empty()
                && host != "localhost"
                && host.len() >= 3
                && !host.eq_ignore_ascii_case("arch")
                && !host.eq_ignore_ascii_case("linux")
            {
                out = out.replace(&host, "localhost");
            }
        }
    }

    out
}

pub fn format_markdown(report: &DiagnosticReport) -> String {
    let mut out = String::new();
    out.push_str("# Clak Doctor: Báo Cáo Chẩn Đoán Hệ Thống\n\n");

    out.push_str("## 1. Môi Trường Hệ Thống\n");
    out.push_str(&format!("- Hệ điều hành: {}\n", report.system.os_name));
    out.push_str(&format!(
        "- Nhân Linux: {} ({})\n",
        report.system.kernel_release, report.system.architecture
    ));
    out.push_str(&format!(
        "- Session: {} (Desktop: {})\n",
        report.system.session_type, report.system.desktop_environment
    ));
    out.push_str(&format!(
        "- Frontend đang dùng: {}\n",
        report.active_frontend.as_str()
    ));
    out.push_str(&format!(
        "- Pacing env_key: `{}`\n\n",
        report.system.env_key
    ));

    out.push_str("## 2. Quyền Hạn & Thiết Bị\n");
    out.push_str(&format!(
        "- `/dev/uinput`: {}\n",
        if report.permissions.uinput_writable {
            "Khả dụng (có quyền ghi)"
        } else if report.permissions.xtest_available {
            "Thiếu quyền ghi (Đang dùng XTest fallback trên X11/XWayland)"
        } else {
            "Thiếu quyền ghi"
        }
    ));
    out.push_str("  * Quyết định tầng xử lý: Quyền ghi `/dev/uinput` cho phép kích hoạt tầng `uinput` (bàn phím ảo phần cứng), áp dụng pacing thích nghi chống nuốt chữ cho các app không hỗ trợ surrounding text (Kitty, Ghostty, Alacritty, Chrome, VSCode, Discord). Nếu thiếu quyền ghi, hệ thống buộc phải lùi về tầng `forwardKey` hoặc XTest fallback với độ trễ cao hơn và dễ rơi phím.\n");
    out.push_str(&format!(
        "- XTest Fallback: {}\n",
        if report.permissions.xtest_available {
            "Khả dụng"
        } else {
            "Không khả dụng"
        }
    ));
    out.push_str(&format!(
        "- `/dev/input/event*`: Đọc được {}/{} thiết bị\n\n",
        report.permissions.input_readable_count, report.permissions.input_total_count
    ));

    if report.active_frontend == crate::ActiveFrontend::IBus {
        out.push_str("## 3. Trạng Thái IBus Daemon\n");
        out.push_str(&format!(
            "- Tiến trình ibus-daemon: {}\n",
            if report.ibus.ibus_daemon_running {
                "Đang chạy"
            } else {
                "Chưa khởi chạy"
            }
        ));
        out.push_str(&format!(
            "- Engine đang kích hoạt: {}\n\n",
            if report.ibus.is_active_engine {
                "clak"
            } else {
                "Khác (chưa chuyển sang clak)"
            }
        ));
    } else {
        out.push_str("## 3. Trạng Thái Fcitx5 Daemon\n");
        if report.daemon.fcitx5_running {
            let pids: Vec<String> = report
                .daemon
                .fcitx5_pids
                .iter()
                .map(|p| p.to_string())
                .collect();
            out.push_str(&format!(
                "- Tiến trình: Đang chạy (PID: {})\n",
                pids.join(", ")
            ));
        } else {
            out.push_str("- Tiến trình: Chưa khởi chạy\n");
        }
        out.push_str(&format!(
            "- Bộ gõ đang kích hoạt: {}\n\n",
            report
                .daemon
                .current_im
                .as_deref()
                .unwrap_or("Không xác định")
        ));

        out.push_str("## 4. Kiểm Tra Bộ Nhớ & Thư Viện Clak\n");
        out.push_str(&format!(
            "- Thư viện libclak: {}\n",
            if report.memory.clak_loaded {
                "Đã được nạp vào tiến trình"
            } else {
                "Chưa được nạp"
            }
        ));
        if let Some(ref path) = report.memory.mapped_path {
            out.push_str(&format!("- Đường dẫn nạp: `{}`\n", sanitize_path(path)));
        }
        if report.memory.is_deleted_inode {
            out.push_str(
                "- Cảnh báo bộ nhớ: Fcitx5 đang giữ file binary cũ (deleted inode) trong RAM\n",
            );
        }
        out.push('\n');
    }

    out.push_str("## 5. Cấu Hình & Khởi Động\n");
    out.push_str(&format!(
        "- File cấu hình: {}\n",
        if report.config.config_file_exists {
            format!(
                "Tồn tại (`{}`)",
                sanitize_path(&report.config.config_path.display().to_string())
            )
        } else {
            "Chưa tạo file riêng (dùng mặc định)".to_string()
        }
    ));
    if report.config.log_file_exists {
        out.push_str(&format!(
            "- Nhật ký debug: Có tồn tại ({:.1} KB)\n",
            report.config.log_size_kb.unwrap_or(0.0)
        ));
    } else {
        out.push_str("- Nhật ký debug: Chưa ghi log\n");
    }
    out.push_str(&format!(
        "- Khởi động cùng hệ thống: {}\n\n",
        if report.autostart.is_enabled {
            "Đã bật"
        } else {
            "Chưa bật"
        }
    ));

    out.push_str("## 6. Biến Môi Trường Input Method\n");
    out.push_str(&format!(
        "- GTK_IM_MODULE: `{}`\n",
        report
            .environment
            .gtk_im_module
            .as_deref()
            .unwrap_or("(không đặt)")
    ));
    match report.environment.gtk_im_module.as_deref() {
        Some("fcitx") => {
            out.push_str("  * Quyết định tầng xử lý: `GTK_IM_MODULE=fcitx` ép ứng dụng GTK kết nối trực tiếp qua DBus IM module, mở khóa trọn vẹn tầng `surrounding` text (thay thế nguyên từ tức thì, mượt mà, không phụ thuộc pacing/delay).\n");
        }
        Some("wayland") | None => {
            out.push_str("  * Quyết định tầng xử lý: Khuyến nghị trên Wayland hiện đại (GNOME 47 / KWin 6). Ứng dụng Wayland native dùng giao thức text-input-v3 để tận dụng tầng `surrounding`, trong khi terminal/Electron tự động fallback sang tầng `uinput`.\n");
        }
        Some(other) => {
            out.push_str(&format!("  * Quyết định tầng xử lý: Giá trị lạ `{}` có thể vô hiệu hóa surrounding text của ứng dụng GTK, đẩy về tầng fallback `forwardKey`.\n", other));
        }
    }
    out.push_str(&format!(
        "- QT_IM_MODULE: `{}`\n",
        report
            .environment
            .qt_im_module
            .as_deref()
            .unwrap_or("(không đặt)")
    ));
    out.push_str(&format!(
        "- XMODIFIERS: `{}`\n",
        report
            .environment
            .xmodifiers
            .as_deref()
            .unwrap_or("(không đặt)")
    ));
    if let Some(ref sdl) = report.environment.sdl_im_module {
        out.push_str(&format!("- SDL_IM_MODULE: `{}`\n", sdl));
    }
    if let Some(ref glfw) = report.environment.glfw_im_module {
        out.push_str(&format!("- GLFW_IM_MODULE: `{}`\n", glfw));
    }
    out.push_str(&format!(
        "- File 99-clak-im.conf: {}\n\n",
        if report.environment.env_file_exists {
            "Đã có"
        } else {
            "Chưa có"
        }
    ));

    if report.active_frontend == crate::ActiveFrontend::IBus {
        out.push_str("## 7. Thành Phần Frontend IBus\n");
        out.push_str(&format!(
            "- Binary `ibus-engine-clak`: {}\n",
            if report.ibus.installed {
                "Đã cài"
            } else {
                "Chưa tìm thấy"
            }
        ));
        out.push_str(&format!(
            "- Component `clak.xml`: {}\n",
            if report.ibus.component_xml_found {
                "Đã cài"
            } else {
                "Chưa tìm thấy"
            }
        ));
        out.push_str(&format!(
            "- `ibus list-engine`: {}\n",
            if report.ibus.clak_in_engine_list {
                "Đã nhận diện `clak`"
            } else {
                "Chưa thấy `clak`"
            }
        ));
        out.push_str(&format!(
            "- Input Sources: {}\n\n",
            if report.ibus.clak_in_sources {
                "Đã thêm `clak`"
            } else {
                "Chưa thêm"
            }
        ));

        out.push_str("## 8. Cấu Hình & Tương Thích Ứng Dụng\n");
    } else {
        out.push_str("## 7. Thư Viện Frontend Fcitx5\n");
        out.push_str(&format!(
            "- GTK 3: {}\n",
            report
                .frontends
                .gtk3_path
                .as_deref()
                .map(sanitize_path)
                .as_deref()
                .unwrap_or("Không tìm thấy")
        ));
        out.push_str(&format!(
            "- GTK 4: {}\n",
            report
                .frontends
                .gtk4_path
                .as_deref()
                .map(sanitize_path)
                .as_deref()
                .unwrap_or("Không tìm thấy")
        ));
        out.push_str(&format!(
            "- Qt 5: {}\n",
            report
                .frontends
                .qt5_path
                .as_deref()
                .map(sanitize_path)
                .as_deref()
                .unwrap_or("Không tìm thấy")
        ));
        out.push_str(&format!(
            "- Qt 6: {}\n\n",
            report
                .frontends
                .qt6_path
                .as_deref()
                .map(sanitize_path)
                .as_deref()
                .unwrap_or("Không tìm thấy")
        ));

        out.push_str("## 8. Cấu Hình Fcitx5 & Tương Thích Ứng Dụng\n");
        out.push_str(&format!(
            "- Fcitx5 Profile: {}\n",
            if report.profile.clak_in_profile {
                if report.profile.is_default_im {
                    "Đã thêm và là bộ gõ mặc định (OK)"
                } else {
                    "Đã thêm nhưng chưa đặt làm mặc định"
                }
            } else {
                "Chưa thêm Clak vào danh sách bộ gõ"
            }
        ));
    }
    if report.wps.installed {
        out.push_str(&format!(
            "- WPS Office: {}\n",
            if report.wps.configured {
                "Đã tối ưu QT_IM_MODULE=fcitx (OK)"
            } else {
                "Chưa tối ưu cho Wayland (cần gán QT_IM_MODULE=fcitx)"
            }
        ));
    }
    if report.jetbrains.installed {
        out.push_str(&format!(
            "- JetBrains IDEs: {}\n",
            if report.jetbrains.unconfigured_ides.is_empty() {
                format!(
                    "Đã tối ưu XToolkit ({})",
                    report.jetbrains.configured_ides.join(", ")
                )
            } else {
                format!(
                    "Chưa tối ưu: {}",
                    report.jetbrains.unconfigured_ides.join(", ")
                )
            }
        ));
    }
    if report.kde.is_kde {
        out.push_str(&format!(
            "- KDE Plasma: {}\n",
            if report.kde.virtual_keyboard_configured {
                "VirtualKeyboard đã trỏ về Fcitx5 (OK)"
            } else {
                "VirtualKeyboard chưa trỏ về Fcitx5 (cần cấu hình kwinrc)"
            }
        ));
    }
    if report.ibus.installed || report.ibus.ibus_daemon_running {
        out.push_str(&format!(
            "- IBus Frontend: {}\n",
            if !report.ibus.installed {
                "ibus-daemon đang chạy nhưng chưa cài ibus-engine-clak"
            } else if !report.ibus.clak_in_engine_list {
                "Đã cài ibus-engine-clak nhưng IBus chưa nạp clak.xml (cần ibus write-cache / restart ibus)"
            } else if report.ibus.is_active_engine {
                "Đã nạp và đang là bộ gõ IBus hiện tại (OK)"
            } else if report.ibus.clak_in_sources {
                "Đã có trong IBus Input Sources (OK)"
            } else {
                "Đã có trong ibus list-engine nhưng chưa thêm vào Input Sources"
            }
        ));
    }
    out.push('\n');

    if !report.conflicts.is_empty() {
        out.push_str("## Ứng Dụng Xung Đột\n");
        for conf in &report.conflicts {
            out.push_str(&format!(
                "- **{}** (PID {}): {}\n",
                conf.app_name, conf.pid, conf.description
            ));
            out.push_str(&format!(
                "  * Hướng khắc phục: `{}`\n",
                conf.resolution_hint
            ));
        }
        out.push('\n');
    }

    if !report.sandbox.chromium_wayland_apps.is_empty()
        || report.sandbox.flatpak_installed
        || report.sandbox.snap_running_count > 0
        || !report.sandbox.ibus_systemd_respawn_units.is_empty()
    {
        out.push_str("## Sandbox & Cờ Wayland IME\n");
        for app in &report.sandbox.chromium_wayland_apps {
            let mode = if !app.ozone_wayland {
                "XWayland / mặc định"
            } else if app.has_enable_wayland_ime {
                if app.has_text_input_v3 {
                    "Wayland Ozone + --enable-wayland-ime + text-input-v3 (OK)"
                } else {
                    "Wayland Ozone + --enable-wayland-ime (OK)"
                }
            } else {
                "Wayland Ozone thiếu --enable-wayland-ime (Cảnh báo)"
            };
            out.push_str(&format!("- {} (PID {}): {}\n", app.app_name, app.pid, mode));
        }
        if report.sandbox.flatpak_installed {
            out.push_str(&format!(
                "- Flatpak: {} ứng dụng đang chạy, override toàn cục: {}, portal: {}\n",
                report.sandbox.flatpak_running_count,
                if report.sandbox.flatpak_override.has_fcitx_env_or_dbus {
                    "đã cấu hình Fcitx"
                } else {
                    "chưa cấu hình Fcitx"
                },
                if report.sandbox.xdg_desktop_portal_running {
                    "đang chạy"
                } else {
                    "chưa chạy"
                }
            ));
        }
        if report.sandbox.snap_running_count > 0 {
            out.push_str(&format!(
                "- Snap: {} tiến trình đang chạy\n",
                report.sandbox.snap_running_count
            ));
        }
        if !report.sandbox.ibus_systemd_respawn_units.is_empty() {
            out.push_str(&format!(
                "- IBus systemd/wants units: {}\n",
                report.sandbox.ibus_systemd_respawn_units.join(", ")
            ));
        }
        out.push('\n');
    }

    out.push_str("## 9. Màn Hình & VSync Budget\n");
    out.push_str(&format!(
        "- Phương thức phát hiện: {}\n",
        report.display.detection_method
    ));
    out.push_str(&format!(
        "- Tần số quét hiệu dụng: {:.1} Hz (Frame budget: {:.2} ms)\n",
        report.display.effective_refresh_rate, report.display.frame_budget_ms
    ));
    if report.display.is_mixed_refresh_rate {
        out.push_str(
            "- Cảnh báo đa màn hình: Phát hiện hỗn hợp tần số quét (khóa mốc an toàn tối thiểu)\n",
        );
    }
    out.push_str("- Danh sách màn hình:\n");
    for mon in &report.display.monitors {
        let focus_tag = if mon.is_active_focus {
            " [Active Focus]"
        } else {
            ""
        };
        let primary_tag = if mon.is_primary { " (Primary)" } else { "" };
        out.push_str(&format!(
            "  * `{}`: {}x{} @ {:.1} Hz{}{}\n",
            mon.name, mon.width, mon.height, mon.refresh_rate, primary_tag, focus_tag
        ));
    }
    out.push('\n');

    out.push_str("## 10. Độ Trễ Phần Cứng & Pacing Đề Xuất\n");
    out.push_str(&format!(
        "- Phản hồi Uinput: {:.2} ms (Jitter: ±{:.2} ms, Write: {:.1} µs)\n",
        report.latency.measured_rtt_ms,
        report.latency.measured_jitter_ms,
        report.latency.uinput_write_us
    ));
    out.push_str(&format!(
        "- Bàn phím lặp lại: Delay {} ms, Interval {} ms\n",
        report.latency.keyboard_repeat_delay_ms, report.latency.keyboard_repeat_interval_ms
    ));
    out.push_str(&format!(
        "- Tải hệ thống: {:.2} (Preempt: {})\n",
        report.latency.system_load, report.latency.scheduler_preempt
    ));
    out.push_str(&format!(
        "- Nguy cơ nhấp nháy: {}\n",
        report.pacing.flicker_risk
    ));
    out.push_str(&format!("  * {}\n", report.pacing.explanation));
    out.push_str("- Bảng cấu hình Pacing tối ưu:\n");
    out.push_str(&format!("  * `gap_ms`: {} ms\n", report.pacing.gap_ms));
    out.push_str(&format!(
        "  * `terminal_post_delay_ms`: {} ms\n",
        report.pacing.terminal_post_delay_ms
    ));
    out.push_str(&format!(
        "  * `browser_post_delay_ms`: {} ms\n",
        report.pacing.browser_post_delay_ms
    ));
    out.push_str(&format!(
        "  * `draftjs_post_delay_ms`: {} ms\n",
        report.pacing.draftjs_post_delay_ms
    ));
    out.push_str(&format!(
        "  * `heavy_app_post_delay_ms`: {} ms\n",
        report.pacing.heavy_app_post_delay_ms
    ));
    out.push_str(&format!(
        "  * `max_surr_lag_ms`: {} ms\n",
        report.pacing.max_surr_lag_ms
    ));
    out.push_str(&format!(
        "  * `max_surr_window_chars`: {} ký tự\n",
        report.pacing.max_surr_window_chars
    ));
    out.push('\n');

    out.push_str("## 11. Thống Kê Pacing & Bộ Đếm Sự Kiện (Zero-Keystroke Telemetry)\n");
    let uptime_secs = report.telemetry.daemon_uptime_seconds;
    let uptime_str = if uptime_secs >= 3600 {
        format!(
            "{} giờ {} phút ({}s)",
            uptime_secs / 3600,
            (uptime_secs % 3600) / 60,
            uptime_secs
        )
    } else if uptime_secs >= 60 {
        format!("{} phút ({}s)", uptime_secs / 60, uptime_secs)
    } else {
        format!("{}s", uptime_secs)
    };
    out.push_str(&format!(
        "- Uptime bộ đếm {}: {}\n",
        report.active_frontend.as_str(),
        uptime_str
    ));
    out.push_str(&format!(
        "- Giao thức kết nối: {}\n",
        report.telemetry.connected_protocol
    ));
    out.push_str(&format!(
        "- Chế độ Pacing đang chạy: `{}`\n",
        report.telemetry.active_pacing_mode
    ));
    out.push_str(&format!(
        "- Tổng thao tác gõ: {} REPLACE, {} FORWARD\n\n",
        report.telemetry.replace_count, report.telemetry.forward_count
    ));

    out.push_str("### Phân Tách Theo 3 Tầng Xử Lý\n");
    out.push_str("> Quyết định tầng xử lý:\n");
    out.push_str("> - `surrounding`: Tầng tối ưu nhất cho GTK/Qt native qua DBus hoặc Wayland text-input protocol (thay thế trực tiếp qua API, 0 rớt phím).\n");
    out.push_str("> - `uinput`: Tầng xử lý chính cho terminal/browser/Electron khi có quyền ghi `/dev/uinput` (dùng adaptive pacing điều tiết nhịp backspace an toàn).\n");
    out.push_str("> - `forwardKey`: Tầng fallback truyền phím thô qua compositor khi không có surrounding và thiếu quyền uinput.\n\n");
    out.push_str("| Tầng xử lý | Số thao tác | p50 | p95 | p99 | Cực đại |\n");
    out.push_str("|---|---|---|---|---|---|\n");
    out.push_str(&format!(
        "| `surrounding` (GTK/Qt Native) | {} | {:.2} ms | {:.2} ms | {:.2} ms | {:.2} ms |\n",
        report.telemetry.surrounding_stats.count,
        report.telemetry.surrounding_stats.p50_latency_ms,
        report.telemetry.surrounding_stats.p95_latency_ms,
        report.telemetry.surrounding_stats.p99_latency_ms,
        report.telemetry.surrounding_stats.max_latency_ms,
    ));
    out.push_str(&format!(
        "| `uinput` (Virtual Keyboard) | {} | {:.2} ms | {:.2} ms | {:.2} ms | {:.2} ms |\n",
        report.telemetry.uinput_stats.count,
        report.telemetry.uinput_stats.p50_latency_ms,
        report.telemetry.uinput_stats.p95_latency_ms,
        report.telemetry.uinput_stats.p99_latency_ms,
        report.telemetry.uinput_stats.max_latency_ms,
    ));
    out.push_str(&format!(
        "| `forwardKey` (Phím xuyên thẳng) | {} | (không độ trễ) | - | - | - |\n\n",
        report.telemetry.forward_count
    ));

    out.push_str("### Trạng Thái Hồ Sơ Pacing (4 Nhóm Ứng Dụng)\n");
    out.push_str("| Nhóm ứng dụng | Delay hiện tại | Sàn (Floor) | Trần (Ceiling) | Gap | Hold phím | ssthresh an toàn |\n");
    out.push_str("|---|---|---|---|---|---|---|\n");
    for g in &report.telemetry.groups {
        out.push_str(&format!(
            "| {} | {} ms | {} ms | {} ms | {} ms | {} µs | {} ms |\n",
            g.name,
            g.current_delay_ms,
            g.floor_ms,
            g.ceiling_ms,
            g.gap_ms,
            g.hold_us,
            g.ssthresh_ms
        ));
    }
    out.push('\n');

    out.push_str("- Bộ đếm sự kiện bất thường (Incidents):\n");
    out.push_str(&format!(
        "  * Lệch đồng hồ (Event loop drift): {}\n",
        report.telemetry.drift_detected_count
    ));
    out.push_str(&format!(
        "  * Sentinel Timeouts: {}\n",
        report.telemetry.sentinel_timeout_count
    ));
    out.push_str(&format!(
        "  * Tràn hàng đợi (Buffer overflows): {}\n",
        report.telemetry.overflow_count
    ));
    out.push_str(&format!(
        "  * Lệch Surrounding Text: {}\n",
        report.telemetry.surrounding_mismatch_count
    ));
    out.push_str("- Bảo mật quyền riêng tư: 100% không ghi ký tự hoặc nội dung văn bản.\n\n");

    out.push_str("> [!TIP] Hướng dẫn dành cho Tester KWin / GNOME:\n");
    out.push_str("> Hãy sử dụng bộ gõ bình thường trong vài giờ làm việc. Khi gặp bất kỳ ứng dụng nào bị nuốt chữ hoặc giật lag, hãy mở terminal chạy lệnh:\n");
    out.push_str("> `clak doctor --markdown`\n");
    out.push_str("> Sau đó copy toàn bộ nội dung báo cáo gửi kèm tên ứng dụng bị lỗi và triệu chứng gặp phải để đội ngũ Clak phân tích chính xác.\n\n");

    out.push_str("## Kết Luận & Hướng Xử Lý\n");
    if report.issues.is_empty() && report.warnings.is_empty() {
        out.push_str("Tất cả kiểm tra đều hoàn hảo. Clak sẵn sàng hoạt động tối ưu.\n");
    } else {
        if !report.issues.is_empty() {
            out.push_str("### Cần Xử Lý (Lỗi nghiêm trọng):\n");
            for (idx, iss) in report.issues.iter().enumerate() {
                out.push_str(&format!("{}. {}\n", idx + 1, iss.message));
                if let Some(ref fix) = iss.fix_command {
                    out.push_str(&format!("   * Lệnh sửa: `{}`\n", fix));
                }
            }
        }
        if !report.warnings.is_empty() {
            out.push_str("\n### Lưu Ý (Khuyến nghị):\n");
            for (idx, warn) in report.warnings.iter().enumerate() {
                out.push_str(&format!("{}. {}\n", idx + 1, warn.message));
                if let Some(ref fix) = warn.fix_command {
                    out.push_str(&format!("   * Khuyến nghị: `{}`\n", fix));
                }
            }
        }
    }

    sanitize_privacy(&out)
}
