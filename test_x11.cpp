// Build: c++ -std=c++17 -Wall -Wextra test_x11.cpp -o test-x11 $(pkg-config --cflags --libs x11 xtst)
// Run: DISPLAY=:99 FUZZER_TEST_DISPLAY=:99 ./test-x11 ./build/fuzzer
// Use a dedicated Xvfb display; never point this test at a desktop session.
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/extensions/XTest.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

using namespace std::chrono_literals;

static bool run(Display* d, const char* binary, const char* home, const char* name,
                const char* args, const std::string& keys, int expected_status,
                const std::string& expected_output, bool hold_grab = false, int paste_test = 0) {
    Atom clipboard = XInternAtom(d, "CLIPBOARD", False);
    Atom utf8 = XInternAtom(d, "UTF8_STRING", False);
    Atom incr = XInternAtom(d, "INCR", False);
    Window owner = None;
    if (paste_test) {
        owner = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1, 1, 0, 0, 0);
        XSetSelectionOwner(d, clipboard, owner, CurrentTime);
        XSync(d, False);
        if (XGetSelectionOwner(d, clipboard) != owner) { XDestroyWindow(d, owner); return false; }
    }
    if (hold_grab && XGrabKeyboard(d, DefaultRootWindow(d), False, GrabModeAsync, GrabModeAsync, CurrentTime) != GrabSuccess)
        return false;
    int input[2], output[2];
    if (pipe(input) || pipe(output)) { perror("pipe"); return false; }
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return false; }
    if (!pid) {
        dup2(input[0], STDIN_FILENO); dup2(output[1], STDOUT_FILENO);
        close(input[0]); close(input[1]); close(output[0]); close(output[1]);
        setenv("HOME", home, 1); setenv("XDG_CONFIG_HOME", home, 1);
        setenv("XDG_CACHE_HOME", home, 1); setenv("XDG_DATA_HOME", home, 1);
        if (*args) execl(binary, binary, "--dmenu", args, static_cast<char*>(nullptr));
        else execl(binary, binary, "--dmenu", static_cast<char*>(nullptr));
        perror("exec"); _exit(127);
    }
    close(input[0]); close(output[1]);
    const char entries[] = "apple\nbanana\ncherry\n";
    bool ok = write(input[1], entries, sizeof(entries) - 1) == sizeof(entries) - 1;
    close(input[1]);
    if (hold_grab) {
        std::this_thread::sleep_for(300ms);
        XUngrabKeyboard(d, CurrentTime);
        XSync(d, False);
    }

    // The application grabs the keyboard after mapping; wait for that grab before typing.
    bool ready = false;
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        int status = XGrabKeyboard(d, DefaultRootWindow(d), False, GrabModeAsync, GrabModeAsync, CurrentTime);
        if (status == AlreadyGrabbed) { ready = true; break; }
        if (status == GrabSuccess) { XUngrabKeyboard(d, CurrentTime); XSync(d, False); }
        int child_status;
        if (waitpid(pid, &child_status, WNOHANG) == pid) { pid = -1; break; }
        std::this_thread::sleep_for(10ms);
    }
    if (ready && paste_test) {
        auto key = [&](KeySym sym, bool press) {
            return XTestFakeKeyEvent(d, XKeysymToKeycode(d, sym), press, CurrentTime) != 0;
        };
        auto paste_key = [&] { return key(XK_Control_L, true) && key(XK_v, true) && key(XK_v, false) && key(XK_Control_L, false); };
        auto next_event = [&](int type, XEvent& ev) {
            auto until = std::chrono::steady_clock::now() + 5s;
            while (std::chrono::steady_clock::now() < until) {
                if (XCheckTypedEvent(d, type, &ev)) return true;
                std::this_thread::sleep_for(10ms);
            }
            return false;
        };
        ok &= paste_key(); XFlush(d);
        XEvent ev{};
        bool got = next_event(SelectionRequest, ev);
        ok &= got && ev.xselectionrequest.selection == clipboard && ev.xselectionrequest.target == utf8;
        if (got && paste_test == 1) {
            XEvent reply{}; reply.xselection.type = SelectionNotify;
            reply.xselection.display = d; reply.xselection.requestor = ev.xselectionrequest.requestor;
            reply.xselection.selection = clipboard; reply.xselection.target = utf8;
            reply.xselection.time = ev.xselectionrequest.time; reply.xselection.property = None;
            XSendEvent(d, reply.xselection.requestor, False, 0, &reply); XFlush(d);
            got = next_event(SelectionRequest, ev);
            ok &= got && ev.xselectionrequest.target == XA_STRING;
            if (got) {
                const unsigned char latin1[] = {'c', 'a', 'f', 0xe9};
                XChangeProperty(d, ev.xselectionrequest.requestor, ev.xselectionrequest.property, XA_STRING, 8,
                                PropModeReplace, latin1, sizeof(latin1));
                reply.xselection.requestor = ev.xselectionrequest.requestor;
                reply.xselection.target = XA_STRING; reply.xselection.property = ev.xselectionrequest.property;
                reply.xselection.time = ev.xselectionrequest.time;
                XSendEvent(d, reply.xselection.requestor, False, 0, &reply); XFlush(d);
            }
        } else if (got && paste_test >= 3 && paste_test <= 5) {
            auto old = ev.xselectionrequest;
            if (paste_test == 3) std::this_thread::sleep_for(2300ms);
            else {
                ok &= key(XK_a, true) && key(XK_a, false);
                if (paste_test == 5) ok &= key(XK_Left, true) && key(XK_Left, false);
                XFlush(d);
                std::this_thread::sleep_for(200ms);
            }
            ok &= paste_key(); XFlush(d);
            got = next_event(SelectionRequest, ev);
            ok &= got;
            if (got) {
                auto request = ev.xselectionrequest;
                const unsigned char fresh[] = "new";
                ok &= old.requestor != request.requestor;
                XEvent reply{}; reply.xselection.type = SelectionNotify; reply.xselection.display = d;
                reply.xselection.requestor = old.requestor; reply.xselection.selection = clipboard;
                reply.xselection.target = utf8; reply.xselection.property = None; reply.xselection.time = old.time;
                XSendEvent(d, request.requestor, False, 0, &reply);
                XChangeProperty(d, request.requestor, request.property, utf8, 8, PropModeReplace, fresh, 3);
                reply.xselection.requestor = request.requestor; reply.xselection.property = request.property;
                reply.xselection.time = request.time;
                XSendEvent(d, request.requestor, False, 0, &reply); XFlush(d);
            }
        } else if (got) {
            auto request = ev.xselectionrequest;
            XSelectInput(d, request.requestor, PropertyChangeMask);
            unsigned long size = 6;
            XChangeProperty(d, request.requestor, request.property, incr, 32, PropModeReplace,
                            reinterpret_cast<unsigned char*>(&size), 1);
            XEvent reply{}; reply.xselection.type = SelectionNotify; reply.xselection.display = d;
            reply.xselection.requestor = request.requestor; reply.xselection.selection = clipboard;
            reply.xselection.target = utf8; reply.xselection.property = request.property; reply.xselection.time = request.time;
            XSendEvent(d, request.requestor, False, 0, &reply); XFlush(d);
            auto deleted = [&] {
                XEvent property{};
                while (next_event(PropertyNotify, property))
                    if (property.xproperty.window == request.requestor && property.xproperty.atom == request.property &&
                        property.xproperty.state == PropertyDelete) return true;
                return false;
            };
            bool acknowledged = deleted(); ok &= acknowledged;
            if (acknowledged) {
                if (paste_test == 2) {
                    ok &= paste_key(); XSync(d, False);
                    std::this_thread::sleep_for(200ms);
                    XEvent extra{}; ok &= !XCheckTypedEvent(d, SelectionRequest, &extra);
                } else std::this_thread::sleep_for(1200ms);
                const unsigned char chunk[] = "foobar";
                XChangeProperty(d, request.requestor, request.property, utf8, 8, PropModeReplace, chunk, 6); XFlush(d);
                acknowledged = deleted(); ok &= acknowledged;
                if (acknowledged) {
                    if (paste_test == 6) std::this_thread::sleep_for(1200ms);
                    XChangeProperty(d, request.requestor, request.property, utf8, 8, PropModeReplace, nullptr, 0); XFlush(d);
                    ok &= deleted();
                }
            }
        }
        // A round trip alone does not guarantee the client processed the final property.
        std::this_thread::sleep_for(200ms);
    }
    if (ready) {
        for (char c : keys) {
            KeySym sym = c == '\n' ? XK_Return : c == '\b' ? XK_BackSpace : c == '\t' ? XK_Tab : c == '\033' ? XK_Escape : static_cast<unsigned char>(c);
            KeyCode code = XKeysymToKeycode(d, sym);
            if (!code || !XTestFakeKeyEvent(d, code, True, CurrentTime) ||
                !XTestFakeKeyEvent(d, code, False, CurrentTime)) { ok = false; break; }
        }
        XSync(d, False);
    } else ok = false;

    int status = 0;
    deadline = std::chrono::steady_clock::now() + 5s;
    bool exited = false;
    while (pid > 0 && std::chrono::steady_clock::now() < deadline) {
        if (waitpid(pid, &status, WNOHANG) == pid) { exited = true; break; }
        std::this_thread::sleep_for(10ms);
    }
    if (pid > 0 && !exited) { kill(pid, SIGKILL); waitpid(pid, &status, 0); }
    std::string result;
    char buffer[1024]; ssize_t n;
    while ((n = read(output[0], buffer, sizeof(buffer))) > 0) result.append(buffer, n);
    close(output[0]);
    ok = ok && exited && WIFEXITED(status) && WEXITSTATUS(status) == expected_status && result == expected_output;
    if (owner) XDestroyWindow(d, owner);
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) std::fprintf(stderr, "  ready=%d exited=%d status=%d output='%s'\n", ready, exited, status, result.c_str());
    return ok;
}

