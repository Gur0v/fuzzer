#include "desktop.h"
#include "xdg.h"
#include "char32.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

struct desktop_list { struct application_list *apps; char **names; char **generic; size_t *indices, count; char *terminal; };

desktop_list *desktop_discover(const char *terminal, int include_actions)
{
    desktop_list *list = calloc(1, sizeof(*list));
    if (!list) return NULL;
    list->terminal = terminal && *terminal ? strdup(terminal) : NULL;
    if (terminal && *terminal && !list->terminal) { free(list); return NULL; }
    list->apps = applications_init();
    if (!list->apps) { free(list->terminal); free(list); return NULL; }
    char_list_t desktops = tll_init();
    const char *current = getenv("XDG_CURRENT_DESKTOP");
    char *copy = current ? strdup(current) : NULL;
    if (current && !copy) { desktop_free(list); return NULL; }
    char *save = NULL;
    for (char *p = copy ? strtok_r(copy, ":", &save) : NULL; p; p = strtok_r(NULL, ":", &save))
        tll_push_back(desktops, p);
    xdg_find_programs(NULL, include_actions != 0, true, &desktops, list->apps);
    tll_free(desktops);
    free(copy);
    size_t n = list->apps->count;
    list->names = calloc(n ? n : 1, sizeof(*list->names));
    list->generic = calloc(n ? n : 1, sizeof(*list->generic));
    list->indices = calloc(n ? n : 1, sizeof(*list->indices));
    if (!list->names || !list->generic || !list->indices) { desktop_free(list); return NULL; }
    for (size_t i = 0; i < n; i++) {
        struct application *app = list->apps->v[i];
        if (app->visible && app->exec && *app->exec) {
            char *name = ac32tombs(app->title);
            if (!name) { desktop_free(list); return NULL; }
            list->indices[list->count] = i;
            list->names[list->count] = name;
            if (app->localized_generic_name)
                list->generic[list->count] = ac32tombs(app->localized_generic_name);
            list->count++;
        }
    }
    return list;
}

void desktop_free(desktop_list *list)
{
    if (!list) return;
    for (size_t i = 0; i < list->count; i++) {
        free(list->names[i]); free(list->generic[i]);
    }
    free(list->names); free(list->generic); free(list->indices); free(list->terminal);
    applications_destroy(list->apps);
    free(list);
}
size_t desktop_count(const desktop_list *list) { return list ? list->count : 0; }
static size_t real_index(const desktop_list *list, size_t i) {
    return list && i < list->count ? list->indices[i] : (size_t)-1;
}
static struct application *entry(const desktop_list *list, size_t i) {
    size_t j = real_index(list, i);
    return j == (size_t)-1 ? NULL : list->apps->v[j];
}
const char *desktop_id(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->id : NULL; }
const char *desktop_icon(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->icon.name : NULL; }
const char *desktop_file(const desktop_list *l, size_t i) { struct application *a = entry(l,i); return a ? a->desktop_file_path : NULL; }
const char *desktop_name(const desktop_list *l, size_t i) { size_t j = real_index(l, i); return j == (size_t)-1 ? NULL : l->names[i]; }

const char *desktop_generic_name(const desktop_list *l, size_t i) { return l && i < l->count ? l->generic[i] : NULL; }

