// SPDX-License-Identifier: GPL-2.0-or-later
//
// End-to-end test: a real fcitx5 Instance loads the built libaccenthold.so,
// and a fake input context plays the application (it inserts the keys that
// are not filtered, applies commits, deletions and forwarded BackSpaces).
// A stand-in "keyboard" engine lets every key through, as the real one does
// for plain letters. Run: make e2e
#include "../src/holdmachine.h"

#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventloopinterface.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonloader.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputmethodentry.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace fcitx;

static int failures = 0;
static void check(bool cond, const std::string &msg) {
    std::printf("%s %s\n", cond ? "PASS" : "FAIL", msg.c_str());
    if (!cond)
        failures++;
}

// -- stand-in keyboard engine ---------------------------------------------
class FakeKeyboard : public InputMethodEngineV2 {
public:
    std::vector<InputMethodEntry> listInputMethods() override {
        std::vector<InputMethodEntry> r;
        r.emplace_back("keyboard-us", "English (US)", "en", "keyboard");
        r.back().setLabel("us");
        return r;
    }
    void keyEvent(const InputMethodEntry &, KeyEvent &) override {}
};
class FakeKeyboardFactory : public AddonFactory {
    AddonInstance *create(AddonManager *) override { return new FakeKeyboard; }
};

// -- the "application" ----------------------------------------------------
class TestIC : public InputContext {
public:
    TestIC(InputContextManager &m, CapabilityFlags caps)
        : InputContext(m, "test-app"), caps_(caps) {
        created();
        setCapabilityFlags(caps);
        sync();
    }
    ~TestIC() override { destroy(); }
    const char *frontend() const override { return "test"; }

    std::string text() const {
        std::string s;
        for (auto &c : chars_)
            s += c;
        return s;
    }
    void insert(const std::string &s) {
        for (auto &c : accenthold::utf8Chars(s))
            chars_.insert(chars_.begin() + cursor_++, c);
        sync();
    }
    void eraseBefore(int n) {
        for (; n > 0 && cursor_ > 0; n--)
            chars_.erase(chars_.begin() + --cursor_);
        sync();
    }
    std::vector<std::string> log;

protected:
    void commitStringImpl(const std::string &s) override {
        log.push_back("commit:" + s);
        insert(s);
    }
    void deleteSurroundingTextImpl(int offset, unsigned int size) override {
        log.push_back("delete:" + std::to_string(offset) + "," +
                      std::to_string(size));
        if (offset == -static_cast<int>(size))
            eraseBefore(static_cast<int>(size));
    }
    void forwardKeyImpl(const ForwardKeyEvent &k) override {
        log.push_back("forward:" + k.rawKey().toString() +
                      (k.isRelease() ? ":up" : ":down"));
        if (!k.isRelease() && k.rawKey().sym() == FcitxKey_BackSpace)
            eraseBefore(1);
    }
    void updatePreeditImpl() override {}

private:
    void sync() {
        if (!caps_.test(CapabilityFlag::SurroundingText))
            return;
        surroundingText().setText(text(), cursor_, cursor_);
        updateSurroundingText();
    }
    CapabilityFlags caps_;
    std::vector<std::string> chars_;
    int cursor_ = 0;
};

// Send a key; when nothing filters a press, the application types it.
static bool send(TestIC *ic, KeySym sym, int evcode, KeyStates states = KeyStates(),
                 bool release = false) {
    KeyEvent ev(ic, Key(sym, states, evcode + 8), release, 0);
    const bool filtered = ic->keyEvent(ev);
    if (!filtered && !release &&
        !states.testAny(KeyStates{KeyState::Ctrl, KeyState::Super})) {
        if (sym == FcitxKey_BackSpace)
            ic->eraseBefore(1);
        else
            ic->insert(Key::keySymToUTF8(sym));
    }
    return filtered;
}
static int listSize(InputContext *ic) {
    auto list = ic->inputPanel().candidateList();
    return list ? list->size() : 0;
}
static bool logged(TestIC *ic, const std::string &entry) {
    for (auto &l : ic->log)
        if (l == entry)
            return true;
    return false;
}

