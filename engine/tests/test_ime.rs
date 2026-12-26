use clak_engine::*;
use std::ffi::CStr;

#[test]
fn test_hypothesis_user_stale_surrounding_tie_to_tie_then_s() {
    let mut ctx = ClakContext::new(Method::Telex);

    // commit tie -> tiê
    ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
    ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
    ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
    let a4 = ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
    assert_eq!(a4.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "tiê");

    // phím s tới, surrounding vẫn là text cũ ("tie", cursor 3)
    let a5 = ctx.process_key(b's' as u32, "s", false, Some("tie"), 3, 3);
    assert_ne!(
        a5.action_type, ACTION_FORWARD,
        "s should not be forwarded as raw character"
    );
    assert_eq!(ctx.last_composed, "tiế");
}

#[test]
fn test_hypothesis_tieengs_with_various_stale_surroundings() {
    // case 1: lagging at "tie"
    {
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
        ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
        ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
        ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
        ctx.process_key(b'n' as u32, "n", false, Some("tie"), 3, 3);
        ctx.process_key(b'g' as u32, "g", false, Some("tie"), 3, 3);
        let a_s = ctx.process_key(b's' as u32, "s", false, Some("tie"), 3, 3);
        assert_ne!(
            a_s.action_type, ACTION_FORWARD,
            "s should not forward on stale 'tie'"
        );
        assert_eq!(ctx.last_composed, "tiếng");
    }

    // case 2: lagging at "tiê"
    {
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
        ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
        ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
        ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
        ctx.process_key(b'n' as u32, "n", false, Some("tiê"), 3, 3);
        ctx.process_key(b'g' as u32, "g", false, Some("tiê"), 3, 3);
        let a_s = ctx.process_key(b's' as u32, "s", false, Some("tiê"), 3, 3);
        assert_ne!(
            a_s.action_type, ACTION_FORWARD,
            "s should not forward on stale 'tiê'"
        );
        assert_eq!(ctx.last_composed, "tiếng");
    }

    // case 3: in a sentence "hom nay tie", app lags at "hom nay tie"
    {
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.process_key(b't' as u32, "t", false, Some("hom nay "), 8, 8);
        ctx.process_key(b'i' as u32, "i", false, Some("hom nay t"), 9, 9);
        ctx.process_key(b'e' as u32, "e", false, Some("hom nay ti"), 10, 10);
        ctx.process_key(b'e' as u32, "e", false, Some("hom nay tie"), 11, 11);
        ctx.process_key(b'n' as u32, "n", false, Some("hom nay tie"), 11, 11);
        ctx.process_key(b'g' as u32, "g", false, Some("hom nay tie"), 11, 11);
        let a_s = ctx.process_key(b's' as u32, "s", false, Some("hom nay tie"), 11, 11);
        assert_ne!(
            a_s.action_type, ACTION_FORWARD,
            "s should not forward in sentence"
        );
        assert_eq!(ctx.last_composed, "tiếng");
    }
}

/// positive test: tie → tiê (replace, surrounding still stale as "tie"), then n g s arrive
/// with stale surrounding still showing "tie" (wayland hasn't caught up yet).
/// to_base_ascii must match and engine must produce "tiếng", not forward 's' raw.
/// this is the exact bug that was filed: "tiêngs" appearing instead of "tiếng".
#[test]
fn test_to_base_ascii_accepts_stale_tie_then_ngs_produces_tieng() {
    let mut ctx = ClakContext::new(Method::Telex);

    // tie (each key with fresh surrounding)
    ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
    ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
    ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
    // second e triggers replacement: "tie" -> "tiê", cursor still at 3
    let a_ee = ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
    assert_eq!(a_ee.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "tiê");

    // wayland hasn't delivered new surrounding yet - still shows "tie", cursor 3
    ctx.process_key(b'n' as u32, "n", false, Some("tie"), 3, 3);
    // 'n' appends without modification, so action is forward, but composition keeps tracking
    assert_eq!(ctx.last_composed, "tiên");

    // surrounding still stale "tie", cursor 3
    ctx.process_key(b'g' as u32, "g", false, Some("tie"), 3, 3);
    assert_eq!(ctx.last_composed, "tiêng");

    // surrounding still stale "tie", cursor 3 - 's' adds tone
    let a_s = ctx.process_key(b's' as u32, "s", false, Some("tie"), 3, 3);
    assert_ne!(
        a_s.action_type, ACTION_FORWARD,
        "s was forwarded raw, got tiêngs bug"
    );
    assert_eq!(ctx.last_composed, "tiếng");
}

#[test]
fn test_to_base_ascii_rejects_when_cursor_jumps() {
    let mut ctx = ClakContext::new(Method::Telex);

    // user types "tieeng" -> "tiêng" with replacement at cursor 3
    ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
    ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
    ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
    let a4 = ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
    assert_eq!(a4.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "tiê");

    // cursor jumps far away to cursor 30 after a different word "tieng"
    let a_s = ctx.process_key(
        b's' as u32,
        "s",
        false,
        Some("hom nay toi di hoc tieng"),
        25,
        25,
    );
    // must not hijack old composition or delete at cursor 25
    assert_ne!(a_s.action_type, ACTION_REPLACE);
}

#[test]
fn test_to_base_ascii_rejects_after_timeout() {
    let mut ctx = ClakContext::new(Method::Telex);

    // user types "tieeng" -> "tiêng"
    ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
    ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
    ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
    let a4 = ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
    assert_eq!(a4.action_type, ACTION_REPLACE);

    // wait longer than 200ms lag window
    std::thread::sleep(std::time::Duration::from_millis(250));

    // when lag window expires, stale lag matching rejects and engine resets
    let a_s = ctx.process_key(b's' as u32, "s", false, Some("tieng"), 5, 5);
    assert_eq!(a_s.action_type, ACTION_FORWARD);
}

#[test]
fn test_to_base_ascii_supports_long_word_nghieng() {
    let mut ctx = ClakContext::new(Method::Telex);

    // nghieengs -> nghiêng
    ctx.process_key(b'n' as u32, "n", false, Some(""), 0, 0);
    ctx.process_key(b'g' as u32, "g", false, Some("n"), 1, 1);
    ctx.process_key(b'h' as u32, "h", false, Some("ng"), 2, 2);
    ctx.process_key(b'i' as u32, "i", false, Some("ngh"), 3, 3);
    ctx.process_key(b'e' as u32, "e", false, Some("nghi"), 4, 4);
    let a_ee = ctx.process_key(b'e' as u32, "e", false, Some("nghie"), 5, 5);
    assert_eq!(a_ee.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "nghiê");

    // stale surrounding remains at "nghie" while app cursor moves forward
    ctx.process_key(b'n' as u32, "n", false, Some("nghie"), 5, 5);
    assert_eq!(ctx.last_composed, "nghiên");
    ctx.process_key(b'g' as u32, "g", false, Some("nghie"), 5, 5);
    assert_eq!(ctx.last_composed, "nghiêng");

    // 's' adds tone to 7-char word, cursor at 5 or advanced
    let a_s = ctx.process_key(b's' as u32, "s", false, Some("nghie"), 5, 5);
    assert_ne!(
        a_s.action_type, ACTION_FORWARD,
        "s must not be forwarded raw for long word nghiêng"
    );
    assert_eq!(ctx.last_composed, "nghiếng");
}

#[test]
fn test_custom_pacing_config_applies_lag_and_window() {
    let mut ctx = ClakContext::new(Method::Telex);
    let mut cfg = clak_engine::config::ClakConfig::default();
    cfg.pacing.max_surr_lag_ms = 400;
    cfg.pacing.max_surr_window_chars = 12;
    ctx.apply_config(&cfg);

    assert_eq!(ctx.max_surr_lag_ms, 400);
    assert_eq!(ctx.max_surr_window_chars, 12);
}

#[test]
fn test_tiengs_reset_bug() {
    let mut ctx = ClakContext::new(Method::Telex);

    // user types "tieeng" -> "tiêng"
    let _a1 = ctx.process_key(b't' as u32, "t", false, Some(""), 0, 0);
    let _a2 = ctx.process_key(b'i' as u32, "i", false, Some("t"), 1, 1);
    let _a3 = ctx.process_key(b'e' as u32, "e", false, Some("ti"), 2, 2);
    let _a4 = ctx.process_key(b'e' as u32, "e", false, Some("tie"), 3, 3);
    let _a5 = ctx.process_key(b'n' as u32, "n", false, Some("tiê"), 4, 4);
    let _a6 = ctx.process_key(b'g' as u32, "g", false, Some("tiên"), 5, 5);
    assert_eq!(ctx.last_composed, "tiêng");

    // wayland async lag: app surrounding text has unaccented "tieng"
    let a_s = ctx.process_key(b's' as u32, "s", false, Some("tieng"), 5, 5);
    assert_ne!(a_s.action_type, ACTION_FORWARD, "s was forwarded raw!");
    assert_eq!(ctx.last_composed, "tiếng");
}

