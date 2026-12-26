use clak_engine::engine::*;

// modern=true, short_w=false (current default behavior)
fn t(s: &str) -> String {
    convert_telex(s, true, false)
}
fn tw(s: &str) -> String {
    convert_telex(s, true, true)
}
// traditional tone placement (short_w enabled)
fn tt(s: &str) -> String {
    convert_telex(s, false, true)
}
fn vt(s: &str) -> String {
    convert_vni(s, false, true)
}

#[test]
fn telex_basic() {
    assert_eq!(t("as"), "á");
    assert_eq!(t("af"), "à");
    assert_eq!(t("ar"), "ả");
    assert_eq!(t("ax"), "ã");
    assert_eq!(t("aj"), "ạ");
    assert_eq!(t("aw"), "ă");
    assert_eq!(t("aa"), "â");
    assert_eq!(t("ee"), "ê");
    assert_eq!(t("oo"), "ô");
    assert_eq!(t("ow"), "ơ");
    assert_eq!(t("uw"), "ư");
    assert_eq!(t("dd"), "đ");
}

#[test]
fn test_informal_abbreviations_and_loanwords() {
    // telex conversion
    assert_eq!(t("kos"), "kó");
    assert_eq!(t("kcos"), "kcó");
    assert_eq!(t("ddcuj"), "đcụ");
    assert_eq!(t("klaf"), "klà");
    assert_eq!(t("kphari"), "kphải");
    assert_eq!(t("croong"), "crông");
    assert_eq!(t("kpaang"), "kpâng");
    assert_eq!(t("kpawng"), "kpăng");
    assert_eq!(t("ddrawk"), "đrăk");
    assert_eq!(t("drawk"), "drăk");

    // auto restore with spelling check
    assert_eq!(convert_telex_auto_restore("kos", true, false), "kó");
    assert_eq!(convert_telex_auto_restore("kcos", true, false), "kcó");
    assert_eq!(convert_telex_auto_restore("ddcuj", true, false), "đcụ");
    assert_eq!(convert_telex_auto_restore("klaf", true, false), "klà");
    assert_eq!(convert_telex_auto_restore("kphari", true, false), "kphải");
    assert_eq!(convert_telex_auto_restore("croong", true, false), "crông");
    assert_eq!(convert_telex_auto_restore("kpaang", true, false), "kpâng");
    assert_eq!(convert_telex_auto_restore("kpawng", true, false), "kpăng");
    assert_eq!(convert_telex_auto_restore("ddrawk", true, false), "đrăk");
    assert_eq!(convert_telex_auto_restore("drawk", true, false), "drăk");
}
#[test]
fn telex_compound() {
    assert_eq!(t("aws"), "ắ");
    assert_eq!(t("aas"), "ấ");
    assert_eq!(t("ees"), "ế");
    assert_eq!(t("oos"), "ố");
    assert_eq!(t("ows"), "ớ");
    assert_eq!(t("uws"), "ứ");
}
#[test]
fn telex_tone_not_lost_on_consonant_gap() {
    assert_eq!(t("for"), "fỏ");
    assert_eq!(t("force"), "fỏce");
    assert_eq!(t("vai"), "vai");
    assert_eq!(t("vaif"), "vài");
}
#[test]
fn telex_words() {
    assert_eq!(t("chaof"), "chào");
    assert_eq!(t("vieejt"), "việt");
    assert_eq!(t("tieengs"), "tiếng");
    assert_eq!(t("quas"), "quá");
    assert_eq!(t("gias"), "giá");
    assert_eq!(t("xin"), "xin");
    assert_eq!(t("tooi"), "tôi");
    assert_eq!(t("laf"), "là");
    assert_eq!(t("cos"), "có");
    assert_eq!(t("khoong"), "không");
    assert_eq!(t("Vieetj"), "Việt");
}

#[test]
fn telex_english_robustness() {
    let mut engine = clak_engine::ClakCore::new(clak_engine::Method::Telex);
    engine.set_auto_restore(true);
    engine.set_auto_restore_english(true);
    engine.set_dict(true);

    let sample = [
        "root",
        "boot",
        "shoot",
        "zoom",
        "keep",
        "meet",
        "deep",
        "draw",
        "hawk",
        "raw",
        "saw",
        "law",
        "boss",
        "loss",
        "cross",
        "pass",
        "mass",
        "less",
        "mess",
        "guess",
        "miss",
        "kiss",
        "off",
        "staff",
        "cliff",
        "stuff",
        "buff",
        "cuff",
        "puff",
        "tariff",
        "sheriff",
        "showoff",
        "playoff",
        "cutoff",
        "kickoff",
        "payoff",
        "turnoff",
        "dropoff",
        "layoff",
        "password",
        "messages",
        "official",
        "offers",
        "issues",
        "effects",
        "currently",
        "commit",
        "branch",
        "checkout",
        "rebase",
        "pull",
        "daemon",
        "socket",
        "buffer",
    ];

    for word in sample {
        assert_eq!(engine.transform(word), word, "failed on {}", word);
    }

    // when auto_restore_english is off (default), trailing doubled tone modifiers un-tone instead of expanding
    engine.set_auto_restore_english(false);
    assert_eq!(engine.transform("miss"), "mis");
    assert_eq!(engine.transform("misst"), "mist");
    assert_eq!(engine.transform("misss"), "miss");
    assert_eq!(engine.transform("boss"), "bos");
    assert_eq!(engine.transform("pass"), "pas");
    assert_eq!(engine.transform("showoff"), "showoff");
    assert_eq!(engine.transform("password"), "password");
}
#[test]
fn telex_uow() {
    assert_eq!(t("uow"), "ươ");
    assert_eq!(t("cuowcs"), "cước");
    assert_eq!(t("dduwowcj"), "được");
    assert_eq!(t("nguwowif"), "người");
    assert_eq!(t("nguwowfi"), "người");
    assert_eq!(t("uwocs"), "ước");
    assert_eq!(t("truwocs"), "trước");
    assert_eq!(t("luwowcs"), "lước");
    assert_eq!(t("truwowcs"), "trước");
    assert_eq!(t("uowus"), "ướu");
    assert_eq!(t("ruowus"), "rướu");
    assert_eq!(t("luoojcw"), "lược");
    assert_eq!(t("oow"), "ơ");
    assert_eq!(t("coow"), "cơ");
    assert_eq!(t("aaw"), "ă");
    assert_eq!(t("ooiw"), "ơi");
    assert_eq!(t("uooiw"), "ươi");
}
#[test]
fn telex_gi_qu() {
    assert_eq!(t("gif"), "gì");
    assert_eq!(t("giowf"), "giờ");
    assert_eq!(t("gioir"), "giỏi");
    assert_eq!(t("gias"), "giá");
    assert_eq!(t("quas"), "quá");
}
#[test]
fn telex_tone_placement() {
    assert_eq!(t("chafo"), "chào");
    assert_eq!(t("toans"), "toán");
    assert_eq!(t("hoaf"), "hoà");
    assert_eq!(t("thowif"), "thời");
    assert_eq!(t("cuar"), "của");
    assert_eq!(t("thoix"), "thõi");
    assert_eq!(t("ofa"), "òa");
    assert_eq!(t("oaf"), "oà");
}
#[test]
fn telex_english() {
    assert_eq!(t("hello"), "hello");
    assert_eq!(t("wood"), "wôd");
    assert_eq!(t("reboot"), "rebôt");
    assert_eq!(t("dete"), "dêt");
    assert_eq!(t("detej"), "dệt");
    assert_eq!(convert_telex_auto_restore("detect", true, false), "detect");
    assert_eq!(convert_telex_auto_restore("detec", true, false), "detec");
    assert_eq!(
        convert_telex_auto_restore("showoff", true, false),
        "showoff"
    );
    assert_eq!(convert_telex_auto_restore("UWCLN", true, false), "ƯCLN");
    assert_eq!(t("delete"), "delete");
    assert_eq!(t("hotel"), "hotel");
    assert_eq!(t("metal"), "metal");
}
#[test]
fn telex_english_toggle_off_word() {
    assert_eq!(t("dow"), "dơ");
    assert_eq!(t("doww"), "dow");
    assert_eq!(t("dowwn"), "down");
    assert_eq!(t("dowwnlo"), "downlo");
    assert_eq!(t("dowwnload"), "download");
    assert_eq!(t("dowwnloads"), "downloads");
    assert_eq!(tt("owwo"), "owo");
    assert_eq!(tt("dowws"), "dows");
    assert_eq!(tt("toiwws"), "toiws");
    assert_eq!(tt("aaas"), "aas");
    assert_eq!(tt("aaaw"), "aaw");
    assert_eq!(tt("dddda"), "ddda");
}
#[test]
fn telex_z() {
    assert_eq!(t("asz"), "a");
}
#[test]
fn telex_w_standalone() {
    assert_eq!(t("w"), "w"); // without short_w: w stays as w
    assert_eq!(tw("w"), "ư"); // with short_w: standalone w → ư
    assert_eq!(tw("ws"), "ứ");
    assert_eq!(tw("wf"), "ừ");
    assert_eq!(tw("wn"), "ưn");
}

