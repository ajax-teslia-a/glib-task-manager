#include "manager.h"
#include "util.h"

static void print_welcome_message(void)
{
    g_autofree gchar *created_at_str = format_timestamp(g_get_monotonic_time());
    g_print("[ Task Manager relative start time: %s ]\n\n", created_at_str);
}

int main(void)
{
    print_welcome_message();

    task_manager_t *tm = TM_Create(MIN_PRIORITY_VALUE_DEFAULT, MAX_PRIORITY_VALUE_DEFAULT, NULL);

    if (!TM_HandleAddCmd(tm, 1, "task1", NULL, NULL)) {
        g_print("error 1\n");
    }

    if (!TM_HandleAddCmd(tm, 1, "task2", NULL, NULL)) {
        g_print("error 2\n");
    }

    {
        g_autoptr(GPtrArray) tags = g_ptr_array_new();
        g_ptr_array_add(tags, "tag1");
        g_ptr_array_add(tags, "tag2");

        if (!TM_HandleAddCmd(tm, 3, "task3", tags, NULL)) {
            g_print("error 3\n");
        }
    }

    {
        g_autoptr(GString) output = TM_HandleTopCmd(tm, 5, NULL);
        if (!output) {
            g_print("error 4\n");
        } else {
            g_print("%s", output->str);
        }
    }

    {
        g_autoptr(GString) output = TM_HandleFindCmd(tm, "tag1", NULL);
        if (!output) {
            g_print("error 5\n");
        } else {
            g_print("%s", output->str);
        }
    }

    if (!TM_HandleTagCmd(tm, 1, "tag1", NULL)) {
        g_print("error 6\n");
    }

    if (!TM_HandleUntagCmd(tm, 2, "tag2", NULL)) {
        g_print("error 7\n");
    }

    {
        g_autoptr(GString) output = TM_HandleFindCmd(tm, "tag1", NULL);
        if (!output) {
            g_print("error 8\n");
        } else {
            g_print("%s", output->str);
        }
    }

    TM_HandleEnqueueCmd(tm, 0, NULL);
    TM_HandleEnqueueCmd(tm, 1, NULL);
    TM_HandleEnqueueCmd(tm, 2, NULL);
    TM_HandleDelCmd(tm, 1, NULL);

    {
        g_autoptr(GString) output = TM_HandleRunCmd(tm, NULL);
        if (!output) {
            g_print("error 9\n");
        } else {
            g_print("%s", output->str);
        }
    }

    {
        g_autoptr(GString) output = TM_HandleRunCmd(tm, NULL);
        if (!output) {
            g_print("error 10\n");
        } else {
            g_print("%s", output->str);
        }
    }

    TM_Delete(tm);
    return 0;
}