#[test]
fn test_nguoif_reset_bug() {
    let mut ctx = ClakContext::new(Method::Telex);

    // user types "nguwowi" -> "ngươi"
    ctx.process_key(b'n' as u32, "n", false, Some(""), 0, 0);
    ctx.process_key(b'g' as u32, "g", false, Some("n"), 1, 1);
    ctx.process_key(b'u' as u32, "u", false, Some("ng"), 2, 2);
    ctx.process_key(b'w' as u32, "w", false, Some("ngu"), 3, 3);
    ctx.process_key(b'o' as u32, "o", false, Some("ngư"), 3, 3);
    ctx.process_key(b'w' as u32, "w", false, Some("ngưo"), 4, 4);
    ctx.process_key(b'i' as u32, "i", false, Some("ngươ"), 4, 4);
    assert_eq!(ctx.last_composed, "ngươi");

    // wayland async lag: app surrounding text has unaccented "nguoi"
    let a_f = ctx.process_key(b'f' as u32, "f", false, Some("nguoi"), 5, 5);
    assert_ne!(a_f.action_type, ACTION_FORWARD, "f was forwarded raw!");
    assert_eq!(ctx.last_composed, "người");
}

#[test]
fn test_surrounding_dd_to_d_stroke() {
    let mut ctx = ClakContext::new(Method::Telex);
    let action = ctx.process_key(b'd' as u32, "d", false, Some("d"), 1, 1);
    assert_eq!(action.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(action.delete_count, 1);
    let commit_text = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
    assert_eq!(commit_text, "đ");
}

#[test]
fn test_address_bar_autocomplete_selection() {
    // cursor=1, anchor=10: user typed 'd', autocomplete showed 'douyin.com'
    // we must NOT seed from surrounding text (that would double-count the 'd')
    // so raw_buffer = "d" only, transform = "d", no replacement → forward
    // the autocomplete fix happens on the second 'd': see test_address_bar_autocomplete_flow
    let mut ctx = ClakContext::new(Method::Telex);
    let action = ctx.process_key(b'd' as u32, "d", false, Some("douyin.com"), 1, 10);
    // engine did not seed from surrounding text, so 'd' alone stays as 'd' → forward
    assert_eq!(action.action_type, ACTION_FORWARD);
}

#[test]
fn test_normal_english_key_forwards() {
    let mut ctx = ClakContext::new(Method::Telex);
    let action = ctx.process_key(b'k' as u32, "k", false, Some("hello "), 6, 6);
    assert_eq!(action.action_type, ACTION_FORWARD);
}

#[test]
fn test_backspace_word_and_space_then_tone() {
    let mut ctx = ClakContext::new(Method::Telex);

    // Document: "tim ra"
    // User deletes 'a', 'r', ' '
    ctx.process_key(0xff08, "", false, Some("tim ra"), 6, 6);
    ctx.process_key(0xff08, "", false, Some("tim r"), 5, 5);
    ctx.process_key(0xff08, "", false, Some("tim "), 4, 4);

    // Now cursor is at 3 after "tim"
    // User types 'f' (huyền) to make "tìm"
    let act = ctx.process_key(b'f' as u32, "f", false, Some("tim"), 3, 3);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "ìm");
}