// ── traditional tone placement (modern=false, short_w=true) ─────────────

#[test]
fn telex_dd_traditional() {
    assert_eq!(tt("dd"), "đ");
    assert_eq!(tt("DD"), "Đ");
    assert_eq!(tt("Dd"), "Đ");
    assert_eq!(tt("dD"), "Đ");
}

#[test]
fn telex_dd_across_chars() {
    // dd → đ works across intervening characters (Unikey-compatible)
    assert_eq!(tt("dad"), "đa");
    assert_eq!(tt("dda"), "đa");
    assert_eq!(tt("dadf"), "đà");
    assert_eq!(tt("dads"), "đá");
    assert_eq!(tt("dadr"), "đả");
    assert_eq!(tt("dadx"), "đã");
    assert_eq!(tt("dadj"), "đạ");
    assert_eq!(tt("dangd"), "đang"); // second d converts first
    assert_eq!(tt("dangdf"), "đàng"); // d...d converts first d
    assert_eq!(tt("DAD"), "ĐA");
    assert_eq!(tt("Dad"), "Đa");
    // Toggle once, then one-shot (like aa): dd→đ, ddd→dd, dddd→ddd
    assert_eq!(tt("dadd"), "dad");
    assert_eq!(tt("ddd"), "dd"); // toggle off once
    assert_eq!(tt("dddd"), "ddd"); // no re-merge, plain d's
    assert_eq!(tt("ddddd"), "dddd"); // plain d's
    assert_eq!(tt("ddda"), "dda"); // plain d's
    assert_eq!(tt("ddddf"), "dddf"); // tone falls through on plain d's
}
#[test]
fn telex_marks_traditional() {
    assert_eq!(tt("aa"), "â");
    assert_eq!(tt("aw"), "ă");
    assert_eq!(tt("ee"), "ê");
    assert_eq!(tt("ew"), "ew"); // ew no longer → ê (use ee)
    assert_eq!(tt("oo"), "ô");
    assert_eq!(tt("ow"), "ơ");
    assert_eq!(tt("uw"), "ư");
    assert_eq!(tt("uow"), "ươ");
}
#[test]
fn telex_w_traditional() {
    assert_eq!(tt("w"), "ư");
    assert_eq!(tt("W"), "Ư");
    assert_eq!(tt("wn"), "ưn");
    assert_eq!(tt("ws"), "ứ");
    assert_eq!(tt("wf"), "ừ");
}
#[test]
fn telex_compound_traditional() {
    assert_eq!(tt("aws"), "ắ");
    assert_eq!(tt("aas"), "ấ");
    assert_eq!(tt("ees"), "ế");
    assert_eq!(tt("oos"), "ố");
    assert_eq!(tt("ows"), "ớ");
    assert_eq!(tt("uws"), "ứ");
}
#[test]
fn telex_words_traditional() {
    assert_eq!(tt("chaof"), "chào");
    assert_eq!(tt("vieejt"), "việt");
    assert_eq!(tt("tieengs"), "tiếng");
    assert_eq!(tt("quas"), "quá");
    assert_eq!(tt("gias"), "giá");
    assert_eq!(tt("xin"), "xin");
    assert_eq!(tt("tooi"), "tôi");
    assert_eq!(tt("laf"), "là");
    assert_eq!(tt("cos"), "có");
    assert_eq!(tt("khoong"), "không");
    assert_eq!(tt("Vieetj"), "Việt");
}
#[test]
fn telex_tone_traditional() {
    // traditional: tone on 2nd vowel for oa/oe/uy open diphthongs
    assert_eq!(tt("toans"), "toán");
    assert_eq!(tt("hoaf"), "hòa");
    assert_eq!(tt("thowif"), "thời");
    assert_eq!(tt("cuar"), "của");
}
#[test]
fn telex_gi_qu_traditional() {
    assert_eq!(tt("gif"), "gì");
    assert_eq!(tt("giowf"), "giờ");
    assert_eq!(tt("gioir"), "giỏi");
}

#[test]
fn telex_gi_qu_tone_reassign() {
    // Incremental typing: tone moves from digraph vowel to new vowel
    assert_eq!(tt("gisa"), "giá"); // gis→gí + a → giá
    assert_eq!(tt("gifa"), "già"); // gif→gì + a → già
    assert_eq!(tt("quisa"), "quía"); // qus→qú + i + a → quía
    assert_eq!(tt("qufa"), "quà"); // quf→qù + a → quà
                                   // Multi-vowel after gi: tone moves to last vowel
    assert_eq!(tt("gias"), "giá"); // already works in one shot
    assert_eq!(tt("giois"), "giói"); // gio + is → giói
}

