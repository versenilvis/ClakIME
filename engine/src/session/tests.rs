use super::*;

#[test]
fn test_session_lifecycle_and_typing() {
    let mut session = ClakSession::new(Method::Telex);
    assert_eq!(*session.state(), SessionState::Idle);

    // type 't'
    let list = session.process_key(
        't' as u32,
        "t",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );
    assert_eq!(list.count, 1);
    unsafe {
        assert_eq!((*list.commands).cmd_type, CMD_FORWARD_KEY);
        assert_eq!((*list.commands).sym, 't' as u32);
    }
    assert!(session.context().is_composing());

    // type 'i'
    let list = session.process_key(
        'i' as u32,
        "i",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );
    assert_eq!(list.count, 1);
    unsafe {
        assert_eq!((*list.commands).cmd_type, CMD_FORWARD_KEY);
    }

    // type 'e'
    let list = session.process_key(
        'e' as u32,
        "e",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );
    assert_eq!(list.count, 1);

    // type 'e' -> replace 'e' with 'ê'
    let list = session.process_key(
        'e' as u32,
        "e",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );
    assert_eq!(list.count, 2);
    unsafe {
        assert_eq!((*list.commands.add(0)).cmd_type, CMD_DELETE_SURROUNDING);
        assert_eq!((*list.commands.add(1)).cmd_type, CMD_COMMIT_STRING);
        let s = std::ffi::CStr::from_ptr((*list.commands.add(1)).text)
            .to_str()
            .unwrap();
        assert_eq!(s, "ê");
    }
}

#[test]
fn test_session_uinput_buffering_and_sentinel_recovery() {
    let mut session = ClakSession::new(Method::Telex);

    // type 'u'
    session.process_key(
        'u' as u32,
        "u",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );

    // type 'w' with uinput -> transform to 'ư' using uinput
    let list = session.process_key(
        'w' as u32,
        "w",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1000,
    );
    assert_eq!(list.count, 2);
    unsafe {
        assert_eq!((*list.commands.add(0)).cmd_type, CMD_EMIT_UINPUT_BACKSPACE);
        assert_eq!((*list.commands.add(0)).count, 2); // 1 real + 1 sentinel
        assert_eq!((*list.commands.add(1)).cmd_type, CMD_START_TIMER);
        assert_eq!((*list.commands.add(1)).timer_id, TIMER_SAFETY);
    }
    assert!(session.is_deleting());
    assert_eq!(session.expected_backspaces(), 2);
    assert_eq!(session.pending_commit(), "ư");

    // incoming key while deleting must be buffered
    let list2 = session.process_key(
        'a' as u32,
        "a",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1005,
    );
    assert_eq!(list2.count, 0);
    assert_eq!(session.buffered_keys_count(), 1);

    // sentinel received -> flushes pending commit and buffered keys
    let list3 = session.on_sentinel_received(1020);
    assert!(list3.count >= 2);
    assert_eq!(session.buffered_keys_count(), 0);
    assert!(!session.is_deleting());
}

#[test]
fn test_session_overflow_forwards_keys_without_unverified_commit() {
    let mut session = ClakSession::new(Method::Telex);

    // type 'u'
    session.process_key(
        'u' as u32,
        "u",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );

    // type 'w' with uinput
    session.process_key(
        'w' as u32,
        "w",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1000,
    );
    assert!(session.is_deleting());

    // buffer 32 keys
    for _ in 0..MAX_BUFFERED_KEYS {
        let l = session.process_key(
            'a' as u32,
            "a",
            false,
            None,
            0,
            0,
            DELETION_UINPUT,
            0,
            10,
            5,
            2,
            100,
            250_000,
            1005,
        );
        assert_eq!(l.count, 0);
    }
    assert_eq!(session.buffered_keys_count(), MAX_BUFFERED_KEYS);

    // 33rd key triggers overflow protection
    let overflow_list = session.process_key(
        'z' as u32,
        "z",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1010,
    );
    // commit 'ư' + 2 cancel timers + 32 'a' forwards + 1 'z' forward
    assert_eq!(overflow_list.count, MAX_BUFFERED_KEYS + 2);
    let commands =
        unsafe { std::slice::from_raw_parts(overflow_list.commands, overflow_list.count) };
    assert!(commands.iter().all(|cmd| cmd.cmd_type != CMD_COMMIT_STRING));
    assert!(!session.is_deleting());
    assert_eq!(session.buffered_keys_count(), 0);
}

