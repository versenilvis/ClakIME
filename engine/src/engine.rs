use crate::{tables, Method};

#[derive(Clone, Copy, Default)]
pub(crate) struct Letter {
    pub(crate) c: char,
    pub(crate) is_vowel: bool,
    pub(crate) variant: u8,
    pub(crate) tone: u8,
    pub(crate) is_dstroke: bool,
    pub(crate) upper: bool,
    pub(crate) from_w: bool,
    pub(crate) horn_propagated: bool,
    pub(crate) circ_toggled: bool,
    pub(crate) horn_toggled: bool,
}

impl Letter {
    pub(crate) fn new(c: char, upper: bool) -> Self {
        let lc = c.to_ascii_lowercase();
        Letter {
            c: lc,
            is_vowel: tables::is_vowel(lc),
            variant: 0,
            tone: 0,
            is_dstroke: false,
            upper,
            from_w: false,
            horn_propagated: false,
            circ_toggled: false,
            horn_toggled: false,
        }
    }
}

fn should_collapse_open_uo(ls: &[Letter], u_idx: usize) -> bool {
    if u_idx + 1 >= ls.len() {
        return false;
    }
    let next = &ls[u_idx + 1];
    if !next.is_vowel || next.c != 'o' || next.variant != 2 {
        return false;
    }
    // cluster must be open (no consonants or vowels following 'o')
    if u_idx + 2 < ls.len() {
        return false;
    }
    let onset: Vec<char> = ls[..u_idx]
        .iter()
        .map(|l| l.c.to_ascii_lowercase())
        .collect();
    match onset.as_slice() {
        ['t', 'h'] => true, // thuơ, thuở
        ['h'] => true,      // huơ, huở
        ['k', 'h'] => true, // khuơ, khuở
        ['q'] => true,      // quơ, quở (when q is onset consonant and u is vowel)
        _ => false,
    }
}

fn emit(ls: &[Letter]) -> String {
    let mut out = String::with_capacity(ls.len() * 3);
    for (i, lt) in ls.iter().enumerate() {
        if lt.is_dstroke {
            out.push_str(if lt.upper {
                tables::D_STROKE_UP
            } else {
                tables::D_STROKE_LO
            });
        } else if lt.is_vowel {
            let variant = if lt.c == 'u' && lt.variant == 2 && should_collapse_open_uo(ls, i) {
                0
            } else {
                lt.variant
            };
            out.push_str(tables::vowel_utf8(lt.c, variant, lt.tone, lt.upper));
        } else {
            out.push(if lt.upper {
                lt.c.to_ascii_uppercase()
            } else {
                lt.c
            });
        }
    }
    out
}

/// Validity gate for a NON-ADJACENT roof application (trailing chars sit
/// between the new key and the target vowel).  The delayed-roof feature
/// intentionally crosses valid final consonants ("nhan"+a → "nhân"), but
/// the same loop also crossed consonants that can never close a syllable:
/// "ava" → "âv", and the aaa-unmerge round-trip turned "avata" into
/// "avta".  Only fire the merge/swap when the candidate word is a valid
/// Vietnamese syllable.  `swap` distinguishes the hook↔circumflex swap
/// (variant 2→1, which also unhooks a preceding hooked u for o) from the
/// plain merge (variant 0→1).  Adjacent applications skip the gate.
fn crossing_roof_valid(ls: &[Letter], i: usize, upper: bool, swap: bool) -> bool {
    if i + 1 >= ls.len() {
        return true;
    }
    // delayed roof crossing over consonants requires an initial consonant before the vowel
    if i == 0 && ls[i + 1..].iter().any(|lt| !lt.is_vowel) {
        return false;
    }
    let mut trial = ls.to_vec();
    trial[i].variant = 1;
    if upper {
        trial[i].upper = true;
    }
    if swap
        && trial[i].c == 'o'
        && i > 0
        && trial[i - 1].is_vowel
        && trial[i - 1].c == 'u'
        && trial[i - 1].variant == 2
    {
        trial[i - 1].variant = 0;
    }
    crate::spelling::is_valid_cvc(&emit(&trial))
}

fn last_vowel_index(ls: &[Letter]) -> Option<usize> {
    ls.iter().rposition(|lt| lt.is_vowel)
}
fn last_d_index(ls: &[Letter]) -> Option<usize> {
    ls.iter()
        .rposition(|lt| lt.c == 'd' && !lt.is_vowel && !lt.is_dstroke)
}