#[test]
fn telex_trailing_consonant_reassign() {
    // Tone between vowels, then consonant closes syllable
    // → tone moves to last vowel (correct Vietnamese spelling)
    assert_eq!(tt("tofan"), "toàn"); // tof→tò + a + n → toàn
    assert_eq!(tt("toafn"), "toàn"); // toa→toa + f→tòa + n→toàn
    assert_eq!(tt("hoafn"), "hoàn"); // hoaf→hòa + n→hoàn
                                     // One-shot: tone after all vowels already works correctly
    assert_eq!(tt("toanf"), "toàn");
    assert_eq!(tt("hoanf"), "hoàn");
}
#[test]
fn telex_uow_traditional() {
    assert_eq!(tt("cuowcs"), "cước");
    assert_eq!(tt("dduwowcj"), "được");
    assert_eq!(tt("nguwowif"), "người");
}
#[test]
fn telex_z_traditional() {
    assert_eq!(tt("asz"), "a");
}
#[test]
fn telex_english_traditional() {
    assert_eq!(tt("hello"), "hello");
}
#[test]
fn telex_more_traditional() {
    assert_eq!(tt("hoanf"), "hoàn");
    assert_eq!(tt("huyeenf"), "huyền");
    assert_eq!(tt("nguyeexn"), "nguyễn");
    assert_eq!(tt("ngoaif"), "ngoài");
    assert_eq!(tt("thuowngf"), "thường");
}
#[test]
fn vni_marks_traditional() {
    assert_eq!(vt("d9"), "đ");
    assert_eq!(vt("a6"), "â");
    assert_eq!(vt("a8"), "ă");
    assert_eq!(vt("e6"), "ê");
    assert_eq!(vt("o6"), "ô");
    assert_eq!(vt("o7"), "ơ");
    assert_eq!(vt("u7"), "ư");
    assert_eq!(vt("uo7"), "ươ");
    assert_eq!(vt("u7o7"), "ươ");
    assert_eq!(vt("thuo73"), "thuở");
    assert_eq!(vt("thu7o73"), "thuở");
    assert_eq!(vt("huo7"), "huơ");
    assert_eq!(vt("hu77o7"), "huơ");
    assert_eq!(vt("thu77o73"), "thuở");
    assert_eq!(vt("THU77O73"), "THUỞ");
    assert_eq!(vt("u77"), "u");
    assert_eq!(vt("u777"), "u7");
    assert_eq!(vt("o77"), "o");
    assert_eq!(vt("uo77"), "uo");
}
#[test]
fn vni_words_traditional() {
    assert_eq!(vt("vie65t"), "việt");
    assert_eq!(vt("tie61ng"), "tiếng");
    assert_eq!(vt("qua1"), "quá");
    assert_eq!(vt("gia1"), "giá");
}
#[test]
fn vni_early_tone_removal() {
    // coda shifts tone_vowel_index away from the vowel carrying early tone
    assert_eq!(vt("to1an0"), "toan");
    assert_eq!(vt("hoa1n0"), "hoan");
    assert_eq!(vt("ti1e6n0"), "tiên");
    assert_eq!(vt("qu1an0"), "quan");
    assert_eq!(convert_vni("to1an0", true, true), "toan");
    assert_eq!(vt("ba1k0"), "bak");
    assert_eq!(vt("to1ak0"), "toak");

    // pre-coda modifier or modern rule shifts target before coda arrives
    assert_eq!(vt("ti1e60"), "tiê");
    assert_eq!(vt("to1a60"), "toâ");
    assert_eq!(vt("tu1o70"), "tươ");
    assert_eq!(vt("gi1a0"), "gia");
    assert_eq!(convert_vni("ho1a0", true, true), "hoa");

    // literal 0 remains when no vowel carries tone
    assert_eq!(vt("a0"), "a0");
    assert_eq!(vt("to1an00"), "toan0");
    assert_eq!(vt("win10"), "win10");
}

// ── Tone replacement tests ─────────────────────────────────────
#[test]
fn telex_tone_replace() {
    assert_eq!(tt("saosf"), "sào"); // sáo + f → sào (acute→grave)
    assert_eq!(tt("saojs"), "sáo"); // sạ + s → sáo (dot→acute)
    assert_eq!(tt("saojr"), "sảo"); // sạo + r → sảo (dot→hook)
    assert_eq!(tt("hoasf"), "hòa"); // hóa + f → hòa (acute→grave, traditional on o)
    assert_eq!(tt("toansr"), "toản"); // toán + r → toản (acute→hook)
}
#[test]
fn teipvni_tone_replace() {
    assert_eq!(tv("saosf"), "sào"); // Telex acute→grave in combined mode
    assert_eq!(tv("sao1f"), "sào"); // VNI acute + Telex grave
}

// ── Double-vowel: merge once, unmerge once, then one-shot ───────
#[test]
fn telex_double_vowel_toggle() {
    assert_eq!(tt("aa"), "â");
    assert_eq!(tt("aaa"), "aa"); // unmerge once
    assert_eq!(tt("aaaa"), "aaa"); // no re-merge, plain a's after
    assert_eq!(tt("ee"), "ê");
    assert_eq!(tt("eee"), "ee");
    assert_eq!(tt("eeee"), "eee"); // no re-merge
    assert_eq!(tt("oo"), "ô");
    assert_eq!(tt("ooo"), "oo");
    assert_eq!(tt("oooo"), "ooo");
    assert_eq!(tt("roo"), "rô");
    assert_eq!(tt("rooot"), "root"); // oo→ô, ooo→oo, t
}

// ── Double-vowel across y/u (vay+a→vây) ────────────────────────
#[test]
fn telex_double_vowel_across_y() {
    assert_eq!(tt("vaya"), "vây");
    assert_eq!(tt("vayaj"), "vậy");
    assert_eq!(tt("vayas"), "vấy");
    assert_eq!(tt("vayaf"), "vầy");
    assert_eq!(tt("mayas"), "mấy");
    assert_eq!(tt("dayaj"), "dậy");
    assert_eq!(tt("quaya"), "quây");
    assert_eq!(tt("quayar"), "quẩy");
    assert_eq!(tt("saua"), "sâu");
    assert_eq!(tt("sauas"), "sấu");
    assert_eq!(tt("dauaf"), "dầu");
    assert_eq!(tt("aay"), "ây");
}

// ── Double-vowel on a hooked vowel swaps hook↔circumflex ───────
#[test]
fn telex_double_vowel_swap() {
    assert_eq!(tt("lawsma"), "lấm");
    assert_eq!(t("lawsma"), "lấm");
    assert_eq!(tt("awsa"), "ấ");
    assert_eq!(tt("luowjco"), "luộc");
    assert_eq!(tv("lawsma"), "lấm");
    assert_eq!(tt("lawsmaa"), "láma");
}

#[test]
fn telex_roof_crossing() {
    assert_eq!(tt("oio"), "ôi");
    assert_eq!(t("oio"), "ôi");
    assert_eq!(tt("ddoio"), "đôi");
    assert_eq!(tt("đoio"), "đôi");
    assert_eq!(tt("doio"), "dôi");
    assert_eq!(tt("oiof"), "ồi");
    assert_eq!(tt("uoio"), "uôi");
    assert_eq!(tt("uoiof"), "uồi");
    assert_eq!(tt("owio"), "ôi");
    assert_eq!(tt("uowio"), "uôi");
    assert_eq!(tv("oio"), "ôi");
    assert_eq!(tt("aia"), "aia");
    assert_eq!(tt("eie"), "eie");
    assert_eq!(tt("vaya"), "vây");
    assert_eq!(tt("saua"), "sâu");
    assert_eq!(tt("eue"), "êu");
    assert_eq!(tt("uouo"), "uouo");
    assert_eq!(tt("oyo"), "oyo");
}