#[test]
fn test_address_bar_stale_surrounding() {
    let mut ctx = ClakContext::new(Method::Telex);
    let act1 = ctx.process_key(b'd' as u32, "d", false, Some("\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("\n"), 0, 0);
    assert_eq!(act2.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(act2.delete_count, 1);
    let commit = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit, "đ");
}

#[test]
fn test_address_bar_autocomplete_flow() {
    let mut ctx = ClakContext::new(Method::Telex);
    let act1 = ctx.process_key(b'd' as u32, "d", false, Some("\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("discord.com"), 1, 11);
    assert_eq!(act2.action_type, ACTION_ADDRESS_BAR_FIX);
    assert_eq!(act2.delete_count, 1);
    let commit = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit, "đ");
}

#[test]
fn test_address_bar_reverse_autocomplete_flow() {
    // wayland text_input_v3 in Ardia/Chromium puts cursor at end of suggestion and anchor at typed prefix
    let mut ctx = ClakContext::new(Method::Telex);
    let act1 = ctx.process_key(b'd' as u32, "d", false, Some(""), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("discord.com"), 11, 1);
    assert_eq!(act2.action_type, ACTION_ADDRESS_BAR_FIX);
    assert_eq!(act2.delete_count, 1);
    let commit = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit, "đ");
}

#[test]
fn test_address_bar_typing_over_selected_url() {
    let mut ctx = ClakContext::new(Method::Telex);
    let act1 = ctx.process_key(
        b'd' as u32,
        "d",
        false,
        Some("https://www.facebook.com"),
        0,
        24,
    );
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx.process_key(
        b'd' as u32,
        "d",
        false,
        Some("https://www.facebook.com"),
        0,
        24,
    );
    assert_eq!(act2.action_type, ACTION_ADDRESS_BAR_FIX);
    assert_eq!(act2.delete_count, 1);
    let commit = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit, "đ");
}

#[test]
fn test_address_bar_delete_and_retype() {
    let mut ctx = ClakContext::new(Method::Telex);
    let act1 = ctx.process_key(b'd' as u32, "d", false, Some("\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("discord.com"), 1, 11);
    assert_eq!(act2.action_type, ACTION_ADDRESS_BAR_FIX);
    assert_eq!(act2.delete_count, 1);

    // dismiss autocomplete suggestion
    let act_bs1 = ctx.process_key(0xff08, "", false, Some("đangcap.vn"), 1, 10);
    assert_eq!(act_bs1.action_type, ACTION_FORWARD);

    // delete 'đ' character
    let act_bs2 = ctx.process_key(0xff08, "", false, Some("đ"), 1, 1);
    assert_eq!(act_bs2.action_type, ACTION_FORWARD);

    // address bar is empty, type 'd' again
    let act3 = ctx.process_key(b'd' as u32, "d", false, Some(""), 0, 0);
    // must forward 'd', not become 'đ'
    assert_eq!(act3.action_type, ACTION_FORWARD);
}

#[test]
fn test_address_bar_autocomplete_with_spaces_query() {
    let mut ctx = ClakContext::new(Method::Telex);
    // user types 'c'
    let a1 = ctx.process_key(b'c' as u32, "c", false, Some(""), 0, 0);
    assert_eq!(a1.action_type, ACTION_FORWARD);

    // browser autocompletes 'claude.ai'(1..9), user types 'a'
    let a2 = ctx.process_key(b'a' as u32, "a", false, Some("claude.ai"), 1, 9);
    assert_eq!(a2.action_type, ACTION_FORWARD);

    // browser autocompletes search suggestion 'cach check hạn gg pro'(2..21), user types 'n'
    let a3 = ctx.process_key(
        b'n' as u32,
        "n",
        false,
        Some("cach check hạn gg pro"),
        2,
        21,
    );
    assert_eq!(a3.action_type, ACTION_FORWARD);
    assert_eq!(ctx.raw_buffer, "can");

    // browser replaced selection with 'can', user types 'h'
    let a4 = ctx.process_key(b'h' as u32, "h", false, Some("can"), 3, 3);
    assert_eq!(a4.action_type, ACTION_FORWARD);
    assert_eq!(ctx.raw_buffer, "canh");

    // browser autocompletes 'canh chua ca loc'(4..17), user types 's'
    let a5 = ctx.process_key(b's' as u32, "s", false, Some("canh chua ca loc"), 4, 17);
    assert_eq!(a5.action_type, ACTION_ADDRESS_BAR_FIX);
    let commit5 = unsafe { CStr::from_ptr(a5.commit_str).to_str().unwrap() };
    assert_eq!(commit5, "ánh");

    // also verify without autocomplete on 's'
    let mut ctx2 = ClakContext::new(Method::Telex);
    ctx2.process_key(b'c' as u32, "c", false, Some(""), 0, 0);
    ctx2.process_key(b'a' as u32, "a", false, Some("claude.ai"), 1, 9);
    ctx2.process_key(
        b'n' as u32,
        "n",
        false,
        Some("cach check hạn gg pro"),
        2,
        21,
    );
    ctx2.process_key(b'h' as u32, "h", false, Some("can"), 3, 3);
    let a5_no_auto = ctx2.process_key(b's' as u32, "s", false, Some("canh"), 4, 4);
    assert_eq!(a5_no_auto.action_type, ACTION_REPLACE);
    let commit_no_auto = unsafe { CStr::from_ptr(a5_no_auto.commit_str).to_str().unwrap() };
    assert_eq!(commit_no_auto, "ánh");
}

#[test]
fn test_backspace_and_retype_with_stale_surrounding() {
    let mut ctx = ClakContext::new(Method::Telex);
    // step 1: type 'dd' -> 'đ'
    ctx.process_key(b'd' as u32, "d", false, Some(""), 0, 0);
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("d"), 1, 1);
    assert_eq!(act2.action_type, ACTION_UINPUT_REPLACE);

    // step 2: backspace deletes 'đ'
    let act_bs = ctx.process_key(0xff08, "", false, Some("đ"), 1, 1);
    assert_eq!(act_bs.action_type, ACTION_FORWARD);

    // step 3: retype 'd' while surrounding is still stale 'đ'(1, 1)
    let act3 = ctx.process_key(b'd' as u32, "d", false, Some("đ"), 1, 1);
    assert_eq!(act3.action_type, ACTION_FORWARD);
    assert_eq!(ctx.raw_buffer, "d");
    assert_eq!(ctx.last_composed, "d");

    // step 4: type second 'd' -> should become 'đ'
    let act4 = ctx.process_key(b'd' as u32, "d", false, Some("d"), 1, 1);
    assert_eq!(act4.action_type, ACTION_UINPUT_REPLACE);
    let commit4 = unsafe { CStr::from_ptr(act4.commit_str).to_str().unwrap() };
    assert_eq!(commit4, "đ");
    assert_eq!(ctx.raw_buffer, "dd");
    assert_eq!(ctx.last_composed, "đ");
}

#[test]
fn test_user_scenario_dd_del_dddddd_del_dd() {
    let mut ctx = ClakContext::new(Method::Telex);
    // step 1: dd -> đ
    let _ = ctx.process_key(b'd' as u32, "d", false, Some(""), 0, 0);
    let _ = ctx.process_key(b'd' as u32, "d", false, Some("d"), 1, 1);
    assert_eq!(ctx.last_composed, "đ");
    assert_eq!(ctx.raw_buffer, "dd");

    // step 2: backspace đ
    let _ = ctx.process_key(0xff08, "", false, Some("đ"), 1, 1);
    assert_eq!(ctx.last_composed, "");
    assert_eq!(ctx.raw_buffer, "");

    // step 3: type dddddd
    for _ in "dddddd".chars() {
        let _ = ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "ddddd");
    assert_eq!(ctx.raw_buffer, "dddddd");

    // step 4: backspace all
    let count = ctx.last_composed.chars().count();
    for _ in 0..count {
        let _ = ctx.process_key(0xff08, "", false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "");
    assert_eq!(ctx.raw_buffer, "");

    // step 5: type dd -> đ cleanly
    let a_d1 = ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    assert_eq!(a_d1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "d");
    assert_eq!(ctx.raw_buffer, "d");

    let a_d2 = ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    assert_eq!(a_d2.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(ctx.last_composed, "đ");
    assert_eq!(ctx.raw_buffer, "dd");
}

#[test]
fn test_surrounding_vietnamese_word_progression() {
    let mut ctx = ClakContext::new(Method::Telex);
    let action = ctx.process_key(b'j' as u32, "j", false, Some("viêt"), 4, 4);
    let commit_text = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
    assert_eq!(action.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(action.delete_count, 2);
    assert_eq!(commit_text, "ệt");
}

fn simulate_typing(input: &str) -> String {
    let mut ctx = ClakContext::new(Method::Telex);
    type_into_document(&mut ctx, input)
}

fn simulate_typing_autocorrect(input: &str) -> String {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.autocorrect = true;
    type_into_document(&mut ctx, input)
}

fn type_into_document(ctx: &mut ClakContext, input: &str) -> String {
    let mut doc = String::new();
    for ch in input.chars() {
        let key_str = ch.to_string();
        let cur = doc.chars().count();
        let action = ctx.process_key(ch as u32, &key_str, false, Some(&doc), cur, cur);
        match action.action_type {
            ACTION_FORWARD => {
                doc.push(ch);
            }
            ACTION_COMMIT => {
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                doc.push_str(s);
            }
            ACTION_REPLACE
            | ACTION_REPLACE_SURROUNDING
            | ACTION_ADDRESS_BAR_FIX
            | ACTION_AUTOCORRECT => {
                let del = action.delete_count;
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                let mut doc_chars: Vec<char> = doc.chars().collect();
                for _ in 0..del {
                    doc_chars.pop();
                }
                doc = doc_chars.into_iter().collect();
                doc.push_str(s);
            }
            _ => {}
        }
    }
    doc
}

fn simulate_typing_fallback(input: &str) -> String {
    let mut ctx = ClakContext::new(Method::Telex);
    let mut doc = String::new();
    for ch in input.chars() {
        let key_str = ch.to_string();
        let action = ctx.process_key(ch as u32, &key_str, false, None, 0, 0);
        match action.action_type {
            ACTION_FORWARD => {
                doc.push(ch);
            }
            ACTION_COMMIT => {
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                doc.push_str(s);
            }
            ACTION_REPLACE
            | ACTION_REPLACE_SURROUNDING
            | ACTION_ADDRESS_BAR_FIX
            | ACTION_AUTOCORRECT => {
                let del = action.delete_count;
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                let mut doc_chars: Vec<char> = doc.chars().collect();
                for _ in 0..del {
                    doc_chars.pop();
                }
                doc = doc_chars.into_iter().collect();
                doc.push_str(s);
            }
            _ => {}
        }
    }
    doc
}

#[test]
fn test_full_vietnamese_typing() {
    assert_eq!(simulate_typing("dd"), "đ");
    assert_eq!(simulate_typing("tieengs"), "tiếng");
    assert_eq!(simulate_typing("vieetj"), "việt");
    assert_eq!(simulate_typing("chaof"), "chào");
    assert_eq!(simulate_typing("nguwowif"), "người");
    assert_eq!(simulate_typing("dduwowcj"), "được");
    assert_eq!(simulate_typing("khoong"), "không");
    assert_eq!(
        simulate_typing("chaof banj tooi laf nguwowif vieetj nam"),
        "chào bạn tôi là người việt nam"
    );
    assert_eq!(simulate_typing("test"), "tét");
    assert_eq!(simulate_typing("assssssssss"), "asssssssss");
}

#[test]
fn test_fallback_vietnamese_typing() {
    assert_eq!(simulate_typing_fallback("dd"), "đ");
    assert_eq!(simulate_typing_fallback("tieengs"), "tiếng");
    assert_eq!(simulate_typing_fallback("vieetj"), "việt");
    assert_eq!(simulate_typing_fallback("chaof"), "chào");
    assert_eq!(simulate_typing_fallback("nguwowif"), "người");
    assert_eq!(simulate_typing_fallback("dduwowcj"), "được");
    assert_eq!(simulate_typing_fallback("khoong"), "không");
    assert_eq!(simulate_typing_fallback("ddaay"), "đây");
    assert_eq!(simulate_typing_fallback("booj"), "bộ");
    assert_eq!(simulate_typing_fallback("mooj"), "mộ");
    assert_eq!(
        simulate_typing_fallback("chaof banj tooi laf nguwowif vieetj nam"),
        "chào bạn tôi là người việt nam"
    );
    assert_eq!(simulate_typing_fallback("test"), "tét");
    assert_eq!(simulate_typing_fallback("tesst"), "test");
    assert_eq!(simulate_typing_fallback("as"), "á");
    assert_eq!(simulate_typing_fallback("ass"), "as");
    assert_eq!(simulate_typing_fallback("asss"), "ass");
    assert_eq!(simulate_typing_fallback("assss"), "asss");
    assert_eq!(simulate_typing_fallback("assssssssss"), "asssssssss");
}

#[test]
fn test_contractions_and_boundary_punctuation() {
    // boundary characters like apostrophe, dot and underscore guard identifiers
    assert_eq!(simulate_typing("doesn't"), "doesn't");
    assert_eq!(simulate_typing("didn't"), "didn't");
    assert_eq!(simulate_typing("wasn't"), "wasn't");
    assert_eq!(simulate_typing("it's"), "it's");
    assert_eq!(simulate_typing("nginx.conf"), "nginx.conf");
    assert_eq!(simulate_typing("my_dir"), "my_dir");
    assert_eq!(simulate_typing("image.gif"), "image.gif");
    assert_eq!(simulate_typing("100w"), "100w");
    assert_eq!(simulate_typing("1casi"), "1cái");

    // slash between words allows Vietnamese typing (e.g. trắng/đen), while /path and :// stay guarded
    assert_eq!(simulate_typing("trawngs/dden"), "trắng/đen");
    assert_eq!(simulate_typing("nam/nuwx"), "nam/nữ");
    assert_eq!(
        simulate_typing("https://githuw/test"),
        "https://githuw/test"
    );
    assert_eq!(simulate_typing("/usrs"), "/usrs");
}

#[test]
fn test_chuns_progression() {
    let mut ctx = ClakContext::new(Method::Telex);
    let keys = ["c", "h", "u", "n", "s"];
    for k in keys {
        ctx.process_key(k.chars().next().unwrap() as u32, k, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "chún");
    ctx.process_key('g' as u32, "g", false, None, 0, 0);
    assert_eq!(ctx.last_composed, "chúng");
}

#[test]
fn test_twitter_placeholder_typing_is() {
    let mut ctx = ClakContext::new(Method::Telex);
    // Twitter/Facebook modal opens with placeholder or button text in surrounding
    let act1 = ctx.process_key(b'i' as u32, "i", false, Some("Có gì đang xảy ra?\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "i");

    let act2 = ctx.process_key(b's' as u32, "s", false, Some("i"), 1, 1);
    assert_eq!(act2.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(act2.delete_count, 1);
    let commit2 = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit2, "í");

    // type second s to toggle to english 'is'
    let act3 = ctx.process_key(b's' as u32, "s", false, Some("í"), 1, 1);
    assert_eq!(act3.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(act3.delete_count, 1);
    let commit3 = unsafe { CStr::from_ptr(act3.commit_str).to_str().unwrap() };
    assert_eq!(commit3, "is");
}

#[test]
fn test_multiline_editor_no_false_autocomplete() {
    let mut ctx = ClakContext::new(Method::Telex);
    // multiline editor with selection (cursor != anchor) should NOT trigger address bar autocomplete
    let act = ctx.process_key(b'i' as u32, "i", false, Some("Line 1\nLine 2"), 0, 6);
    assert_eq!(act.action_type, ACTION_FORWARD);
}

#[test]
fn test_twitter_draftjs_trailing_newline_is() {
    let mut ctx = ClakContext::new(Method::Telex);
    // simulate Twitter Draft.js composer where empty box has '\n' and typed word has trailing '\n'
    let act1 = ctx.process_key(b'i' as u32, "i", false, Some("\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "i");

    // key 's' arrives with surrounding "i\n" and cursor=1
    let act2 = ctx.process_key(b's' as u32, "s", false, Some("i\n"), 1, 1);
    assert_eq!(act2.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(act2.delete_count, 1);
    let commit2 = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit2, "í");
}

#[test]
fn test_twitter_draftjs_reseed_uaj_to_ua_with_dot() {
    let mut ctx = ClakContext::new(Method::Telex);
    // even if reset happened between u and a:
    ctx.reset();
    // user presses 'a' with surrounding "u\n"
    let act1 = ctx.process_key(b'a' as u32, "a", false, Some("u\n"), 1, 1);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "ua");

    // user presses 'j' with surrounding "ua\n"
    let act2 = ctx.process_key(b'j' as u32, "j", false, Some("ua\n"), 2, 2);
    assert_eq!(act2.action_type, ACTION_UINPUT_REPLACE);
    assert_eq!(act2.delete_count, 2);
    let commit2 = unsafe { CStr::from_ptr(act2.commit_str).to_str().unwrap() };
    assert_eq!(commit2, "ụa");
}

#[test]
fn test_typing_over_selected_word_in_sentence() {
    let mut ctx = ClakContext::new(Method::Telex);
    let text = "Fcitx5 and Wayland";
    // user selects "and" (indices 7..10) and types "và" (v, a, f)
    let a1 = ctx.process_key(b'v' as u32, "v", false, Some(text), 7, 10);
    assert_eq!(a1.action_type, ACTION_FORWARD);

    // editor replaced "and" with "v", cursor at 8, anchor at 8
    let a2 = ctx.process_key(b'a' as u32, "a", false, Some("Fcitx5 v Wayland"), 8, 8);
    assert_eq!(a2.action_type, ACTION_FORWARD);

    // typing 'f' to transform "va" -> "và"
    let a3 = ctx.process_key(b'f' as u32, "f", false, Some("Fcitx5 va Wayland"), 9, 9);
    assert_eq!(a3.action_type, ACTION_REPLACE);
    assert_eq!(a3.delete_count, 1);
    let commit3 = unsafe { CStr::from_ptr(a3.commit_str).to_str().unwrap() };
    assert_eq!(commit3, "à");
}

#[test]
fn test_bracket_shortcuts() {
    let mut ctx = ClakContext::new(Method::Telex);
    let a1 = ctx.process_key(b'[' as u32, "[", false, None, 0, 0);
    assert_eq!(a1.action_type, ACTION_REPLACE);
    let commit1 = unsafe { CStr::from_ptr(a1.commit_str).to_str().unwrap() };
    assert_eq!(commit1, "ơ");

    let a2 = ctx.process_key(b'[' as u32, "[", false, None, 0, 0);
    assert_eq!(a2.action_type, ACTION_REPLACE);
    assert_eq!(a2.delete_count, 1);
    let commit2 = unsafe { CStr::from_ptr(a2.commit_str).to_str().unwrap() };
    assert_eq!(commit2, "[");
}

#[test]
fn test_macro_expansion() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("vn".to_string(), "Việt Nam".to_string());
    ctx.process_key(b'v' as u32, "v", false, None, 0, 0);
    ctx.process_key(b'n' as u32, "n", false, None, 1, 1);
    let act = ctx.process_key(0x20, " ", false, None, 2, 2);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "Việt Nam ");
}

#[test]
fn test_macro_case_uppercase() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("vn".to_string(), "Việt Nam".to_string());
    ctx.process_key(b'V' as u32, "V", false, None, 0, 0);
    ctx.process_key(b'N' as u32, "N", false, None, 1, 1);
    let act = ctx.process_key(0x20, " ", false, None, 2, 2);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "VIỆT NAM ");
}

#[test]
fn test_macro_case_capitalized() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("ko".to_string(), "không".to_string());
    ctx.process_key(b'K' as u32, "K", false, None, 0, 0);
    ctx.process_key(b'o' as u32, "o", false, None, 1, 1);
    let act = ctx.process_key(0x20, " ", false, None, 2, 2);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "Không ");
}

#[test]
fn test_macro_case_title_case_multiword() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros
        .insert("hcm".to_string(), "hồ chí minh".to_string());
    ctx.process_key(b'H' as u32, "H", false, None, 0, 0);
    ctx.process_key(b'c' as u32, "c", false, None, 1, 1);
    ctx.process_key(b'm' as u32, "m", false, None, 2, 2);
    let act = ctx.process_key(0x20, " ", false, None, 3, 3);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 3);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "Hồ Chí Minh ");
}
#[test]
fn test_macro_undo_on_backspace() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("k".to_string(), "không".to_string());
    ctx.process_key(b'k' as u32, "k", false, None, 0, 0);
    let act = ctx.process_key(0x20, " ", false, None, 1, 1);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "không ");

    // immediate backspace undoes macro expansion and restores raw trigger with space
    let act_bs = ctx.process_key(0xff08, "", false, None, 6, 6);
    assert_eq!(act_bs.action_type, ACTION_REPLACE);
    assert_eq!(act_bs.delete_count, 6);
    let commit_bs = unsafe { CStr::from_ptr(act_bs.commit_str).to_str().unwrap() };
    assert_eq!(commit_bs, "k ");

    // subsequent backspace does not undo macro again
    let act_bs2 = ctx.process_key(0xff08, "", false, None, 2, 2);
    assert_eq!(act_bs2.action_type, ACTION_FORWARD);
}

