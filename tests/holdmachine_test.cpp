// SPDX-License-Identifier: GPL-2.0-or-later
// Port of extension/tests/holdMachine.test.js from Accent Hold, case by case,
// plus tests of the table parser. Run: make test
#include "../src/accenttable.h"
#include "../src/holdmachine.h"

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace accenthold;

static int failures = 0;
static const Table DEFAULT = parseAccentLines(defaultAccentLines());

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};
static void check(bool cond, const std::string &msg) {
    if (!cond)
        throw Fail(msg);
}

template <typename F>
static void test(const char *name, F fn) {
    try {
        fn();
        std::printf("PASS %s\n", name);
    } catch (const Fail &e) {
        failures++;
        std::printf("FAIL %s: %s\n", name, e.what());
    }
}

static std::string kinds(const std::vector<Action> &actions) {
    static const char *names[] = {"arm",  "disarm", "release", "show",
                                  "move", "hide",   "replace"};
    std::string s;
    for (const auto &a : actions)
        s += std::string(s.empty() ? "" : ",") +
             names[static_cast<int>(a.kind)];
    return s;
}

static KeyInfo mk(uint32_t keyval, int keycode, const std::string &ch,
                  uint32_t state = 0) {
    KeyInfo k;
    k.keyval = keyval;
    k.keycode = keycode;
    k.ch = ch;
    k.state = state;
    return k;
}
static KeyInfo up(KeyInfo k) {
    k.release = true;
    return k;
}
static KeyInfo shortcut(KeyInfo k) {
    k.shortcut = true;
    return k;
}

static const KeyInfo E = mk(0x65, 18, "e");
static const KeyInfo EUP = up(E);
static const KeyInfo X = mk(0x78, 45, "x");
static KeyInfo digit(int n) {
    return mk(0x30 + n, n + 1, std::to_string(n));
}
static KeyInfo nav(const std::string &name) {
    static const std::map<std::string, uint32_t> KEYVALS{
        {"Left", 0xff51},     {"Up", 0xff52},       {"Right", 0xff53},
        {"Down", 0xff54},     {"Tab", 0xff09},      {"ISO_Left_Tab", 0xfe20},
        {"Return", 0xff0d},   {"KP_Enter", 0xff8d}, {"space", 0x20},
        {"Escape", 0xff1b},   {"KP_Left", 0xff96},  {"KP_Up", 0xff97},
        {"KP_Right", 0xff98}, {"KP_Down", 0xff99},
    };
    KeyInfo k;
    k.keyval = KEYVALS.at(name);
    k.name = name;
    if (name == "space")
        k.ch = " ";
    return k;
}

static HoldMachine machine(const Table *t = &DEFAULT, bool pick = false) {
    return HoldMachine([t]() -> const Table & { return *t; },
                       [pick] { return pick; });
}
static std::vector<Action> open(HoldMachine &m) {
    m.key(E);
    return m.holdElapsed();
}
static bool isReplace(const std::vector<Action> &a, const std::string &base,
                      const std::string &text) {
    return kinds(a) == "hide,replace" && a[1].base == base &&
           a[1].text == text;
}
static int eCount() { return static_cast<int>(DEFAULT.at("e").size()); }