// Only an onset can take a delayed stroke. Adjacent dd also works in
// consonant abbreviations (vcdd), but not after a vowel (embedded).
fn telex_d_target(ls: &[Letter], free_marking: bool) -> Option<usize> {
    let i = ls.iter().rposition(|l| l.c == 'd')?;
    if i + 1 == ls.len() {
        return (i == 0 || !ls[i - 1].is_vowel).then_some(i);
    }
    (free_marking && ls[..i].iter().all(|l| l.c.is_ascii_digit())).then_some(i)
}

fn is_valid_vietnamese_initial(initial: &[Letter], first_vowel: char, allow_foreign: bool) -> bool {
    let fv = first_vowel.to_ascii_lowercase();
    match initial.len() {
        0 => true,
        1 => {
            let c0 = initial[0].c.to_ascii_lowercase();
            match c0 {
                'j' | 'w' | 'z' => allow_foreign,
                'k' => matches!(fv, 'e' | 'i' | 'y' | 'o' | 'ô') || allow_foreign,
                'c' => !matches!(fv, 'e' | 'i' | 'y'),
                'q' => fv == 'u',
                'g' => fv != 'e',
                _ => true,
            }
        }
        2 => {
            let c0 = initial[0].c.to_ascii_lowercase();
            let c1 = initial[1].c.to_ascii_lowercase();
            let is_d0 = initial[0].is_dstroke || initial[0].c == 'đ' || initial[0].c == 'Đ';
            match (c0, c1) {
                ('g', 'h') => matches!(fv, 'e' | 'i'),
                ('n', 'g') => !matches!(fv, 'e' | 'i'),
                ('c', 'h')
                | ('g', 'i')
                | ('k', 'h')
                | ('n', 'h')
                | ('p', 'h')
                | ('q', 'u')
                | ('t', 'h')
                | ('t', 'r') => true,
                ('c', 'r')
                | ('k', 'p')
                | ('d', 'r')
                | ('k', 'l')
                | ('p', 'l')
                | ('b', 'l')
                | ('b', 'r')
                | ('p', 'r')
                | ('f', 'r') => true,
                _ if is_d0 && (c1 == 'c' || c1 == 'r') => {
                    if c1 == 'r' {
                        true
                    } else {
                        is_valid_vietnamese_initial(&initial[1..], first_vowel, allow_foreign)
                    }
                }
                ('k', _) | ('v', 'c') => {
                    is_valid_vietnamese_initial(&initial[1..], first_vowel, allow_foreign)
                }
                _ => false,
            }
        }
        3 => {
            let c0 = initial[0].c.to_ascii_lowercase();
            let c1 = initial[1].c.to_ascii_lowercase();
            let c2 = initial[2].c.to_ascii_lowercase();
            if c0 == 'n' && c1 == 'g' && c2 == 'h' {
                matches!(fv, 'e' | 'i')
            } else if c0 == 'k' {
                is_valid_vietnamese_initial(&initial[1..], first_vowel, allow_foreign)
            } else {
                false
            }
        }
        _ => {
            if initial[0].c.eq_ignore_ascii_case(&'k') {
                is_valid_vietnamese_initial(&initial[1..], first_vowel, allow_foreign)
            } else {
                false
            }
        }
    }
}

fn is_valid_vietnamese_coda(coda: &[Letter]) -> bool {
    match coda.len() {
        0 => true,
        1 => matches!(
            coda[0].c.to_ascii_lowercase(),
            'c' | 'm' | 'n' | 'p' | 't' | 'w'
        ),
        2 => {
            let c0 = coda[0].c.to_ascii_lowercase();
            let c1 = coda[1].c.to_ascii_lowercase();
            matches!((c0, c1), ('c', 'h') | ('n', 'g') | ('n', 'h'))
        }
        _ => false,
    }
}