// ── No crossing over consonants that can't close a syllable ──────
#[test]
fn telex_no_crossing_over_invalid_finals() {
    // The delayed-roof merge crossed ANY trailing consonant: "ava" →
    // "âv", and the aaa-unmerge round-trip then turned "avata" into
    // "avta" ("avatar" → "avtar").  Merges across trailing chars now
    // require the result to be a valid Vietnamese syllable.
    assert_eq!(t("ava"), "ava");
    assert_eq!(tt("ava"), "ava");
    assert_eq!(t("avat"), "avat");
    assert_eq!(t("avata"), "avata");
    assert_eq!(t("eve"), "eve");
    assert_eq!(t("ovo"), "ovo");
    assert_eq!(t("lava"), "lava");
    assert_eq!(t("bava"), "bava");
    // Intended delayed-roof crossings keep working.
    assert_eq!(tt("nhana"), "nhân");
    assert_eq!(tt("khanas"), "khấn");
    assert_eq!(t("chata"), "chât");
    assert_eq!(tt("lawsma"), "lấm");
    // TeipVni copy of the loop has the same gate.
    assert_eq!(tv("avata"), "avata");
    assert_eq!(tv("nhana"), "nhân");
    assert_eq!(tv("lawsma"), "lấm");
}

#[test]
fn telex_w_toggle() {
    assert_eq!(tt("w"), "ư");
    assert_eq!(tt("ww"), "w");
    assert_eq!(tt("www"), "ww");
    assert_eq!(tt("wws"), "ws");
    assert_eq!(tt("wwayland"), "wayland");
    assert_eq!(tt("wwindow"), "window");
}
#[test]
fn telex_w_toggle_regular() {
    assert_eq!(tt("aw"), "ă"); // a+w → ă
    assert_eq!(tt("aww"), "aw"); // ă+w → a + literal w → aw
    assert_eq!(tt("ow"), "ơ"); // o+w → ơ
    assert_eq!(tt("oww"), "ow"); // ơ+w → o + literal w → ow
    assert_eq!(tt("uw"), "ư"); // u+w → ư
    assert_eq!(tt("uww"), "uw"); // ư+w → u + literal w → uw
    assert_eq!(tt("ew"), "ew");
    assert_eq!(tt("uow"), "ươ"); // u+o+w → ươ
    assert_eq!(tt("uoww"), "uow"); // ươ+w → uo + literal w → uow
                                   // Triple-w: one-shot after toggle (like aa→â, aaa→aa, aaaa→aaa)
    assert_eq!(tt("owww"), "oww"); // ơ→o toggle off once, then literal w's
    assert_eq!(tt("uowww"), "uoww"); // ươ→uo toggle off once, then literal w's
                                     // uu + w → ưu (horn on first u of cluster, matches Unikey Windows)
    assert_eq!(tt("uuw"), "ưu");
    assert_eq!(tt("uuww"), "uuw"); // 2nd w: toggle ưu→uu + literal w → uuw
    assert_eq!(tt("uuws"), "ứu"); // uuw + acute
}

// ── w-target tests: w applies to last modifiable vowel ──────────
#[test]
fn telex_w_target() {
    // toi+w: w modifies 'o' (last modifiable), not 'i'
    assert_eq!(tt("toiw"), "tơi");
    assert_eq!(tt("toiws"), "tới"); // toi + w + sắc → tới
    assert_eq!(tt("toiwf"), "tời"); // toi + w + huyền → tời
    assert_eq!(tt("toiwr"), "tởi"); // toi + w + hỏi → tởi
    assert_eq!(tt("toiwj"), "tợi"); // toi + w + nặng → tợi
                                    // nguoi + w + f = người (w→ơ on o, uow→ươ, f→huyền on ư)
    assert_eq!(tt("nguoiwf"), "người");
    assert_eq!(tt("nguoiws"), "ngưới");
    // muoi + w + f = mười
    assert_eq!(tt("muoiwf"), "mười");
    // tuoi + w + s = tưới
    assert_eq!(tt("tuoiws"), "tưới");
    // "tuổi" correctly typed as tuooir (oo→ô)
    assert_eq!(tt("tuooir"), "tuổi");
    assert_eq!(tt("tuooif"), "tuồi");
}
#[test]
fn telex_toan() {
    // "toàn" has trailing consonant → tone on 2nd vowel always
    assert_eq!(tt("toanf"), "toàn");
    assert_eq!(t("toanf"), "toàn");
    assert_eq!(tt("hoanf"), "hoàn");
    assert_eq!(t("hoanf"), "hoàn");
    // open diphthong oa/oe/uy: always 2nd vowel
    // òa typed as ofa (tone between vowels), oà typed as oaf (tone after)
    assert_eq!(t("oaf"), "oà"); // tone after all vowels → 2nd
    assert_eq!(t("ofa"), "òa"); // tone between vowels → 1st
    assert_eq!(tt("oaf"), "òa"); // traditional: tone on 1st vowel
    assert_eq!(tt("ofa"), "òa"); // tone between vowels → 1st (typing order)
}

// ── TeipVni (combined Telex + VNI) tests ─────────────────────────
fn tv(s: &str) -> String {
    convert_teip_vni(s, false, true)
}

