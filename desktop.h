#ifndef FUZZER_DESKTOP_H
#define FUZZER_DESKTOP_H

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Strings returned by accessors belong to the list and remain valid until freed.
 * Discovery uses the process locale; initialize it before calling this API. */
typedef struct desktop_list desktop_list;
desktop_list *desktop_discover(const char *terminal, int include_actions);
void desktop_free(desktop_list *list);
size_t desktop_count(const desktop_list *list);
const char *desktop_name(const desktop_list *list, size_t index);
const char *desktop_generic_name(const desktop_list *list, size_t index);
const char *desktop_id(const desktop_list *list, size_t index);
const char *desktop_icon(const desktop_list *list, size_t index);
const char *desktop_file(const desktop_list *list, size_t index);
/* Returns child PID on successful exec, -1 with errno on failure. The caller
 * must waitpid() successful children. No shell is used. */
pid_t desktop_launch(const desktop_list *list, size_t index);

#ifdef __cplusplus
}
#endif
#endif