int main() {
    char a0[] = "e2e", a1[] = "--disable=all", a2[] = "--enable=keyboard,accenthold";
    char *argv[] = {a0, a1, a2};
    Instance instance(3, argv);
    FakeKeyboardFactory keyboardFactory;
    StaticAddonRegistry registry{{"keyboard", &keyboardFactory}};
    instance.addonManager().registerDefaultLoader(&registry);

    std::unique_ptr<TestIC> ic, raw, pwd;
    std::vector<std::unique_ptr<EventSourceTime>> timers;
    const uint64_t t0 = now(CLOCK_MONOTONIC);
    auto at = [&](int ms, std::function<void()> fn) {
        timers.push_back(instance.eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, t0 + static_cast<uint64_t>(ms) * 1000, 1000,
            [fn](EventSourceTime *, uint64_t) {
                fn();
                return true;
            }));
    };
    const KeyStates SHIFT{KeyState::Shift};
    const KeyStates REPEAT{KeyState::Repeat};

    at(300, [&] {
        check(instance.addonManager().addon("accenthold") != nullptr,
              "addon loaded from libaccenthold.so");
        ic = std::make_unique<TestIC>(instance.inputContextManager(),
                                      CapabilityFlag::SurroundingText);
        ic->focusIn();
        check(instance.inputMethod(ic.get()) == "keyboard-us",
              "keyboard-us is the input method");
        // Tap.
        send(ic.get(), FcitxKey_e, 18);
        send(ic.get(), FcitxKey_e, 18, KeyStates(), true);
        check(ic->text() == "e" && listSize(ic.get()) == 0,
              "tap types e, no popup");
        // Hold e: fcitx5 repeats arrive with the Repeat bit and are swallowed.
        send(ic.get(), FcitxKey_e, 18);
    });
    at(450, [&] {
        check(send(ic.get(), FcitxKey_e, 18, REPEAT), "repeat while armed swallowed");
    });
    at(800, [&] {
        check(listSize(ic.get()) == 7, "hold e shows 7 variants");
        check(logged(ic.get(), "forward:e:up"), "release forwarded to the app");
        check(send(ic.get(), FcitxKey_e, 18, REPEAT), "repeat while open swallowed");
        check(ic->text() == "ee", "only one e typed while held");
        check(send(ic.get(), FcitxKey_2, 3), "digit 2 swallowed");
        check(send(ic.get(), FcitxKey_2, 3, KeyStates(), true), "its release swallowed");
        check(!send(ic.get(), FcitxKey_e, 18, KeyStates(), true),
              "held letter release reaches the app");
        check(ic->text() == "eè", "e replaced by è (" + ic->text() + ")");
        check(logged(ic.get(), "delete:-1,1"), "deleted through surrounding text");
        check(listSize(ic.get()) == 0, "popup closed");
        // Shift+E.
        send(ic.get(), FcitxKey_Shift_L, 42);
        send(ic.get(), FcitxKey_E, 18, SHIFT);
    });
    at(1300, [&] {
        check(listSize(ic.get()) == 7, "hold Shift+E shows capitals");
        send(ic.get(), FcitxKey_1, 2, SHIFT);
        send(ic.get(), FcitxKey_E, 18, SHIFT, true);
        send(ic.get(), FcitxKey_Shift_L, 42, SHIFT, true);
        check(ic->text() == "eèÉ", "Shift+E then 1 gives É");
        // Escape keeps the letter.
        send(ic.get(), FcitxKey_o, 24);
    });
    at(1800, [&] {
        check(listSize(ic.get()) == 8, "hold o shows 8 variants");
        check(send(ic.get(), FcitxKey_Escape, 1), "Escape swallowed");
        check(send(ic.get(), FcitxKey_Escape, 1, KeyStates(), true), "Escape release swallowed");
        send(ic.get(), FcitxKey_o, 24, KeyStates(), true);
        check(ic->text() == "eèÉo" && listSize(ic.get()) == 0,
              "Escape keeps the plain o");
        send(ic.get(), FcitxKey_a, 30);
    });
    at(2300, [&] {
        check(!send(ic.get(), FcitxKey_space, 57), "space goes through");
        send(ic.get(), FcitxKey_a, 30, KeyStates(), true);
        check(ic->text() == "eèÉoa " && listSize(ic.get()) == 0,
              "space closes and keeps the plain a");
        send(ic.get(), FcitxKey_u, 22);
    });
    at(2800, [&] {
        auto list = ic->inputPanel().candidateList();
        check(list && list->size() == 5, "hold u shows 5 variants");
        if (list)
            list->candidate(1).select(ic.get()); // a click
        send(ic.get(), FcitxKey_u, 22, KeyStates(), true);
        check(ic->text() == "eèÉoa ü", "clicking the second variant gives ü");
        send(ic.get(), FcitxKey_n, 49);
    });
    at(3300, [&] {
        send(ic.get(), FcitxKey_Right, 106);
        check(send(ic.get(), FcitxKey_Return, 28), "Enter swallowed");
        send(ic.get(), FcitxKey_n, 49, KeyStates(), true);
        check(ic->text() == "eèÉoa üń", "Right then Enter picks the second (ń)");
        // Ctrl+e never arms.
        send(ic.get(), FcitxKey_e, 18, KeyStates{KeyState::Ctrl});
    });
    at(3800, [&] {
        check(listSize(ic.get()) == 0, "Ctrl+e opens nothing");
        send(ic.get(), FcitxKey_e, 18, KeyStates{KeyState::Ctrl}, true);
        // Shortcut picker: Ctrl+Super+e, then o, Right, Enter.
        check(send(ic.get(), FcitxKey_e, 18,
                   KeyStates{KeyState::Ctrl, KeyState::Super}),
              "shortcut swallowed");
        check(ic->inputPanel().auxUp().toString() == "Escribe una letra…",
              "picker asks for a letter");
        check(send(ic.get(), FcitxKey_o, 24), "letter swallowed");
        check(listSize(ic.get()) == 8, "picker shows the variants of o");
        send(ic.get(), FcitxKey_o, 24, KeyStates(), true);
        send(ic.get(), FcitxKey_Right, 106);
        send(ic.get(), FcitxKey_Return, 28);
        check(ic->text() == "eèÉoa üńö", "picker commits ö (" + ic->text() + ")");
        check(send(ic.get(), FcitxKey_e, 18,
                   KeyStates{KeyState::Ctrl, KeyState::Super}, true),
              "shortcut release swallowed");
        ic->focusOut();
        // No surrounding text (terminal, XWayland): BackSpace + commit.
        raw = std::make_unique<TestIC>(instance.inputContextManager(),
                                       CapabilityFlags{});
        raw->focusIn();
        send(raw.get(), FcitxKey_e, 18);
    });
    at(4300, [&] {
        send(raw.get(), FcitxKey_3, 4);
        send(raw.get(), FcitxKey_e, 18, KeyStates(), true);
        check(logged(raw.get(), "forward:BackSpace:down"), "BackSpace forwarded");
    });
    at(4500, [&] {
        check(raw->text() == "ê", "BackSpace then ê committed (" + raw->text() + ")");
        raw->focusOut();
        // Focus change cancels.
        ic->focusIn();
        send(ic.get(), FcitxKey_a, 30);
    });
    at(5000, [&] {
        check(listSize(ic.get()) == 8, "hold a shows variants");
        ic->focusOut();
        check(listSize(ic.get()) == 0, "focus out closes the popup");
        send(ic.get(), FcitxKey_a, 30, KeyStates(), true);
        // Password field.
        pwd = std::make_unique<TestIC>(
            instance.inputContextManager(),
            CapabilityFlags{CapabilityFlag::SurroundingText,
                            CapabilityFlag::Password});
        pwd->focusIn();
        send(pwd.get(), FcitxKey_e, 18);
    });
    at(5500, [&] {
        check(listSize(pwd.get()) == 0, "nothing in password fields");
        send(pwd.get(), FcitxKey_e, 18, KeyStates(), true);
        pwd->focusOut();
        ic.reset();
        raw.reset();
        pwd.reset();
        instance.exit();
    });

    instance.exec();
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