#[test]
fn test_macro_undo_cleared_on_subsequent_key() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("k".to_string(), "không".to_string());
    ctx.process_key(b'k' as u32, "k", false, None, 0, 0);
    ctx.process_key(0x20, " ", false, None, 1, 1);

    // type another letter
    ctx.process_key(b'a' as u32, "a", false, None, 6, 6);

    // backspace now deletes 'a', does not undo macro
    let act = ctx.process_key(0xff08, "", false, None, 7, 7);
    assert_eq!(act.action_type, ACTION_FORWARD);
}

#[test]
fn test_autocorrect_undo_on_backspace() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.autocorrect = true;
    for ch in "nheiuef".chars() {
        ctx.process_key(ch as u32, &ch.to_string(), false, None, 0, 0);
    }
    let act = ctx.process_key(0x20, " ", false, None, 7, 7);
    assert_eq!(act.action_type, ACTION_AUTOCORRECT);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "nhiều ");

    // immediate backspace undoes autocorrect and restores orig text
    let act_bs = ctx.process_key(0xff08, "", false, None, 7, 7);
    assert_eq!(act_bs.action_type, ACTION_REPLACE);
    assert_eq!(act_bs.delete_count, 6);
    let commit_bs = unsafe { CStr::from_ptr(act_bs.commit_str).to_str().unwrap() };
    assert_eq!(commit_bs, "nheiuef ");

    // subsequent backspace does normal uncommit or editing
    let act_bs2 = ctx.process_key(0xff08, "", false, None, 8, 8);
    assert_eq!(act_bs2.action_type, ACTION_FORWARD);
}

#[test]
fn test_zero_width_filtering_surrounding() {
    use clak_engine::ime::surrounding::{extract_word_immediate, extract_word_trimmed};
    assert_eq!(extract_word_immediate("\u{200b}dong"), "dong");
    assert_eq!(extract_word_trimmed("\u{200b}dong "), "dong");
    assert_eq!(extract_word_immediate("\u{200b}"), "");
    assert_eq!(extract_word_immediate("\u{feff}tieng"), "tieng");
}

#[test]
fn test_macro_enter_trigger() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("vn".to_string(), "Việt Nam".to_string());
    ctx.process_key(b'v' as u32, "v", false, None, 0, 0);
    ctx.process_key(b'n' as u32, "n", false, None, 1, 1);
    let act = ctx.process_key(0xff0d, "\n", false, None, 2, 2);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "Việt Nam\n");
}

#[test]
fn test_enter_key_does_not_autocorrect_foreign_clusters() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.process_key(b't' as u32, "t", false, None, 0, 0);
    ctx.process_key(b'h' as u32, "h", false, None, 1, 1);
    ctx.process_key(b'r' as u32, "r", false, None, 2, 2);
    ctx.process_key(b'e' as u32, "e", false, None, 3, 3);
    let act = ctx.process_key(0xff0d, "\n", false, None, 4, 4);
    assert_eq!(act.action_type, ACTION_FORWARD);
}