#[test]
fn teipvni_telex_words() {
    assert_eq!(tv("vieejt"), "việt");
    assert_eq!(tv("dd"), "đ");
    assert_eq!(tv("aa"), "â");
    assert_eq!(tv("aw"), "ă");
    assert_eq!(tv("ee"), "ê");
    assert_eq!(tv("oo"), "ô");
    assert_eq!(tv("ow"), "ơ");
    assert_eq!(tv("uw"), "ư");
    assert_eq!(tv("uow"), "ươ");
    assert_eq!(tv("w"), "ư");
}
#[test]
fn teipvni_vni_marks() {
    assert_eq!(tv("a6"), "â");
    assert_eq!(tv("a8"), "ă");
    assert_eq!(tv("e6"), "ê");
    assert_eq!(tv("o6"), "ô");
    assert_eq!(tv("o7"), "ơ");
    assert_eq!(tv("u7"), "ư");
    assert_eq!(tv("uo7"), "ươ");
    assert_eq!(tv("u7o7"), "ươ");
    assert_eq!(tv("thuo73"), "thuở");
    assert_eq!(tv("thu7o73"), "thuở");
    assert_eq!(tv("huo7"), "huơ");
    assert_eq!(tv("hu77o7"), "huơ");
    assert_eq!(tv("thu77o73"), "thuở");
    assert_eq!(tv("THU77O73"), "THUỞ");
    assert_eq!(tv("u77"), "u");
    assert_eq!(tv("u777"), "u7");
    assert_eq!(tv("o77"), "o");
    assert_eq!(tv("uo77"), "uo");
    assert_eq!(tv("d9"), "đ");
}
#[test]
fn teipvni_numbers() {
    // VNI tones
    assert_eq!(tv("qua1"), "quá");
    assert_eq!(tv("gia1"), "giá");
    assert_eq!(tv("vie65t"), "việt");
    assert_eq!(tv("tie61ng"), "tiếng");
}
#[test]
fn teipvni_mixed() {
    // Mix Telex and VNI in same stream
    assert_eq!(tv("vie6t"), "viêt"); // VNI circumflex + Telex
    assert_eq!(tv("vie6ts"), "viết"); // VNI circumflex + Telex tone
    assert_eq!(tv("tie6ngs"), "tiếng");
}
#[test]
fn teipvni_early_tone_removal() {
    // pre-coda cases with both vni 0 and telex z
    assert_eq!(tv("ti1e60"), "tiê");
    assert_eq!(tv("ti1e6z"), "tiê");
    assert_eq!(tv("tie1e0"), "tiê");
    assert_eq!(tv("tiseez"), "tiê");
    assert_eq!(tv("to1a60"), "toâ");
    assert_eq!(tv("tu1o70"), "tươ");
    assert_eq!(tv("tu1o7z"), "tươ");
    assert_eq!(convert_teip_vni("ho1a0", true, true), "hoa");
    assert_eq!(convert_teip_vni("ho1az", true, true), "hoa");

    // coda and partial/invalid coda cases
    assert_eq!(tv("to1an0"), "toan");
    assert_eq!(tv("hoa1n0"), "hoan");
    assert_eq!(tv("ti1e6n0"), "tiên");
    assert_eq!(tv("ti1enz"), "tien");
    assert_eq!(tv("ba1k0"), "bak");
    assert_eq!(tv("ba1kz"), "bak");
    assert_eq!(tv("to1ak0"), "toak");
    assert_eq!(tv("to1akz"), "toak");

    // literal 0/z remains when no vowel carries tone
    assert_eq!(tv("0"), "0");
    assert_eq!(tv("z"), "z");
    assert_eq!(tv("a0"), "a0");
    assert_eq!(tv("ja10"), "ja10");
    assert_eq!(tv("ti1e600"), "tiê0");
    assert_eq!(tv("ti1e6zz"), "tiêz");
    assert_eq!(convert_teip_vni("win10", false, false), "win10");
    assert_eq!(tv("win10"), "ưin");
}

// ── VIQR tests ──────────────────────────────────────────────────
fn viqr(s: &str) -> String {
    convert_viqr(s)
}

#[test]
fn viqr_marks() {
    assert_eq!(viqr("a^"), "â");
    assert_eq!(viqr("a("), "ă");
    assert_eq!(viqr("e^"), "ê");
    assert_eq!(viqr("o^"), "ô");
    assert_eq!(viqr("o+"), "ơ");
    assert_eq!(viqr("u+"), "ư");
    assert_eq!(viqr("dd"), "đ");
}
#[test]
fn viqr_tones() {
    assert_eq!(viqr("a'"), "á");
    assert_eq!(viqr("a`"), "à");
    assert_eq!(viqr("a?"), "ả");
    assert_eq!(viqr("a~"), "ã");
    assert_eq!(viqr("a."), "ạ");
}
#[test]
fn viqr_words() {
    assert_eq!(viqr("vie^'t"), "viết");
    assert_eq!(viqr("nu+o+'c"), "nước");
    assert_eq!(viqr("ngu+o+`i"), "người");
}
#[test]
fn viqr_dd() {
    assert_eq!(viqr("dd"), "đ");
    assert_eq!(viqr("DD"), "Đ");
}
#[test]
fn viqr_english() {
    assert_eq!(viqr("hello"), "hello");
}

#[test]
fn full_parity() {
    // This test verifies full parity for all 73 reference cases.
    // traditional settings: modern=false (traditional tone placement), short_w=true

    struct Case {
        input: &'static str,
        expected: &'static str,
        method: u8,
    }
    // method: 1=Telex, 2=VNI, 3=VIQR, 4=TeipVni
    let cases = [
        // ── Telex ──
        Case {
            input: "dd",
            expected: "đ",
            method: 1,
        },
        Case {
            input: "DD",
            expected: "Đ",
            method: 1,
        },
        Case {
            input: "Dd",
            expected: "Đ",
            method: 1,
        },
        Case {
            input: "dD",
            expected: "Đ",
            method: 1,
        },
        Case {
            input: "aa",
            expected: "â",
            method: 1,
        },
        Case {
            input: "aw",
            expected: "ă",
            method: 1,
        },
        Case {
            input: "ee",
            expected: "ê",
            method: 1,
        },
        Case {
            input: "ew",
            expected: "ew", // ew no longer → ê (use ee)
            method: 1,
        },
        Case {
            input: "oo",
            expected: "ô",
            method: 1,
        },
        Case {
            input: "ow",
            expected: "ơ",
            method: 1,
        },
        Case {
            input: "uw",
            expected: "ư",
            method: 1,
        },
        Case {
            input: "uow",
            expected: "ươ",
            method: 1,
        },
        Case {
            input: "w",
            expected: "ư",
            method: 1,
        },
        Case {
            input: "W",
            expected: "Ư",
            method: 1,
        },
        Case {
            input: "wn",
            expected: "ưn",
            method: 1,
        },
        Case {
            input: "ws",
            expected: "ứ",
            method: 1,
        },
        Case {
            input: "wf",
            expected: "ừ",
            method: 1,
        },
        Case {
            input: "aws",
            expected: "ắ",
            method: 1,
        },
        Case {
            input: "aas",
            expected: "ấ",
            method: 1,
        },
        Case {
            input: "ees",
            expected: "ế",
            method: 1,
        },
        Case {
            input: "oos",
            expected: "ố",
            method: 1,
        },
        Case {
            input: "ows",
            expected: "ớ",
            method: 1,
        },
        Case {
            input: "uws",
            expected: "ứ",
            method: 1,
        },
        Case {
            input: "chaof",
            expected: "chào",
            method: 1,
        },
        Case {
            input: "vieejt",
            expected: "việt",
            method: 1,
        },
        Case {
            input: "tieengs",
            expected: "tiếng",
            method: 1,
        },
        Case {
            input: "quas",
            expected: "quá",
            method: 1,
        },
        Case {
            input: "gias",
            expected: "giá",
            method: 1,
        },
        Case {
            input: "xin",
            expected: "xin",
            method: 1,
        },
        Case {
            input: "tooi",
            expected: "tôi",
            method: 1,
        },
        Case {
            input: "laf",
            expected: "là",
            method: 1,
        },
        Case {
            input: "cos",
            expected: "có",
            method: 1,
        },
        Case {
            input: "khoong",
            expected: "không",
            method: 1,
        },
        Case {
            input: "Vieetj",
            expected: "Việt",
            method: 1,
        },
        Case {
            input: "toans",
            expected: "toán",
            method: 1,
        },
        Case {
            input: "hoaf",
            expected: "hòa",
            method: 1,
        },
        Case {
            input: "thowif",
            expected: "thời",
            method: 1,
        },
        Case {
            input: "cuar",
            expected: "của",
            method: 1,
        },
        Case {
            input: "gif",
            expected: "gì",
            method: 1,
        },
        Case {
            input: "giowf",
            expected: "giờ",
            method: 1,
        },
        Case {
            input: "gioir",
            expected: "giỏi",
            method: 1,
        },
        Case {
            input: "cuowcs",
            expected: "cước",
            method: 1,
        },
        Case {
            input: "dduwowcj",
            expected: "được",
            method: 1,
        },
        Case {
            input: "nguwowif",
            expected: "người",
            method: 1,
        },
        Case {
            input: "asz",
            expected: "a",
            method: 1,
        },
        Case {
            input: "hello",
            expected: "hello",
            method: 1,
        },
        Case {
            input: "hoanf",
            expected: "hoàn",
            method: 1,
        },
        Case {
            input: "huyeenf",
            expected: "huyền",
            method: 1,
        },
        Case {
            input: "nguyeexn",
            expected: "nguyễn",
            method: 1,
        },
        Case {
            input: "ngoaif",
            expected: "ngoài",
            method: 1,
        },
        Case {
            input: "thuowngf",
            expected: "thường",
            method: 1,
        },
        // ── VNI ──
        Case {
            input: "d9",
            expected: "đ",
            method: 2,
        },
        Case {
            input: "a6",
            expected: "â",
            method: 2,
        },
        Case {
            input: "a8",
            expected: "ă",
            method: 2,
        },
        Case {
            input: "e6",
            expected: "ê",
            method: 2,
        },
        Case {
            input: "o6",
            expected: "ô",
            method: 2,
        },
        Case {
            input: "o7",
            expected: "ơ",
            method: 2,
        },
        Case {
            input: "u7",
            expected: "ư",
            method: 2,
        },
        Case {
            input: "uo7",
            expected: "ươ",
            method: 2,
        },
        Case {
            input: "vie65t",
            expected: "việt",
            method: 2,
        },
        Case {
            input: "tie61ng",
            expected: "tiếng",
            method: 2,
        },
        Case {
            input: "qua1",
            expected: "quá",
            method: 2,
        },
        Case {
            input: "gia1",
            expected: "giá",
            method: 2,
        },
        // ── TeipVni ──
        Case {
            input: "vie61t",
            expected: "viết",
            method: 4,
        },
        Case {
            input: "vieejt",
            expected: "việt",
            method: 4,
        },
        Case {
            input: "tie61ng",
            expected: "tiếng",
            method: 4,
        },
        Case {
            input: "a6",
            expected: "â",
            method: 4,
        },
        Case {
            input: "dd",
            expected: "đ",
            method: 4,
        },
        // ── VIQR ──
        Case {
            input: "dd",
            expected: "đ",
            method: 3,
        },
        Case {
            input: "DD",
            expected: "Đ",
            method: 3,
        },
        Case {
            input: "vie^'t",
            expected: "viết",
            method: 3,
        },
        Case {
            input: "nu+o+'c",
            expected: "nước",
            method: 3,
        },
        Case {
            input: "ngu+o+`i",
            expected: "người",
            method: 3,
        },
    ];

    let mut failures = Vec::new();
    for c in &cases {
        let result = match c.method {
            1 => convert_telex(c.input, false, true),
            2 => convert_vni(c.input, false, true),
            3 => convert_viqr(c.input),
            4 => convert_teip_vni(c.input, false, true),
            _ => unreachable!(),
        };
        if result != c.expected {
            failures.push(format!(
                "[m{}] '{}' -> '{}' (expected '{}')",
                c.method, c.input, result, c.expected
            ));
        }
    }
    assert!(
        failures.is_empty(),
        "{} full parity failures:\n{}",
        failures.len(),
        failures.join("\n")
    );
}