int main(int argc, char** argv) {
    const char* display = std::getenv("DISPLAY");
    const char* test_display = std::getenv("FUZZER_TEST_DISPLAY");
    if (!display || !*display || !test_display || !*test_display || std::strcmp(display, test_display)) {
        std::puts("SKIP: set DISPLAY and FUZZER_TEST_DISPLAY to the same dedicated test display"); return 77;
    }
    Display* d = XOpenDisplay(nullptr);
    int event, error, major, minor;
    if (!d) { std::puts("SKIP: cannot open test display"); return 77; }
    if (!XTestQueryExtension(d, &event, &error, &major, &minor)) {
        std::puts("SKIP: XTest extension unavailable"); XCloseDisplay(d); return 77;
    }
    if (argc != 2) { std::fprintf(stderr, "usage: %s /path/to/fuzzer\n", argv[0]); XCloseDisplay(d); return 2; }
    char home[] = "/tmp/fuzzer-x11-XXXXXX";
    if (!mkdtemp(home)) { perror("mkdtemp"); XCloseDisplay(d); return 1; }
    bool ok = true;
    ok &= run(d, argv[1], home, "filter and select", "", "ban\n", 0, "banana\n");
    ok &= run(d, argv[1], home, "filtered original index", "--index", "cher\n", 0, "2\n");
    ok &= run(d, argv[1], home, "cancel", "", "\033", 1, "");
    ok &= run(d, argv[1], home, "backspace on empty", "", "\b\n", 0, "apple\n");
    ok &= run(d, argv[1], home, "ignore tab control", "", "z\t\n", 0, "z\n");
    ok &= run(d, argv[1], home, "retry keyboard grab", "", "\n", 0, "apple\n", true);
    ok &= run(d, argv[1], home, "long unmatched input", "", std::string(256, 'z') + "\n", 0, std::string(256, 'z') + "\n");
    ok &= run(d, argv[1], home, "clipboard STRING fallback", "", "\n", 0, "caf\xc3\xa9\n", false, 1);
    ok &= run(d, argv[1], home, "serialize INCR pastes", "", "\n", 0, "foobar\n", false, 2);
    ok &= run(d, argv[1], home, "stalled paste recovers", "", "\n", 0, "new\n", false, 3);
    ok &= run(d, argv[1], home, "edit cancels paste", "", "\n", 0, "anew\n", false, 4);
    ok &= run(d, argv[1], home, "cursor move cancels paste", "", "\n", 0, "newa\n", false, 5);
    ok &= run(d, argv[1], home, "slow INCR progress", "", "\n", 0, "foobar\n", false, 6);
    XCloseDisplay(d);
    rmdir(home);
    return ok ? 0 : 1;
}