fn tone_vowel_index(ls: &[Letter], modern: bool, allow_foreign: bool) -> Option<usize> {
    let end = last_vowel_index(ls)?;
    let mut start = end;
    while start > 0 && ls[start - 1].is_vowel {
        start -= 1;
    }
    if start < end
        && start > 0
        && ((ls[start].c == 'u' && ls[start - 1].c == 'q')
            || (ls[start].c == 'i' && ls[start - 1].c == 'g'))
    {
        start += 1;
    }
    if start > end {
        start = end;
    }
    // disallow tone on invalid initial consonants or coda
    let digit_prefix_len = ls[..start]
        .iter()
        .take_while(|lt| lt.c.is_ascii_digit())
        .count();
    let initial_slice = &ls[digit_prefix_len..start];
    if !initial_slice.is_empty()
        && !is_valid_vietnamese_initial(initial_slice, ls[start].c, allow_foreign)
    {
        return None;
    }
    if end + 1 < ls.len() && !is_valid_vietnamese_coda(&ls[end + 1..]) {
        return None;
    }
    let count = end - start + 1;
    if count < 3 {
        for i in (start..=end).rev() {
            if ls[i].variant != 0 {
                return Some(i);
            }
        }
    }
    if count == 1 {
        return Some(start);
    }
    if count >= 3 {
        if ls[start].c == 'u'
            && start + 2 <= end
            && ls[start + 1].c == 'y'
            && ls[start + 2].c == 'e'
        {
            return Some(start + 2);
        }
        return Some(start + 1);
    }
    if end + 1 < ls.len() {
        return Some(end);
    }
    let (c1, c2) = (ls[start].c, ls[end].c);
    if (c1 == 'o' && (c2 == 'a' || c2 == 'e')) || (c1 == 'u' && c2 == 'y') {
        return if modern { Some(end) } else { Some(start) };
    }
    Some(start)
}

/// After a hook change (w key), recalculate the correct tone position and
/// move the tone if it's on the wrong vowel. Ported from fcitx5-unikey's
/// tone re-positioning in processHook / processHookWithUO.
fn reposition_tone_after_hook(ls: &mut [Letter], modern: bool, allow_foreign: bool) {
    let end = match last_vowel_index(ls) {
        Some(e) => e,
        None => return,
    };
    let mut start = end;
    while start > 0 && ls[start - 1].is_vowel {
        start -= 1;
    }
    // Skip gi/qu digraph vowels
    if start < end
        && start > 0
        && ((ls[start].c == 'u' && ls[start - 1].c == 'q')
            || (ls[start].c == 'i' && ls[start - 1].c == 'g'))
    {
        start += 1;
    }
    if start > end {
        return;
    }

    // Find which vowel in the cluster currently has tone
    let cur_tone_idx = (start..=end).find(|&i| ls[i].tone != 0);
    let tone_val = match cur_tone_idx {
        Some(i) => ls[i].tone,
        None => return, // no tone → nothing to reposition
    };

    // Find where tone SHOULD be after the hook change
    let new_tone_idx = match tone_vowel_index(ls, modern, allow_foreign) {
        Some(i) => i,
        None => return,
    };

    // Move tone if position changed
    if Some(new_tone_idx) != cur_tone_idx {
        if let Some(old) = cur_tone_idx {
            ls[old].tone = 0;
        }
        ls[new_tone_idx].tone = tone_val;
    }
}

fn clear_vowel_tone(ls: &mut [Letter]) -> bool {
    let mut cleared = false;
    for lt in ls.iter_mut() {
        if lt.is_vowel && lt.tone != 0 {
            lt.tone = 0;
            cleared = true;
        }
    }
    cleared
}

fn apply_vni_horn(ls: &mut [Letter]) -> bool {
    let Some(vi) = last_vowel_index(ls) else {
        return false;
    };
    if !matches!(ls[vi].c, 'o' | 'u') || ls[vi].horn_toggled {
        return false;
    }
    if ls[vi].variant == 2 {
        ls[vi].variant = 0;
        ls[vi].horn_toggled = true;
        if ls[vi].c == 'o' && vi > 0 && ls[vi - 1].c == 'u' && ls[vi - 1].variant == 2 {
            ls[vi - 1].variant = 0;
            ls[vi - 1].horn_toggled = true;
        }
    } else {
        ls[vi].variant = 2;
        if ls[vi].c == 'o' && vi > 0 && ls[vi - 1].c == 'u' && !ls[vi - 1].horn_toggled {
            ls[vi - 1].variant = 2;
        }
    }
    true
}

fn telex_tone(c: char) -> Option<u8> {
    match c.to_ascii_lowercase() {
        's' => Some(2),
        'f' => Some(1),
        'r' => Some(3),
        'x' => Some(4),
        'j' => Some(5),
        _ => None,
    }
}
fn vni_tone(c: char) -> Option<u8> {
    match c {
        '1' => Some(2),
        '2' => Some(1),
        '3' => Some(3),
        '4' => Some(4),
        '5' => Some(5),
        _ => None,
    }
}