#[test]
fn test_macro_raw_buffer_trigger() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.macros.insert("ddc".to_string(), "được".to_string());
    ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    ctx.process_key(b'd' as u32, "d", false, None, 1, 1);
    ctx.process_key(b'c' as u32, "c", false, None, 2, 2);
    let act = ctx.process_key(0x20, " ", false, None, 2, 2);
    assert_eq!(act.action_type, ACTION_REPLACE);
    assert_eq!(act.delete_count, 2);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "được ");
}

#[test]
fn test_delete_all_and_retype() {
    let mut ctx = ClakContext::new(Method::Telex);
    // step 1: type "in" -> forwards 'i', forwards 'n'
    ctx.process_key(b'i' as u32, "i", false, Some("\n"), 0, 0);
    ctx.process_key(b'n' as u32, "n", false, Some("i\n"), 1, 1);
    // step 2: type 's' -> replaces to "ín"
    let act_s = ctx.process_key(b's' as u32, "s", false, Some("in\n"), 2, 2);
    assert_eq!(act_s.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "ín");

    // step 3: user deletes everything in the editor!
    // editor text is now "\n", cursor at 0
    // user types 'i' again
    let act_i = ctx.process_key(b'i' as u32, "i", false, Some("\n"), 0, 0);
    assert_eq!(act_i.action_type, ACTION_FORWARD);
    assert_eq!(ctx.raw_buffer, "i");
    assert_eq!(ctx.last_composed, "i");

    // user types 'n'
    let act_n = ctx.process_key(b'n' as u32, "n", false, Some("i\n"), 1, 1);
    assert_eq!(act_n.action_type, ACTION_FORWARD);
    assert_eq!(ctx.raw_buffer, "in");
    assert_eq!(ctx.last_composed, "in");

    // user types 's'
    let act_s2 = ctx.process_key(b's' as u32, "s", false, Some("in\n"), 2, 2);
    assert_eq!(act_s2.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "ín");
}

#[test]
fn test_is_composing_state() {
    let mut ctx = ClakContext::new(Method::Telex);
    assert!(!unsafe { clak_is_composing(&ctx as *const ClakContext) });

    ctx.process_key(b't' as u32, "t", false, None, 0, 0);
    assert!(unsafe { clak_is_composing(&ctx as *const ClakContext) });

    ctx.reset();
    assert!(!unsafe { clak_is_composing(&ctx as *const ClakContext) });
}

#[test]
fn test_rapid_typing_lagging_surrounding_dduowcj() {
    let mut ctx = ClakContext::new(Method::Telex);
    // key 1: 'd' -> forwards 'd'
    let act1 = ctx.process_key(b'd' as u32, "d", false, Some(""), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "d");

    // key 2: 'd' -> replaces to 'đ'
    let act2 = ctx.process_key(b'd' as u32, "d", false, Some("d"), 1, 1);
    assert_eq!(act2.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "đ");

    // key 3: 'u' arrives before app processed replace, app still reports "d" at cursor 1
    let act3 = ctx.process_key(b'u' as u32, "u", false, Some("d"), 1, 1);
    assert_eq!(act3.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "đu");

    // key 4: 'o' -> app caught up to "đu" at cursor 2
    let act4 = ctx.process_key(b'o' as u32, "o", false, Some("đu"), 2, 2);
    assert_eq!(act4.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "đuo");

    // key 5: 'w' -> replaces to "đươ"
    let act5 = ctx.process_key(b'w' as u32, "w", false, Some("đuo"), 3, 3);
    assert_eq!(act5.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "đươ");

    // key 6: 'c' arrives before app processed replace, app still reports "đuo" at cursor 3
    let act6 = ctx.process_key(b'c' as u32, "c", false, Some("đuo"), 3, 3);
    assert_eq!(act6.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "đươc");

    // key 7: 'j' -> replaces to "được"
    let act7 = ctx.process_key(b'j' as u32, "j", false, Some("đươc"), 4, 4);
    assert_eq!(act7.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "được");
}

#[test]
fn test_rapid_typing_lagging_surrounding_viet_tone_marks() {
    let mut ctx = ClakContext::new(Method::Telex);
    // Type "việt" (v-i-e-e-t-j) rapidly in a multiline document
    // Surrounding text lags behind at "v" or "vi"
    ctx.process_key(b'v' as u32, "v", false, Some("xin chao "), 9, 9);
    ctx.process_key(b'i' as u32, "i", false, Some("xin chao v"), 10, 10);
    // 1st 'e' -> "vie"
    let act_e1 = ctx.process_key(b'e' as u32, "e", false, Some("xin chao vi"), 11, 11);
    assert_eq!(act_e1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "vie");

    // 2nd 'e' -> replaces to "viê"
    let act_e2 = ctx.process_key(b'e' as u32, "e", false, Some("xin chao vie"), 12, 12);
    assert_eq!(act_e2.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "viê");

    // Client still reports "xin chao vi" at cursor 11 due to Wayland roundtrip latency
    // User immediately types 't' -> "viêt"
    let act_t = ctx.process_key(b't' as u32, "t", false, Some("xin chao vi"), 11, 11);
    assert_eq!(act_t.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "viêt");

    // Client STILL reports "xin chao vi" at cursor 11
    // User types tone 'j' -> "việt"
    // IME MUST NOT RESET or eat letters!
    let act_j = ctx.process_key(b'j' as u32, "j", false, Some("xin chao vi"), 11, 11);
    assert_eq!(act_j.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "việt");
}

#[test]
fn test_twitter_draftjs_uppercase_dd_to_capital_d_stroke() {
    let mut ctx = ClakContext::new(Method::Telex);
    // Key 1: 'D' forwarded, editor gets "D\n"
    let act1 = ctx.process_key(b'D' as u32, "D", false, Some("\n"), 0, 0);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    assert_eq!(ctx.last_composed, "D");

    // Twitter / DraftJS remounts DOM, causing reset of IME context
    ctx.reset();
    assert!(ctx.last_composed.is_empty());

    // Key 2: 'D' pressed. Surrounding text reports "D\n" cursor 1.
    // Engine must seed "D", accept uppercase 'D' as telex modifier, and replace to "Đ"!
    let act2 = ctx.process_key(b'D' as u32, "D", false, Some("D\n"), 1, 1);
    assert_eq!(act2.action_type, ACTION_REPLACE);
    assert_eq!(ctx.last_composed, "Đ");
}

#[test]
fn test_delayed_circumflex_and_auto_restore() {
    // detej produces dệt
    assert_eq!(simulate_typing("detej"), "dệt");
    assert_eq!(simulate_typing_fallback("detej"), "dệt");

    // detec auto-restores to detec, detect produces detect
    assert_eq!(simulate_typing("detect"), "detect");
    assert_eq!(simulate_typing_fallback("detect"), "detect");

    // detee cleanly unmerges to dete without triple e
    assert_eq!(simulate_typing("detee"), "dete");
    assert_eq!(simulate_typing_fallback("detee"), "dete");

    // space after incomplete stop coda restores to dete
    assert_eq!(simulate_typing("dete "), "dete ");
    assert_eq!(simulate_typing_fallback("dete "), "dete ");

    // enter after incomplete stop coda restores to dete\n
    assert_eq!(simulate_typing("dete\n"), "dete\n");
    assert_eq!(simulate_typing_fallback("dete\n"), "dete\n");

    // completed stop codas keep their vietnamese form on space
    assert_eq!(simulate_typing("detej "), "dệt ");
    assert_eq!(simulate_typing_fallback("detej "), "dệt ");

    assert_eq!(simulate_typing("detes "), "dết ");
    assert_eq!(simulate_typing_fallback("detes "), "dết ");

    // non-stop codas keep valid vietnamese words on space
    assert_eq!(simulate_typing("tooi "), "tôi ");
    assert_eq!(simulate_typing_fallback("tooi "), "tôi ");

    assert_eq!(simulate_typing("ddi "), "đi ");
    assert_eq!(simulate_typing_fallback("ddi "), "đi ");

    assert_eq!(simulate_typing("chata "), "chata ");
    assert_eq!(simulate_typing_fallback("chata "), "chata ");

    assert_eq!(simulate_typing("chatas "), "chất ");
    assert_eq!(simulate_typing_fallback("chatas "), "chất ");
}

#[test]
fn test_smart_autocorrect_in_ime() {
    // default: autocorrect is false (opt-in), so typing scrambled words without enabling autocorrect does nothing
    assert_eq!(simulate_typing("nheiuef "), "nheiuef ");

    // when enabled: autocorrect triggers on word-break (space)
    assert_eq!(simulate_typing_autocorrect("nheiuef "), "nhiều ");
    assert_eq!(simulate_typing_autocorrect("thoogn "), "thông ");
    assert_eq!(simulate_typing_autocorrect("beeits "), "biết ");
    assert_eq!(simulate_typing_autocorrect("bnja "), "bạn ");
    assert_eq!(simulate_typing_autocorrect("khnog "), "không ");
    assert_eq!(simulate_typing_autocorrect("kieur "), "kiểu ");
    assert_eq!(simulate_typing_autocorrect("dudowjc "), "được ");

    // english words must never be autocorrected
    assert_eq!(simulate_typing_autocorrect("chief "), "chief ");
    assert_eq!(simulate_typing_autocorrect("brief "), "brief ");
    assert_eq!(simulate_typing_autocorrect("server "), "server ");
    assert_eq!(simulate_typing_autocorrect("tests "), "tests ");
}