#[test]
fn comprehensive_vietnamese() {
    // Comprehensive test covering all Vietnamese syllable patterns.
    // Uses traditional settings: modern=false, short_w=true.
    // method: 1=Telex, 2=VNI, 3=VIQR, 4=TeipVni.
    // Method 0 = Telex (traditional) for brevity.

    let cases: &[(&str, &str, u8)] = &[
        // single vowels
        ("as", "á", 1),
        ("af", "à", 1),
        ("ar", "ả", 1),
        ("ax", "ã", 1),
        ("aj", "ạ", 1),
        ("es", "é", 1),
        ("ef", "è", 1),
        ("er", "ẻ", 1),
        ("ex", "ẽ", 1),
        ("ej", "ẹ", 1),
        ("is", "í", 1),
        ("if", "ì", 1),
        ("ir", "ỉ", 1),
        ("ix", "ĩ", 1),
        ("ij", "ị", 1),
        ("os", "ó", 1),
        ("of", "ò", 1),
        ("or", "ỏ", 1),
        ("ox", "õ", 1),
        ("oj", "ọ", 1),
        ("us", "ú", 1),
        ("uf", "ù", 1),
        ("ur", "ủ", 1),
        ("ux", "ũ", 1),
        ("uj", "ụ", 1),
        ("ys", "ý", 1),
        ("yf", "ỳ", 1),
        ("yr", "ỷ", 1),
        ("yx", "ỹ", 1),
        ("yj", "ỵ", 1),
        // ═══ MARKED VOWELS (breve/circumflex/horn) + tones ═══
        // ă = aw
        ("aw", "ă", 1),
        ("aws", "ắ", 1),
        ("awf", "ằ", 1),
        ("awr", "ẳ", 1),
        ("awx", "ẵ", 1),
        ("awj", "ặ", 1),
        // â = aa
        ("aa", "â", 1),
        ("aas", "ấ", 1),
        ("aaf", "ầ", 1),
        ("aar", "ẩ", 1),
        ("aax", "ẫ", 1),
        ("aaj", "ậ", 1),
        // ê = ee / ew
        ("ee", "ê", 1),
        ("ees", "ế", 1),
        ("eef", "ề", 1),
        ("eer", "ể", 1),
        ("eex", "ễ", 1),
        ("eej", "ệ", 1),
        // ew no longer → ê (use ee for circumflex)
        // tone keys still apply: e+w+s → éw (tone on e, w literal)
        ("ew", "ew", 1),
        ("ews", "éw", 1),
        ("ewf", "èw", 1),
        ("ewr", "ẻw", 1),
        // ô = oo
        ("oo", "ô", 1),
        ("oos", "ố", 1),
        ("oof", "ồ", 1),
        ("oor", "ổ", 1),
        ("oox", "ỗ", 1),
        ("ooj", "ộ", 1),
        // ơ = ow
        ("ow", "ơ", 1),
        ("ows", "ớ", 1),
        ("owf", "ờ", 1),
        ("owr", "ở", 1),
        ("owx", "ỡ", 1),
        ("owj", "ợ", 1),
        // ư = uw
        ("uw", "ư", 1),
        ("uws", "ứ", 1),
        ("uwf", "ừ", 1),
        ("uwr", "ử", 1),
        ("uwx", "ữ", 1),
        ("uwj", "ự", 1),
        // ═══ dd → đ ═══
        ("dd", "đ", 1),
        // ═══ STANDALONE w → ư ═══
        ("w", "ư", 1),
        ("ws", "ứ", 1),
        ("wf", "ừ", 1),
        ("wr", "ử", 1),
        ("wx", "ữ", 1),
        ("wj", "ự", 1),
        ("wn", "ưn", 1),
        ("wt", "ưt", 1),
        // diphthongs closed
        // ai, ao, au
        ("ais", "ái", 1),
        ("aif", "ài", 1),
        ("air", "ải", 1),
        ("aix", "ãi", 1),
        ("aij", "ại", 1),
        ("aos", "áo", 1),
        ("aof", "ào", 1),
        ("aor", "ảo", 1),
        ("aox", "ão", 1),
        ("aoj", "ạo", 1),
        ("aus", "áu", 1),
        ("auf", "àu", 1),
        ("aur", "ảu", 1),
        ("aux", "ãu", 1),
        ("auj", "ạu", 1),
        // ây, ay
        ("aays", "ấy", 1),
        ("aayf", "ầy", 1),
        ("aayr", "ẩy", 1),
        ("aayx", "ẫy", 1),
        ("aayj", "ậy", 1),
        ("ays", "áy", 1),
        ("ayf", "ày", 1),
        ("ayr", "ảy", 1),
        ("ayx", "ãy", 1),
        ("ayj", "ạy", 1),
        // eo, êu
        ("eos", "éo", 1),
        ("eof", "èo", 1),
        ("eor", "ẻo", 1),
        ("eox", "ẽo", 1),
        ("eoj", "ẹo", 1),
        ("eeus", "ếu", 1),
        ("eeuf", "ều", 1),
        ("eeur", "ểu", 1),
        ("eeux", "ễu", 1),
        ("eeuj", "ệu", 1),
        // oi, ôi, ơi, ui, ưi, ưu
        ("ois", "ói", 1),
        ("oif", "òi", 1),
        ("oir", "ỏi", 1),
        ("oix", "õi", 1),
        ("oij", "ọi", 1),
        ("oois", "ối", 1),
        ("ooif", "ồi", 1),
        ("ooir", "ổi", 1),
        ("ooix", "ỗi", 1),
        ("ooij", "ội", 1),
        ("owis", "ới", 1),
        ("owif", "ời", 1),
        ("owir", "ởi", 1),
        ("owix", "ỡi", 1),
        ("owij", "ợi", 1),
        ("uis", "úi", 1),
        ("uif", "ùi", 1),
        ("uir", "ủi", 1),
        ("uix", "ũi", 1),
        ("uij", "ụi", 1),
        ("uwis", "ứi", 1),
        ("uwif", "ừi", 1),
        ("uwir", "ửi", 1),
        ("uwix", "ữi", 1),
        ("uwij", "ựi", 1),
        ("uwus", "ứu", 1),
        ("uwuf", "ừu", 1),
        ("uwur", "ửu", 1),
        ("uwux", "ữu", 1),
        // oa, oe, uy closed
        ("oans", "oán", 1),
        ("oanf", "oàn", 1),
        ("oanr", "oản", 1),
        ("oanx", "oãn", 1),
        ("oanj", "oạn", 1),
        ("oats", "oát", 1),
        ("oatf", "oàt", 1),
        ("oatr", "oảt", 1),
        ("oens", "oén", 1),
        ("oenf", "oèn", 1),
        ("uyns", "uýn", 1),
        ("uynf", "uỳn", 1),
        ("uynr", "uỷn", 1),
        // oa, oe, uy open
        ("oas", "óa", 1),
        ("oaf", "òa", 1),
        ("oar", "ỏa", 1),
        ("oax", "õa", 1),
        ("oaj", "ọa", 1),
        ("oes", "óe", 1),
        ("oef", "òe", 1),
        ("uys", "úy", 1),
        ("uyf", "ùy", 1),
        ("uyr", "ủy", 1),
        ("uyx", "ũy", 1),
        ("uyj", "ụy", 1),
        // TRIPHTHONGS
        // oai, oay (tone on middle vowel)
        ("oais", "oái", 1),
        ("oaif", "oài", 1),
        ("oair", "oải", 1),
        ("oaix", "oãi", 1),
        ("oaij", "oại", 1),
        ("oays", "oáy", 1),
        ("oayf", "oày", 1),
        ("oayr", "oảy", 1),
        ("oayx", "oãy", 1),
        ("oayj", "oạy", 1),
        // uây (tone on middle vowel â)
        ("uaays", "uấy", 1),
        ("uaayf", "uầy", 1),
        ("uaayr", "uẩy", 1),
        ("uaayx", "uẫy", 1),
        ("uaayj", "uậy", 1),
        // uyê (tone on ê)
        ("uyeef", "uyề", 1),
        ("uyees", "uyế", 1),
        ("uyeer", "uyể", 1),
        ("uyeex", "uyễ", 1),
        ("uyeej", "uyệ", 1),
        // iê, yê
        ("ieef", "iề", 1),
        ("iees", "iế", 1),
        ("ieer", "iể", 1),
        ("ieex", "iễ", 1),
        ("ieej", "iệ", 1),
        ("yeef", "yề", 1),
        ("yees", "yế", 1),
        ("yeer", "yể", 1),
        ("yeex", "yễ", 1),
        ("yeej", "yệ", 1),
        // uôi = u + ô + i (oo→ô, tone on ô which has variant≠0)
        ("uoois", "uối", 1),
        ("uooif", "uồi", 1),
        ("uooir", "uổi", 1),
        ("uooix", "uỗi", 1),
        ("uooij", "uội", 1),
        // ươi = u + ơ + i (w targets o, uow spread → ươ, tone on ơ which has variant≠0)
        ("uoiws", "ưới", 1),
        ("uoiwf", "ười", 1),
        ("uoiwr", "ưởi", 1),
        ("uoiwx", "ưỡi", 1),
        ("uoiwj", "ượi", 1),
        // ═══ GI / QU initial consonant digraphs ═══
        ("gif", "gì", 1),
        ("gis", "gí", 1),
        ("gir", "gỉ", 1),
        ("gix", "gĩ", 1),
        ("gij", "gị", 1),
        ("gias", "giá", 1),
        ("giaf", "già", 1),
        ("giar", "giả", 1),
        ("giax", "giã", 1),
        ("giaj", "giạ", 1),
        ("gioir", "giỏi", 1),
        ("gioif", "giòi", 1),
        ("giois", "giói", 1),
        ("quas", "quá", 1),
        ("quaf", "quà", 1),
        ("quar", "quả", 1),
        ("quax", "quã", 1),
        ("quaj", "quạ", 1),
        ("quys", "quý", 1),
        ("quyf", "quỳ", 1),
        ("quyr", "quỷ", 1),
        ("quyx", "quỹ", 1),
        ("quyj", "quỵ", 1),
        // ═══ REAL WORDS ═══
        ("chaof", "chào", 1),
        ("vieejt", "việt", 1),
        ("tieengs", "tiếng", 1),
        ("khoong", "không", 1),
        ("cuar", "của", 1),
        ("cuowcs", "cước", 1),
        ("dduwowcj", "được", 1),
        ("nguwowif", "người", 1),
        ("thuowngf", "thường", 1),
        ("hoanf", "hoàn", 1),
        ("huyeenf", "huyền", 1),
        ("nguyeexn", "nguyễn", 1),
        ("ngoaif", "ngoài", 1),
        ("ngoafi", "ngoài", 1),
        ("vaya", "vây", 1),
        ("vayaj", "vậy", 1),
        ("vayas", "vấy", 1),
        ("mayas", "mấy", 1),
        // Double-vowel across consonant: nhan+a→nhân, khan+a→khân
        ("nhana", "nhân", 1),
        ("khanas", "khấn", 1),
        ("nhanaa", "nhana", 1),
        ("toans", "toán", 1),
        ("thowif", "thời", 1),
        ("xin", "xin", 1),
        ("tooi", "tôi", 1),
        ("laf", "là", 1),
        ("cos", "có", 1),
        ("banj", "bạn", 1),
        ("minhf", "mình", 1),
        ("nawm", "năm", 1),
        ("thangs", "tháng", 1),
        ("truwowngf", "trường", 1),
        ("luaatj", "luật", 1),
        // ═══ dd ACROSS CHARACTERS (Unikey-compatible) ═══
        ("dad", "đa", 1),
        ("DAD", "ĐA", 1),
        ("Dad", "Đa", 1),
        ("dda", "đa", 1),
        ("dadf", "đà", 1),
        ("dads", "đá", 1),
        ("dadr", "đả", 1),
        ("dadx", "đã", 1),
        ("dadj", "đạ", 1),
        // Toggle only for non-consecutive d's; at most one đ
        ("dadd", "dad", 1),
        // Consecutive d's after first đ: all literal
        ("ddd", "dd", 1),
        ("dddd", "ddd", 1),
        // ═══ CONSONANT CLUSTERS ═══
        ("nhas", "nhá", 1),
        ("nghir", "nghỉ", 1),
        ("gheps", "ghép", 1),
        ("truws", "trứ", 1),
        ("thas", "thá", 1),
        ("phos", "phó", 1),
        ("khas", "khá", 1),
        ("chays", "cháy", 1),
        ("ngays", "ngáy", 1),
        // ═══ FINAL CONSONANT VARIETY ═══
        ("ddejp", "đẹp", 1),
        ("maats", "mất", 1),
        ("bacs", "bác", 1),
        ("ngachs", "ngách", 1),
        ("banhf", "bành", 1),
        ("tins", "tín", 1),
        ("metj", "mẹt", 1),
        // ═══ z (tone removal) ═══
        ("asz", "a", 1),
        ("awsjz", "ă", 1),
        ("aasz", "â", 1),
        // ═══ ENGLISH PASS-THROUGH (words without Telex tone/mark keys s/f/r/x/j/w/z) ═══
        ("hello", "hello", 1),
        ("bacon", "bacon", 1),
        ("thing", "thing", 1),
        ("climb", "climb", 1),
        // ═══ CAPITALIZATION ═══
        ("As", "Á", 1),
        ("Af", "À", 1),
        ("Aas", "Ấ", 1),
        ("Aws", "Ắ", 1),
        ("Dd", "Đ", 1),
        ("DD", "Đ", 1),
        ("W", "Ư", 1),
        ("Ws", "Ứ", 1),
        ("Vieetj", "Việt", 1),
        ("Tooi", "Tôi", 1),
        // ═══ VNI method ═══
        ("d9", "đ", 2),
        ("a6", "â", 2),
        ("a8", "ă", 2),
        ("e6", "ê", 2),
        ("o6", "ô", 2),
        ("o7", "ơ", 2),
        ("u7", "ư", 2),
        ("uo7", "ươ", 2),
        ("vie65t", "việt", 2),
        ("tie61ng", "tiếng", 2),
        ("qua1", "quá", 2),
        ("gia1", "giá", 2),
        // ═══ TeipVni combined ═══
        ("vie61t", "viết", 4),
        ("vieejt", "việt", 4),
        ("tie61ng", "tiếng", 4),
        ("a6", "â", 4),
        ("dd", "đ", 4),
        // ═══ VIQR method ═══
        ("dd", "đ", 3),
        ("DD", "Đ", 3),
        ("vie^'t", "viết", 3),
        ("nu+o+'c", "nước", 3),
        ("ngu+o+`i", "người", 3),
    ];

    let mut failures = Vec::new();
    for &(input, expected, method) in cases {
        let result = match method {
            1 => convert_telex(input, false, true),
            2 => convert_vni(input, false, true),
            3 => convert_viqr(input),
            4 => convert_teip_vni(input, false, true),
            _ => unreachable!(),
        };
        if result != expected {
            failures.push(format!(
                "[m{}] '{}' -> '{}' (expected '{}')",
                method, input, result, expected
            ));
        }
    }
    assert!(
        failures.is_empty(),
        "{} comprehensive failures (traditional mode):\n{}",
        failures.len(),
        failures.join("\n")
    );
}