extern bool fuzzel_tokenize_cmdline(char *, char ***);
extern char **environ;
static void exec_no_shell(char **argv)
{
    if (strchr(argv[0], '/')) { execve(argv[0], argv, environ); return; }
    const char *path = getenv("PATH");
    if (!path) path = "/bin:/usr/bin";
    int denied = 0;
    for (const char *p = path;;) {
        const char *end = strchr(p, ':');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        size_t len = n + strlen(argv[0]) + 2;
        char file[len];
        if (n) { memcpy(file, p, n); file[n] = '/'; strcpy(file + n + 1, argv[0]); }
        else strcpy(file, argv[0]);
        execve(file, argv, environ);
        if (errno == EACCES) denied = 1;
        else if (errno != ENOENT && errno != ENOTDIR) return;
        if (!end) break;
        p = end + 1;
    }
    errno = denied ? EACCES : ENOENT;
}
pid_t desktop_launch(const desktop_list *list, size_t index)
{
    struct application *app = entry(list, index);
    if (!app) { errno = EINVAL; return -1; }
    char *cmd = strdup(app->exec);
    if (!cmd) return -1;
    /* Desktop string escapes are decoded before command-line quoting. */
    char *out = cmd;
    for (const char *p = app->exec; *p; p++) {
        if (*p != '\\') { *out++ = *p; continue; }
        switch (*++p) {
        case 's': *out++ = ' '; break;
        case 'n': *out++ = '\n'; break;
        case 't': *out++ = '\t'; break;
        case 'r': *out++ = '\r'; break;
        case '\\': *out++ = '\\'; break;
        default: free(cmd); errno = EINVAL; return -1;
        }
    }
    *out = 0;
    char **args = NULL, **term = NULL, **argv = NULL;
    char *termcmd = NULL;
    if (!fuzzel_tokenize_cmdline(cmd, &args) || !args || !args[0] || !*args[0]) goto invalid;
    size_t argc = 0;
    while (args[argc]) argc++;
    argv = calloc(argc * 2 + 2, sizeof(*argv));
    if (!argv) goto error;
    size_t count = 0;
    for (size_t i = 0; i < argc; i++) {
        char *src = args[i], *dst = src;
        if (!strcmp(src, "%i")) {
            if (app->icon.name && *app->icon.name) { argv[count++] = "--icon"; argv[count++] = app->icon.name; }
            continue;
        }
        if (!strcmp(src, "%c")) { argv[count++] = list->names[index]; continue; }
        if (!strcmp(src, "%k")) { argv[count++] = app->desktop_file_path; continue; }
        bool dropped = false;
        while (*src) {
            if (*src != '%') { *dst++ = *src++; continue; }
            src++;
            if (*src == '%') { *dst++ = '%'; src++; }
            else if (*src && strchr("fFuUdDnNvm", *src)) { src++; dropped = true; }
            else goto invalid;
        }
        *dst = 0;
        if (*args[i] || !dropped) argv[count++] = args[i];
    }
    if (!count || !*argv[0]) goto invalid;
    if (app->use_terminal) {
        if (!list->terminal) { errno = ENXIO; goto error; }
        termcmd = strdup(list->terminal);
        if (!termcmd) goto error;
        if (!fuzzel_tokenize_cmdline(termcmd, &term) || !term || !term[0] || !*term[0]) goto invalid;
        size_t nt = 0, slots = 0;
        while (term[nt]) { if (!strcmp(term[nt], "{cmd}")) slots++; nt++; }
        if (slots > 1) goto invalid;
        if (nt == 1 && !slots) { errno = EINVAL; goto error; }
        char **joined = calloc(nt + count + 1, sizeof(*joined));
        if (!joined) goto error;
        size_t j = 0;
        for (size_t i = 0; i < nt; i++) {
            if (!strcmp(term[i], "{cmd}")) for (size_t k = 0; k < count; k++) joined[j++] = argv[k];
            else joined[j++] = term[i];
        }
        if (!slots) for (size_t k = 0; k < count; k++) joined[j++] = argv[k];
        free(argv); argv = joined;
    }
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) < 0) goto error;
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        if (app->path && chdir(app->path) < 0) goto fail;
        int fd = open("/dev/null", O_RDONLY);
        if (fd < 0 || dup2(fd, STDIN_FILENO) < 0) goto fail;
        if (fd != STDIN_FILENO) close(fd);
        exec_no_shell(argv);
    fail: {
        int err = errno;
        (void)write(fds[1], &err, sizeof(err));
        _exit(127);
    }}
    int saved = errno;
    close(fds[1]); free(argv); free(args); free(term); free(termcmd); free(cmd);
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
invalid:
    errno = EINVAL;
error: {
    int saved = errno;
    free(argv); free(args); free(term); free(termcmd); free(cmd);
    errno = saved;
    return -1;
}
}