#[test]
fn test_smart_autocorrect_action_and_no_backspace_hijack() {
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.autocorrect = true;
    for ch in "nheiuef".chars() {
        ctx.process_key(ch as u32, &ch.to_string(), false, None, 0, 0);
    }
    // on space, autocorrect fires with ACTION_AUTOCORRECT
    let act_sp = ctx.process_key(b' ' as u32, " ", false, None, 0, 0);
    assert_eq!(act_sp.action_type, ACTION_AUTOCORRECT);
    assert_eq!(act_sp.delete_count, 7);
    let commit = unsafe { CStr::from_ptr(act_sp.commit_str).to_str().unwrap() };
    let del = unsafe { CStr::from_ptr(act_sp.delete_str).to_str().unwrap() };
    assert_eq!(commit, "nhiều ");
    assert_eq!(del, "nheiuef ");

    // backspace immediately after autocorrect reverts to original scrambled word
    let act_bs = ctx.process_key(0xff08, "", false, None, 7, 7);
    assert_eq!(act_bs.action_type, ACTION_REPLACE);
    assert_eq!(act_bs.delete_count, 6);
    let commit_undo = unsafe { CStr::from_ptr(act_bs.commit_str).to_str().unwrap() };
    assert_eq!(commit_undo, "nheiuef ");
}

#[test]
fn test_typing_dudowjc_with_default_config() {
    let mut ctx = ClakContext::new(Method::Telex);
    let cfg = clak_engine::config::ClakConfig::load();
    ctx.apply_config(&cfg);
    let mut doc = String::new();
    for ch in "dudowjc ".chars() {
        let key_str = ch.to_string();
        let cur = doc.chars().count();
        let action = ctx.process_key(ch as u32, &key_str, false, Some(&doc), cur, cur);
        match action.action_type {
            ACTION_FORWARD => doc.push(ch),
            ACTION_COMMIT => {
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                doc.push_str(s);
            }
            ACTION_REPLACE
            | ACTION_REPLACE_SURROUNDING
            | ACTION_ADDRESS_BAR_FIX
            | ACTION_AUTOCORRECT => {
                let del = action.delete_count;
                let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                let mut doc_chars: Vec<char> = doc.chars().collect();
                for _ in 0..del {
                    doc_chars.pop();
                }
                doc = doc_chars.into_iter().collect();
                doc.push_str(s);
            }
            _ => {}
        }
    }
    assert_eq!(doc, "được ");
}

#[test]
fn test_typing_desktop() {
    let mut cfg = clak_engine::config::ClakConfig::default();
    cfg.spelling.auto_restore = true;

    let simulate = |input: &str| -> String {
        let mut local_ctx = ClakContext::new(Method::Telex);
        local_ctx.apply_config(&cfg);
        let mut doc = String::new();
        for ch in input.chars() {
            let key_str = ch.to_string();
            let cur = doc.chars().count();
            let action = local_ctx.process_key(ch as u32, &key_str, false, Some(&doc), cur, cur);
            match action.action_type {
                ACTION_FORWARD => doc.push(ch),
                ACTION_COMMIT => {
                    let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                    doc.push_str(s);
                }
                ACTION_REPLACE
                | ACTION_REPLACE_SURROUNDING
                | ACTION_ADDRESS_BAR_FIX
                | ACTION_AUTOCORRECT => {
                    let del = action.delete_count;
                    let s = unsafe { CStr::from_ptr(action.commit_str).to_str().unwrap() };
                    let mut doc_chars: Vec<char> = doc.chars().collect();
                    for _ in 0..del {
                        doc_chars.pop();
                    }
                    doc = doc_chars.into_iter().collect();
                    doc.push_str(s);
                }
                _ => {}
            }
        }
        doc
    };

    // test typing desktop both directly and with double s tone cancellation
    assert_eq!(simulate("desktop "), "desktop ");
    assert_eq!(simulate("dessktop "), "desktop ");
    assert_eq!(simulate("rose "), "rose ");
    assert_eq!(simulate("roses "), "roses ");
    assert_eq!(simulate("nose "), "nose ");
    assert_eq!(simulate("dose "), "dose ");
    assert_eq!(simulate("desktop"), "desktop");
    assert_eq!(simulate("dessktop"), "desktop");

    // test other english words ending with stop codas
    assert_eq!(simulate("test "), "tét ");
    assert_eq!(simulate("tesst "), "test ");
    assert_eq!(simulate("laptop "), "laptop ");
    assert_eq!(simulate("react "), "react ");
}

#[test]
fn test_surrounding_text_multibyte_and_clamped_boundary_slicing() {
    let mut ctx = ClakContext::new(Method::Telex);

    // multibyte text with 'đ', 'ế', 'ệ'
    let text = "đường đến tiếng Việt";
    let char_len = text.chars().count();

    // 1. cursor = 0
    let a1 = ctx.process_key(b'a' as u32, "a", false, Some(text), 0, 0);
    assert_eq!(a1.action_type, ACTION_FORWARD);

    // 2. cursor = char_len (at end of text, typing non-modifier key)
    let mut ctx2 = ClakContext::new(Method::Telex);
    let a2 = ctx2.process_key(b'q' as u32, "q", false, Some(text), char_len, char_len);
    assert_eq!(a2.action_type, ACTION_FORWARD);

    // 3. cursor > char_len (out of bounds, e.g. 9999, non-modifier key)
    let mut ctx3 = ClakContext::new(Method::Telex);
    let a3 = ctx3.process_key(b'q' as u32, "q", false, Some(text), 9999, 9999);
    assert_eq!(a3.action_type, ACTION_FORWARD);

    // 4. selection across multibyte chars
    let mut ctx4 = ClakContext::new(Method::Telex);
    let a4 = ctx4.process_key(b'x' as u32, "x", false, Some(text), 0, 5);
    assert_eq!(a4.action_type, ACTION_FORWARD);

    // 5. word seeding right after multibyte word "đến "
    let mut ctx5 = ClakContext::new(Method::Telex);
    let den_text = "đến ";
    let den_len = den_text.chars().count();
    let a5 = ctx5.process_key(b's' as u32, "s", false, Some(den_text), den_len, den_len);
    assert_eq!(a5.action_type, ACTION_FORWARD);
}

#[test]
fn test_decompose_to_vni_roundtrip() {
    use clak_engine::{decompose_to_vni, ClakCore};
    for method in [Method::Vni, Method::TeipVni] {
        let core = ClakCore::new(method);
        for w in [
            "tiến",
            "người",
            "được",
            "đường",
            "Đặc",
            "hỏi",
            "quả",
            "ươ",
            "thuở",
            "huơ",
            "quơ",
            "THUỞ",
            "HUƠ",
        ] {
            assert_eq!(core.transform(&decompose_to_vni(w)), w, "word {w}");
        }
    }

    // editing a seeded uơ word keeps plain u intact across both VNI methods
    for method in [Method::Vni, Method::TeipVni] {
        let mut ctx = ClakContext::new(method);
        let act = ctx.process_key(b'0' as u32, "0", false, Some("thuở"), 4, 4);
        assert_eq!(act.action_type, ACTION_REPLACE);
        let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
        assert_eq!(commit, "ơ");
        assert_eq!(act.delete_count, 1);
    }
}

#[test]
fn test_vni_backspace_reseeds_with_vni_keys() {
    let mut ctx = ClakContext::new(Method::Vni);
    let act = ctx.process_key(0xff08, "", false, Some("tiếng"), 5, 5);
    assert_eq!(act.action_type, ACTION_FORWARD);
    // "tiến" left, user retypes tone 5 -> "tiện"
    let act = ctx.process_key(b'5' as u32, "5", false, Some("tiến"), 4, 4);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "ện");
    assert_eq!(act.delete_count, 2);
}

#[test]
fn test_vni_click_seed_at_word_end() {
    let mut ctx = ClakContext::new(Method::Vni);
    let act = ctx.process_key(b'2' as u32, "2", false, Some("xin chao"), 8, 8);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "ào");
}

#[test]
fn test_seed_mid_word_uses_left_part_only() {
    let mut ctx = ClakContext::new(Method::Telex);
    // "tiến" with cursor after "tiế", user types j -> "tiệ" left of "n"
    let act = ctx.process_key(b'j' as u32, "j", false, Some("tiến"), 3, 3);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "ệ");
    assert_eq!(act.delete_count, 1);
}

