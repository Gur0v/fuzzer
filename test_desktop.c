#include "desktop.h"
#include <assert.h>
#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void write_entry(const char *root, const char *name, const char *contents) {
    char path[512]; snprintf(path, sizeof(path), "%s/applications/%s", root, name);
    FILE *f = fopen(path, "w"); assert(f); assert(fputs(contents, f) >= 0); assert(!fclose(f));
}

static int has_name(desktop_list *l, const char *name) {
    for (size_t i = 0; i < desktop_count(l); i++)
        if (!strcmp(desktop_name(l, i), name)) return 1;
    return 0;
}

int main(void) {
    char root[] = "/tmp/fuzzer-desktop-XXXXXX";
    assert(mkdtemp(root));
    char dir[512], file[512], link[512], output[512], data[2048];
    snprintf(dir, sizeof(dir), "%s/applications", root); assert(!mkdir(dir, 0700));
    snprintf(file, sizeof(file), "%s/applications/a.desktop", root);
    snprintf(link, sizeof(link), "%s/applications/b.desktop", root);
    snprintf(output, sizeof(output), "%s/out", root);
    FILE *f = fopen(file, "w"); assert(f);
    fprintf(f, "[Desktop Entry]\nType=Application\nName=Test App\nGenericName=Example\nIcon=test-icon\nExec=/bin/echo \"hello\\sworld\" %%%% %%c %%i %%k %%f\nTerminal=true\n");
    fclose(f); assert(!symlink(file, link));
    assert(!setenv("XDG_DATA_HOME", root, 1)); assert(!setenv("XDG_DATA_DIRS", "/nonexistent", 1));
    desktop_list *l = desktop_discover(NULL, 0); assert(l && desktop_count(l) == 2);
    assert(desktop_generic_name(l, 0) && !strcmp(desktop_generic_name(l, 0), "Example"));
    errno = 0; assert(desktop_launch(l, 0) == -1 && errno == ENXIO); desktop_free(l);
    l = desktop_discover("xterm", 0); assert(l); errno = 0;
    assert(desktop_launch(l, 0) == -1 && errno == EINVAL); desktop_free(l);
    char terminal[1024]; snprintf(terminal, sizeof(terminal), "/usr/bin/env {cmd}");
    l = desktop_discover(terminal, 0); assert(l && desktop_count(l) == 2);
    int saved = dup(1); assert(saved >= 0); assert(freopen(output, "w", stdout));
    pid_t pid = desktop_launch(l, 0); assert(pid > 0); int status; assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
    fflush(stdout); assert(dup2(saved, 1) >= 0); close(saved);
    f = fopen(output, "r"); assert(f); size_t n = fread(data, 1, sizeof(data)-1, f); data[n] = 0; fclose(f);
    assert(strstr(data, "hello world % Test App --icon test-icon ")); assert(strstr(data, ".desktop\n"));
    desktop_free(l); unlink(link); unlink(file); unlink(output);

    char lower[] = "/tmp/fuzzer-desktop-lower-XXXXXX"; assert(mkdtemp(lower));
    char lowerdir[512]; snprintf(lowerdir, sizeof(lowerdir), "%s/applications", lower); assert(!mkdir(lowerdir, 0700));
    assert(!setenv("XDG_DATA_DIRS", lower, 1));
    write_entry(root, "same.desktop", "[Desktop Entry]\nType=Application\nName=Preferred\nExec=/bin/true\n");
    write_entry(lower, "same.desktop", "[Desktop Entry]\nType=Application\nName=Shadowed\nExec=/bin/true\n");
    write_entry(root, "hidden.desktop", "[Desktop Entry]\nType=Application\nName=Hidden\nHidden=true\nExec=/bin/true\n");
    write_entry(lower, "hidden.desktop", "[Desktop Entry]\nType=Application\nName=Hidden fallback\nExec=/bin/true\n");
    write_entry(root, "invalid.desktop", "not a desktop entry\n");
    write_entry(lower, "invalid.desktop", "[Desktop Entry]\nType=Application\nName=Fallback\nExec=/bin/true\n");
    write_entry(root, "actions.desktop", "[Desktop Entry]\nType=Application\nName=Actions\nExec=/bin/true\nActions=Open;\n[Desktop Action Open]\nName=Open\nExec=/bin/true\n");
    write_entry(lower, "actions.desktop", "[Desktop Entry]\nType=Application\nName=Action fallback\nExec=/bin/true\n");
    write_entry(root, "ignored.txt", "[Desktop Entry]\nType=Application\nName=Ignored\nExec=/bin/true\n");
    write_entry(root, "missing-type.desktop", "[Desktop Entry]\nName=Missing type\nExec=/bin/true\n");
    write_entry(root, "link.desktop", "[Desktop Entry]\nType=Link\nName=Link\nExec=/bin/true\n");
    write_entry(root, "directory.desktop", "[Desktop Entry]\nType=Directory\nName=Directory\nExec=/bin/true\n");
    write_entry(root, "empty-type.desktop", "[Desktop Entry]\nType=\nName=Empty type\nExec=/bin/true\n");
    write_entry(root, "wrong-case.desktop", "[Desktop Entry]\nType=application\nName=Wrong case\nExec=/bin/true\n");
    write_entry(root, "fallback-type.desktop", "[Desktop Entry]\nType=Link\nName=Wrong type\nExec=/bin/true\n");
    write_entry(lower, "fallback-type.desktop", "[Desktop Entry]\nType=Application\nName=Type fallback\nExec=/bin/true\n");
    l = desktop_discover(NULL, 0); assert(l && desktop_count(l) == 4);
    assert(has_name(l, "Preferred") && has_name(l, "Fallback") && has_name(l, "Actions") && has_name(l, "Type fallback"));
    assert(!has_name(l, "Hidden") && !has_name(l, "Hidden fallback"));
    desktop_free(l);
    assert(setlocale(LC_ALL, "C.UTF-8"));
    l = desktop_discover(NULL, 1); assert(l && desktop_count(l) == 5);
    assert(has_name(l, "Preferred") && has_name(l, "Fallback") && !has_name(l, "Action fallback"));
    desktop_free(l);
    const char *names[] = {"same.desktop", "hidden.desktop", "invalid.desktop", "actions.desktop", "ignored.txt",
                           "missing-type.desktop", "link.desktop", "directory.desktop", "empty-type.desktop",
                           "wrong-case.desktop", "fallback-type.desktop"};
    for (size_t i = 0; i < sizeof(names)/sizeof(names[0]); i++) {
        snprintf(file, sizeof(file), "%s/%s", dir, names[i]); unlink(file);
        snprintf(file, sizeof(file), "%s/%s", lowerdir, names[i]); unlink(file);
    }
    char target[512], alias[512], cycle[512];
    snprintf(target, sizeof(target), "%s/target", root); assert(!mkdir(target, 0700));
    snprintf(file, sizeof(file), "%s/target/app.desktop", root);
    f = fopen(file, "w"); assert(f); assert(fputs("[Desktop Entry]\nType=Application\nName=Linked directory\nExec=/bin/true\n", f) >= 0); assert(!fclose(f));
    snprintf(alias, sizeof(alias), "%s/applications/linked", root); assert(!symlink(target, alias));
    snprintf(link, sizeof(link), "%s/applications/other", root); assert(!symlink(target, link));
    snprintf(cycle, sizeof(cycle), "%s/target/cycle", root); assert(!symlink(dir, cycle));
    snprintf(file, sizeof(file), "%s/applications/linked-app.desktop", lower);
    f = fopen(file, "w"); assert(f); assert(fputs("[Desktop Entry]\nType=Application\nName=Lower priority\nExec=/bin/true\n", f) >= 0); assert(!fclose(f));
    l = desktop_discover(NULL, 0); assert(l && desktop_count(l) == 2);
    assert(has_name(l, "Linked directory") && !has_name(l, "Lower priority"));
    desktop_free(l);
    unlink(file); unlink(cycle); unlink(link); unlink(alias);
    snprintf(file, sizeof(file), "%s/target/app.desktop", root); unlink(file); rmdir(target);
    rmdir(lowerdir); rmdir(lower); rmdir(dir); rmdir(root); return 0;
}