#[test]
fn delayed_initial_roof_accepts_dictionary_words_and_releases_english() {
    for convert in [t, tv] {
        for (keys, expected) in [
            ("ama", "âm"),
            ("Ama", "Âm"),
            ("AMA", "ÂM"),
            ("ana", "ân"),
            ("eme", "êm"),
            ("ene", "ên"),
            ("omo", "ôm"),
            ("ono", "ôn"),
            ("anar", "ẩn"),
            ("Anar", "Ẩn"),
            ("anas", "ấn"),
            ("amaf", "ầm"),
            ("onor", "ổn"),
            ("omos", "ốm"),
            ("anra", "ẩn"),
            ("anars", "ấn"),
            ("anarz", "ân"),
            ("emer", "ểm"),
            ("ener", "ển"),
            ("enger", "ểng"),
        ] {
            assert_eq!(convert(keys), expected, "{keys}");
        }
        for word in [
            "amaz", "amazing", "amateur", "anal", "enem", "ava", "avatar", "avata", "anarchy",
            "analyst", "analysis", "analyze", "amazon", "enemy", "anatomy",
        ] {
            assert_eq!(convert(word), word, "{word}");
        }
    }
}

#[test]
fn unmatched_vni_digits_are_literal() {
    for convert in [vt, tv] {
        for word in ["9", "1999", "abc9", "d99"] {
            assert_eq!(convert(word), if word == "d99" { "đ9" } else { word });
        }
        assert_eq!(convert("version9"), format!("{}9", convert("version")));
        assert_eq!(convert("d9"), "đ");
    }
}

#[test]
fn closed_o_to_horn_preserves_tone_and_case() {
    for convert in [t, tv] {
        for (raw, expected) in [
            ("oongw", "ưng"),
            ("coongw", "cưng"),
            ("Coongws", "Cứng"),
            ("ddoongfw", "đừng"),
            ("DDOONGWF", "ĐỪNG"),
            ("oocsw", "ức"),
            ("coongjw", "cựng"),
            ("coongjws", "cứng"),
            ("luoongw", "lương"),
            ("poongw", "pơng"),
            ("oow", "ơ"),
            ("congw", "cơng"),
            ("coongww", "coongw"),
        ] {
            assert_eq!(convert(raw), expected, "{raw}");
        }
    }
    for convert in [vt, tv] {
        for (raw, expected) in [("o6ng7", "ưng"), ("d9o6ng27", "đừng"), ("o6c17", "ức")] {
            assert_eq!(convert(raw), expected, "{raw}");
        }
    }
}