#[test]
fn test_vni_and_telex_uppercase_and_tone_remove_seed() {
    use clak_engine::{decompose_to_vni, ClakCore};
    let core = ClakCore::new(Method::Vni);
    for w in ["ĐƯỢC", "TIẾNG", "QUỐC", "HỎI"] {
        assert_eq!(core.transform(&decompose_to_vni(w)), w, "word {w}");
    }

    let mut vni_ctx = ClakContext::new(Method::Vni);
    let act = vni_ctx.process_key(b'0' as u32, "0", false, Some("toán"), 4, 4);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "an");

    let mut telex_ctx = ClakContext::new(Method::Telex);
    let act = telex_ctx.process_key(b'z' as u32, "z", false, Some("tiếng"), 5, 5);
    assert_eq!(act.action_type, ACTION_REPLACE);
    let commit = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
    assert_eq!(commit, "êng");

    // do not reseed into an identifier separator on the right
    let mut ident_ctx = ClakContext::new(Method::Telex);
    let act = ident_ctx.process_key(b's' as u32, "s", false, Some("tien_bien"), 4, 4);
    assert_eq!(act.action_type, ACTION_FORWARD);
}

#[test]
fn test_typing_informal_abbreviations_and_loanwords() {
    let mut cfg = clak_engine::config::ClakConfig::default();
    cfg.spelling.enabled = true;
    cfg.spelling.auto_restore = true;

    let mut ctx = ClakContext::new(Method::Telex);
    ctx.apply_config(&cfg);

    for ch in "kos".chars() {
        let s = ch.to_string();
        ctx.process_key(ch as u32, &s, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "kó");

    ctx.reset();
    for ch in "kcos".chars() {
        let s = ch.to_string();
        ctx.process_key(ch as u32, &s, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "kcó");

    ctx.reset();
    for ch in "ddcuj".chars() {
        let s = ch.to_string();
        ctx.process_key(ch as u32, &s, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "đcụ");

    ctx.reset();
    for ch in "croong".chars() {
        let s = ch.to_string();
        ctx.process_key(ch as u32, &s, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "crông");

    ctx.reset();
    for ch in "draf".chars() {
        let s = ch.to_string();
        ctx.process_key(ch as u32, &s, false, None, 0, 0);
    }
    assert_eq!(ctx.last_composed, "draf");
}

#[test]
fn test_backspace_after_double_tone_un_tone_does_not_swallow_key() {
    let mut cfg = clak_engine::config::ClakConfig::default();
    cfg.spelling.enabled = true;
    cfg.spelling.auto_restore = true;

    let mut ctx = ClakContext::new(Method::Telex);
    ctx.apply_config(&cfg);
    let mut doc = String::new();

    let apply = |doc: &mut String, ch_opt: Option<char>, act: clak_engine::ImeAction| {
        if act.action_type == ACTION_FORWARD {
            if let Some(ch) = ch_opt {
                doc.push(ch);
            } else {
                doc.pop();
            }
        } else if act.action_type == ACTION_REPLACE {
            for _ in 0..act.delete_count {
                doc.pop();
            }
            let s = unsafe { CStr::from_ptr(act.commit_str).to_str().unwrap() };
            doc.push_str(s);
        }
    };

    for ch in "Messi".chars() {
        let act = ctx.process_key(ch as u32, &ch.to_string(), false, None, 0, 0);
        apply(&mut doc, Some(ch), act);
    }
    assert_eq!(doc, "Mesi");

    // backspace 'i', then retype 's' and 'i' -> must produce "Messi" without swallowing 's'
    let bs_act = ctx.process_key(0xff08, "", false, None, 0, 0);
    apply(&mut doc, None, bs_act);
    assert_eq!(doc, "Mes");

    let s_act = ctx.process_key(b's' as u32, "s", false, None, 0, 0);
    apply(&mut doc, Some('s'), s_act);
    assert_eq!(doc, "Mess");

    let i_act = ctx.process_key(b'i' as u32, "i", false, None, 0, 0);
    apply(&mut doc, Some('i'), i_act);
    assert_eq!(doc, "Messi");

    // surrounding-seeded "Mes" followed by 's', 'i' must also produce "Messi"
    let mut ctx_seed = ClakContext::new(Method::Telex);
    ctx_seed.apply_config(&cfg);
    let act1 = ctx_seed.process_key(b's' as u32, "s", false, Some("Mes"), 3, 3);
    assert_eq!(act1.action_type, ACTION_FORWARD);
    let act2 = ctx_seed.process_key(b'i' as u32, "i", false, Some("Mess"), 4, 4);
    assert_eq!(act2.action_type, ACTION_FORWARD);
    assert_eq!(ctx_seed.last_composed, "Messi");
}

#[test]
fn test_dynamic_colon_macro_tab_and_undo() {
    let mut ctx = ClakContext::new(Method::Telex);
    // type `:tinh 125*38:` without surrounding text, then Tab
    for ch in ":tinh 125*38:".chars() {
        let mut buf = [0u8; 4];
        let s = ch.encode_utf8(&mut buf);
        ctx.process_key(ch as u32, s, false, None, 0, 0);
    }
    let tab_act = ctx.process_key(0xff09, "\t", false, None, 0, 0);
    assert_eq!(tab_act.action_type, ACTION_REPLACE);
    assert_eq!(tab_act.delete_count, ":tinh 125*38:".chars().count());
    let commit = unsafe {
        std::ffi::CStr::from_ptr(tab_act.commit_str)
            .to_str()
            .unwrap()
    };
    assert_eq!(commit, "4750");

    // immediate BackSpace must undo back to `:tinh 125*38:`
    let undo_act = ctx.process_key(0xff08, "", false, None, 0, 0);
    assert_eq!(undo_act.action_type, ACTION_REPLACE);
    assert_eq!(undo_act.delete_count, "4750".len());
    let undo_commit = unsafe {
        std::ffi::CStr::from_ptr(undo_act.commit_str)
            .to_str()
            .unwrap()
    };
    assert_eq!(undo_commit, ":tinh 125*38:");

    // C++/Rust scope resolution `std::cout:` + Tab must NOT trigger dynamic macro
    let mut ctx_code = ClakContext::new(Method::Telex);
    let code_act = ctx_code.process_key(0xff09, "\t", false, Some("std::cout:"), 10, 10);
    assert_eq!(code_act.action_type, ACTION_FORWARD);
}

#[test]
fn test_tab_only_regular_macro() {
    let mut cfg = clak_engine::config::ClakConfig::default();
    cfg.macros.items.push(clak_engine::config::MacroItem {
        trigger: "dt".to_string(),
        replace: "điện thoại".to_string(),
        tab_only: true,
    });
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.apply_config(&cfg);

    // Space must NOT expand a tab_only macro
    ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    ctx.process_key(b't' as u32, "t", false, None, 0, 0);
    let sp = ctx.process_key(b' ' as u32, " ", false, None, 0, 0);
    assert_eq!(sp.action_type, ACTION_FORWARD);

    // Tab MUST expand a tab_only macro without trailing tab
    ctx.process_key(b'd' as u32, "d", false, None, 0, 0);
    ctx.process_key(b't' as u32, "t", false, None, 0, 0);
    let tab = ctx.process_key(0xff09, "\t", false, None, 0, 0);
    assert_eq!(tab.action_type, ACTION_REPLACE);
    assert_eq!(tab.delete_count, 2);
    let commit = unsafe { std::ffi::CStr::from_ptr(tab.commit_str).to_str().unwrap() };
    assert_eq!(commit, "điện thoại");
}

#[test]
fn free_marking_preserves_english_and_respects_word_breaks() {
    for method in ["telex", "teip_vni"] {
        for restore in [true, false] {
            let mut cfg = ClakConfig::default();
            cfg.general.method = method.into();
            cfg.spelling.auto_restore_english = restore;
            for enabled in [true, false] {
                cfg.spelling.free_marking = enabled;
                let mut ctx = ClakContext::new(Method::Telex);
                ctx.apply_config(&cfg);
                let input = "anar nhana aanr ";
                let expected = if enabled {
                    "ẩn nhân ẩn "
                } else {
                    "anar nhana ẩn "
                };
                assert_eq!(type_into_document(&mut ctx, input), expected);
                for word in [
                    "analysis",
                    "anarchy",
                    "anarchist",
                    "onoff",
                    "speedtest",
                    "anatomy",
                    "amazon",
                    "Amazon",
                    "amazing",
                    "amateur",
                    "enemy",
                    "deepseek",
                    "messenger",
                    "energy",
                    "emergency",
                ] {
                    let text = format!("{word} ");
                    assert_eq!(type_into_document(&mut ctx, &text), text, "{method}");
                }
                for (prefix, vietnamese) in [
                    ("amaz", "amaz"),
                    ("anal", "anal"),
                    ("emer", "ểm"),
                    ("ener", "ển"),
                    ("enger", "ểng"),
                ] {
                    let expected = if enabled && (!restore || prefix == "enger") {
                        vietnamese
                    } else {
                        prefix
                    };
                    ctx.reset();
                    assert_eq!(type_into_document(&mut ctx, prefix), expected, "{method}");
                }
            }
        }
    }
}

#[test]
fn vni_and_viqr_use_configured_shape_placement() {
    let mut cfg = ClakConfig::default();
    let mut ctx = ClakContext::new(Method::Vni);
    for enabled in [true, false] {
        cfg.spelling.free_marking = enabled;
        cfg.general.method = "vni".into();
        ctx.apply_config(&cfg);
        let input = "9 1999 version9 d9 dan9 ban8 an63 a6n3 ";
        let expected = if enabled {
            "9 1999 version9 đ đan băn ẩn ẩn "
        } else {
            "9 1999 version9 đ dan9 ban8 an63 ẩn "
        };
        assert_eq!(type_into_document(&mut ctx, input), expected);

        cfg.general.method = "viqr".into();
        ctx.apply_config(&cfg);
        assert_eq!(
            type_into_document(&mut ctx, "an^? a^n? "),
            if enabled { "ẩn ẩn " } else { "an^? ẩn " }
        );
        assert_eq!(
            type_into_document(&mut ctx, "tie^'ng nu+o+'c hello. hello? "),
            "tiếng nước hello. hello? "
        );
    }
}

#[test]
fn editing_existing_accents_never_leaks_reconstructed_keys() {
    for method in ["telex", "teip_vni", "vni", "viqr"] {
        let mut cfg = ClakConfig::default();
        cfg.general.method = method.into();
        for (seed, next, extended) in [("cá", "n", "cán"), ("là", "m", "làm"), ("tổ", "n", "tổn")]
        {
            let mut ctx = ClakContext::new(Method::Telex);
            ctx.apply_config(&cfg);
            let cur = seed.chars().count();
            let append =
                ctx.process_key(next.as_bytes()[0] as u32, next, false, Some(seed), cur, cur);
            assert_eq!(append.action_type, ACTION_FORWARD, "{method} {seed}");
            assert_eq!(ctx.last_composed, extended);
            // An invalid continuation must preserve the existing accents,
            // not replace "cán" with synthetic keys such as "casn" or "ca1n".
            let act = ctx.process_key(b'k' as u32, "k", false, Some(extended), cur + 1, cur + 1);
            assert_eq!(act.action_type, ACTION_FORWARD, "{method} {extended}");
            assert_eq!(act.delete_count, 0);
        }
    }
}

#[test]
fn free_marking_restores_english_mid_sentence_without_autocorrect() {
    for method in ["telex", "teip_vni"] {
        let mut cfg = ClakConfig::default();
        cfg.general.method = method.into();
        cfg.spelling.autocorrect = false;
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.apply_config(&cfg);
        assert_eq!(
            type_into_document(
                &mut ctx,
                "aam ama amazon ana analysis eme emergency omo ono amar Ama "
            ),
            "âm âm amazon ân analysis êm emergency ôm ôn ẩm Âm "
        );
    }
}

#[test]
fn free_marking_preserves_english_d_sequences() {
    let words = [
        "embedded",
        "Embedded",
        "EMBEDDED",
        "embeded",
        "embeddedness",
        "riddled",
        "nodded",
        "embedding",
        "embeddings",
        "padded",
        "shredded",
        "wedded",
        "bedded",
        "reddened",
        "address",
        "added",
        "middle",
        "sudden",
        "daddy",
        "decided",
        "downloaded",
        "divided",
        "dreaded",
    ];
    for method in ["telex", "teip_vni"] {
        for free in [true, false] {
            for autocorrect in [true, false] {
                let mut cfg = ClakConfig::default();
                cfg.general.method = method.into();
                cfg.spelling.free_marking = free;
                cfg.spelling.autocorrect = autocorrect;
                cfg.spelling.auto_restore_english = false;
                for word in words {
                    let mut ctx = ClakContext::new(Method::Telex);
                    ctx.apply_config(&cfg);
                    assert_eq!(
                        type_into_document(&mut ctx, word),
                        word,
                        "{method} free={free} autocorrect={autocorrect}"
                    );
                }
            }
        }
    }
    for word in words {
        assert_eq!(simulate_typing_fallback(word), word);
    }
}

#[test]
fn free_marking_initial_d_in_mixed_sentences() {
    for method in ["telex", "teip_vni"] {
        let mut cfg = ClakConfig::default();
        cfg.general.method = method.into();
        cfg.spelling.free_marking = true;
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.apply_config(&cfg);
        assert_eq!(
            type_into_document(
                &mut ctx,
                "embedded ddaay dangd dawngd duwowcjd dduongwf padded ama anar amazon "
            ),
            "embedded đây đang đăng được đường padded âm ẩn amazon "
        );
    }
}

#[test]
fn delayed_marks_validate_the_syllable_before_editing() {
    for method in ["telex", "teip_vni"] {
        for restore in [false, true] {
            let mut cfg = ClakConfig::default();
            cfg.general.method = method.into();
            cfg.spelling.auto_restore = restore;
            cfg.spelling.auto_restore_english = false;
            cfg.spelling.free_marking = true;
            let mut ctx = ClakContext::new(Method::Telex);
            ctx.apply_config(&cfg);
            for word in [
                "proto",
                "Proto",
                "PROTO",
                "protocol",
                "prototype",
                "proton",
                "promo",
                "avatar",
                "embedded",
            ] {
                ctx.reset();
                for (i, key) in word.char_indices() {
                    let act = ctx.process_key(
                        key as u32,
                        &key.to_string(),
                        false,
                        Some(&word[..i]),
                        i,
                        i,
                    );
                    assert_eq!(act.action_type, ACTION_FORWARD, "{method} {word} key {i}");
                    assert_eq!(act.delete_count, 0);
                }
            }
        }
    }
}

#[test]
fn delayed_marks_accept_vietnamese_in_different_orders() {
    for (keys, expected) in [
        ("anra", "ẩn"),
        ("anar", "ẩn"),
        ("ongor", "ổng"),
        ("nhana", "nhân"),
        ("khonog", "không"),
        ("diemder", "điểm"),
        ("tienges", "tiếng"),
        ("vietej", "việt"),
        ("nguoiwf", "người"),
        ("duongdwf", "đường"),
        ("huongws", "hướng"),
        ("luongwj", "lượng"),
        ("dawngd", "đăng"),
        ("dangdf", "đàng"),
        ("ddoio", "đôi"),
        ("nhanaa", "nhana"),
    ] {
        assert_eq!(simulate_typing(keys), expected, "{keys}");
        assert_eq!(
            simulate_typing_fallback(keys),
            expected,
            "{keys} without surrounding"
        );
    }
}

#[test]
fn free_marking_releases_invalid_continuations_before_space() {
    for word in [
        "amazon",
        "analysis",
        "anatomy",
        "emergency",
        "energy",
        "onoff",
        "detect",
        "delete",
        "programming",
        "promotion",
        "photograph",
        "tomorrow",
        "shower",
        "narrow",
        "download",
        "arrow",
        "common",
        "editor",
        "avocado",
        "release",
        "resource",
        "modern",
        "spelling",
        "response",
        "database",
        "calculator",
        "architecture",
        "typing",
        "announcement",
        "description",
        "embedded",
        "padded",
        "address",
        "riddled",
        "analyst",
        "anarchy",
        "flower",
    ] {
        assert_eq!(simulate_typing(word), word);
        assert_eq!(simulate_typing_fallback(word), word);
    }
}

#[test]
fn delayed_mark_is_released_on_the_first_invalid_key() {
    let mut cfg = ClakConfig::default();
    cfg.spelling.auto_restore_english = false;
    cfg.spelling.free_marking = true;
    for restore in [false, true] {
        cfg.spelling.auto_restore = restore;
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.apply_config(&cfg);
        for (keys, expected) in [
            ("emer", "ểm"),
            ("emerg", "emerg"),
            ("ener", "ển"),
            ("energ", "ểng"),
            ("energy", "energy"),
            ("ama", "âm"),
            ("amaz", "amaz"),
        ] {
            ctx.reset();
            assert_eq!(type_into_document(&mut ctx, keys), expected, "{keys}");
        }
    }
}

#[test]
fn english_with_adjacent_hook_respects_spelling_restore() {
    let mut cfg = ClakConfig::default();
    cfg.spelling.auto_restore = true;
    cfg.spelling.auto_restore_english = false;
    cfg.spelling.free_marking = true;
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.apply_config(&cfg);
    for keys in ["brown", "crown", "flower"] {
        ctx.reset();
        assert_eq!(type_into_document(&mut ctx, keys), keys);
    }
}

#[test]
fn closed_o_redirect_requires_free_marking_and_preserves_direct_typing() {
    let mut cfg = ClakConfig::default();
    for (method, raw, expected) in [
        (
            "telex",
            "oongw coongw ddoongfw oocsw luoongw ",
            "ưng cưng đừng ức lương ",
        ),
        (
            "teip_vni",
            "oongw coongw ddoongfw oocsw ",
            "ưng cưng đừng ức ",
        ),
        ("vni", "o6ng7 d9o6ng27 o6c17 ", "ưng đừng ức "),
    ] {
        cfg.general.method = method.into();
        cfg.spelling.free_marking = true;
        let mut ctx = ClakContext::new(Method::Telex);
        ctx.apply_config(&cfg);
        assert_eq!(type_into_document(&mut ctx, raw), expected, "{method}");
    }
    cfg.general.method = "telex".into();
    cfg.spelling.free_marking = false;
    let mut ctx = ClakContext::new(Method::Telex);
    ctx.apply_config(&cfg);
    assert_ne!(type_into_document(&mut ctx, "coongw"), "cưng");
    ctx.reset();
    assert_eq!(type_into_document(&mut ctx, "cuwng"), "cưng");
}
