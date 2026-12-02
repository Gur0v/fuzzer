// Build: c++ -std=c++17 -Wall -Wextra test_x11.cpp -o test-x11 $(pkg-config --cflags --libs x11 xtst)
// Run: DISPLAY=:99 FUZZER_TEST_DISPLAY=:99 ./test-x11 ./build/fuzzer
// Use a dedicated Xvfb display; never point this test at a desktop session.
#include <X11/Xlib.h>
#include <X11/keysym.h>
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
                const std::string& expected_output, bool hold_grab = false) {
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
    if (ready) {
        for (char c : keys) {
            KeySym sym = c == '\n' ? XK_Return : c == '\b' ? XK_BackSpace : c == '\033' ? XK_Escape : static_cast<unsigned char>(c);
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
    ok &= run(d, argv[1], home, "retry keyboard grab", "", "\n", 0, "apple\n", true);
    ok &= run(d, argv[1], home, "long unmatched input", "", std::string(256, 'z') + "\n", 0, std::string(256, 'z') + "\n");
    XCloseDisplay(d);
    rmdir(home);
    return ok ? 0 : 1;
}