pub fn convert_telex(input: &str, modern: bool, short_w: bool) -> String {
    convert_telex_with_options(input, modern, short_w, false)
}

pub fn convert_telex_with_options(
    input: &str,
    modern: bool,
    short_w: bool,
    allow_foreign: bool,
) -> String {
    convert_telex_impl(input, Method::Telex, modern, short_w, allow_foreign, true)
}

/// Telex conversion with auto-restore: if the composed output is not valid
/// Vietnamese and differs from the raw input, return the raw input instead.
/// Skips auto-restore when the input has Vietnamese composition markers
/// (dd, vowel+w, double vowels): those signal intentional IME transforms
pub fn convert_telex_auto_restore(input: &str, modern: bool, short_w: bool) -> String {
    convert_telex_auto_restore_with_options(input, modern, short_w, false)
}

pub fn convert_telex_auto_restore_with_options(
    input: &str,
    modern: bool,
    short_w: bool,
    allow_foreign: bool,
) -> String {
    let composed = convert_telex_impl(input, Method::Telex, modern, short_w, allow_foreign, true);
    let known = crate::spelling::is_valid_cvc_with_options(&composed, allow_foreign);
    if crate::should_auto_restore(input, &composed, known, false) {
        input.to_string()
    } else {
        composed
    }
}

// Re-evaluate the whole raw word on each key. A bare delayed roof is valid
// for âm/ân, êm/ên and ôm/ôn, but the z in "amaz" must see the original "ama".
fn delayed_initial_roof(input: &str, hybrid: bool) -> Option<([Letter; 2], &str)> {
    let &[first, coda, a, ..] = input.as_bytes() else {
        return None;
    };
    let vowel = first.to_ascii_lowercase();
    if !matches!(vowel, b'a' | b'e' | b'o') {
        return None;
    }
    let (tone, rest) = if input.len() == 3 {
        if a.to_ascii_lowercase() != vowel || !matches!(coda.to_ascii_lowercase(), b'm' | b'n') {
            return None;
        }
        (0, "")
    } else {
        let b = input.as_bytes()[3];
        let tone_key = if a.to_ascii_lowercase() == vowel {
            b as char
        } else if b.to_ascii_lowercase() == vowel {
            a as char
        } else {
            return None;
        };
        let tone =
            telex_tone(tone_key).or_else(|| if hybrid { vni_tone(tone_key) } else { None })?;
        // Allow subsequent tone edits, but release English continuations.
        let rest = input.get(4..)?;
        if !matches!(coda.to_ascii_lowercase(), b'c' | b'm' | b'n' | b'p' | b't')
            || !rest.chars().all(|c| {
                c.eq_ignore_ascii_case(&'z')
                    || telex_tone(c).is_some()
                    || (hybrid && matches!(c, '0'..='5'))
            })
            || (!rest.is_empty() && crate::has_consecutive_modifiers(input))
            || crate::english_dict::is_english_prefix4(&input[..4])
        {
            return None;
        }
        (tone, rest)
    };
    let mut initial = Letter::new(first as char, first.is_ascii_uppercase());
    initial.variant = 1;
    initial.tone = tone;
    let pair = [
        initial,
        Letter::new(coda as char, coda.is_ascii_uppercase()),
    ];
    crate::spelling::is_valid_vietnamese_word(&emit(&pair)).then_some((pair, rest))
}

