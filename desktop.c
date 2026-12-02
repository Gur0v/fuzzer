#include "desktop.h"
#include "xdg.h"
#include "char32.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

struct desktop_list { struct application_list *apps; char **names; };

desktop_list *desktop_discover(const char *terminal, int include_actions)
{
    desktop_list *list = calloc(1, sizeof(*list));
    if (!list) return NULL;
    list->apps = applications_init();
    if (!list->apps) { free(list); return NULL; }
    char_list_t desktops = tll_init();
    const char *current = getenv("XDG_CURRENT_DESKTOP");
    char *copy = current ? strdup(current) : NULL;
    if (current && !copy) { desktop_free(list); return NULL; }
    char *save = NULL;
    for (char *p = copy ? strtok_r(copy, ":", &save) : NULL; p; p = strtok_r(NULL, ":", &save))
        tll_push_back(desktops, p);
    xdg_find_programs(terminal, include_actions != 0, true, &desktops, list->apps);
    tll_free(desktops);
    free(copy);
    list->names = calloc(list->apps->count ? list->apps->count : 1, sizeof(*list->names));
    if (!list->names) { desktop_free(list); return NULL; }
    for (size_t i = 0; i < list->apps->count; i++) {
        struct application *app = list->apps->v[i];
        if (app->visible && app->exec && *app->exec)
            list->names[i] = ac32tombs(app->title);
    }
    return list;
}

void desktop_free(desktop_list *list)
{
    if (!list) return;
    if (list->names) {
        for (size_t i = 0; i < list->apps->count; i++) free(list->names[i]);
        free(list->names);
    }
    applications_destroy(list->apps);
    free(list);
}
size_t desktop_count(const desktop_list *list) {
    size_t n = 0;
    if (list) for (size_t i = 0; i < list->apps->count; i++) n += list->names[i] != NULL;
    return n;
}
static size_t real_index(const desktop_list *list, size_t i) {
    if (list) for (size_t j = 0; j < list->apps->count; j++)
        if (list->names[j] && i-- == 0) return j;
    return (size_t)-1;
}
static struct application *entry(const desktop_list *list, size_t i) {
    size_t j = real_index(list, i);
    return j == (size_t)-1 ? NULL : list->apps->v[j];
}
const char *desktop_id(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->id : NULL; }
const char *desktop_icon(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->icon.name : NULL; }
const char *desktop_file(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->desktop_file_path : NULL; }
const char *desktop_name(const desktop_list *l, size_t i) { size_t j = real_index(l, i); return j == (size_t)-1 ? NULL : l->names[j]; }

extern bool fuzzel_tokenize_cmdline(char *, char ***);
pid_t desktop_launch(const desktop_list *list, size_t index)
{
    struct application *app = entry(list, index);
    if (!app) { errno = EINVAL; return -1; }
    char *cmd = strdup(app->exec);
    if (!cmd) return -1;
    char **argv = NULL;
    if (!fuzzel_tokenize_cmdline(cmd, &argv) || !argv || !argv[0] || !*argv[0]) {
        free(argv); free(cmd); errno = EINVAL; return -1;
    }
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) < 0) { free(argv); free(cmd); return -1; }
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        if (app->path && chdir(app->path) < 0) goto fail;
        int fd = open("/dev/null", O_RDONLY);
        if (fd < 0 || dup2(fd, STDIN_FILENO) < 0) goto fail;
        if (fd != STDIN_FILENO) close(fd);
        execvp(argv[0], argv);
    fail: {
        int err = errno;
        (void)write(fds[1], &err, sizeof(err));
        _exit(127);
    }}
    int saved = errno;
    close(fds[1]); free(argv); free(cmd);
    if (pid < 0) { close(fds[0]); errno = saved; return -1; }
    int err = 0; ssize_t n;
    do { n = read(fds[0], &err, sizeof(err)); } while (n < 0 && errno == EINTR);
    saved = errno; close(fds[0]);
    if (n != 0) {
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        errno = n == sizeof(err) ? err : (n < 0 ? saved : EIO);
        return -1;
    }
    return pid;
}
