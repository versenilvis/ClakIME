# Changelog

All notable changes to this project are documented in this file.

## [v0.11.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.11.1) - 2027-01-01

### Bug fixes

- Preserve held Shift in Fcitx5 and validate uppercase Telex syllables ([b111b5](https://github.com/versenilvis/ClakIME/commit/b111b5b2841edde107ee5c28587d7dd44367df1e))

## [v0.11.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.11.0) - 2026-12-31

### Bug fixes

- Keep adaptive replacement delays in Codex chat ([61952d](https://github.com/versenilvis/ClakIME/commit/61952d664c99cf4c976c8b374f3c1c022776a221))
- Avoid false browser, site and editor detection ([4b34cf](https://github.com/versenilvis/ClakIME/commit/4b34cfafb7bd9719e5a73afb81d66840e86871da))
- Parse quoted Hyprland titles and distinguish X replies from the Ardia address bar ([1b9d69](https://github.com/versenilvis/ClakIME/commit/1b9d69aba9a28cda226f8e0d007de23c154fa049))
- Isolate adaptive pacing for Google Docs canvas editors ([8cdf07](https://github.com/versenilvis/ClakIME/commit/8cdf07334b6388871eff25da0a3f774af97b1eea))
- Preserve English double d sequences with Telex free marking ([48b793](https://github.com/versenilvis/ClakIME/commit/48b79372888fd956cdc8548e6598dcc3a984e856))
- Distinguish Claude editors and isolate their adaptive pacing ([31c198](https://github.com/versenilvis/ClakIME/commit/31c1988bea4b97238156d15f56d7ad4cafc59649))
- Avoid held letter and digit keycodes during Wayland replacements ([815bae](https://github.com/versenilvis/ClakIME/commit/815baed08e7ef9b3408c72f029e6a0fa56720e29))
- Keep edit spacing comparisons compatible with C++17 ([18824f](https://github.com/versenilvis/ClakIME/commit/18824f9f620f691ea81b663cb0f3086165b8fd55))
- Recognize hidden text with headers older than 1.5.34 ([c918ce](https://github.com/versenilvis/ClakIME/commit/c918ce31825fbeecb068ec950d3551fa2b56ebfc))

### Documentation

- Breaking change — eligible Wayland fields now prefer WVK by default ([6e045b](https://github.com/versenilvis/ClakIME/commit/6e045b8c32e21659a34dd1ed023d9838a89685b9))

### Features

- Pace deletion bursts by echo feedback on Fcitx5 and IBus ([d9fe8f](https://github.com/versenilvis/ClakIME/commit/d9fe8fa69c293bdc56b85100c7fac6c84dcff9a5))
- Support tone-preserving ông and ôc conversion to ưng and ưc ([ee2f33](https://github.com/versenilvis/ClakIME/commit/ee2f33ff3700650c8c1681f32c7a644b04d4ff7b))
- Adapt uinput timing to verified edits on Fcitx5 and IBus ([42f191](https://github.com/versenilvis/ClakIME/commit/42f191e7c444d70bdefc92fce2e2e91dd6463049))
- Send eligible Hyprland edits through an opt-in Wayland virtual keyboard ([2a8b95](https://github.com/versenilvis/ClakIME/commit/2a8b9558c22b7c4f433e6cfc901c3a55ae9c186f))
- Adapt Wayland edit bursts to field feedback and verify IBus deletions ([f6dc86](https://github.com/versenilvis/ClakIME/commit/f6dc863c509d403e38d8ce6014e38cd17be94006))
- Adapt Wayland key spacing to field feedback ([99d5fd](https://github.com/versenilvis/ClakIME/commit/99d5fd4676adf7a2f588de07438b30cc88daac91))

### Refactors

- Validate delayed marks by syllable and release invalid continuations ([009ef8](https://github.com/versenilvis/ClakIME/commit/009ef8b946c75c388c345c08b421cfd5bdbe6bdb))
- Share edit scheduling and route replacements by field capabilities ([a96379](https://github.com/versenilvis/ClakIME/commit/a963791ce0910843939f8dd2ef25eb1113ed3b46))

## [v0.10.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.10.4) - 2026-12-20

### Bug fixes

- Detect frozen Ardia context and intermittent replacement errors ([b2ec7a](https://github.com/versenilvis/ClakIME/commit/b2ec7a28b938167f758b8363597b4bd0c5d8a070))
- Honor free marking and preserve surrounding text during edits ([65137c](https://github.com/versenilvis/ClakIME/commit/65137cd53deaf20534a60ee1e5d17dc57ead8c33))
- Apply delayed circumflexes immediately with free marking ([1c87b4](https://github.com/versenilvis/ClakIME/commit/1c87b41a710d399a9c20d40882c35761e76b494d))

## [v0.10.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.10.3) - 2026-12-17

### Bug fixes

- Handle hidden Ardia completions during Telex replacements ([6b561b](https://github.com/versenilvis/ClakIME/commit/6b561b4ba261123290a61def265e88cca54191f3))

## [v0.10.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.10.2) - 2026-12-08

### Bug fixes

- Retain adaptive pacing and abort unconfirmed replacements ([ea8717](https://github.com/versenilvis/ClakIME/commit/ea8717790e5ac8cb6474dc9e5296c13777e43dde))
- Retain adaptive pacing and abort unconfirmed replacements ([236057](https://github.com/versenilvis/ClakIME/commit/2360574c9423676815bfe609ed39f224c1d13a00))
- Apply initial group settings before preserving learned delay ([f5cc38](https://github.com/versenilvis/ClakIME/commit/f5cc385de3d67f2ab7fc8d19e47126dbe6c72ffe))

## [v0.10.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.10.1) - 2026-12-05

### Bug fixes

- Support editing earlier words on no-surrounding sites via recent_line cursor and non-ASCII seeding ([f57d2c](https://github.com/versenilvis/ClakIME/commit/f57d2c8b40137a63df771bf56051bba2805d76b0))

### Refactors

- Update typing tab styling and replace delete button text with trash icon ([e40a46](https://github.com/versenilvis/ClakIME/commit/e40a463e294258bfed6c5b696765a7cda8e7c1cb))

## [v0.10.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.10.0) - 2026-12-05

### Bug fixes

- Use vendor ID 0x0FAC for keyd compatibility ([ff5a01](https://github.com/versenilvis/ClakIME/commit/ff5a01d2680d4d1e64a4b85c2d1687138e7baf4d))
- Include ibus_bridge.h in ibus_engine.h ([24b8da](https://github.com/versenilvis/ClakIME/commit/24b8da1617e92d297064824d0c6f2b22a4e59a29))
- Include ibus_bridge.h in ibus_session.cpp ([244b84](https://github.com/versenilvis/ClakIME/commit/244b840e8ecc2ff6607e446acccce7abbf24ac3a))

### Features

- Add ibus-engine-clak frontend sharing clak_platform ([7e82b2](https://github.com/versenilvis/ClakIME/commit/7e82b2b24798b82399168055e4b202c099846dd6))
- Detect and auto-configure Clak in IBus and GNOME input sources ([4a2be2](https://github.com/versenilvis/ClakIME/commit/4a2be235bf7a1f809ad79473a9a6ee7d41f74f9b))
- Support IBus auto-detect/install/update/uninstall via shared lib ([343e21](https://github.com/versenilvis/ClakIME/commit/343e21610485627dd19065390299e1603804f420))
- Support toggle shortcuts via shared ToggleHotkeyTracker ([dad708](https://github.com/versenilvis/ClakIME/commit/dad708013e061799a2b11cc5ae8f79dff4375a06))
- Use InputMode property for GNOME indicator and add spelling/autocorrect tray options ([7023d8](https://github.com/versenilvis/ClakIME/commit/7023d8bc979dc66484f26f6fead82ad36dfeea63))
- Persist last-used frontend in last_frontend ([d52c56](https://github.com/versenilvis/ClakIME/commit/d52c56df3d0e9a4dbda60b68f357296b58d799d8))
- Make doctor checks, conflicts, and auto-fix frontend-aware ([d22d3a](https://github.com/versenilvis/ClakIME/commit/d22d3af2126defbdd95393dd522a2d735c58047c))
- Make Doctor tab fully frontend-aware for IBus ([cf559c](https://github.com/versenilvis/ClakIME/commit/cf559cd77ad2950f8c04cdab91baf6eca9c44883))

### Refactors

- Decouple shared C++ platform modules from Fcitx5 ([4684e9](https://github.com/versenilvis/ClakIME/commit/4684e98a2386b6918a1860068280719d307a8ea6))
- Organize src into core/ and frontends/{fcitx5,ibus}/ ([1fe2d9](https://github.com/versenilvis/ClakIME/commit/1fe2d91636a798b8c63f2f5ceb738ead1b8cdf70))
- Split state.cpp and ibus_engine.cpp into focused modules ([14fedd](https://github.com/versenilvis/ClakIME/commit/14fedda2fb60def6cd1fb579b9e016c9ce708afa))
- Remove unused header ([ca5f92](https://github.com/versenilvis/ClakIME/commit/ca5f9207dc6bd97cf8218ad3f87d9a7faccbdb20))
- Extract shared ui, ime, and bundle helpers into scripts/lib ([9668bc](https://github.com/versenilvis/ClakIME/commit/9668bcd1531a93d70ca967d0644860364bd513ff))
- Remove unused header ([66cdea](https://github.com/versenilvis/ClakIME/commit/66cdea17f98a83c6b9b61463b0eb69ef91b2e20c))
- Install and update only the active frontend unless --all ([f3c55f](https://github.com/versenilvis/ClakIME/commit/f3c55f6f5eab7a016d8f357296bcdd9eb266e629))

## [v0.9.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.9.4) - 2026-11-29

### Bug fixes

- Support Flatpak com.wps.Office in check_wps and fix_wps_compatibility ([104888](https://github.com/versenilvis/ClakIME/commit/10488878ad032648b5cd1402bf97a9e8a1565d1f))
- Keep printable keys on commitString within 50ms of commit on D-Bus/IBus ([a7a73e](https://github.com/versenilvis/ClakIME/commit/a7a73e306189158b3cc1461318ade2573192fd55))
- Allow Vietnamese typing after slash between words (e.g. trắng/đen) ([d40cf7](https://github.com/versenilvis/ClakIME/commit/d40cf75cdd2fcd972411faaef676119a02d70ee2))

### Features

- Show VI/EN status icon in system tray and keep menu language icon bright ([449abb](https://github.com/versenilvis/ClakIME/commit/449abb3fd68dad87ae8bf2b601c21bf19c7db952))

## [v0.9.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.9.3) - 2026-11-26

### Bug fixes

- Correct open uo cluster to uơ and preserve mid-word short vowels ([f4136d](https://github.com/versenilvis/ClakIME/commit/f4136dd60eeee7663b3cc54e6f1555364f8fdcda))
- Track cursor on navigation keys in address bar and fix uncommit re-toning ([5f0074](https://github.com/versenilvis/ClakIME/commit/5f0074b5d4607ddf87403ae4f2dd48f138886366))
- Filter zero-width characters in word boundary extraction ([503cb1](https://github.com/versenilvis/ClakIME/commit/503cb1d1c44b4dc6f9941847c21c5af5c59f0f68))
- Require modified vowel for English-shared loanword onsets like dr ([f014d1](https://github.com/versenilvis/ClakIME/commit/f014d1c94b7503add23214d1a3323e4650840329))
- Preserve doubled literal modifier state on backspace and prevent key swallow ([f53c7b](https://github.com/versenilvis/ClakIME/commit/f53c7b9e9f5e6ab0e7e2303248436a08b8a21d5a))
- Use solid fill for sparkles/gear, thicker stroke for translate/bold-B ([94f216](https://github.com/versenilvis/ClakIME/commit/94f216c9bc2d97610af2ee487ae85fc8b0f752a0))
- Keyboard icon solid fill white ([fd7a8b](https://github.com/versenilvis/ClakIME/commit/fd7a8b226695b0221f93ee627ec7b60197d9effc))
- Keyboard icon fill white body with dark key cutouts ([6c2891](https://github.com/versenilvis/ClakIME/commit/6c28914d0465e64bff9b4991d8988eafb9fc38fe))
- Lang shows Tiếng Anh when off, no icon toggle for lang/method ([81b193](https://github.com/versenilvis/ClakIME/commit/81b193b2bbdab94ba35c884e0eca8d78a5f5e8e1))
- View-refresh stroke-width 2.5 to match filled icons ([58bc7c](https://github.com/versenilvis/ClakIME/commit/58bc7c28e985767cfb2fcf3cc5597169d4053abd))
- Re-attach tray actions on InputContextFocusIn so menu items persist ([9037fc](https://github.com/versenilvis/ClakIME/commit/9037fc6e83b549a521115ce8a4edbe9b91bfbe10))
- Handle reverse cursor/anchor selection in address bar autocomplete ([39f3e7](https://github.com/versenilvis/ClakIME/commit/39f3e7bcc296b19092093a876ca6b3f6126a6328))
- Allow Space in addition to Tab to expand :dynamic: macros ([8ee1c8](https://github.com/versenilvis/ClakIME/commit/8ee1c8a7b49a8cf06d219bc74cfdc5d27cac172d))
- Route plain Tab through handleKey for macro expansion ([cea6a2](https://github.com/versenilvis/ClakIME/commit/cea6a2279c75b8cdde936de650a35c86c5ef3cf1))
- Use uinput for BackSpace undo in browsers to avoid omnibox deleteSurroundingText bug ([f01868](https://github.com/versenilvis/ClakIME/commit/f0186815470da59741500b2496cef063810897fd))
- Browser BackSpace undo pacing + watchEvent Ubuntu compat ([7b7fab](https://github.com/versenilvis/ClakIME/commit/7b7fab12492c5353bd7030a873dd8660fff049be))
- Use forwardKey for BackSpace undo in browsers + handle stale pre-expand surr ([e0f1c1](https://github.com/versenilvis/ClakIME/commit/e0f1c10187c4553076400adaab27ff8d35f1b954))

### Features

- Support title case expansion for multi-word replacements ([9dadd1](https://github.com/versenilvis/ClakIME/commit/9dadd1bd712fb2bc5e0411b36702f92e7256b537))
- Support undoing macro expansion and autocorrect on backspace ([f7c012](https://github.com/versenilvis/ClakIME/commit/f7c0128e390a60a75ebcd21e40d71f13045ca8d3))
- Preserve detected runtime app quirks across focus switches ([54a154](https://github.com/versenilvis/ClakIME/commit/54a154d25f405819f6af062b53923758e854a6bb))
- Add Sway and Niri IPC trackers and KDE Wayland AT-SPI fallback ([2b3a13](https://github.com/versenilvis/ClakIME/commit/2b3a1338a2f609895d88ce2f92e6a8fcd98873c1))
- Detect Chromium Wayland IME flags, Flatpak/Snap sandboxes, and IBus/SDL/GLFW conflicts ([3fef6e](https://github.com/versenilvis/ClakIME/commit/3fef6e730a1b8b6e77f1181b19755ffae76b62da))
- Add quick toggle actions to Fcitx5 tray menu ([0c9f46](https://github.com/versenilvis/ClakIME/commit/0c9f468bd74fcb41269cdd60f5a19946705d4f68))
- Replace emoji prefixes with custom SVG icons ([db05b5](https://github.com/versenilvis/ClakIME/commit/db05b502cd9300daf8f84245b10583ce841d9cae))
- Use distinct Runeicons SVGs for each tray item ([2bddd0](https://github.com/versenilvis/ClakIME/commit/2bddd087df7462cad0ac0d6f04802ad0cb298ade))
- Update icons to HeroIcons, white=on gray=off, gear for settings ([70044e](https://github.com/versenilvis/ClakIME/commit/70044e2cad6c0c5b6ed82887f21bde4426a03958))
- Override view-refresh icon for Restart action ([6e8702](https://github.com/versenilvis/ClakIME/commit/6e8702a40f495eafa74a7332409925753f59bce0))
- Auto-detect unknown Chromium/Gecko browsers at runtime ([9f1947](https://github.com/versenilvis/ClakIME/commit/9f1947b74f08dc7d607960d979b3b35b2418d399))
- Add :command: + Tab dynamic macros with JSON template support ([654f05](https://github.com/versenilvis/ClakIME/commit/654f051145e94167b53f7e6694899e4e56711ff1))
- Unify regular/dynamic macros in Typing tab with Tab-only option ([93fafa](https://github.com/versenilvis/ClakIME/commit/93fafa3b3539459e37392db2b860cdfc3280b930))

### Refactors

- Split ime.rs into modular submodules under engine/src/ime ([84cfa5](https://github.com/versenilvis/ClakIME/commit/84cfa5b10e4d5438ce5af99e63ed49b365e1993d))
- Extract caret tracker, editor context, and hotkey handler from clak state ([7c619e](https://github.com/versenilvis/ClakIME/commit/7c619ed0f4862e04e4e8060aabb79b38a5fac951))
- Extract core engine and c ffi from lib.rs ([a8c15e](https://github.com/versenilvis/ClakIME/commit/a8c15e4009f8f8d38e9afc6cd94839af5ad82802))
- Extract doctor formatter, updater, shortcuts, and config sync from main.rs ([143499](https://github.com/versenilvis/ClakIME/commit/1434990492e1bc2a00f5c944ed83b81d056c36f6))
- Split session module into mod.rs and tests.rs ([8b04d0](https://github.com/versenilvis/ClakIME/commit/8b04d0e6d05815f34dc8d3b3625a54bd66f8056f))
- Remove unused header ([715d64](https://github.com/versenilvis/ClakIME/commit/715d64daf34104761e5def72187a415bbc797121))

## [v0.9.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.9.2) - 2026-11-16

### Bug fixes

- Allow surrounding text in url bar ([ce2062](https://github.com/versenilvis/ClakIME/commit/ce2062030d8fe2074cc9b85cb6aa390058af8960))
- Honor calibrated custom profile and enhance doctor ui responsiveness ([449ce8](https://github.com/versenilvis/ClakIME/commit/449ce89ba6a071f829c228f95c41742627c67603))
- Support informal abbreviations and loanwords with spelling check ([15b2e7](https://github.com/versenilvis/ClakIME/commit/15b2e776ed0b0c1e1bf6b60ac90c6e442e3e24b4))
- Keep banner text left-aligned next to icon instead of centering ([f281d8](https://github.com/versenilvis/ClakIME/commit/f281d8d30894f812d399ba9b6681b97e61250e0c))

### Features

- Rollback version ([2b42b4](https://github.com/versenilvis/ClakIME/commit/2b42b40f56a02f2e26d6a90c78fb1d85f8f4379b))
- Support z,f,w,j as consonants ([640436](https://github.com/versenilvis/ClakIME/commit/6404361dcbf0e9524d71b8332e3d27c5c6961c49))
- Refine responsive spacing, row padding and window sizing ([aaf1e1](https://github.com/versenilvis/ClakIME/commit/aaf1e140a95b5c6312724c7bc626e3ad9c7cca00))

## [v0.9.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.9.1) - 2026-11-16

### Bug fixes

- Steam ([a77b20](https://github.com/versenilvis/ClakIME/commit/a77b2035c5c577a260172e5fd3fcca93e37875ba))
- Steam ([c41379](https://github.com/versenilvis/ClakIME/commit/c413796afd6dffa504634420e8e619837d1bb046))
- Restore forwardKey custom deletion and fix surrounding text lag ([1f2d62](https://github.com/versenilvis/ClakIME/commit/1f2d628b694f1b0b4644a137d45a99cb68ff6f6e))

## [v0.9.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.9.0) - 2026-11-11

### Bug fixes

- Harden forwardkey backspace fallback with keycode 22 and delayed commit ([2a06bd](https://github.com/versenilvis/ClakIME/commit/2a06bdc0a590367de9c1435ad1f19457bb0690fa))
- Detect url autofill shape, preserve delete_ignored streak, and guard send_select shift ([887ca1](https://github.com/versenilvis/ClakIME/commit/887ca1767f847735df53eb01412d016aeaa4cff7))
- Keep xterm.js on uinput and detect kde konsole case-insensitively ([c31d74](https://github.com/versenilvis/ClakIME/commit/c31d745dbb2f50489035f5fac9bd768130a937c2))
- Keep clak registered across fcitx5 reloads and test runs ([31f588](https://github.com/versenilvis/ClakIME/commit/31f5881a9286ce481fafdf4db07dcb65d85a80ae))
- Preserve plain u in uơ decomposition and clear toned vowel on VNI tone removal ([7b03a5](https://github.com/versenilvis/ClakIME/commit/7b03a51bb6f6a1e067210864a163a3ce0a083e4d))
- Make fcitx5 readiness check compatible with 5.0.14 and verify shutdown exit ([030fd7](https://github.com/versenilvis/ClakIME/commit/030fd78dd0c2adf9bb6ee208c7bc10a27cd617e2))
- Require established url evidence for address-bar autofill detection ([d143b3](https://github.com/versenilvis/ClakIME/commit/d143b35c2e849bb2caa861be13bf6516b6a4c6e8))
- Finalize deferred fallback on key buffer overflow and guard stale timers ([061e4b](https://github.com/versenilvis/ClakIME/commit/061e4b976fd12f13831f66cac5d026c1c0522858))
- Guard replacement-path url-shape check with app mode and meta site ([a62de1](https://github.com/versenilvis/ClakIME/commit/a62de16c31f05627722c8219aba99b9b872b1e8c))
- Represent inaccessible keyboard as unknown shift state and guard send_select ([fce01e](https://github.com/versenilvis/ClakIME/commit/fce01e3f1b0827f481c8fa7dc9f5ced4f01aa704))
- Prevent command injection via USER in fix_input_permissions ([c211a1](https://github.com/versenilvis/ClakIME/commit/c211a1a3b2a2c6406e7d197ea90f16747e23bf6c))
- Drop excessive event node ACLs to prevent input sniffing ([f91d27](https://github.com/versenilvis/ClakIME/commit/f91d27fed3b7ae779df2a7d4faea3933467ab54d))
- Prevent untrusted script and binary execution from CWD ([e4d2dc](https://github.com/versenilvis/ClakIME/commit/e4d2dcabc0e4fab1e96058f7445e71f9566a7f32))
- Bypass IME and disable logging on password fields ([469637](https://github.com/versenilvis/ClakIME/commit/469637512a7834fa679ecc5e3460297a61b88f1d))

### Features

- Support vni word reseeding and mid-word editing ([6c9c95](https://github.com/versenilvis/ClakIME/commit/6c9c9527c76ae6d37169f5c117dbe9c5d1ffdda1))

### Refactors

- Delegate replacement-path url-shape check to guarded currentProfile ([a45458](https://github.com/versenilvis/ClakIME/commit/a45458efba0ec50e1bb56a4e3b7f65b51e9c07aa))
- Unify state into rust engine ([ba400b](https://github.com/versenilvis/ClakIME/commit/ba400b7c3e5a12e7ff884d2f91b34b0dccb5bbc5))

## [v0.8.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.8.4) - 2026-11-10

### Features

- Add auto_restore_english option for doubled tone modifiers ([93c5bc](https://github.com/versenilvis/ClakIME/commit/93c5bc1ddb0e877300915f849ed9df517b22b1f9))

## [v0.8.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.8.3) - 2026-11-07

### Bug fixes

- Allow uncommit word resumption without surrounding text in terminals ([c4e7e8](https://github.com/versenilvis/ClakIME/commit/c4e7e88bb361b327d77b6df2f4471815ddedd4ef))

## [v0.8.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.8.2) - 2026-11-07

### Bug fixes

- Support ghostty with committed deletion and fix terminal candidate uncommit ([7c390c](https://github.com/versenilvis/ClakIME/commit/7c390c14b2ed01bab634738e21747ff67c4f18f5))

## [v0.8.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.8.1) - 2026-11-07

### Bug fixes

- English words ([87b9da](https://github.com/versenilvis/ClakIME/commit/87b9daf045696a1aecae8448e8d5f15c581c33c4))

## [v0.8.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.8.0) - 2026-11-06

### Bug fixes

- Stabilize address bar pacing delay and prevent spurious autofill backspaces ([794a4d](https://github.com/versenilvis/ClakIME/commit/794a4d2248b4edbfcd7c346fe3bb6f4359f1a7b0))
- Route claude.ai and ai web editors through uinput with draftjs pacing ([c520f5](https://github.com/versenilvis/ClakIME/commit/c520f5d50754b0d3c73cbb8fedffb5b25e7a8017))
- Allow word seeding and re-toning after backspace ([9935ce](https://github.com/versenilvis/ClakIME/commit/9935ce94e9d70a976b02794a58dd16b0b5bf785b))
- Treat only search bar as draftjs and keep chat composer on surrounding text ([a64a5a](https://github.com/versenilvis/ClakIME/commit/a64a5afc08354b2fdefebcf9368be9a6b06dc423))
- Preserve unwind strategy to ensure catch_unwind protects fcitx5 daemon ([a9cdd9](https://github.com/versenilvis/ClakIME/commit/a9cdd972d3d9eee2cb959c7565cd4b512b5b68ff))
- Clamp selection bounds on surrounding text and add ci panic guard ([b83f21](https://github.com/versenilvis/ClakIME/commit/b83f214e693d6fa68d90f32a8501556a62a8f94d))
- Flush replay batch before uinput backspaces and expand buffer capacity ([83fa00](https://github.com/versenilvis/ClakIME/commit/83fa00bd9a4865e9c7670f05841ec7ab060fd5ea))
- Restrict to_base_ascii matching with temporal and cursor boundary guards ([a430d1](https://github.com/versenilvis/ClakIME/commit/a430d12059efa25cb34f64fff28b622d79852567))
- Make key hold duration configurable and enforce 1ms hold for wayland compositors ([3372b4](https://github.com/versenilvis/ClakIME/commit/3372b45634e71706542243e46001b5484e4173e8))
- Absorb rapid backspaces in memory during replay ([549e9a](https://github.com/versenilvis/ClakIME/commit/549e9ab46cc00fd3f8ee36c5cdce84ae8f4762ff))
- Guard rich text editor fallback with browser check ([5333e9](https://github.com/versenilvis/ClakIME/commit/5333e9c6d1a94f157937a36c68a5de8918492267))
- Flush queued keys in fifo order on buffer overflow ([b8f246](https://github.com/versenilvis/ClakIME/commit/b8f246a0e4280ebf656dd793567329f4fa6169e9))
- Use stable compositor commit prefix in env_key and expose in diagnostics ([d4c805](https://github.com/versenilvis/ClakIME/commit/d4c80524e0a3699e98fda57a2adcc581702d65dc))
- Enforce hold_us in paced uinput and scale pre_delay with rtt ([ac6005](https://github.com/versenilvis/ClakIME/commit/ac6005bc30840e1da3e90afd66db4e2ca6338034))

### Documentation

- Document thread safety and enable strip in release packaging ([f399df](https://github.com/versenilvis/ClakIME/commit/f399df6f0a9fa49df3185c2189c6ce92abdf0288))

### Features

- Add firefox address bar autocomplete heuristic and messenger settle pacing ([10e5eb](https://github.com/versenilvis/ClakIME/commit/10e5eb493dd5fb4bcebb7b23b84a6fca0f3210c3))
- Add uncommit word resurrection on backspace after trailing space ([154d1f](https://github.com/versenilvis/ClakIME/commit/154d1ffa28b3d279033d288acac7603506e7ba3d))
- Add X11 window hierarchy traversal for app resolution ([1261e1](https://github.com/versenilvis/ClakIME/commit/1261e16b102b84c12eb211edaa20041305beb7b0))
- Support per-app mode rules in engine and runtime dispatch ([4a25a5](https://github.com/versenilvis/ClakIME/commit/4a25a5b7c8062902fa888cf4951dba35a565e6cf))
- Update advanced settings to configure per-app modes ([e21f04](https://github.com/versenilvis/ClakIME/commit/e21f0447a81f683c425485b0eba5a31bb79e907c))
- Warn on GTK_IM_MODULE=fcitx in wayland session ([d87f34](https://github.com/versenilvis/ClakIME/commit/d87f34d38ce424163dc8529006331023a38fd19a))
- Parameterize pacing constants and add fixed delay env overrides ([747d9e](https://github.com/versenilvis/ClakIME/commit/747d9ee6c5abbec5623e29760eaffded53d22682))
- Persist learned clean floor with environment fingerprint and 7-day ttl ([ce56fd](https://github.com/versenilvis/ClakIME/commit/ce56fddc9746be88af0a10079984e23ba2a59175))
- Add human readable env_key and zero keystroke pacing telemetry ([0e6794](https://github.com/versenilvis/ClakIME/commit/0e67946c767c95eb875e652e2f461fb9fa627358))
- Accelerate decay when rtt is low and generalize rtt auto pacing ([152d43](https://github.com/versenilvis/ClakIME/commit/152d43608f73bd31d34e116e469faa6adcadb7fb))
- Implement tcp-style ssthresh decay and dynamic baseline rtt ([c4a66e](https://github.com/versenilvis/ClakIME/commit/c4a66e55c06b7660c8efa182fc5cf3d8936c02c2))
- Enrich telemetry with 3-tier stats, pacing snapshot and sanitize privacy ([ecc6f6](https://github.com/versenilvis/ClakIME/commit/ecc6f6bcd76418c803847f06ae090865dcc67db9))
- Fix fixed baseline parity, isolate ssthresh and sanitize doctor telemetry ([512795](https://github.com/versenilvis/ClakIME/commit/512795354dc0d5376fc6188c51ba18ae4c956c5d))
- Make fixed_13_backoff default, fix sentinel timeout recovery and WebDraftJs threshold ([9b9fac](https://github.com/versenilvis/ClakIME/commit/9b9fac3caee4d5ef5c006c8f2fed42df7f4d2aff))

### Performance

- Eliminate heap allocations in surrounding text processing ([e98cd6](https://github.com/versenilvis/ClakIME/commit/e98cd673a5025a4fe0caf334eed3a9175292946e))

### Refactors

- Make adaptive engine strictly in-memory without disk persistence ([a5fee4](https://github.com/versenilvis/ClakIME/commit/a5fee45184ec74e3b8b9b8ca99bed61e07aba7a6))

## [v0.7.8](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.8) - 2026-11-03

### Bug fixes

- Preserve un-toned English words over doubled raw modifiers ([f18b51](https://github.com/versenilvis/ClakIME/commit/f18b51a58eb03c898086bda84ad2e8499889ede7))

### Features

- Add Ctrl+Z undo for autocorrect and guard English words like rose ([97665a](https://github.com/versenilvis/ClakIME/commit/97665a3adbc50dfb235a37303532a61d9276f6b0))

## [v0.7.7](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.7) - 2026-10-31

### Bug fixes

- Auto-restore intervocalic doubled modifiers and guard delayed roof ([3abf81](https://github.com/versenilvis/ClakIME/commit/3abf8179db3d208bc09922e4558def8de6ff49ff))
- Do not auto-restore trailing doubled tone modifiers that un-toned ([5accd3](https://github.com/versenilvis/ClakIME/commit/5accd3f05619d204552e456ee249f99c6505a169))

### Documentation

- New ui ([62b6da](https://github.com/versenilvis/ClakIME/commit/62b6dab12d88fc41f358ce8410cf497266a0131f))

## [v0.7.6](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.6) - 2026-10-31

### Bug fixes

- Filter gjs desktop shell and resolve vte terminal crash ([7ccda6](https://github.com/versenilvis/ClakIME/commit/7ccda6ba88ed1318792909b931169d5d50b175af))
- Dynamically raise draftjs pacing ceiling for vm environments ([2a6dab](https://github.com/versenilvis/ClakIME/commit/2a6dab2f295ea01727b3b8230c4a54074ea4401a))
- Guard atspi initialization to gnome wayland sessions only ([5388a2](https://github.com/versenilvis/ClakIME/commit/5388a2c0feab5c97948bc6b84aafffcd47ef76f8))
- Auto-fix environment conflicts and restore auto-fix action button ([b9dde3](https://github.com/versenilvis/ClakIME/commit/b9dde3716f2595486df53b10b1c95df859e26667))
- Resolve showCustomInputMethodInformation dynamically via dlsym for older fcitx5 ([a86e3a](https://github.com/versenilvis/ClakIME/commit/a86e3a6dccb5726ab964e4f6e37f98cc41433e81))
- Run check before bumping versions and cleanup tag on failure ([ccf497](https://github.com/versenilvis/ClakIME/commit/ccf49761524434386248ab4c1376c91f565472cc))

### Features

- Copy file to vm for testing ([f76bfe](https://github.com/versenilvis/ClakIME/commit/f76bfe18b36eee251347780f22a9d6c088aa9db7))
- Implement dynamic rtt auto-pacing and settle compensation ([bdb058](https://github.com/versenilvis/ClakIME/commit/bdb0586d7278a7eae9d67b5fa492ea13f05d1618))

## [v0.7.5](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.5) - 2026-10-31

### Bug fixes

- New electron version on antigravity ([2bc921](https://github.com/versenilvis/ClakIME/commit/2bc92160d16289891224eea41425500326f9868a))
- Detect frozen cursor at non-zero offsets and honor terminal capability in vscode ([331236](https://github.com/versenilvis/ClakIME/commit/33123654e1cd68ba9a62938c1c8880530c2015c5))
- Buffer rapid keystrokes during in-flight surrounding replacements ([4585de](https://github.com/versenilvis/ClakIME/commit/4585de91f8bedf891cf17695dbdec38c551a1391))
- Prevent vscode terminal from bouncing back to surrounding text across words ([599d4a](https://github.com/versenilvis/ClakIME/commit/599d4aafbe8eaf3d86f3e890ab22d0cdc383ac8c))
- Disallow tone on foreign initial j and remove jut from dict ([3c6b9d](https://github.com/versenilvis/ClakIME/commit/3c6b9db4ab66c41cc23bfe5e1fe12c4bdc8c165c))
- Disallow tone on invalid consonant pairs like gho and keep double s ([7120c0](https://github.com/versenilvis/ClakIME/commit/7120c039563b39bac3d51f9a7aa35364803f7c52))
- Prevent vscode editor from falsely switching to draftjs uinput ([808a1f](https://github.com/versenilvis/ClakIME/commit/808a1fe26ae20a8f831259e810c075246f65330d))
- Refresh index before dirty check in tag recipe ([373586](https://github.com/versenilvis/ClakIME/commit/373586b490efc2387cd123feda6f7d5dc3042df9))

### Features

- Filter sub-frame ipc lag for surrounding text mismatches ([25c4d3](https://github.com/versenilvis/ClakIME/commit/25c4d3f4f4fbb3b0d8ab5e6aaa7ce91e14f5ce8c))
- Compensate for event loop timer drift on fcitx starvation ([db3a54](https://github.com/versenilvis/ClakIME/commit/db3a54238558a12502c602098a4ac339613e0fbd))
- Add compensatory wait before post-uinput commit replay ([c268d2](https://github.com/versenilvis/ClakIME/commit/c268d25c362bccffc7ed36123656b36b3ab78494))
- Preserve doubled modifier english words and smart telex cleanup ([b78901](https://github.com/versenilvis/ClakIME/commit/b789015e78e2240a2e42f4916725e820736bff84))
- Preserve w as unit after digits and allow leading digits in words ([3540b0](https://github.com/versenilvis/ClakIME/commit/3540b0f6bb1fca3bb60719c2417641510a1d02b7))
- Protect contractions, tech words, and invalid d/đ syllables ([432616](https://github.com/versenilvis/ClakIME/commit/432616cbc4fd59b9584d65b09144b6d1158c9425))
- Guard code identifiers and file extensions following boundary characters ([8dbfef](https://github.com/versenilvis/ClakIME/commit/8dbfeff2aaa4f64f1f7d5e8da3223ce9fdc8f6b8))

## [v0.7.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.4) - 2026-10-23

### Bug fixes

- Fix syntax error in update.sh and detect clak-bin package ([916426](https://github.com/versenilvis/ClakIME/commit/91642638d070869ed23d18ad9587b5bf16f7207a))
- Route Meta sites to surrounding text on Hyprland and uinput on KDE ([dc2cb7](https://github.com/versenilvis/ClakIME/commit/dc2cb778c2486f6b6dd957400f8655d9b6a2d98e))
- Fix fcitx5 daemon restart logic to replace process and flush memory ([7e8e54](https://github.com/versenilvis/ClakIME/commit/7e8e5435344fad955a53f46977d932b03a0142bd))
- Exclude pure ascii words from incomplete stop coda restore ([3e7cd2](https://github.com/versenilvis/ClakIME/commit/3e7cd2b8c6438a1e0b309d9aa061a4debc0ea89e))
- Quote sed expression and use VERBATIM in install-user desktop target ([6d956b](https://github.com/versenilvis/ClakIME/commit/6d956bda4ebc6226e2fd3515c719a4ac11336836))
- Use dbus controller to query and switch IM, add toast feedback ([f1f213](https://github.com/versenilvis/ClakIME/commit/f1f2133328d901da06ce2d164375841ff1f77421))
- Resolve current im via group default and sync profile layout ([68e2b1](https://github.com/versenilvis/ClakIME/commit/68e2b1f23b2951d041f685af5671f61ec34c1433))
- Skip daemon restart test in ci and headless environments ([785ae3](https://github.com/versenilvis/ClakIME/commit/785ae30e81d3b7aea613f33c6fc6cd97270ca6e2))

### Features

- Add multi-monitor display and latency pacing benchmark ([074d46](https://github.com/versenilvis/ClakIME/commit/074d4629fc67cfa429643d5abdb52d8b2ab7aa29))
- Default to custom preset and auto-apply hardware pacing profile ([caa707](https://github.com/versenilvis/ClakIME/commit/caa70758ee368e7453884f218ac822eec36da552))
- Add 1-click switch to clak and auto pacing calibration action cards ([f0b269](https://github.com/versenilvis/ClakIME/commit/f0b269ee67fa58c5629f63fcc4c3c83e7f11c2c4))

## [v0.7.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.3) - 2026-10-23

### Features

- Align default settings with user profile ([1deb1b](https://github.com/versenilvis/ClakIME/commit/1deb1b70e9e48a9fd75971eb32190707eb817e51))

## [v0.7.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.2) - 2026-10-20

### Bug fixes

- Route gnome-terminal and vte terminals to vte profile ([4031c8](https://github.com/versenilvis/ClakIME/commit/4031c84c941cb5c361653db20f6f8cee9e30295e))
- Top-align pacing tab items and remove confusing telemetry box ([23171b](https://github.com/versenilvis/ClakIME/commit/23171bc97858e58aa56a54253979889bfdd087bd))

### Documentation

- Add adaptive pacing architecture design ([9c6946](https://github.com/versenilvis/ClakIME/commit/9c6946c8adebcf06d27e2f6a758edd76fb7ea545))

### Features

- Add pacing presets and delay adjustment in advanced settings ([a65a39](https://github.com/versenilvis/ClakIME/commit/a65a397430732f8a5561cdca09c97922ea81c752))
- Add dedicated pacing tab with telemetry and grouped delay sliders ([407060](https://github.com/versenilvis/ClakIME/commit/4070606e5900f306cb8aac365fe583c7ac1e8643))
- Implement aimd adaptive pacing engine with state persistence ([8855c5](https://github.com/versenilvis/ClakIME/commit/8855c56dc02bcbb051ac1c9abeac78095f869bc1))

## [v0.7.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.1) - 2026-10-20

### Bug fixes

- Support source build, gnome terminal variants, and ubuntu multiarch ([9733d9](https://github.com/versenilvis/ClakIME/commit/9733d9e2473f3a35f43b0aab1a4c34d0c7cd8ee0))

## [v0.7.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.7.0) - 2026-10-20

### Bug fixes

- Forward cursor movement and selection navigation keys ([12fd2e](https://github.com/versenilvis/ClakIME/commit/12fd2e18839a4a9c6a373d0a54afea3badb3d56b))
- Isolate surrounding text and tune PTY pacing constants ([c7b198](https://github.com/versenilvis/ClakIME/commit/c7b19869966a713bc33abbd5fe0c3aeef3cf4766))
- Enable instant uinput fallback and frozen cursor detection for vscode terminal ([63325d](https://github.com/versenilvis/ClakIME/commit/63325dcdcc94d789fb99d1e39c11ec8aba8fbb05))
- Dispatch key events to modal handler before navigation intercept ([f24ade](https://github.com/versenilvis/ClakIME/commit/f24ade1fa56ce64a9e784dd4d13634c762f533cd))
- Suggest clak doctor --fix instead of manual command ([8a2a56](https://github.com/versenilvis/ClakIME/commit/8a2a564c413f7a07f8ef56cdfce13f62ef2324d6))
- Allow 'gìn' syllable in CVC validator and fix e2e test scripts ([b766d5](https://github.com/versenilvis/ClakIME/commit/b766d5c52c131b6ba87b9eb63fbb20a724253be3))
- Fix surrounding text state tracking and draftjs cursor recovery ([5cbf9d](https://github.com/versenilvis/ClakIME/commit/5cbf9d29a091518e8b79ba53a332c10df7bb22db))
- Support fedora lib64 path and bootstrap rustup in ubuntu ci ([ae38d9](https://github.com/versenilvis/ClakIME/commit/ae38d9358e66adbb1f23db40badddbdcdc1405fe))
- Sync lib64 paths across install, update, uninstall and bootstrap rustup in fedora ci ([cac9a2](https://github.com/versenilvis/ClakIME/commit/cac9a21ab6260db32d438174f4e78b68c2171ddd))
- Dynamically assert distro addon path in CI and guard uninstall against package manager files ([0be625](https://github.com/versenilvis/ClakIME/commit/0be62513fc550b74b7a77d90dac12d96f16d04b3))
- Install fcitx5 runtime packages in CI and clean user configs on managed packages ([4b9995](https://github.com/versenilvis/ClakIME/commit/4b9995850ed244bd386a9f27cdb95f4da8265c87))
- Guard steam wrapper deletion with xmodifiers signature and preserve modified fcitx5 config ([caa6be](https://github.com/versenilvis/ClakIME/commit/caa6bea4d9a138226ea7ed75d891886f0deb1b60))
- Batch pending commit with buffered keys to prevent wayland swallow ([bb4424](https://github.com/versenilvis/ClakIME/commit/bb44249263a682386ec910f7dfc2780cb82f3ca8))
- Configure steam with ibus xmodifiers ([016f5f](https://github.com/versenilvis/ClakIME/commit/016f5ff526b93e5af0e3fcb41f878da1e7807b15))
- Pass cursor move keys natively to preserve shift selection ([78c54c](https://github.com/versenilvis/ClakIME/commit/78c54c84cfb47774c7f6c9965dbaab2bb77df058))
- Disallow circumflex crossing consonants for e and o ([bbab69](https://github.com/versenilvis/ClakIME/commit/bbab69fc52a70281534e2c31a9f1ce5001ab5e45))
- Restore delayed circumflex with auto-restore on stop codas ([1fedf1](https://github.com/versenilvis/ClakIME/commit/1fedf193d9c90b4e5b62aad2bea937dcf40d7c9b))
- Increase shift tap hold tolerance to 350ms and add diagnostics ([477257](https://github.com/versenilvis/ClakIME/commit/4772574626fadea5d36fb129cf3551caba4af7a5))
- Do not call deleteSurroundingText when replacing selection ([b85c83](https://github.com/versenilvis/ClakIME/commit/b85c83d37457c0c12769cb8f581773ca44535974))
- Forward shift release on autofix and remove blocking wl-paste ([13f1ad](https://github.com/versenilvis/ClakIME/commit/13f1adfea592f504a747bd19450892f4865ac5d0))
- Fix TikTok input freeze, key swallowing, and sentinel deletion race ([8a34d6](https://github.com/versenilvis/ClakIME/commit/8a34d687e7419b0bcd657f1a0672af3ca7cbb47d))
- Disable autocorrect on enter and protect foreign consonant clusters ([c3c591](https://github.com/versenilvis/ClakIME/commit/c3c59134753c3c7889446392cc7eda2e9113cfc9))
- Auto format ([a9af2a](https://github.com/versenilvis/ClakIME/commit/a9af2a7807264946163bb579dcf233f43de707ef))
- Improve responsive layout and spacing on full window ([737145](https://github.com/versenilvis/ClakIME/commit/737145f5e9ca73e47ed6278949035db1233216c9))
- Dynamically detect fcitx5 module include dirs for nix and hermetic builds ([55e6e7](https://github.com/versenilvis/ClakIME/commit/55e6e712ac946494da70c3a5933479dfa1ef5159))

### Documentation

- Update license description ([8586f3](https://github.com/versenilvis/ClakIME/commit/8586f35155ae05729f2ce59c5c37c129705e90f4))
- New ui ([bb04b7](https://github.com/versenilvis/ClakIME/commit/bb04b7210a956ed54397d4f259c0e96556343a28))

### Features

- 1-click addon activation, doctor auto-fix, and Twitter/terminal IME fixes ([#4](https://github.com/versenilvis/ClakIME/issues/4)) ([7ad696](https://github.com/versenilvis/ClakIME/commit/7ad6962ed6705d41ede5c501f2f9178a9eddfcbb))
- Add XTest fallback for X11 when direct uinput is unavailable ([412f3f](https://github.com/versenilvis/ClakIME/commit/412f3f1e8a6e7b0ae418d630acb92e4e0023820f))
- Support synchronous ASCII DEL erasure for VTE terminals ([613db3](https://github.com/versenilvis/ClakIME/commit/613db3f8b07832ecefae14e181659938560caa80))
- Report XTest fallback status when uinput permission is missing ([f812b5](https://github.com/versenilvis/ClakIME/commit/f812b5a1a84b727b2fb9faa4fe7d1b24b70229c4))
- Enhance browser domain extraction and atspi active window detection ([7f567d](https://github.com/versenilvis/ClakIME/commit/7f567d2c1f06b384b0859e4162b2ae49520ea0c6))
- Record sentinel emission timestamp and log rtt csv ([49ffbd](https://github.com/versenilvis/ClakIME/commit/49ffbdd6de8208cc10706f575e69600ea5a9874d))
- Add Shift tap selection and word auto-fix with quick undo ([d7f404](https://github.com/versenilvis/ClakIME/commit/d7f4045656beaedec338ac19ffbaa2556e6be68f))
- Add primary selection fallback for address bar autofix ([f8e529](https://github.com/versenilvis/ClakIME/commit/f8e529fcacf4e367aa3cac53c3250e95c3980baa))
- Add mid-word click to retone and modify existing words ([6c2821](https://github.com/versenilvis/ClakIME/commit/6c28214dd203e01b613ef4fd3944013d04c6e4ec))
- Add smart autocorrect and safe adaptive typo learning ([53dc9e](https://github.com/versenilvis/ClakIME/commit/53dc9e11a56e53e61b9c71377eb84050f7b8b8fa))
- Handle autocorrect action with shift tap undo and normal backspace ([7713d8](https://github.com/versenilvis/ClakIME/commit/7713d890c96943fff1198c77a917220d9928d7bb))
- Reorganize settings tabs and add autocorrect toggle ([c8c3f3](https://github.com/versenilvis/ClakIME/commit/c8c3f31c3f9edce9ff3c267c148b733849240571))
- Autocorrect scrambled dudowjc and dduowjc to được ([3c9eb4](https://github.com/versenilvis/ClakIME/commit/3c9eb4208149a9d559c157be6b4d010544831786))
- Sync fcitx environment variables to systemd and dbus ([545179](https://github.com/versenilvis/ClakIME/commit/5451793e43637fb6786c878c5fbd984d5a940e82))
- Add KDE Plasma support and desktop shell filtering ([bba926](https://github.com/versenilvis/ClakIME/commit/bba926f5658c907f48e2a9effb0c0c85326d714f))

### Performance

- Optimize user_words lookup using pre-indexed base vowels ([89c19d](https://github.com/versenilvis/ClakIME/commit/89c19d0ec54ded2c9fadc49c8a9b5eed41f9858f))

### Refactors

- Clean up codebase and decouple app profiles ([f65dd8](https://github.com/versenilvis/ClakIME/commit/f65dd83898e3c3717d063cc21b077d882f02b109))
- Extract unit tests into engine/tests suite ([4f81ac](https://github.com/versenilvis/ClakIME/commit/4f81ac99a7dc5c748e9e1218e826178af828ecd9))

## [v0.5.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.5.0) - 2026-10-10

### Bug fixes

- Synthetic repeat for held transform keys on wayland ([6f3369](https://github.com/versenilvis/ClakIME/commit/6f33696a2a6ad72cb45b5a1f90d7162ba962b7e0))
- Holding backspace not working ([ec5af4](https://github.com/versenilvis/ClakIME/commit/ec5af4201e22914c183d25daa74efb127f05d4cb))
- Typing "speedtest" missing "e" ([b98a74](https://github.com/versenilvis/ClakIME/commit/b98a7424ca680f9d318372dac54cb182e26e6e47))
- Closes typed as cloes ([f8d6fa](https://github.com/versenilvis/ClakIME/commit/f8d6fa1096f5e9ba02f74e2a97b231f677490b0c))
- Address bar autocomplete with spaces ([c6c337](https://github.com/versenilvis/ClakIME/commit/c6c33765a03baf0e8e64d53146191e5f9192d57d))

### Documentation

- Update docs ([2e6bb3](https://github.com/versenilvis/ClakIME/commit/2e6bb3562dabef3613ae5289a1b84139289f18c3))
- Update menu section ([41012b](https://github.com/versenilvis/ClakIME/commit/41012bfd083b0608fb14557006a1fbcbfa872ef1))

### Features

- Support steam client ([14bf58](https://github.com/versenilvis/ClakIME/commit/14bf589c7b4dde21e47a906b7e316bc4908865ee))

### Refactors

- Seperate state into small modules ([23640f](https://github.com/versenilvis/ClakIME/commit/23640f0b783a57bef65a8b6bd2ebfac9e6e85ae2))

## [v0.4.5](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.5) - 2026-10-08

### Documentation

- Small note about testing environment ([03a1a2](https://github.com/versenilvis/ClakIME/commit/03a1a2beb6c7fb8194d1a397a9b0caeb9ad86661))

### Performance

- Trim down to retain only Vietnamese and necessary characters ([1a72ee](https://github.com/versenilvis/ClakIME/commit/1a72eefa77368f5f706778388e179d77028298cc))
- Compress release archives with xz and auto-extract in installer ([05a03b](https://github.com/versenilvis/ClakIME/commit/05a03bc7ff16983fde5e4395756e658fcd10410a))

## [v0.4.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.4) - 2026-10-07

### Bug fixes

- Use fcitx5 dbus controller to add clak and switch im reliably ([87a6c5](https://github.com/versenilvis/ClakIME/commit/87a6c52eedc815ba62ab439100bac3e175c98ad4))

## [v0.4.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.3) - 2026-10-07

### Bug fixes

- Add doctor reminder in post_upgrade and ensure 1-click activates clak immediately ([1b6a71](https://github.com/versenilvis/ClakIME/commit/1b6a71b9d863ed44e69e556744d73a116b09c5c9))

## [v0.4.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.2) - 2026-10-07

### Bug fixes

- Redesign doctor tab layout to prevent horizontal overflow ([b4ccae](https://github.com/versenilvis/ClakIME/commit/b4ccae54bd1dbe5951c54f688a3570557ab04f7f))
- Dynamic layout for doctor console log to eliminate empty void ([d5cecd](https://github.com/versenilvis/ClakIME/commit/d5cecdaeeaa612909a664fc34661255f46281118))

### Documentation

- Fix typos and enhance readability ([4e8b53](https://github.com/versenilvis/ClakIME/commit/4e8b533e235d0f77afbfda58a5d83ae22b8dae5b))
- Indicate that clak menu, not its core ([d4161a](https://github.com/versenilvis/ClakIME/commit/d4161af18b608d57a81d21381b28c2f40245846f))

### Features

- Backspace hold policy to prevent over-deletion ([6af36d](https://github.com/versenilvis/ClakIME/commit/6af36d3787b7c74a3cc47d1272e52b6c69f1b46e))
- Binary replacement detection in engine and one-click reload in ui ([18606f](https://github.com/versenilvis/ClakIME/commit/18606fa302131b85790fdfc5285c665bc222356f))
- Tolerance for lagging surrounding text during rapid typing ([dbb3f0](https://github.com/versenilvis/ClakIME/commit/dbb3f09d4bbf11cb71c8e61848ae8e5b0dc4394b))
- Dynamically update subModeLabel to VI and EN ([0dd908](https://github.com/versenilvis/ClakIME/commit/0dd9082e46a5e5b8c0bfafd07120ecea45b8b016))
- Packaging udev rules and 1-click compatibility setup in clak-gui ([049665](https://github.com/versenilvis/ClakIME/commit/049665337eb606bc011cdfa9b66f30c7be89000c))
- Prompt user to run diagnostics in AUR install and auto-run diagnostics on gui startup ([4f3a89](https://github.com/versenilvis/ClakIME/commit/4f3a8900b5c4d8e2b23ebd29e2e57eccce423786))

### Performance

- Optimize for input using draftjs ([cccb3c](https://github.com/versenilvis/ClakIME/commit/cccb3c83bb542d3ce7e662dd38eb3937f59ab69b))

## [v0.4.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.1) - 2026-10-06

### Documentation

- Reformat ([7550ab](https://github.com/versenilvis/ClakIME/commit/7550ab78b2c382c64f306872353a234a414c9404))
- Settings menu and feedback info ([e37c90](https://github.com/versenilvis/ClakIME/commit/e37c909c528b85ac83e9545791847af502d1e471))

### Performance

- Trim unused font weights, disable accessibility, and enable fat LTO ([23e9d6](https://github.com/versenilvis/ClakIME/commit/23e9d697a703893ee2798ef7440e2dc3103fd09a))

## [v0.4.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.4.0) - 2026-10-06

### Features

- Automatically diagnose system issues ([#2](https://github.com/versenilvis/ClakIME/issues/2)) ([915456](https://github.com/versenilvis/ClakIME/commit/915456a48f984adfdeffa9425571e2e039c860f6))

### Performance

- Maximize production performance and optimize storage caching ([820aa3](https://github.com/versenilvis/ClakIME/commit/820aa31076ba40a5092f27a9a3dfe39c5841d3b0))

## [v0.3.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.3.2) - 2026-10-05

## [v0.3.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.3.1) - 2026-10-05

### Bug fixes

- Eliminate timing flake in rapid selection deletion test ([d6eb2a](https://github.com/versenilvis/ClakIME/commit/d6eb2a7c7fe5302d605b637fed3b8dc1390745b6))

### Documentation

- Refine Clak feature descriptions in README ([c4ebef](https://github.com/versenilvis/ClakIME/commit/c4ebef4bdfaa8090274985726e02bc3f2218f0dd))

### Features

- Support jetbrains apps ([f9b6db](https://github.com/versenilvis/ClakIME/commit/f9b6db21067cb89f10d21105612e5f87b48022ac))

## [v0.3.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.3.0) - 2026-10-05

### Bug fixes

- Fix duplicate characters by restoring backspace release events and delay pacing ([270f1c](https://github.com/versenilvis/ClakIME/commit/270f1c41e6d33577fafbd7dec0cbd7a9c791c1ae))
- Restore classic 950x700 floating window size ([a8a9b9](https://github.com/versenilvis/ClakIME/commit/a8a9b9ba8998fa748fa16ce51194340d7af6e248))

### Documentation

- Small note ([91d3d8](https://github.com/versenilvis/ClakIME/commit/91d3d8f6d876cd47448e1206c9b3cf2c02dd048a))
- Add image to uninstall ([9ae079](https://github.com/versenilvis/ClakIME/commit/9ae0798878fd2656d6908b288a22e79f52610267))

## [v0.2.11](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.11) - 2026-10-05

### Bug fixes

- Using renderer-skia-opengl to render correct font ([f97b77](https://github.com/versenilvis/ClakIME/commit/f97b776982c1c461cd7357a5d9cdd67f7cdc4449))

### Documentation

- Small note ([d2c22c](https://github.com/versenilvis/ClakIME/commit/d2c22c83f507c77bfb04da67b00a0ac092fb16fd))

### Features

- Uninstall setting option ([5e0219](https://github.com/versenilvis/ClakIME/commit/5e02193adc108aadeeae62cbf104d99c0ca9091b))

## [v0.2.10](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.10) - 2026-10-05

### Bug fixes

- Prevent word deletion on space and improve terminal compatibility ([#1](https://github.com/versenilvis/ClakIME/issues/1)) ([8055aa](https://github.com/versenilvis/ClakIME/commit/8055aa608f383df91ee533713c99f8229fdfd5fc))

## [v0.2.9](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.9) - 2026-10-05

### Bug fixes

- Resolve installer hangs, dynamic download size, and optimize install flow ([8b7325](https://github.com/versenilvis/ClakIME/commit/8b7325670cd5126e14a973211258078f4341f2ea))
- Always restore original fcitx5 config backup on uninstall ([927c5e](https://github.com/versenilvis/ClakIME/commit/927c5ec8e651f387639335886051de697a454d09))
- Resolve ubuntu compatibility, desktop path, and multiarch paths ([9855fa](https://github.com/versenilvis/ClakIME/commit/9855fa32d787e1957ac25c8ee48e2f9f04d030dd))
- Enable window resizing, fix sidebar clipping and add tab scrollview ([e7ee95](https://github.com/versenilvis/ClakIME/commit/e7ee9592de04a5200e8df68b789c3ac1bc95d0ab))
- Adjust default floating window size to 880x560 ([2e49c4](https://github.com/versenilvis/ClakIME/commit/2e49c47000a5bd0ee2ab98f4347903c664f5de13))

### Features

- Prompt user to install fcitx5 if missing and stop if declined ([f42173](https://github.com/versenilvis/ClakIME/commit/f42173df2d12b48d1276435376da0b8b575f7d8a))

### Refactors

- Apply safe installer enhancements and avoid invasive system changes ([1b293f](https://github.com/versenilvis/ClakIME/commit/1b293f9b18a3dbc5417a14393e445b1960eb7c54))
- Remove dead pkg_cmd variable and streamline ensure_fcitx5 ([4f291a](https://github.com/versenilvis/ClakIME/commit/4f291a83d1af5820764b61ad97e239605677097c))

## [v0.2.9](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.9) - 2026-10-05

### Bug fixes

- Resolve installer hangs, dynamic download size, and optimize install flow ([8b7325](https://github.com/versenilvis/ClakIME/commit/8b7325670cd5126e14a973211258078f4341f2ea))
- Always restore original fcitx5 config backup on uninstall ([927c5e](https://github.com/versenilvis/ClakIME/commit/927c5ec8e651f387639335886051de697a454d09))
- Resolve ubuntu compatibility, desktop path, and multiarch paths ([9855fa](https://github.com/versenilvis/ClakIME/commit/9855fa32d787e1957ac25c8ee48e2f9f04d030dd))

### Features

- Prompt user to install fcitx5 if missing and stop if declined ([f42173](https://github.com/versenilvis/ClakIME/commit/f42173df2d12b48d1276435376da0b8b575f7d8a))

### Refactors

- Apply safe installer enhancements and avoid invasive system changes ([1b293f](https://github.com/versenilvis/ClakIME/commit/1b293f9b18a3dbc5417a14393e445b1960eb7c54))
- Remove dead pkg_cmd variable and streamline ensure_fcitx5 ([4f291a](https://github.com/versenilvis/ClakIME/commit/4f291a83d1af5820764b61ad97e239605677097c))

## [v0.2.8](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.8) - 2026-10-04

### Bug fixes

- Preserve wayland environment on fcitx5 reload and enable local configuration ([eb18b6](https://github.com/versenilvis/ClakIME/commit/eb18b61a3646af023d6d35e2b9bddf941d05d8ae))
- Import sf pro text font and increase feature title weight ([020c7a](https://github.com/versenilvis/ClakIME/commit/020c7a3ddb016e89b61fd178fbbc48490d2f0866))

## [v0.2.7](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.7) - 2026-10-04

### Bug fixes

- Restore authentic clak logo icons with high contrast ([7e06d4](https://github.com/versenilvis/ClakIME/commit/7e06d4ec6f1e3263e66d75c6b943723e340fcb75))

## [v0.2.6](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.6) - 2026-10-04

### Documentation

- Highlight recommendation to use only Clak with terminal colors ([d2c11a](https://github.com/versenilvis/ClakIME/commit/d2c11a6f144601b485957a46b6d6b54051382c84))
- Sync notify-send message and guard tag existence ([e20a61](https://github.com/versenilvis/ClakIME/commit/e20a61ecef8e0682833bb761687c945d9d93df5d))

### Features

- Show VI/EN state at input cursor and keep tray icon stable ([380e9a](https://github.com/versenilvis/ClakIME/commit/380e9a57427db587639dcf7fed7d1d6f6246cf7a))

## [v0.2.5](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.5) - 2026-10-04

### Bug fixes

- Make icons white with black border and fix library path ([4bc5b5](https://github.com/versenilvis/ClakIME/commit/4bc5b577863e422aa54519fb665336cc6ae96746))

## [v0.2.4](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.4) - 2026-10-04

### Bug fixes

- Refresh all icons to white contrast and update en mode indicator ([c8f7b1](https://github.com/versenilvis/ClakIME/commit/c8f7b1153517b701259d19d06480b17626aa2ca0))
- Fix ctrl+shift toggle by preserving modifier state across reset ([ff8253](https://github.com/versenilvis/ClakIME/commit/ff8253cf299838b7a677d7581e2df94d7dd3044a))

## [v0.2.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.3) - 2026-10-04

### Bug fixes

- Detect and clean residual fcitx5 profile and config in uninstall ([98f723](https://github.com/versenilvis/ClakIME/commit/98f7238343c3286845c9449cf553fc01bfcb698c))
- Restart fcitx5 on uninstall to immediately flush tray icon ([95b416](https://github.com/versenilvis/ClakIME/commit/95b41629e406b71c724c19c5920797365fd398e6))
- Use white fill for status icons and add post-install notification ([0511a1](https://github.com/versenilvis/ClakIME/commit/0511a15a18b9377000756d8aefb4c4c32f012de8))
- Add subtle dark contrast border to status icons ([524e76](https://github.com/versenilvis/ClakIME/commit/524e76a318b17f7ae745bbdc42a327ead62cff0a))

### Documentation

- Fix file path ([e62505](https://github.com/versenilvis/ClakIME/commit/e62505cb4d8a07bde3612e1d8ea4006894efcb7e))
- Fix relative file paths from docs directory ([ed9f15](https://github.com/versenilvis/ClakIME/commit/ed9f15129a61ae00ac777ecb22f75435d971504b))

### Features

- Add tag recipe for automated release bumping ([70ac42](https://github.com/versenilvis/ClakIME/commit/70ac426a64c66931f29225b9db47afa7348d1223))
- Add clak-bin package and update readme ([213681](https://github.com/versenilvis/ClakIME/commit/213681f2306ce643ffafdcc7a60847d203f26cc5))

### Refactors

- Organize recipes into logical groups ([91ca79](https://github.com/versenilvis/ClakIME/commit/91ca793661c557db4d077deae1acd2d3840c09cd))

## [v0.2.3](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.3) - 2026-10-04

### Bug fixes

- Detect and clean residual fcitx5 profile and config in uninstall ([98f723](https://github.com/versenilvis/ClakIME/commit/98f7238343c3286845c9449cf553fc01bfcb698c))
- Restart fcitx5 on uninstall to immediately flush tray icon ([95b416](https://github.com/versenilvis/ClakIME/commit/95b41629e406b71c724c19c5920797365fd398e6))
- Use white fill for status icons and add post-install notification ([0511a1](https://github.com/versenilvis/ClakIME/commit/0511a15a18b9377000756d8aefb4c4c32f012de8))
- Add subtle dark contrast border to status icons ([524e76](https://github.com/versenilvis/ClakIME/commit/524e76a318b17f7ae745bbdc42a327ead62cff0a))

### Documentation

- Fix file path ([e62505](https://github.com/versenilvis/ClakIME/commit/e62505cb4d8a07bde3612e1d8ea4006894efcb7e))
- Fix relative file paths from docs directory ([ed9f15](https://github.com/versenilvis/ClakIME/commit/ed9f15129a61ae00ac777ecb22f75435d971504b))

### Features

- Add tag recipe for automated release bumping ([70ac42](https://github.com/versenilvis/ClakIME/commit/70ac426a64c66931f29225b9db47afa7348d1223))
- Add clak-bin package and update readme ([213681](https://github.com/versenilvis/ClakIME/commit/213681f2306ce643ffafdcc7a60847d203f26cc5))

### Refactors

- Organize recipes into logical groups ([91ca79](https://github.com/versenilvis/ClakIME/commit/91ca793661c557db4d077deae1acd2d3840c09cd))

## [v0.2.2](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.2) - 2026-10-04

### Bug fixes

- Optimize package size and add missing app descriptions ([90d896](https://github.com/versenilvis/ClakIME/commit/90d8966fd13e2f6d5bc6671373c16d7b56ff4284))

## [v0.2.1](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.1) - 2026-10-04

### Bug fixes

- Set _pkgname to ClakIME for archive root folder ([38c957](https://github.com/versenilvis/ClakIME/commit/38c9578fcb1384bf67c89e8e0b90412578b6df65))

## [v0.2.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.2.0) - 2026-10-04

<div align="center">
  <img width="949" height="700" alt="image" src="https://github.com/user-attachments/assets/778c2e42-b4a5-46db-96df-2e1858077601" />
  
  <strong>NEW UI</strong>
  
</div>

### Bug fixes

- Add 50ms guard against false resets from web applications ([cadbb2](https://github.com/versenilvis/ClakIME/commit/cadbb25c8680e8186dd03354ed916fec934f55b0))
- Handle rapid selection deletion and prevent buffering shortcut keys ([3999a3](https://github.com/versenilvis/ClakIME/commit/3999a35d73d754a15e58de6288c35d227ce16980))
- Default excluded apps and macros to empty ([42cf4a](https://github.com/versenilvis/ClakIME/commit/42cf4ac8161d2ebcff000b4f9026712d3e3604b7))
- Guard against stale selection in browser autocomplete detection ([751bdc](https://github.com/versenilvis/ClakIME/commit/751bdc4e9cf138d2d1ca5a2bc570d13fbfc0882b))
- Resolve autostart disable dispatch in clak ([bde478](https://github.com/versenilvis/ClakIME/commit/bde47837436fa705a89d0585341f090c5550019d))
- Correct clak_config_free return type to void in core.h ([bd677c](https://github.com/versenilvis/ClakIME/commit/bd677c2d5fbfa00f90879b185d3f046439100586))
- Clean environment conf when disabling autostart ([3fbe4a](https://github.com/versenilvis/ClakIME/commit/3fbe4a77cd70aa0dab5ed325ce3d4ae38c48b15f))
- Bound per-app state map to prevent unbounded memory growth ([3645af](https://github.com/versenilvis/ClakIME/commit/3645af6306c9582950fce02d18f6b27131a9b100))

### Documentation

- Update installing guide ([8b671c](https://github.com/versenilvis/ClakIME/commit/8b671c2efc3d529844ba7a2d1d4bf1d6a0996f92))
- Add wps proof ([da784b](https://github.com/versenilvis/ClakIME/commit/da784b1558acbbe0ae874761473597d85cfdfaa3))
- Add comprehensive test documentation with test case tables ([0d1870](https://github.com/versenilvis/ClakIME/commit/0d18708e917d25bbcf4c580107e94f728681f351))
- Enrich technical documentation with architecture diagram, invariants, dispatch paths, and API surface ([3fe2b8](https://github.com/versenilvis/ClakIME/commit/3fe2b81fd977e37e852ba4fa15ae7feedb4aa582))
- Adjust capitalization to natural sentence casing across docs ([c42d84](https://github.com/versenilvis/ClakIME/commit/c42d845e07b9f7bd837e13b0c4e38a3f79951894))
- Add api.md reference manual covering C-FFI surface and data structures ([782322](https://github.com/versenilvis/ClakIME/commit/7823224ec690e326b8a494661ac68f5922724598))
- Replace absolute file URI links with relative repository paths ([695e93](https://github.com/versenilvis/ClakIME/commit/695e93636f21a3acc2b7fd9a0ed8879166be5aff))

### Features

- Add configuration system, inotify reload, and shortcuts ([7f5830](https://github.com/versenilvis/ClakIME/commit/7f58301f0b1c73967798ce8e449d9ee784dba9ca))
- Add clak bench CLI with group filtering and p99 regression assertion ([740950](https://github.com/versenilvis/ClakIME/commit/74095031540ad10db5dbb1535b4739f8675c0c72))
- Reset composition on mouse click via libinput tracker ([6e8660](https://github.com/versenilvis/ClakIME/commit/6e8660b79fa5875c311b61efa812b02ed45b33d9))
- Add clak doctor environment diagnostic utility and just recipe ([c92886](https://github.com/versenilvis/ClakIME/commit/c9288698e428601daea3f3055f5f86f5365a4963))
- Add standalone uninstall script ([bc12ed](https://github.com/versenilvis/ClakIME/commit/bc12ed2900b4034516d64f4b146a75367e95b5ee))
- Add wps office compatibility detection, wrappers, and benchmark tooling ([9ec566](https://github.com/versenilvis/ClakIME/commit/9ec566467d612230218c79eac6b81d361d99c016))
- Add autostart management and update configuration ([857321](https://github.com/versenilvis/ClakIME/commit/8573215be42a9e775821b81908bc5ac14e70ee54))
- Add autostart management subcommand and doctor check ([bbdc3c](https://github.com/versenilvis/ClakIME/commit/bbdc3c80c66e1ea865a3ab89340c8f0b4f13ba25))
- Configure autostart on install and cleanup on uninstall ([4f9a39](https://github.com/versenilvis/ClakIME/commit/4f9a3945abe124e116596badf3bc1d3501520822))
- Support macro expansion with case matching and enter tab triggers ([071485](https://github.com/versenilvis/ClakIME/commit/071485ed8fab3a82f215fa076d39c474f8cbe339))
- Separate safety timeout into fast 50ms default and 250ms selection deletion ([016bc1](https://github.com/versenilvis/ClakIME/commit/016bc15055b8fcd3037eba5cf9d79930f559be66))
- Implement auto capitalize after sentence boundary ([c6beaa](https://github.com/versenilvis/ClakIME/commit/c6beaa98dd57ff43c28ace50dcc3c2dfa9a9031c))
- Add adaptive wait latency tracking for dynamic safety recovery ([0cf313](https://github.com/versenilvis/ClakIME/commit/0cf31306af6a697415799f1f5b96e9a4ed4292de))
- Support fallback to fcitx program and detect terminal editor processes on gnome ([74252d](https://github.com/versenilvis/ClakIME/commit/74252d5ef610d08ca56f43f72434ac652ea9e8c5))
- Add clak-gui Slint configuration application ([175073](https://github.com/versenilvis/ClakIME/commit/175073131401d541e8229e29104153ddc333676c))
- Add settings action to tray icon menu ([abdbca](https://github.com/versenilvis/ClakIME/commit/abdbcaa423f05a20f16f46b5bb1601d26c160c32))

### Performance

- Narrow mutex lock to emission and release during thread sleeps ([364888](https://github.com/versenilvis/ClakIME/commit/364888955b3953bdee113426ae05bf0a432bbb87))

### Refactors

- Rename bin to cli ([3d1ae8](https://github.com/versenilvis/ClakIME/commit/3d1ae8b07321f11ae10d41dcb2e119f184279952))

### Security

- Auto vuln scan ([226ade](https://github.com/versenilvis/ClakIME/commit/226ade324032876558738d52d1567491f5397813))
- Verify sha256 checksums before archive extraction ([95c19c](https://github.com/versenilvis/ClakIME/commit/95c19c156b8e9718110b4bbf8bd4da45b2fb3e06))

## [v0.1.0](https://github.com/versenilvis/ClakIME/releases/tag/v0.1.0) - 2026-10-02

### Bug fixes

- Detect wayland and gtk4 terminals ([d648d1](https://github.com/versenilvis/ClakIME/commit/d648d188d17f8fec4a567e27f3148e30d761a7a5))
- Wrong cursor detector ([41e410](https://github.com/versenilvis/ClakIME/commit/41e4101734f87b3c91a7c0a488c9c194c00c7448))
- Accidentally triggered wrong flag ([298504](https://github.com/versenilvis/ClakIME/commit/2985048d09bc8b7f02b0f2cd1a89f4d9bebe0ae7))
- Fix typing over selection and clippy ([b63766](https://github.com/versenilvis/ClakIME/commit/b6376625f76c1f9d0c6ec752fcc55e8d02dbdbae))
- Set cargoRoot for engine ([cea1a3](https://github.com/versenilvis/ClakIME/commit/cea1a3f1fa3a139d5edd71239f83f8ec396f970e))

### Documentation

- Telegram and neovim ([979166](https://github.com/versenilvis/ClakIME/commit/9791668314056bb9bc18531ebc76eb4d2ee32d57))
- Removed test message ([02f68e](https://github.com/versenilvis/ClakIME/commit/02f68e04b1c4ad295b1b77f70d8f2d58a5277bf6))
- Fix neovim format ([ae3159](https://github.com/versenilvis/ClakIME/commit/ae3159f134c4b896171e560e5f9b4511b0b6245e))
- Document cursor near word and why surrounding over uinput ([4a4d0d](https://github.com/versenilvis/ClakIME/commit/4a4d0d6008869a92cf6e670b01fac41d986eaeb8))
- Add vscode family pacing and xterm.js explanation ([92fe5c](https://github.com/versenilvis/ClakIME/commit/92fe5c5d1744012485585c82f0ff6877f63439fc))

### Features

- Clak input method ([456376](https://github.com/versenilvis/ClakIME/commit/4563768f17a774cde88597532dd2f678d4e97c90))
- Cursor detector ([982ba6](https://github.com/versenilvis/ClakIME/commit/982ba676cd07b75888e9df223f1ef2135a67f3ad))
- Detect vscode family ([7ed102](https://github.com/versenilvis/ClakIME/commit/7ed102f204e65de8ff28cd92ac8d58f5c60c008e))
- Install and update ([4650f3](https://github.com/versenilvis/ClakIME/commit/4650f3e3ba0ff01049679c3c5d0c72ee9e3fd0db))