#[test]
fn test_session_batch_absorption_during_replay() {
    let mut session = ClakSession::new(Method::Telex);

    // type 'u'
    session.process_key(
        'u' as u32,
        "u",
        false,
        None,
        0,
        0,
        DELETION_SURROUNDING,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    );

    // type 'w' with uinput
    session.process_key(
        'w' as u32,
        "w",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1000,
    );
    assert!(session.is_deleting());

    // buffer 'o', 'n', 'g' while deleting
    session.process_key(
        'o' as u32,
        "o",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1005,
    );
    session.process_key(
        'n' as u32,
        "n",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1006,
    );
    session.process_key(
        'g' as u32,
        "g",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        10,
        5,
        2,
        100,
        250_000,
        1007,
    );
    assert_eq!(session.buffered_keys_count(), 3);

    // sentinel received -> batched commit "ương"
    let list = session.on_sentinel_received(1020);
    assert_eq!(list.count, 3);
    unsafe {
        assert_eq!((*list.commands.add(0)).cmd_type, CMD_CANCEL_TIMER);
        assert_eq!((*list.commands.add(1)).cmd_type, CMD_CANCEL_TIMER);
        assert_eq!((*list.commands.add(2)).cmd_type, CMD_COMMIT_STRING);
        let s = std::ffi::CStr::from_ptr((*list.commands.add(2)).text)
            .to_str()
            .unwrap();
        assert_eq!(s, "ương");
    }
}

#[test]
fn physical_backspace_does_not_confirm_an_injection_or_bypass_timeout() {
    let mut session = ClakSession::new(Method::Telex);
    for key in ['d', 'd'] {
        session.process_key(
            key as u32,
            "d",
            false,
            None,
            0,
            0,
            DELETION_UINPUT,
            0,
            10,
            0,
            2,
            0,
            250000,
            1,
        );
    }
    assert!(session.is_deleting());
    assert!(!session.on_backspace_received());
    session.process_key(
        0xff08,
        "",
        false,
        None,
        0,
        0,
        DELETION_UINPUT,
        0,
        0,
        0,
        0,
        0,
        0,
        2,
    );
    assert_eq!(session.buffered_keys_count(), 1);
    assert_eq!(session.on_timer_fired(TIMER_COMMIT, 3).count, 0);
    let result = session.on_timer_fired(TIMER_SAFETY, 250001);
    assert_eq!(result.count, 2);
    unsafe {
        assert_eq!((*result.commands).cmd_type, CMD_CANCEL_TIMER);
        assert_eq!((*result.commands.add(1)).cmd_type, CMD_FORWARD_KEY);
        assert_eq!((*result.commands.add(1)).sym, 0xff08);
    }
    assert!(!session.is_deleting());
    assert_eq!(session.on_sentinel_received(260000).count, 0);
}

#[test]
fn keyboard_edit_takes_only_fresh_requests_and_preserves_composition() {
    let mut session = ClakSession::new(Method::Telex);
    let key = |s: &mut ClakSession, c: char| {
        s.process_key(
            c as u32,
            &c.to_string(),
            false,
            None,
            0,
            0,
            DELETION_UINPUT,
            0,
            10,
            0,
            2,
            0,
            250000,
            1,
        );
    };
    key(&mut session, 'a');
    assert!(!session.take_keyboard_edit(1));
    key(&mut session, 'a');
    assert_eq!(session.pending_commit(), "â");
    assert!(!session.take_keyboard_edit(2));
    assert!(session.take_keyboard_edit(1));
    assert!(!session.take_keyboard_edit(1));
    assert_eq!(session.on_timer_fired(TIMER_SAFETY, 500000).count, 0);
    key(&mut session, 's');
    assert_eq!(session.pending_commit(), "ấ");
    assert!(!session.on_backspace_received());
    assert!(!session.take_keyboard_edit(1));
    assert!(session.is_deleting());
}

