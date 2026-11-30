pub mod checks;
pub mod report;

use serde::{Deserialize, Serialize};

pub use checks::autostart::{
    check_autostart, disable_autostart, enable_autostart, fix_environment_conflicts,
    AutostartStatus,
};
pub use checks::compatibility::{
    check_ibus, check_jetbrains, check_kde, check_profile, check_wps, fix_fcitx5_profile,
    fix_ibus_profile, fix_jetbrains_compatibility, fix_kde_virtual_keyboard, fix_wps_compatibility,
    restart_fcitx5_daemon, restart_ibus_daemon, IbusStatus, JetBrainsStatus, KdeStatus,
    ProfileStatus, WpsStatus,
};
pub use checks::config::{check_config, ConfigStatus};
pub use checks::conflicts::{check_conflicts, AppConflict};
pub use checks::daemon::{check_daemon, DaemonStatus};
pub use checks::display::{check_display, DisplayEnvironment, MonitorInfo};
pub use checks::environment::{check_environment, EnvironmentStatus};
pub use checks::frontends::{check_frontends, FrontendStatus};
pub use checks::latency::{
    check_latency, check_telemetry, LatencyBenchmark, LayerStats, PacingGroupSnapshot,
    PacingTelemetry,
};
pub use checks::memory::{check_memory, MemoryInspection};
pub use checks::pacing_calc::{calculate_pacing, PacingRecommendation};
pub use checks::permissions::{check_permissions, fix_input_permissions, PermissionChecks};
pub use checks::sandbox::{
    check_sandbox_status, ChromiumAppImeInfo, FlatpakOverrideAssessment, SandboxStatus,
};
pub use checks::system::{check_system, SystemInfo};

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DiagnosticIssue {
    pub title: String,
    pub message: String,
    pub fix_command: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DiagnosticWarning {
    pub title: String,
    pub message: String,
    pub fix_command: Option<String>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
pub enum ActiveFrontend {
    #[default]
    Fcitx5,
    IBus,
}

impl ActiveFrontend {
    pub fn as_str(&self) -> &'static str {
        match self {
            ActiveFrontend::Fcitx5 => "Fcitx5",
            ActiveFrontend::IBus => "IBus",
        }
    }
}

pub fn read_last_frontend() -> Option<String> {
    let base = std::env::var("XDG_DATA_HOME").unwrap_or_else(|_| {
        let home = std::env::var("HOME").unwrap_or_else(|_| ".".to_string());
        format!("{}/.local/share", home)
    });
    let path = std::path::PathBuf::from(base).join("clak/last_frontend");
    std::fs::read_to_string(path)
        .ok()
        .map(|s| s.trim().to_string())
        .filter(|s| s == "fcitx5" || s == "ibus")
}

pub fn detect_active_frontend_with(
    fcitx5_running: bool,
    ibus_running: bool,
    env: &EnvironmentStatus,
    last_frontend: Option<&str>,
) -> ActiveFrontend {
    if fcitx5_running && !ibus_running {
        return ActiveFrontend::Fcitx5;
    }
    if ibus_running && !fcitx5_running {
        return ActiveFrontend::IBus;
    }

    match last_frontend {
        Some("ibus") => return ActiveFrontend::IBus,
        Some("fcitx5") => return ActiveFrontend::Fcitx5,
        _ => {}
    }

    let env_ibus = env
        .xmodifiers
        .as_deref()
        .is_some_and(|x| x.contains("ibus"))
        || env.qt_im_module.as_deref() == Some("ibus")
        || env.gtk_im_module.as_deref() == Some("ibus");
    let env_fcitx = env
        .xmodifiers
        .as_deref()
        .is_some_and(|x| x.contains("fcitx"))
        || env
            .qt_im_module
            .as_deref()
            .is_some_and(|x| x.contains("fcitx"))
        || env
            .gtk_im_module
            .as_deref()
            .is_some_and(|x| x.contains("fcitx"));

    if env_ibus && !env_fcitx {
        ActiveFrontend::IBus
    } else {
        ActiveFrontend::Fcitx5
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct DiagnosticReport {
    #[serde(default)]
    pub active_frontend: ActiveFrontend,
    pub system: SystemInfo,
    pub permissions: PermissionChecks,
    pub daemon: DaemonStatus,
    pub memory: MemoryInspection,
    pub config: ConfigStatus,
    pub autostart: AutostartStatus,
    pub environment: EnvironmentStatus,
    pub frontends: FrontendStatus,
    pub profile: ProfileStatus,
    pub wps: WpsStatus,
    pub jetbrains: JetBrainsStatus,
    pub kde: KdeStatus,
    #[serde(default)]
    pub ibus: IbusStatus,
    pub display: DisplayEnvironment,
    pub latency: LatencyBenchmark,
    pub pacing: PacingRecommendation,
    pub telemetry: PacingTelemetry,
    pub conflicts: Vec<AppConflict>,
    #[serde(default)]
    pub sandbox: SandboxStatus,
    pub issues: Vec<DiagnosticIssue>,
    pub warnings: Vec<DiagnosticWarning>,
}

impl DiagnosticReport {
    pub fn to_markdown(&self) -> String {
        report::format_markdown(self)
    }

    pub fn is_healthy(&self) -> bool {
        self.issues.is_empty()
    }
}

// purely read-only diagnostics execution with zero side-effects
pub fn run_diagnostics() -> DiagnosticReport {
    run_diagnostics_for(None)
}

pub fn run_diagnostics_for(override_frontend: Option<ActiveFrontend>) -> DiagnosticReport {
    let mut system = check_system();
    let permissions = check_permissions();
    let daemon = check_daemon();
    let memory = check_memory(&daemon.fcitx5_pids);
    let config = check_config();
    let autostart = check_autostart();
    let environment = check_environment();
    let frontends = check_frontends();
    let sandbox = check_sandbox_status();
    let profile = check_profile();
    let wps = check_wps();
    let jetbrains = check_jetbrains();
    let kde = check_kde();
    let ibus = check_ibus();
    let last_frontend = read_last_frontend();
    let active_frontend = override_frontend.unwrap_or_else(|| {
        detect_active_frontend_with(
            daemon.fcitx5_running,
            ibus.ibus_daemon_running,
            &environment,
            last_frontend.as_deref(),
        )
    });
    system.env_key = checks::system::detect_env_key_for(active_frontend);
    let conflicts = check_conflicts(active_frontend);

    let mut issues = Vec::new();
    let mut warnings = Vec::new();

    if !permissions.uinput_writable {
        if permissions.xtest_available {
            warnings.push(DiagnosticWarning {
                title: "Đang dùng XTest fallback cho phím ảo".to_string(),
                message: "Thiếu quyền ghi /dev/uinput, đang tạm dùng XTest trên X11/XWayland. Khuyên dùng uinput để hỗ trợ toàn diện trên Wayland và terminal".to_string(),
                fix_command: Some("clak doctor --fix".to_string()),
            });
        } else {
            issues.push(DiagnosticIssue {
                title: "Thiếu quyền /dev/uinput".to_string(),
                message: "Người dùng chưa có quyền ghi vào /dev/uinput để gửi phím ảo khi cần"
                    .to_string(),
                fix_command: Some("clak doctor --fix".to_string()),
            });
        }
    }

    if permissions.input_total_count > 0 && permissions.input_readable_count == 0 {
        warnings.push(DiagnosticWarning {
            title: "Không đọc được /dev/input".to_string(),
            message: "Thiếu quyền đọc chuột để tự động reset buffer khi click chuột".to_string(),
            fix_command: Some("clak doctor --fix".to_string()),
        });
    }

    if active_frontend == ActiveFrontend::Fcitx5 {
        if !profile.clak_in_profile {
            issues.push(DiagnosticIssue {
                title: "Chưa thêm Clak vào Fcitx5".to_string(),
                message: "Clak chưa được thêm vào danh sách bộ gõ trong ~/.config/fcitx5/profile"
                    .to_string(),
                fix_command: Some(
                    "Bấm nút 'Kích hoạt 1-Click' trên thanh thông báo hoặc chạy clak doctor"
                        .to_string(),
                ),
            });
        } else if !profile.is_default_im {
            warnings.push(DiagnosticWarning {
                title: "Chưa đặt Clak làm mặc định".to_string(),
                message: "Clak đã có trong danh sách nhưng DefaultIM chưa phải là clak".to_string(),
                fix_command: Some("Đặt DefaultIM=clak trong ~/.config/fcitx5/profile".to_string()),
            });
        }

        if wps.installed && !wps.configured {
            warnings.push(DiagnosticWarning {
                title: "WPS Office chưa tối ưu".to_string(),
                message: "WPS Office chạy Qt5 nội bộ trên XWayland cần biến QT_IM_MODULE=fcitx để không bị nuốt dấu".to_string(),
                fix_command: Some("Bấm nút 'Tối ưu hóa WPS Office' trong Tab Bác sĩ".to_string()),
            });
        }
    }

    if jetbrains.installed && !jetbrains.unconfigured_ides.is_empty() {
        warnings.push(DiagnosticWarning {
            title: format!("JetBrains IDEs chưa tối ưu ({})", jetbrains.unconfigured_ides.join(", ")),
            message: "Java runtime trên Wayland có lỗi JBR-5672 gây mất focus khi đổi tab. Cần thêm -Dawt.toolkit.name=sun.awt.X11.XToolkit".to_string(),
            fix_command: Some("Bấm nút 'Tối ưu hóa JetBrains' trong Tab Bác sĩ".to_string()),
        });
    }

    if active_frontend == ActiveFrontend::Fcitx5 {
        if kde.is_kde && !kde.virtual_keyboard_configured {
            warnings.push(DiagnosticWarning {
                title: "KDE Plasma chưa đặt VirtualKeyboard cho Fcitx5".to_string(),
                message: "KWin Wayland cần đặt VirtualKeyboard thành Fcitx5 để bộ gõ hiển thị khung popup và hoạt động chính xác".to_string(),
                fix_command: Some("kwriteconfig6 --file kwinrc --group Wayland --key InputMethod /usr/share/applications/org.fcitx.Fcitx5.desktop hoặc chạy clak doctor --fix".to_string()),
            });
        }

        if !daemon.fcitx5_running {
            issues.push(DiagnosticIssue {
                title: "Fcitx5 chưa chạy".to_string(),
                message: "Tiến trình Fcitx5 daemon chưa khởi chạy trong session hiện tại"
                    .to_string(),
                fix_command: Some("fcitx5 -d".to_string()),
            });
        } else {
            if let Some(ref im) = daemon.current_im {
                if im != "clak" {
                    warnings.push(DiagnosticWarning {
                        title: "Chưa chọn bộ gõ Clak".to_string(),
                        message: format!("Bộ gõ đang kích hoạt là '{}', chưa chuyển sang Clak", im),
                        fix_command: Some("fcitx5-remote -s clak".to_string()),
                    });
                }
            }

            if !memory.clak_loaded {
                issues.push(DiagnosticIssue {
                    title: "Chưa nạp libclak.so".to_string(),
                    message: "Fcitx5 chưa nạp thư viện libclak.so vào tiến trình".to_string(),
                    fix_command: Some("Đảm bảo addon đã được cài vào ~/.local/lib/fcitx5 hoặc /usr/lib/fcitx5 và khởi động lại: fcitx5 -r -d".to_string()),
                });
            } else if memory.is_deleted_inode {
                warnings.push(DiagnosticWarning {
                    title: "Thư viện cũ trong RAM".to_string(),
                    message: "Fcitx5 đang giữ inode cũ của libclak.so trong RAM sau khi build/cài đè file mới".to_string(),
                    fix_command: Some("fcitx5 -r -d".to_string()),
                });
            }
        }
    } else {
        if !ibus.installed || !ibus.component_xml_found {
            issues.push(DiagnosticIssue {
                title: "Chưa cài Clak cho IBus".to_string(),
                message: "Thiếu ibus-engine-clak hoặc khai báo component clak.xml".to_string(),
                fix_command: Some("bash scripts/install.sh --ibus".to_string()),
            });
        } else if !ibus.ibus_daemon_running {
            issues.push(DiagnosticIssue {
                title: "IBus chưa chạy".to_string(),
                message: "Tiến trình ibus-daemon chưa khởi chạy trong session hiện tại".to_string(),
                fix_command: Some("ibus-daemon -drx".to_string()),
            });
        } else {
            if !ibus.clak_in_engine_list {
                issues.push(DiagnosticIssue {
                    title: "IBus chưa nạp component Clak".to_string(),
                    message: "clak.xml đã cài nhưng chưa xuất hiện trong ibus list-engine"
                        .to_string(),
                    fix_command: Some(
                        "IBUS_COMPONENT_PATH=$HOME/.local/share/ibus/component:/usr/share/ibus/component ibus-daemon -drx -t refresh".to_string(),
                    ),
                });
            }
            if !ibus.clak_in_sources {
                warnings.push(DiagnosticWarning {
                    title: "Chưa thêm Clak vào Input Sources".to_string(),
                    message: "Clak đã sẵn sàng trong IBus nhưng chưa được thêm vào danh sách bộ gõ của desktop"
                        .to_string(),
                    fix_command: Some("clak doctor --fix".to_string()),
                });
            }
        }
    }

    if active_frontend == ActiveFrontend::Fcitx5 {
        if !autostart.is_enabled {
            warnings.push(DiagnosticWarning {
                title: "Chưa bật khởi động cùng hệ thống".to_string(),
                message: "Chưa kích hoạt tự động chạy Clak khi đăng nhập vào hệ thống".to_string(),
                fix_command: Some("clak autostart --enable".to_string()),
            });
        }

        // validate environment variables for Fcitx5
        let is_wayland = std::env::var("WAYLAND_DISPLAY").is_ok()
            || std::env::var("XDG_SESSION_TYPE")
                .map(|s| s == "wayland")
                .unwrap_or(false);
        if let Some(ref gtk_im) = environment.gtk_im_module {
            if gtk_im == "ibus" {
                issues.push(DiagnosticIssue {
                    title: "GTK_IM_MODULE xung đột với IBus".to_string(),
                    message: "GTK_IM_MODULE đang được đặt là 'ibus', khiến ứng dụng GTK bỏ qua Fcitx5 và gây nuốt chữ".to_string(),
                    fix_command: Some("Xóa dòng GTK_IM_MODULE trong ~/.config/environment.d/99-clak-im.conf hoặc ~/.profile".to_string()),
                });
            } else if is_wayland && (gtk_im == "fcitx" || gtk_im == "fcitx5") {
                warnings.push(DiagnosticWarning {
                    title: "GTK_IM_MODULE được đặt trên Wayland".to_string(),
                    message: "GTK_IM_MODULE=fcitx chạy qua DBus bất đồng bộ, có thể gây chèn thừa ký tự khi gõ nhanh. Trên Wayland nên để trống để GTK dùng giao thức text-input-v3 gốc".to_string(),
                    fix_command: Some("Xóa biến GTK_IM_MODULE khỏi môi trường (ví dụ trong ~/.config/environment.d/ hoặc ~/.pam_environment)".to_string()),
                });
            }
        }
        if let Some(ref qt_im) = environment.qt_im_module {
            if qt_im == "ibus" {
                let (msg, fix) = if environment.env_file_exists {
                    (
                        "QT_IM_MODULE trong phiên hiện tại đang nhận từ IBus. File 99-clak-im.conf đã có sẵn, cần đăng xuất và đăng nhập lại để GNOME nạp mới".to_string(),
                        "Đăng xuất và đăng nhập lại phiên làm việc (hoặc khởi động lại máy)".to_string(),
                    )
                } else {
                    (
                        "QT_IM_MODULE đang được đặt là 'ibus', khiến ứng dụng Qt bỏ qua Fcitx5"
                            .to_string(),
                        "Đổi QT_IM_MODULE=fcitx trong ~/.config/environment.d/99-clak-im.conf"
                            .to_string(),
                    )
                };
                issues.push(DiagnosticIssue {
                    title: "QT_IM_MODULE xung đột với IBus".to_string(),
                    message: msg,
                    fix_command: Some(fix),
                });
            }
        }
        if let Some(ref xmod) = environment.xmodifiers {
            if xmod.contains("ibus") {
                let fix = if environment.env_file_exists {
                    "Đăng xuất và đăng nhập lại phiên làm việc (hoặc khởi động lại máy)".to_string()
                } else {
                    "export XMODIFIERS=@im=fcitx".to_string()
                };
                warnings.push(DiagnosticWarning {
                    title: "XMODIFIERS xung đột với IBus".to_string(),
                    message: format!("XMODIFIERS đang là '{}', cần đổi thành '@im=fcitx'", xmod),
                    fix_command: Some(fix),
                });
            }
        }

        if !environment.env_file_exists {
            warnings.push(DiagnosticWarning {
                title: "Chưa cấu hình 99-clak-im.conf".to_string(),
                message: "Chưa tìm thấy file ~/.config/environment.d/99-clak-im.conf được sinh bởi trình cài đặt".to_string(),
                fix_command: Some("Chạy bash scripts/install.sh để cấu hình biến môi trường tự động".to_string()),
            });
        }

        // check frontend packages
        if !frontends.gtk3 && !frontends.gtk4 {
            warnings.push(DiagnosticWarning {
                title: "Thiếu module Fcitx5 Frontend GTK".to_string(),
                message: "Chưa tìm thấy thư viện im-fcitx5 cho GTK3/GTK4. Các ứng dụng GTK có thể fallback về XIM và nuốt chữ khi gõ nhanh".to_string(),
                fix_command: Some("Cài đặt frontend GTK: Ubuntu/Debian: sudo apt install fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 | Arch: sudo pacman -S fcitx5-gtk".to_string()),
            });
        }
        if !frontends.qt5 && !frontends.qt6 {
            warnings.push(DiagnosticWarning {
                title: "Thiếu module Fcitx5 Frontend Qt".to_string(),
                message: "Chưa tìm thấy plugin fcitx5platforminputcontext cho Qt5/Qt6".to_string(),
                fix_command: Some("Cài đặt frontend Qt: Ubuntu/Debian: sudo apt install fcitx5-frontend-qt5 fcitx5-frontend-qt6 | Arch: sudo pacman -S fcitx5-qt".to_string()),
            });
        }
    }

    for conf in &conflicts {
        warnings.push(DiagnosticWarning {
            title: format!("Xung đột ứng dụng: {}", conf.app_name),
            message: conf.description.clone(),
            fix_command: Some(conf.resolution_hint.clone()),
        });
    }

    if active_frontend == ActiveFrontend::Fcitx5 && !sandbox.ibus_systemd_respawn_units.is_empty() {
        let units = sandbox.ibus_systemd_respawn_units.join(", ");
        warnings.push(DiagnosticWarning {
            title: "IBus systemd/D-Bus có nguy cơ tự khởi động lại".to_string(),
            message: format!(
                "Phát hiện unit IBus ({}) có thể tự respawn trên session và tranh chấp bắt phím với Fcitx5",
                units
            ),
            fix_command: Some(
                "systemctl --user mask org.freedesktop.IBus.session.GNOME.service ibus.service && ibus exit".to_string(),
            ),
        });
    }

    if active_frontend == ActiveFrontend::Fcitx5
        && environment
            .sdl_im_module
            .as_deref()
            .is_some_and(|v| v.contains("ibus"))
    {
        warnings.push(DiagnosticWarning {
            title: "SDL_IM_MODULE đang trỏ tới ibus".to_string(),
            message: "Biến SDL_IM_MODULE=ibus có thể khiến ứng dụng/game SDL gửi phím qua IBus thay vì Fcitx5".to_string(),
            fix_command: Some("unset SDL_IM_MODULE || export SDL_IM_MODULE=fcitx".to_string()),
        });
    }

    if active_frontend == ActiveFrontend::Fcitx5
        && environment
            .glfw_im_module
            .as_deref()
            .is_some_and(|v| v.contains("ibus"))
    {
        warnings.push(DiagnosticWarning {
            title: "GLFW_IM_MODULE đang trỏ tới ibus".to_string(),
            message: "Biến GLFW_IM_MODULE=ibus có thể gây sai lệch nhập liệu trên ứng dụng GLFW/Kitty khi đang dùng Fcitx5".to_string(),
            fix_command: Some("unset GLFW_IM_MODULE".to_string()),
        });
    }

    for app in sandbox
        .chromium_wayland_apps
        .iter()
        .filter(|a| a.needs_ime_flag_warning)
    {
        warnings.push(DiagnosticWarning {
            title: format!("{} chạy Wayland thiếu cờ IME", app.app_name),
            message: format!(
                "{} (PID {}) đang bật Ozone Wayland nhưng thiếu --enable-wayland-ime nên có thể rớt phím hoặc mất text-input",
                app.app_name, app.pid
            ),
            fix_command: Some(
                "Thêm --enable-wayland-ime --wayland-text-input-version=3 vào chrome/electron flags".to_string(),
            ),
        });
    }

    if sandbox.flatpak_installed || sandbox.snap_running_count > 0 {
        if sandbox.flatpak_override.has_ibus_conflict {
            warnings.push(DiagnosticWarning {
                title: "Flatpak override đang trỏ về IBus".to_string(),
                message:
                    "Cấu hình ~/.local/share/flatpak/overrides/global đang đặt biến IM thành ibus"
                        .to_string(),
                fix_command: Some(
                    "flatpak override --user --env=XMODIFIERS=@im=fcitx --env=QT_IM_MODULE=fcitx"
                        .to_string(),
                ),
            });
        } else if (!sandbox.flatpak_apps_detected.is_empty() || sandbox.flatpak_running_count > 0)
            && (!sandbox.flatpak_override.has_global_override
                || !sandbox.flatpak_override.has_fcitx_env_or_dbus)
        {
            warnings.push(DiagnosticWarning {
                title: "Flatpak thiếu cấu hình override cho Fcitx5".to_string(),
                message: "Ứng dụng Flatpak có thể không nhận diện được Fcitx5/Clak trong sandbox nếu thiếu socket hoặc biến môi trường IM".to_string(),
                fix_command: Some(
                    "flatpak override --user --socket=wayland --talk-name=org.fcitx.Fcitx5 --talk-name=org.freedesktop.portal.Fcitx --env=XMODIFIERS=@im=fcitx --env=QT_IM_MODULE=fcitx".to_string(),
                ),
            });
        }
        if (sandbox.flatpak_running_count > 0 || sandbox.snap_running_count > 0)
            && !sandbox.xdg_desktop_portal_running
        {
            warnings.push(DiagnosticWarning {
                title: "Thiếu xdg-desktop-portal cho ứng dụng sandbox".to_string(),
                message: "Có tiến trình Flatpak/Snap đang chạy nhưng không thấy xdg-desktop-portal hoạt động".to_string(),
                fix_command: Some("systemctl --user start xdg-desktop-portal".to_string()),
            });
        }
    }

    let display = check_display();
    let latency = check_latency();
    let pacing = calculate_pacing(&display, &latency);

    if display.is_mixed_refresh_rate {
        warnings.push(DiagnosticWarning {
            title: "Màn hình hỗn hợp (Mixed Refresh Rate)".to_string(),
            message: format!(
                "Phát hiện nhiều màn hình có tần số quét khác nhau. Khuyến nghị áp dụng mốc {:.0}Hz an toàn để chống nuốt chữ",
                display.effective_refresh_rate
            ),
            fix_command: None,
        });
    }

    DiagnosticReport {
        active_frontend,
        system,
        permissions,
        daemon,
        memory,
        config,
        autostart,
        environment,
        frontends,
        profile,
        wps,
        jetbrains,
        kde,
        ibus,
        display,
        latency,
        pacing,
        telemetry: checks::latency::check_telemetry(),
        conflicts,
        sandbox,
        issues,
        warnings,
    }
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct AutoFixSummary {
    pub profile_fixed: bool,
    pub fcitx5_restarted: bool,
    pub autostart_enabled: bool,
    pub env_fixed: bool,
    pub wps_patched: usize,
    pub jetbrains_patched: usize,
    pub kde_fixed: bool,
    pub permissions_fixed: bool,
    pub pacing_fixed: bool,
    pub im_switched: bool,
    pub errors: Vec<String>,
}

impl AutoFixSummary {
    pub fn has_any_action(&self) -> bool {
        self.profile_fixed
            || self.fcitx5_restarted
            || self.autostart_enabled
            || self.env_fixed
            || self.wps_patched > 0
            || self.jetbrains_patched > 0
            || self.kde_fixed
            || self.permissions_fixed
            || self.pacing_fixed
            || self.im_switched
    }
}

// switch active input method to clak via dbus controller and fcitx5-remote
pub fn switch_to_clak() -> bool {
    let _ = checks::compatibility::fix_fcitx5_profile();
    let _ = std::process::Command::new("busctl")
        .args([
            "--user",
            "call",
            "org.fcitx.Fcitx5",
            "/controller",
            "org.fcitx.Fcitx.Controller1",
            "SetCurrentIM",
            "s",
            "clak",
        ])
        .status();
    let _ = std::process::Command::new("fcitx5-remote")
        .args(["-o"])
        .status();
    std::process::Command::new("fcitx5-remote")
        .args(["-s", "clak"])
        .status()
        .map(|s| s.success())
        .unwrap_or(false)
}

// configure custom pacing profile from measured benchmark
pub fn apply_pacing_profile(
    pacing: &checks::pacing_calc::PacingRecommendation,
) -> Result<(), std::io::Error> {
    let mut cfg = clak_engine::config::ClakConfig::load();
    cfg.pacing.preset = "custom".to_string();
    cfg.pacing.draftjs_delay_ms = pacing.draftjs_post_delay_ms;
    cfg.pacing.draftjs_gap_ms = pacing.gap_ms;
    cfg.pacing.terminal_delay_ms = pacing.terminal_post_delay_ms;
    cfg.pacing.terminal_gap_ms = (pacing.gap_ms / 2).max(2);
    cfg.pacing.heavy_app_delay_ms = pacing.heavy_app_post_delay_ms;
    cfg.pacing.heavy_app_gap_ms = (pacing.gap_ms * 2 / 3).max(3);
    cfg.pacing.max_surr_lag_ms = pacing.max_surr_lag_ms;
    cfg.pacing.max_surr_window_chars = pacing.max_surr_window_chars;
    cfg.save()
}

pub fn auto_fix_all(include_permissions: bool) -> AutoFixSummary {
    let mut summary = AutoFixSummary::default();
    let pre_report = run_diagnostics();

    // 1. Setup profile & daemon fixes for the active frontend
    if pre_report.active_frontend == ActiveFrontend::Fcitx5 {
        if !pre_report.profile.clak_in_profile || !pre_report.profile.is_default_im {
            match fix_fcitx5_profile() {
                Ok(_) => summary.profile_fixed = true,
                Err(e) => summary.errors.push(format!("Lỗi cấu hình profile: {}", e)),
            }
        }

        if pre_report.daemon.fcitx5_running
            && (!pre_report.memory.clak_loaded || pre_report.memory.is_deleted_inode)
        {
            if restart_fcitx5_daemon() {
                summary.fcitx5_restarted = true;
            } else {
                summary
                    .errors
                    .push("Khởi động lại Fcitx5 không thành công".to_string());
            }
        } else if pre_report.daemon.fcitx5_running
            && pre_report.daemon.current_im.as_deref() != Some("clak")
            && switch_to_clak()
        {
            summary.im_switched = true;
        }

        let has_env_conflict = pre_report.environment.gtk_im_module.as_deref() == Some("ibus")
            || pre_report.environment.qt_im_module.as_deref() == Some("ibus")
            || pre_report
                .environment
                .xmodifiers
                .as_deref()
                .is_some_and(|x| x.contains("ibus"))
            || !pre_report.environment.env_file_exists;

        if has_env_conflict {
            match fix_environment_conflicts() {
                Ok(_) => summary.env_fixed = true,
                Err(e) => summary
                    .errors
                    .push(format!("Lỗi sửa xung đột môi trường: {}", e)),
            }
        }

        if !pre_report.autostart.is_enabled {
            match enable_autostart() {
                Ok(_) => summary.autostart_enabled = true,
                Err(e) => summary
                    .errors
                    .push(format!("Lỗi cấu hình khởi động: {}", e)),
            }
        }

        if summary.env_fixed
            && pre_report.daemon.fcitx5_running
            && !summary.fcitx5_restarted
            && restart_fcitx5_daemon()
        {
            summary.fcitx5_restarted = true;
        }

        if pre_report.wps.installed && !pre_report.wps.configured {
            match fix_wps_compatibility() {
                Ok(count) => summary.wps_patched = count,
                Err(e) => summary.errors.push(format!("Lỗi cấu hình WPS: {}", e)),
            }
        }
    } else if pre_report.ibus.installed
        && (!pre_report.ibus.clak_in_sources || !pre_report.ibus.clak_in_engine_list)
    {
        match fix_ibus_profile() {
            Ok(_) => summary.profile_fixed = true,
            Err(e) => summary.errors.push(format!("Lỗi cấu hình IBus: {}", e)),
        }
    }

    // 5. Fix JetBrains compatibility if needed
    if pre_report.jetbrains.installed && !pre_report.jetbrains.unconfigured_ides.is_empty() {
        match fix_jetbrains_compatibility() {
            Ok(count) => summary.jetbrains_patched = count,
            Err(e) => summary
                .errors
                .push(format!("Lỗi cấu hình JetBrains: {}", e)),
        }
    }

    // 5b. Fix KDE VirtualKeyboard if needed
    if pre_report.kde.is_kde && !pre_report.kde.virtual_keyboard_configured {
        match fix_kde_virtual_keyboard() {
            Ok(_) => {
                summary.kde_fixed = true;
                summary.fcitx5_restarted = true;
            }
            Err(e) => summary
                .errors
                .push(format!("Lỗi cấu hình KDE VirtualKeyboard: {}", e)),
        }
    }

    // 6. Fix permissions if requested and needed
    if include_permissions
        && (!pre_report.permissions.uinput_writable
            || pre_report.permissions.input_readable_count == 0)
    {
        match fix_input_permissions() {
            Ok(_) => summary.permissions_fixed = true,
            Err(e) => summary
                .errors
                .push(format!("Lỗi cấp quyền thiết bị: {}", e)),
        }
    }

    // pacing is no longer written here, a fix pass must not silently change timing
    // use `clak doctor --tune-pacing` or the GUI button to apply it explicitly

    summary
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_diagnostics_runs_cleanly_without_panics() {
        let report = run_diagnostics();
        assert!(!report.system.architecture.is_empty());
        let md = report.to_markdown();
        assert!(md.contains("# Clak Doctor: Báo Cáo Chẩn Đoán Hệ Thống"));
        assert!(md.contains("## 9. Màn Hình & VSync Budget"));
        assert!(md.contains("## 10. Độ Trễ Phần Cứng & Pacing Đề Xuất"));
    }

    #[test]
    fn test_report_serialization() {
        let report = run_diagnostics();
        let json = serde_json::to_string(&report).expect("failed to serialize report");
        assert!(json.contains("system"));
        assert!(json.contains("permissions"));
        assert!(json.contains("environment"));
        assert!(json.contains("frontends"));
        assert!(json.contains("display"));
        assert!(json.contains("latency"));
        assert!(json.contains("pacing"));
    }

    #[test]
    fn test_pacing_calculation_formula() {
        let display = DisplayEnvironment {
            monitors: vec![MonitorInfo {
                name: "eDP-1".to_string(),
                width: 2560,
                height: 1600,
                refresh_rate: 120.0,
                is_active_focus: true,
                is_primary: true,
            }],
            effective_refresh_rate: 120.0,
            frame_budget_ms: 8.33,
            is_mixed_refresh_rate: false,
            detection_method: "Test".to_string(),
        };

        let latency = LatencyBenchmark {
            uinput_accessible: true,
            uinput_write_us: 10.0,
            measured_rtt_ms: 2.0,
            measured_jitter_ms: 0.5,
            keyboard_repeat_delay_ms: 500,
            keyboard_repeat_interval_ms: 30,
            scheduler_preempt: "PREEMPT_DYNAMIC".to_string(),
            system_load: 0.8,
        };

        let pacing = calculate_pacing(&display, &latency);
        assert!(pacing.gap_ms >= 2);
        assert!(pacing.gap_ms <= 15);
        assert!(pacing.terminal_post_delay_ms >= 4);
        assert!(pacing.browser_post_delay_ms >= 6);
        assert!(pacing.draftjs_post_delay_ms >= 8);
        assert!(pacing.estimated_replace_ms > 0.0);
    }

    #[test]
    fn test_mixed_refresh_rate_fail_safe() {
        // simulation of laptop 120hz and external 60hz without active focus
        let display = DisplayEnvironment {
            monitors: vec![
                MonitorInfo {
                    name: "eDP-1".to_string(),
                    width: 1920,
                    height: 1080,
                    refresh_rate: 120.0,
                    is_active_focus: false,
                    is_primary: true,
                },
                MonitorInfo {
                    name: "HDMI-A-1".to_string(),
                    width: 2560,
                    height: 1440,
                    refresh_rate: 60.0,
                    is_active_focus: false,
                    is_primary: false,
                },
            ],
            effective_refresh_rate: 60.0,
            frame_budget_ms: 16.67,
            is_mixed_refresh_rate: true,
            detection_method: "Test Multi".to_string(),
        };

        let latency = LatencyBenchmark {
            uinput_accessible: true,
            uinput_write_us: 15.0,
            measured_rtt_ms: 2.5,
            measured_jitter_ms: 0.8,
            keyboard_repeat_delay_ms: 600,
            keyboard_repeat_interval_ms: 25,
            scheduler_preempt: "PREEMPT".to_string(),
            system_load: 1.2,
        };

        let pacing = calculate_pacing(&display, &latency);
        assert!(pacing.explanation.contains("Fail-Safe đa màn hình"));
        assert_eq!(display.effective_refresh_rate, 60.0);
        assert!(pacing.draftjs_post_delay_ms >= 16);
    }

    #[test]
    fn test_restart_fcitx5_daemon_functionality() {
        let _guard = ENV_MUTEX.lock().unwrap();
        let updated = checks::compatibility::update_addon_library_line(
            "[Addon]\nLibrary=/home/dev/build/libclak\nType=SharedLibrary\n",
            "/home/dev/.local/lib/fcitx5/libclak",
        );
        assert_eq!(
            updated.as_deref(),
            Some("[Addon]\nLibrary=/home/dev/.local/lib/fcitx5/libclak\nType=SharedLibrary\n")
        );

        // only restart live desktop daemon when explicitly opted in so cargo test never replaces active session config
        if std::env::var("CLAK_TEST_LIVE_DAEMON").is_err() || std::env::var("CI").is_ok() {
            return;
        }
        if std::process::Command::new("fcitx5")
            .arg("--version")
            .output()
            .map(|o| !o.status.success())
            .unwrap_or(true)
        {
            return;
        }
        let ok = restart_fcitx5_daemon();
        if ok {
            let status = check_daemon();
            assert!(status.fcitx5_running);
            assert!(!status.fcitx5_pids.is_empty());
        }
    }

    static ENV_MUTEX: std::sync::Mutex<()> = std::sync::Mutex::new(());

    #[test]
    fn test_apply_pacing_profile() {
        let _guard = ENV_MUTEX.lock().unwrap();
        let tmp_dir = std::env::temp_dir().join(format!("clak_diag_test_{}", std::process::id()));
        let _ = std::fs::create_dir_all(&tmp_dir);
        let prev_xdg = std::env::var("XDG_CONFIG_HOME");
        std::env::set_var("XDG_CONFIG_HOME", &tmp_dir);

        let pacing = checks::pacing_calc::PacingRecommendation {
            gap_ms: 5,
            terminal_post_delay_ms: 10,
            browser_post_delay_ms: 14,
            draftjs_post_delay_ms: 18,
            heavy_app_post_delay_ms: 22,
            max_surr_lag_ms: 200,
            max_surr_window_chars: 8,
            estimated_replace_ms: 28.0,
            flicker_risk: "Thấp".to_string(),
            explanation: "test profile".to_string(),
        };

        let res = apply_pacing_profile(&pacing);
        assert!(res.is_ok());

        let cfg = clak_engine::config::ClakConfig::load();
        assert_eq!(cfg.pacing.preset, "custom");
        assert_eq!(cfg.pacing.draftjs_delay_ms, 18);
        assert_eq!(cfg.pacing.draftjs_gap_ms, 5);
        assert_eq!(cfg.pacing.terminal_delay_ms, 10);
        assert_eq!(cfg.pacing.heavy_app_delay_ms, 22);
        assert_eq!(cfg.pacing.max_surr_lag_ms, 200);
        assert_eq!(cfg.pacing.max_surr_window_chars, 8);

        // restore environment
        match prev_xdg {
            Ok(v) => std::env::set_var("XDG_CONFIG_HOME", v),
            Err(_) => std::env::remove_var("XDG_CONFIG_HOME"),
        }
        let _ = std::fs::remove_dir_all(&tmp_dir);
    }

    #[test]
    fn test_doctor_never_creates_or_modifies_config_toml() {
        let _guard = ENV_MUTEX.lock().unwrap();
        let tmp_dir = std::env::temp_dir().join(format!("clak_doctor_ro_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&tmp_dir);
        let _ = std::fs::create_dir_all(&tmp_dir);
        let prev_xdg = std::env::var("XDG_CONFIG_HOME");
        std::env::set_var("XDG_CONFIG_HOME", &tmp_dir);

        let cfg_path = clak_engine::config::config_path();
        assert!(!cfg_path.exists());

        // running diagnostics must not create config.toml
        let _report = run_diagnostics();
        assert!(!cfg_path.exists());

        // if config.toml exists, running diagnostics must not modify its contents
        let initial = "[pacing]\npreset = \"balanced\"\ndraftjs_delay_ms = 16\n";
        let _ = std::fs::create_dir_all(cfg_path.parent().unwrap());
        std::fs::write(&cfg_path, initial).unwrap();
        let _report2 = run_diagnostics();
        let after = std::fs::read_to_string(&cfg_path).unwrap();
        assert_eq!(after, initial);

        match prev_xdg {
            Ok(v) => std::env::set_var("XDG_CONFIG_HOME", v),
            Err(_) => std::env::remove_var("XDG_CONFIG_HOME"),
        }
        let _ = std::fs::remove_dir_all(&tmp_dir);
    }

    #[test]
    fn test_fix_environment_conflicts() {
        let _guard = ENV_MUTEX.lock().unwrap();
        std::env::set_var("GTK_IM_MODULE", "ibus");
        let res = fix_environment_conflicts();
        assert!(res.is_ok());
        assert!(std::env::var("GTK_IM_MODULE").is_err());
        assert_eq!(std::env::var("QT_IM_MODULE").unwrap(), "fcitx");
        assert_eq!(std::env::var("XMODIFIERS").unwrap(), "@im=fcitx");
    }

    #[test]
    fn test_gtk_im_module_fcitx_warns_on_wayland() {
        let _guard = ENV_MUTEX.lock().unwrap();
        std::env::set_var("WAYLAND_DISPLAY", "wayland-1");
        std::env::set_var("GTK_IM_MODULE", "fcitx");

        let report = run_diagnostics_for(Some(ActiveFrontend::Fcitx5));
        let has_warning = report
            .warnings
            .iter()
            .any(|w| w.title.contains("GTK_IM_MODULE được đặt trên Wayland"));
        assert!(
            has_warning,
            "diagnostics must warn when GTK_IM_MODULE=fcitx on Wayland"
        );

        std::env::remove_var("GTK_IM_MODULE");
    }

    #[test]
    fn test_sdl_and_glfw_ibus_warn_in_diagnostics() {
        let _guard = ENV_MUTEX.lock().unwrap();
        let prev_sdl = std::env::var("SDL_IM_MODULE");
        let prev_glfw = std::env::var("GLFW_IM_MODULE");
        std::env::set_var("SDL_IM_MODULE", "ibus");
        std::env::set_var("GLFW_IM_MODULE", "ibus");

        let report = run_diagnostics_for(Some(ActiveFrontend::Fcitx5));
        let has_sdl_warn = report
            .warnings
            .iter()
            .any(|w| w.title.contains("SDL_IM_MODULE"));
        let has_glfw_warn = report
            .warnings
            .iter()
            .any(|w| w.title.contains("GLFW_IM_MODULE"));
        assert!(has_sdl_warn, "must warn when SDL_IM_MODULE=ibus");
        assert!(has_glfw_warn, "must warn when GLFW_IM_MODULE=ibus");

        match prev_sdl {
            Ok(v) => std::env::set_var("SDL_IM_MODULE", v),
            Err(_) => std::env::remove_var("SDL_IM_MODULE"),
        }
        match prev_glfw {
            Ok(v) => std::env::set_var("GLFW_IM_MODULE", v),
            Err(_) => std::env::remove_var("GLFW_IM_MODULE"),
        }
    }

    #[test]
    fn test_doctor_privacy_no_leak() {
        let report = run_diagnostics();
        let md = report.to_markdown();

        if let Ok(home) = std::env::var("HOME") {
            if !home.is_empty() {
                assert!(
                    !md.contains(&home),
                    "markdown output leaked HOME path: {}",
                    home
                );
            }
        }
        if let Ok(user) = std::env::var("USER") {
            if !user.is_empty() && user.len() >= 3 && user != "arch" && user != "linux" {
                assert!(
                    !md.contains(&format!("/home/{}", user)),
                    "markdown output leaked /home/$USER"
                );
            }
        }
        assert!(
            md.contains("Quyết định tầng xử lý"),
            "markdown output must explicitly explain processing tier decision"
        );
        assert!(
            md.contains("`/dev/uinput`"),
            "markdown output must mention /dev/uinput"
        );
        assert!(
            md.contains("GTK_IM_MODULE"),
            "markdown output must mention GTK_IM_MODULE"
        );
    }

    #[test]
    fn detect_active_frontend_respects_running_and_last_frontend() {
        let empty_env = EnvironmentStatus {
            gtk_im_module: None,
            qt_im_module: None,
            xmodifiers: None,
            sdl_im_module: None,
            glfw_im_module: None,
            env_file_exists: false,
            env_file_path: std::path::PathBuf::new(),
        };
        assert_eq!(
            detect_active_frontend_with(true, false, &empty_env, Some("ibus")),
            ActiveFrontend::Fcitx5
        );
        assert_eq!(
            detect_active_frontend_with(false, true, &empty_env, Some("fcitx5")),
            ActiveFrontend::IBus
        );
        assert_eq!(
            detect_active_frontend_with(true, true, &empty_env, Some("ibus")),
            ActiveFrontend::IBus
        );
        assert_eq!(
            detect_active_frontend_with(false, false, &empty_env, Some("ibus")),
            ActiveFrontend::IBus
        );
        let ibus_env = EnvironmentStatus {
            gtk_im_module: None,
            qt_im_module: Some("ibus".to_string()),
            xmodifiers: Some("@im=ibus".to_string()),
            sdl_im_module: None,
            glfw_im_module: None,
            env_file_exists: false,
            env_file_path: std::path::PathBuf::new(),
        };
        assert_eq!(
            detect_active_frontend_with(false, false, &ibus_env, None),
            ActiveFrontend::IBus
        );
    }
}
