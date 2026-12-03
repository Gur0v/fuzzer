#include "config.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>
#include <sys/wait.h>
#include <vector>
#include <string>

static void check_cli(const char* binary, std::vector<const char*> args, bool help) {
    int output[2];
    assert(pipe(output) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        dup2(output[1], STDOUT_FILENO);
        close(output[0]); close(output[1]);
        args.insert(args.begin(), binary);
        args.push_back(nullptr);
        execv(binary, const_cast<char* const*>(args.data()));
        _exit(127);
    }
    close(output[1]);
    std::string text;
    char buffer[256];
    ssize_t n;
    while ((n = read(output[0], buffer, sizeof buffer)) > 0) text.append(buffer, n);
    close(output[0]);
    int status;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status));
    if (help) assert(WEXITSTATUS(status) == 0 && text.find("Usage: fuzzer") == 0);
    else assert(WEXITSTATUS(status) != 0 && text.empty());
}

int main(int argc, char** argv) {
    assert(argc == 2);
    char name[] = "/tmp/fuzzer-config-XXXXXX";
    int fd = mkstemp(name);
    assert(fd >= 0);
    close(fd);
    Config c;
    assert(c.ui.font == "monospace" && c.ui.lines == 15 && c.ui.icons_enabled && c.ui.icon_theme.empty() && c.ui.colors.at("background") == "fdf6e3ff");
    {
        std::ofstream f(name);
        f << "[main]\nfont=Sans:size=12\nprompt=go> \nlines=20\nwidth=40\n"
             "horizontal-pad=2\nvertical-pad=3\ninner-pad=4\nicon-theme=Adwaita\nicons-enabled=no\n"
             "unknown=ignored\n[colors]\nbackground=11223344\n[border]\nwidth=2\nradius=5\n";
    }
    assert(load_config(c, name));
    assert(c.ui.font == "Sans:size=12" && c.ui.prompt == "go>" && c.ui.lines == 20);
    assert(c.ui.width == 40 && c.ui.hpad == 2 && c.ui.vpad == 3 && c.ui.inner_pad == 4);
    assert(c.ui.border == 2 && c.ui.icon_theme == "Adwaita" && !c.ui.icons_enabled);
    assert(c.ui.colors.at("background") == "11223344");
    {
        std::ofstream f(name);
        f << "[main]\nlines=0\nwidth=12x\nicons-enabled=maybe\n[colors]\ntext=notcolor\n";
    }
    assert(!load_config(c, name));
    assert(c.ui.lines == 20 && c.ui.width == 40 && !c.ui.icons_enabled);
    {
        std::ofstream f(name);
        f << "[]\n";
    }
    assert(!load_config(c, name));
    assert(c.ui.lines == 20);
    check_cli(argv[1], {"--config", name, "--help"}, true);
    check_cli(argv[1], {"--config", "/nonexistent/fuzzer.ini", "--help"}, true);
    check_cli(argv[1], {"--help", "--config"}, true);
    check_cli(argv[1], {"--unknown", "--help"}, true);
    check_cli(argv[1], {"--prompt", "--config=ignored", "--help"}, true);
    check_cli(argv[1], {"--lines", "--help", "--config", name}, false);
    const char* args[] = {"fuzzer", "--config", name};
    std::string path;
    assert(config_path_from_args(3, args, path) && path == name);
    const char* prompt[] = {"fuzzer", "--prompt", "--config=not-a-path", "--config", name};
    path.clear();
    assert(config_path_from_args(5, prompt, path) && path == name);
    const char* lines[] = {"fuzzer", "--lines", "--config", "--config=actual"};
    path.clear();
    assert(config_path_from_args(4, lines, path) && path == "actual");
    const char* end[] = {"fuzzer", "--", "--config=ignored"};
    path.clear();
    assert(config_path_from_args(3, end, path) && path.empty());
    const char* bad[] = {"fuzzer", "--config="};
    assert(!config_path_from_args(2, bad, path));
    std::remove(name);
    assert(!load_config(c, name));
}
