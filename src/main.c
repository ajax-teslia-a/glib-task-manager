#include "manager.h"
#include "cli.h"
#include "util.h"

#include <locale.h>

static void print_welcome_message(void)
{
    g_autofree gchar *created_at_str = format_timestamp(g_get_monotonic_time());
    g_print("[ Task Manager relative start time: %s ]\n\n", created_at_str);
}

int main(void)
{
    setlocale(LC_ALL, "");
    print_welcome_message();

    g_autoptr(GError) err = NULL;
    g_autoptr(task_manager_t) tm = TM_Create(MIN_PRIORITY_VALUE_DEFAULT, MAX_PRIORITY_VALUE_DEFAULT, &err);
    if (!tm) {
        g_printerr("TM_Create failed: %s\n", err->message);
        return EXIT_FAILURE;
    }

    cli_t cli = {
        .tm = tm,
        .hist_size = CLI_CMD_HISTORY_SIZE_DEFAULT,
    };

    if (!CLI_Init(&cli, &err)) {
        g_printerr("CLI_Init failed: %s\n", err->message);
        CLI_Deinit(&cli);
        return EXIT_FAILURE;
    }

    if (!CLI_Start(&cli, &err)) {  // loops until "quit" command or EOF
        g_printerr("CLI_Start failed: %s\n", err->message);
    }

    CLI_Deinit(&cli);
    return 0;
}