#[test]
fn keyboard_edit_does_not_take_autofill_or_buffered_requests() {
    for extra in [0, 1] {
        let mut session = ClakSession::new(Method::Telex);
        for c in if extra == 0 { "dda" } else { "dd" }.chars() {
            session.process_key(
                c as u32,
                &c.to_string(),
                false,
                None,
                0,
                0,
                DELETION_UINPUT,
                extra,
                10,
                0,
                2,
                0,
                250000,
                1,
            );
        }
        assert!(session.is_deleting());
        assert!(!session.take_keyboard_edit(1));
        assert!(!session.take_keyboard_edit(2));
        assert_eq!(session.pending_commit(), "đ");
    }
}

#[test]
fn matched_surrounding_requires_exact_unicode_before_caret() {
    let text = Some("🙂aấx");
    assert!(matches_deletion(text, 3, 3, 2, "aấ"));
    assert!(!matches_deletion(text, 3, 2, 2, "aấ"));
    assert!(!matches_deletion(text, 3, 3, 2, "aâ"));
    assert!(!matches_deletion(text, 3, 3, 1, "aấ"));
    assert!(!matches_deletion(text, 1, 1, 2, "aấ"));
    assert!(!matches_deletion(text, 5, 5, 1, "x"));
    assert!(!matches_deletion(None, 1, 1, 1, "a"));
}

#[test]
fn matched_surrounding_keeps_delete_and_commit_adjacent() {
    let mut session = ClakSession::new(Method::Telex);
    for (key, before, after) in [('a', "", ""), ('a', "a", "â"), ('s', "â", "ấ")] {
        let pos = before.chars().count();
        session.process_key(
            key as u32,
            &key.to_string(),
            false,
            Some(before),
            pos,
            pos,
            DELETION_MATCHED_SURROUNDING,
            0,
            10,
            0,
            2,
            0,
            250000,
            1,
        );
        if after.is_empty() {
            continue;
        }
        let [delete, commit] = &session.commands_buf[..] else {
            panic!("expected a single replacement")
        };
        assert_eq!(
            (delete.cmd_type, delete.offset, delete.count),
            (CMD_DELETE_SURROUNDING, -1, 1)
        );
        assert_eq!(commit.cmd_type, CMD_COMMIT_STRING);
        assert_eq!(
            unsafe { CStr::from_ptr(commit.text) }.to_str().unwrap(),
            after
        );
        assert!(!session.is_deleting());
    }
}

#[test]
fn matched_surrounding_without_snapshot_preserves_fallback() {
    let mut session = ClakSession::new(Method::Telex);
    for _ in 0..2 {
        session.process_key(
            'a' as u32,
            "a",
            false,
            None,
            0,
            0,
            DELETION_MATCHED_SURROUNDING,
            0,
            10,
            0,
            2,
            0,
            250000,
            1,
        );
    }
    assert_eq!(session.commands_buf[0].cmd_type, CMD_EMIT_UINPUT_BACKSPACE);
    assert_eq!(session.pending_commit(), "â");
}

#[test]
fn address_bar_keyboard_edit_checks_visible_suffix() {
    let mut session = ClakSession::new(Method::Telex);
    for _ in 0..2 {
        session.process_key(
            'a' as u32,
            "a",
            false,
            None,
            0,
            0,
            DELETION_UINPUT,
            0,
            10,
            0,
            2,
            0,
            250000,
            1,
        );
    }
    let matches = |before: &CStr| unsafe {
        crate::ffi::clak_session_matches_keyboard_suffix(&session, before.as_ptr())
    };
    assert!(matches(c"đùa"));
    assert!(!matches(c"đù"));
    assert!(!matches(c"abc"));
    assert!(session.take_keyboard_edit(1));
}