// TeipVni accepts the same letter modifiers as Telex plus VNI digits.
pub(crate) fn convert_telex_impl(
    input: &str,
    method: Method,
    modern: bool,
    short_w: bool,
    allow_foreign: bool,
    free_marking: bool,
) -> String {
    let hybrid = method == Method::TeipVni;
    let mut ls: Vec<Letter> = Vec::with_capacity(input.len());
    let mut remaining = input;
    if free_marking {
        if let Some((pair, rest)) = delayed_initial_roof(input, hybrid) {
            ls.extend(pair);
            remaining = rest;
        }
    }
    let mut reverted = false;
    for (offset, ch) in remaining.char_indices() {
        let lc = ch.to_ascii_lowercase();
        let upper = ch.is_ascii_uppercase();
        if reverted {
            ls.push(Letter::new(ch, upper));
            continue;
        }
        if hybrid
            && lc.is_ascii_digit()
            && apply_vni_key(&mut ls, lc, modern, allow_foreign, free_marking)
        {
            continue;
        }
        if lc == 'd' {
            if let Some(i) = telex_d_target(&ls, free_marking) {
                if !ls[i].is_dstroke {
                    ls[i].is_dstroke = true;
                    ls[i].upper |= upper;
                    continue;
                }
                // dadd escapes đa to dad. A continuation such as daddy needs
                // the original keys, while an adjacent ddd stays escaped as dd.
                if i + 1 < ls.len() && offset + 1 < remaining.len() {
                    return input.to_owned();
                }
                ls[i].is_dstroke = false;
                reverted = true;
            }
        }
        if matches!(lc, 'a' | 'e' | 'o') {
            let mut consumed = false;
            if let Some(vi) = last_vowel_index(&ls) {
                // If any matching vowel was already toggled off, don't reapply.
                let any_circ_toggled = ls[..=vi]
                    .iter()
                    .any(|lt| lt.is_vowel && lt.c == lc && lt.circ_toggled);
                if !any_circ_toggled {
                    for i in (0..=vi).rev() {
                        if ls[i].is_vowel {
                            if ls[i].c == lc {
                                if !free_marking && i + 1 != ls.len() {
                                    break;
                                }
                                if i < vi {
                                    // Roof crossing rules (x-unikey VSeqList
                                    // withRoof): a crosses y/u (ây, âu),
                                    // e crosses u (êu), o crosses i
                                    // (ôi, uôi). Any other intermediate
                                    // vowel blocks the roof.
                                    let blocked = ls[i + 1..=vi].iter().any(|lt| {
                                        lt.is_vowel
                                            && !matches!(
                                                (lc, lt.c),
                                                ('a', 'y' | 'u') | ('e', 'u') | ('o', 'i')
                                            )
                                    });
                                    if blocked {
                                        break;
                                    }
                                }
                                if ls[i].variant == 0 {
                                    if !crossing_roof_valid(&ls, i, upper, false) {
                                        break;
                                    }
                                    ls[i].variant = 1;
                                    if upper {
                                        ls[i].upper = true;
                                    }
                                    consumed = true;
                                    break;
                                }
                                if ls[i].variant == 1 {
                                    if i + 1 < ls.len() {
                                        let mut trial = ls.to_vec();
                                        trial[i].variant = 0;
                                        if !crate::spelling::is_valid_cvc(&emit(&trial)) {
                                            break;
                                        }
                                    }
                                    ls[i].variant = 0;
                                    ls[i].circ_toggled = true;
                                    reverted = true;
                                    break;
                                } // unmerge once
                                if ls[i].variant == 2 {
                                    if !crossing_roof_valid(&ls, i, upper, true) {
                                        break;
                                    }
                                    ls[i].variant = 1;
                                    if upper {
                                        ls[i].upper = true;
                                    }
                                    if ls[i].c == 'o'
                                        && i > 0
                                        && ls[i - 1].is_vowel
                                        && ls[i - 1].c == 'u'
                                        && ls[i - 1].variant == 2
                                    {
                                        ls[i - 1].variant = 0;
                                    }
                                    consumed = true;
                                    break;
                                }
                            }
                        } else {
                            break;
                        }
                    }
                }
            }
            if consumed {
                continue;
            }
        }
        if lc == 'w'
            && (free_marking
                || ls.last().is_some_and(|l| l.is_vowel)
                || last_vowel_index(&ls).is_none())
        {
            let hook_result = crate::vseq::try_apply_hook(&mut ls);
            match hook_result {
                crate::vseq::HookResult::Applied => {
                    reposition_tone_after_hook(&mut ls, modern, allow_foreign);
                    continue;
                }
                crate::vseq::HookResult::ToggledOff => {
                    reposition_tone_after_hook(&mut ls, modern, allow_foreign);
                    reverted = true;
                }
                crate::vseq::HookResult::ToggledToLiteral => {
                    reverted = true;
                    continue;
                }
                crate::vseq::HookResult::NotApplicable => {
                    if crate::vseq::try_insert_horn(&mut ls, short_w, upper) {
                        continue;
                    }
                }
            }
        }
        if let Some(t) = telex_tone(lc) {
            if let Some(vi) = tone_vowel_index(&ls, modern, allow_foreign) {
                if ls[vi].tone == t {
                    ls[vi].tone = 0;
                    reverted = true;
                } else {
                    ls[vi].tone = t;
                    continue;
                }
            }
        }
        if lc == 'z' && clear_vowel_tone(&mut ls) {
            continue;
        }
        ls.push(Letter::new(ch, upper));
        // Horn propagation: ư+o→ươ, ơ+u→ươ within vowel cluster.
        // TeipVni handles both horns explicitly (u7o7), so do not toggle twice.
        if !hybrid && ls.len() >= 2 {
            let last = ls.len() - 1;
            if ls[last].is_vowel && ls[last].variant == 0 {
                let prev = last - 1;
                if ls[prev].is_vowel && ls[prev].variant == 2 {
                    if ls[prev].c == 'u' && ls[last].c == 'o' {
                        ls[last].variant = 2;
                        ls[last].horn_propagated = true;
                    }
                    if ls[prev].c == 'o' && ls[last].c == 'u' {
                        let has_u_horn_before = prev >= 1
                            && ls[prev - 1].is_vowel
                            && ls[prev - 1].c == 'u'
                            && ls[prev - 1].variant == 2;
                        if !has_u_horn_before {
                            ls[last].variant = 2;
                            ls[last].horn_propagated = true;
                        }
                    }
                }
            }
        }
        // Tone reassignment: when a new vowel is pushed, move tone if the
        // vowel structure has changed.
        // e.g. "gis"→"gí" then "a"→"giá" (tone moves from i to a).
        // e.g. "ngoaf"→"ngòa" then "i"→"ngoài" (triphthong, tone to middle).
        if ls.len() >= 2 {
            let last = ls.len() - 1;
            if ls[last].is_vowel {
                // Find first vowel in the cluster
                let first_vowel = (0..last).find(|&j| ls[j].is_vowel);
                if let Some(fv) = first_vowel {
                    let vcount = last - fv + 1;
                    // gi/qu digraph: move tone from digraph vowel to new vowel
                    if vcount >= 2 {
                        for j in (fv..last).rev() {
                            if ls[j].tone != 0 {
                                let move_tone = (ls[j].c == 'i' && j > 0 && ls[j - 1].c == 'g')
                                    || (ls[j].c == 'u' && j > 0 && ls[j - 1].c == 'q');
                                if move_tone {
                                    ls[last].tone = ls[j].tone;
                                    ls[j].tone = 0;
                                }
                                break;
                            }
                        }
                    }
                    if vcount >= 3 && (fv..=last).all(|j| ls[j].is_vowel) {
                        for j in (fv..last).rev() {
                            if ls[j].tone != 0 {
                                let t = ls[j].tone;
                                ls[j].tone = 0;
                                let target = if ls[fv].c == 'u'
                                    && fv + 2 <= last
                                    && ls[fv + 1].c == 'y'
                                    && ls[fv + 2].c == 'e'
                                {
                                    fv + 2
                                } else {
                                    fv + 1
                                };
                                if target <= last && target != j {
                                    ls[target].tone = t;
                                } else {
                                    ls[j].tone = t;
                                }
                                break;
                            }
                        }
                    }
                }
            } else if lc != 'w' {
                if let Some(end) = last_vowel_index(&ls) {
                    if end + 1 < ls.len() {
                        let fv = (0..end).find(|&j| ls[j].is_vowel);
                        if let Some(fv) = fv {
                            if fv < end {
                                for j in (fv..end).rev() {
                                    if ls[j].tone != 0 {
                                        ls[end].tone = ls[j].tone;
                                        ls[j].tone = 0;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    emit(&ls)
}

pub fn convert_teip_vni(input: &str, modern: bool, short_w: bool) -> String {
    convert_teip_vni_with_options(input, modern, short_w, false)
}

pub fn convert_teip_vni_with_options(
    input: &str,
    modern: bool,
    short_w: bool,
    allow_foreign: bool,
) -> String {
    convert_telex_impl(input, Method::TeipVni, modern, short_w, allow_foreign, true)
}

/// VIQR (Vietnamese Quoted-Readable) conversion.
///
/// Uses ASCII punctuation as diacritic markers:
///   ^ circumflex, ( breve, + horn (modifiers)
///   ' sac, ` huyen, ? hoi, ~ nga, . nang (tones)
///   dd -> đ d-stroke
pub fn convert_viqr(input: &str) -> String {
    convert_viqr_impl(input, true)
}

pub(crate) fn convert_viqr_impl(input: &str, free_marking: bool) -> String {
    let mut ls: Vec<Letter> = Vec::with_capacity(input.len());
    for ch in input.chars() {
        let lc = ch.to_ascii_lowercase();
        let n = ls.len();

        // Modifier characters: apply to last vowel
        match ch {
            '^' | '(' | '+' if free_marking || ls.last().is_some_and(|l| l.is_vowel) => {
                if let Some(vi) = last_vowel_index(&ls) {
                    match (ch, ls[vi].c) {
                        ('^', 'a' | 'e' | 'o') => {
                            ls[vi].variant = 1;
                            continue;
                        }
                        ('(', 'a') => {
                            ls[vi].variant = 2;
                            continue;
                        }
                        ('+', 'o' | 'u') => {
                            ls[vi].variant = 2;
                            continue;
                        }
                        _ => {} // illegal combination: fall through to literal
                    }
                }
            }
            _ => {}
        }

        // Tone characters
        match ch {
            '\'' => {
                if let Some(vi) = last_vowel_index(&ls) {
                    ls[vi].tone = 2;
                    continue;
                }
            }
            '`' => {
                if let Some(vi) = last_vowel_index(&ls) {
                    ls[vi].tone = 1;
                    continue;
                }
            }
            '?' => {
                if let Some(vi) = last_vowel_index(&ls) {
                    ls[vi].tone = 3;
                    continue;
                }
            }
            '~' => {
                if let Some(vi) = last_vowel_index(&ls) {
                    ls[vi].tone = 4;
                    continue;
                }
            }
            '.' => {
                if let Some(vi) = last_vowel_index(&ls) {
                    ls[vi].tone = 5;
                    continue;
                }
            }
            _ => {}
        }

        // dd → đ
        if lc == 'd' && n > 0 && ls[n - 1].c == 'd' && !ls[n - 1].is_vowel && !ls[n - 1].is_dstroke
        {
            ls[n - 1].is_dstroke = true;
            if ch.is_ascii_uppercase() {
                ls[n - 1].upper = true;
            }
            continue;
        }

        ls.push(Letter::new(ch, ch.is_ascii_uppercase()));
    }
    emit(&ls)
}

pub fn convert_vni(input: &str, modern: bool, _short_w: bool) -> String {
    convert_vni_impl(input, modern, false, true)
}

pub fn convert_vni_with_options(
    input: &str,
    modern: bool,
    _short_w: bool,
    allow_foreign: bool,
) -> String {
    convert_vni_impl(input, modern, allow_foreign, true)
}

// Consume a digit only when it actually has a target. In particular, a
// literal 9 must survive at the start of a number or in a word without d.
fn apply_vni_key(
    ls: &mut [Letter],
    key: char,
    modern: bool,
    allow_foreign: bool,
    free_marking: bool,
) -> bool {
    if let Some(tone) = vni_tone(key) {
        if let Some(i) = tone_vowel_index(ls, modern, allow_foreign) {
            ls[i].tone = tone;
            return true;
        }
        return false;
    }
    match key {
        '0' => clear_vowel_tone(ls),
        '9' => {
            let Some(i) = last_d_index(ls).filter(|&i| free_marking || i + 1 == ls.len()) else {
                return false;
            };
            ls[i].is_dstroke = true;
            true
        }
        '6'..='8' if free_marking || ls.last().is_some_and(|l| l.is_vowel) => {
            if key == '7' {
                return apply_vni_horn(ls);
            }
            let Some(i) = last_vowel_index(ls) else {
                return false;
            };
            match (key, ls[i].c) {
                ('6', 'a' | 'e' | 'o') => ls[i].variant = 1,
                ('8', 'a') => ls[i].variant = 2,
                _ => return false,
            }
            true
        }
        _ => false,
    }
}

pub(crate) fn convert_vni_impl(
    input: &str,
    modern: bool,
    allow_foreign: bool,
    free_marking: bool,
) -> String {
    let mut ls = Vec::with_capacity(input.len());
    for ch in input.chars() {
        if ch.is_ascii_digit() && apply_vni_key(&mut ls, ch, modern, allow_foreign, free_marking) {
            continue;
        }
        if ch.is_ascii_alphanumeric() {
            ls.push(Letter::new(ch, ch.is_ascii_uppercase()));
        }
    }
    emit(&ls)
}