int main() {
    // -- tap and hold ------------------------------------------------------
    test("tap types the letter and disarms", [] {
        auto m = machine();
        check(!m.key(E).consumed, "press passes");
        auto r = m.key(EUP);
        check(!r.consumed && kinds(r.actions) == "disarm", "release disarms");
    });
    test("arm carries the key so the release can be forwarded later", [] {
        auto m = machine();
        auto r = m.key(E);
        check(kinds(r.actions) == "arm" && r.actions[0].key.keyval == 0x65,
              "arm with key");
    });
    test("hold releases the key for the application, then shows", [] {
        auto m = machine();
        m.key(E);
        auto a = m.holdElapsed();
        check(kinds(a) == "release,show", "release before show");
        check(a[0].key.keyval == 0x65 && a[0].key.keycode == 18,
              "release of the held key");
        check(a[1].candidates == DEFAULT.at("e"), "candidates");
    });
    test("hold then digit replaces", [] {
        auto m = machine();
        check(kinds(m.key(E).actions) == "arm", "arms");
        check(m.holdElapsed()[1].kind == ActionKind::Show, "shows");
        check(!m.key(EUP).consumed, "release reaches the app");
        auto r = m.key(digit(2));
        check(r.consumed, "digit swallowed");
        check(isReplace(r.actions, "e", "è"), "replace è");
    });
    test("pick on release: opens with nothing highlighted", [] {
        auto m = machine(&DEFAULT, true);
        check(open(m)[1].index == -1, "no highlight");
    });
    test("pick on release: release after moving picks", [] {
        auto m = machine(&DEFAULT, true);
        open(m);
        check(m.key(nav("Right")).actions[0].index == 0, "first Right -> 0");
        m.key(up(nav("Right")));
        check(m.key(nav("Right")).actions[0].index == 1, "moves right");
        auto r = m.key(EUP);
        check(!r.consumed, "held-key release reaches the application");
        check(isReplace(r.actions, "e", "è"), "picks highlighted");
        check(m.state() == State::Idle, "idle after the pick");
    });
    test("pick on release: Left from no highlight goes to the last", [] {
        auto m = machine(&DEFAULT, true);
        open(m);
        auto r = m.key(nav("Left"));
        check(kinds(r.actions) == "move" && r.actions[0].index == eCount() - 1,
              "last");
    });
    test("pick on release: release without moving keeps the letter", [] {
        auto m = machine(&DEFAULT, true);
        open(m);
        auto r = m.key(EUP);
        check(!r.consumed && kinds(r.actions) == "hide", "nothing picked");
        check(m.state() == State::Idle, "closed");
    });
    test("pick on release: Enter with nothing highlighted goes on", [] {
        auto m = machine(&DEFAULT, true);
        open(m);
        auto r = m.key(nav("Return"));
        check(!r.consumed && kinds(r.actions) == "hide", "plain letter kept");
    });
    test("pick on release: off by default", [] {
        auto m = machine();
        open(m);
        m.key(nav("Right"));
        check(m.key(EUP).actions.empty(), "nothing picked");
        check(m.state() == State::Open, "still shown");
    });
    test("pick on release: a quick tap is unchanged", [] {
        auto m = machine(&DEFAULT, true);
        m.key(E);
        auto r = m.key(EUP);
        check(!r.consumed && kinds(r.actions) == "disarm", "tap disarms");
    });
    test("pick on release: letting go of Shift first changes nothing", [] {
        auto m = machine(&DEFAULT, true);
        KeyInfo bigE = mk(0x45, 18, "E", 1);
        KeyInfo shift = mk(0xffe1, 42, "", 1);
        shift.modifier = true;
        m.key(bigE);
        m.holdElapsed();
        m.key(nav("Right"));
        check(!m.key(up(shift)).consumed, "Shift release reaches the app");
        check(m.key(E).consumed, "repeat, now lowercase, swallowed");
        auto r = m.key(EUP);
        check(!r.consumed, "release reaches the app");
        check(isReplace(r.actions, "E", "É"), "picks É");
    });
    test("holdElapsed when not armed does nothing", [] {
        auto m = machine();
        check(m.holdElapsed().empty(), "idle");
        open(m);
        check(m.holdElapsed().empty(), "already open");
    });
    test("holdElapsed with a table entry that vanished goes idle", [] {
        Table t{{"e", {"é"}}};
        auto m = machine(&t);
        m.key(E);
        t.erase("e");
        check(m.holdElapsed().empty(), "no show");
        check(m.state() == State::Idle, "idle");
    });
    test("empty table entries never arm", [] {
        Table t{{"e", {}}};
        auto m = machine(&t);
        check(m.key(E).actions.empty(), "empty entry ignored");
    });
    test("arrows move, a digit chooses", [] {
        auto m = machine();
        open(m);
        check(m.key(nav("Right")).actions[0].index == 1, "moves right");
        auto r = m.key(digit(2));
        check(r.consumed && r.actions[1].text == "è", "digit 2 is è");
    });
    // -- space dismisses and keeps the plain letter; Enter picks -----------
    test("space while open closes without choosing and goes through", [] {
        auto m = machine();
        open(m);
        m.key(EUP);
        auto r = m.key(nav("space"));
        check(!r.consumed && kinds(r.actions) == "hide", "only hides");
        check(m.state() == State::Idle, "idle");
    });
    for (const char *name : {"Return", "KP_Enter"}) {
        test(name, [name] {
            auto m = machine();
            open(m);
            m.key(EUP);
            auto r = m.key(nav(name));
            check(r.consumed, "swallowed");
            check(isReplace(r.actions, "e", "é"), "picks the first variant");
            check(m.state() == State::Idle, "idle");
        });
    }
    test("Enter picks the variant after the arrows moved it", [] {
        auto m = machine();
        open(m);
        m.key(EUP);
        m.key(nav("Right"));
        auto r = m.key(nav("Return"));
        check(r.consumed && isReplace(r.actions, "e", "è"), "picks è");
    });
    test("keypad navigation, space still dismisses, KP_Enter picks", [] {
        auto m = machine();
        open(m);
        m.key(nav("KP_Right"));
        auto r = m.key(nav("space"));
        check(!r.consumed && kinds(r.actions) == "hide", "space goes through");
        open(m);
        m.key(nav("Left"));
        check(m.key(nav("KP_Enter")).consumed, "KP_Enter picks");
    });
    // -- the held letter pressed again -------------------------------------
    test("held letter again before its release is a repeat", [] {
        auto m = machine();
        open(m);
        auto r = m.key(E);
        check(r.consumed && r.actions.empty(), "repeat swallowed");
        check(m.state() == State::Open, "still open");
    });
    test("held letter again after its release is a new keystroke", [] {
        auto m = machine();
        open(m);
        check(!m.key(EUP).consumed, "release forwarded");
        auto r = m.key(E);
        check(!r.consumed, "second e reaches the app");
        check(kinds(r.actions) == "hide,arm", "hides and arms again");
        check(m.state() == State::Armed, "armed");
        check(!m.key(EUP).consumed && m.state() == State::Idle, "tap: ee");
    });
    test("other key while open keeps the letter", [] {
        auto m = machine();
        open(m);
        auto r = m.key(X);
        check(!r.consumed && r.actions[0].kind == ActionKind::Hide,
              "x passes and hides");
    });
    test("non-accentable keys and shortcuts never arm", [] {
        auto m = machine();
        check(m.key(X).actions.empty(), "x");
        check(m.key(shortcut(E)).actions.empty(), "Ctrl+e");
    });
    // -- swallowed keys stay swallowed until released ----------------------
    test("a chosen digit: its repeats and release never reach the app", [] {
        auto m = machine();
        open(m);
        m.key(EUP);
        check(m.key(digit(1)).consumed, "press chooses");
        check(m.state() == State::Idle, "idle");
        auto rep = m.key(digit(1));
        check(rep.consumed && rep.actions.empty(), "repeat swallowed");
        check(m.key(up(digit(1))).consumed, "release swallowed");
        check(!m.key(digit(1)).consumed, "next press is a plain digit");
    });
    test("Escape release swallowed, held letter release is not", [] {
        auto m = machine();
        open(m);
        check(m.key(nav("Escape")).consumed, "Escape press");
        check(m.key(up(nav("Escape"))).consumed, "Escape release");
        check(!m.key(EUP).consumed, "held letter release forwarded");
    });
    test("cancel forgets swallowed keys", [] {
        auto m = machine();
        open(m);
        m.key(digit(9)); // out of range: swallowed, popup stays
        m.cancel();
        check(!m.key(up(digit(9))).consumed, "release forwarded after cancel");
    });
    test("keypad arrows navigate like the arrows", [] {
        auto m = machine();
        open(m);
        check(m.key(nav("KP_Right")).actions[0].index == 1, "KP_Right");
        check(m.key(nav("KP_Left")).actions[0].index == 0, "KP_Left");
        check(m.key(nav("KP_Down")).actions[0].index == 1, "KP_Down");
        check(m.key(nav("KP_Up")).actions[0].index == 0, "KP_Up");
    });
    // -- navigation and selection ------------------------------------------
    test("Tab and ISO_Left_Tab navigate", [] {
        auto m = machine();
        open(m);
        check(m.key(nav("Tab")).actions[0].index == 1, "Tab forward");
        check(m.key(nav("ISO_Left_Tab")).actions[0].index == 0, "Shift+Tab");
    });
    test("navigation wraps around", [] {
        auto m = machine();
        open(m);
        check(m.key(nav("Left")).actions[0].index == eCount() - 1, "to last");
        check(m.key(nav("Right")).actions[0].index == 0, "to first");
    });
    test("keypad digits choose", [] {
        auto m = machine();
        open(m);
        KeyInfo kp3;
        kp3.keyval = 0xffb3;
        kp3.keypadDigit = 2;
        auto r = m.key(kp3);
        check(r.consumed && r.actions[1].text == "ê", "KP_3 is ê");
    });
    test("a digit beyond the candidates is swallowed, popup stays", [] {
        auto m = machine();
        open(m);
        auto r = m.key(digit(9));
        check(r.consumed && r.actions.empty(), "nothing happens");
        check(m.state() == State::Open, "still open");
    });
    test("Ctrl+digit while open is a shortcut: forwarded, closed", [] {
        auto m = machine();
        open(m);
        auto r = m.key(shortcut(digit(1)));
        check(!r.consumed && kinds(r.actions) == "hide", "forwarded, hidden");
        check(m.state() == State::Idle, "idle");
    });
    test("at most nine candidates are offered", [] {
        Table t{{"e",
                 {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"}}};
        auto m = machine(&t);
        m.key(E);
        check(m.holdElapsed()[1].candidates.size() == 9, "nine");
        check(m.key(digit(9)).actions[1].text == "9", "digit 9 -> ninth");
    });
    test("candidateClicked ignores bad indexes and the wrong state", [] {
        auto m = machine();
        check(m.candidateClicked(0).empty(), "idle");
        open(m);
        check(m.candidateClicked(-1).empty(), "negative");
        check(m.candidateClicked(eCount()).empty(), "past the end");
        check(isReplace(m.candidateClicked(1), "e", "è"), "click");
    });
    // -- cancel, modifiers, rollover, repeats ------------------------------
    test("cancel from each state", [] {
        auto m = machine();
        check(m.cancel().empty(), "idle");
        m.key(E);
        check(kinds(m.cancel()) == "disarm", "armed");
        open(m);
        check(kinds(m.cancel()) == "hide", "open");
        check(m.state() == State::Idle, "idle after cancel");
    });
    test("a modifier while armed or open is forwarded", [] {
        auto m = machine();
        KeyInfo shift = mk(0xffe1, 42, "");
        shift.modifier = true;
        m.key(E);
        check(!m.key(shift).consumed && m.state() == State::Armed, "armed");
        check(!m.key(up(shift)).consumed && m.state() == State::Armed,
              "armed, release");
        m.holdElapsed();
        check(!m.key(shift).consumed && m.state() == State::Open, "open");
    });
    test("rollover: a second letter disarms and re-arms", [] {
        auto m = machine();
        KeyInfo a = mk(0x61, 30, "a");
        m.key(E);
        auto r = m.key(a);
        check(!r.consumed, "a reaches the app");
        check(kinds(r.actions) == "disarm,arm", "disarm e, arm a");
        check(!m.key(EUP).consumed, "late release of e forwarded");
        check(m.holdElapsed()[1].candidates == DEFAULT.at("a"), "variants a");
    });
    test("key repeats while armed are swallowed", [] {
        auto m = machine();
        m.key(E);
        auto r = m.key(E);
        check(r.consumed && r.actions.empty(), "repeat swallowed");
        check(m.state() == State::Armed, "still armed");
        check(!m.key(EUP).consumed && m.state() == State::Idle, "tap");
    });
    // -- describeKey -------------------------------------------------------
    test("describeKey maps the input method arguments to a key", [] {
        const uint32_t CONTROL = 1 << 2, SHIFT = 1 << 0;
        auto press = describeKey(0x65, 18, SHIFT, false, 'e');
        check(press.ch == "e" && !press.release && !press.shortcut &&
                  !press.modifier,
              "Shift+e is text");
        check(press.state == SHIFT, "state kept");
        check(describeKey(0x65, 18, SHIFT, true, 'e').release, "release");
        check(describeKey(0x65, 18, CONTROL, false, 'e').shortcut, "Ctrl+e");
        check(describeKey(0xffe1, 42, 0, false, 0).modifier, "Shift_L");
        check(describeKey(0xff51, 105, 0, false, 0).name == "Left", "Left");
        check(describeKey(0x41, 30, 0, false, 'A').name.empty(), "letter");
        check(describeKey(0xffb3, 81, 0, false, '3').keypadDigit == 2,
              "KP_3 -> 2");
        check(describeKey(0xff08, 14, 0, false, 8).ch.empty(), "control char");
        check(describeKey(0xe9, 18, 0, false, 0xe9).ch == "é", "UTF-8");
        check(describeKey(0xff51, 105, 0, false, 0).ch.empty(), "zero");
    });
    // -- surrounding text --------------------------------------------------
    test("surroundingRun counts the letters before the cursor", [] {
        check(surroundingRun(true, "thee", 4, 4, "e") == 2, "two");
        check(surroundingRun(true, "thee", 2, 2, "e") == 0, "middle");
        check(surroundingRun(true, "eee", 3, 3, "e") == 3, "whole");
        check(surroundingRun(true, "", 0, 0, "e") == 0, "empty");
        check(surroundingRun(true, "caféé", 5, 5, "é") == 2, "multibyte");
    });
    test("surroundingRun rejects unusable surrounding text", [] {
        check(surroundingRun(false, "", 0, 0, "e") == -1, "no text");
        check(surroundingRun(true, "thee", 2, 4, "e") == -1, "selection");
        check(surroundingRun(true, "the", 9, 9, "e") == -1, "out of range");
    });
    test("deletableCount deletes only what was inserted since the press", [] {
        check(deletableCount(0, 1) == 1, "one letter");
        check(deletableCount(0, 5) == 5, "client repeated four times");
        check(deletableCount(2, 3) == 1, "after thee");
        check(deletableCount(2, 2) == 0, "stale: BackSpace path");
        check(deletableCount(-1, 3) == 1, "no snapshot: last letter");
        check(deletableCount(0, 0) == 0, "no letter");
        check(deletableCount(0, -1) == 0, "unusable now");
    });
    // -- table parser ------------------------------------------------------
    test("default table matches the original", [] {
        check(DEFAULT.size() == 20, "20 base letters");
        check(DEFAULT.at("e") == std::vector<std::string>{"é", "è", "ê", "ë",
                                                          "ē", "ė", "ę"},
              "e");
        check(DEFAULT.at("S") == std::vector<std::string>{"Ś", "Š"}, "S");
    });
    test("parser accepts spaces, commas and a colon", [] {
        auto t = parseAccentLines({"e: é, è", "= ≠ ≈", "a : á"});
        check(t.at("e") == std::vector<std::string>{"é", "è"}, "colon+commas");
        check(t.at("=") == std::vector<std::string>{"≠", "≈"}, "symbol");
        check(t.at("a") == std::vector<std::string>{"á"}, "spaced colon");
    });
    test("parser skips bad lines, falls back when nothing is usable", [] {
        auto t = parseAccentLines({"ee é", "x", "o ó"});
        check(t.size() == 1 && t.count("o"), "only o kept");
        check(parseAccentLines({"", "zz"}).size() == 20, "fallback");
    });

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
