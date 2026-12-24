/* Keep console events inside a separate, hidden console. The outer process
 * relays output and propagates the inner harness result without retrying it. */
#include <windows.h>
#include "signal_protocol.h"

// Helper to convert signal names for Windows Console Events
static DWORD signal_name_to_windows(const char* sig_name) {
    if (_stricmp(sig_name, "INT") == 0 || _stricmp(sig_name, "CTRL_C") == 0) return CTRL_C_EVENT;
    if (_stricmp(sig_name, "QUIT") == 0 || _stricmp(sig_name, "BREAK") == 0 || _stricmp(sig_name, "CTRL_BREAK") == 0) return CTRL_BREAK_EVENT;
    if (_stricmp(sig_name, "TERM") == 0 || _stricmp(sig_name, "SIGTERM") == 0) return CTRL_CLOSE_EVENT;
    return (DWORD)-1; // Indicate not a console signal
}

/* Builds the command line from the args
 * Starting from the 'from'th argument (1 base - argv[0] is the program name)
 * and prepending 'prefix1' and 'prefix2' if any
 */
static char* build_windows_command_line(int argc, char* argv[], int from, char* prefix1, char* prefix2) {
    size_t total_len = 0;
    // Calculate the required length
    if (prefix1) total_len += strlen(prefix1) + 3; // 3 = 2 speech marks and a space
    if (prefix2) total_len += strlen(prefix2) + 3;

    for (int i = from; i < argc; ++i) {
        size_t arg_len = strlen(argv[i]);
        // Base length + space + potential quotes
        total_len += arg_len + 3; // Generous estimate for space + quotes
        // A more precise quote check could refine this
    }
    total_len++; // For null terminator

    char* cmdline = (char*)malloc(total_len);
    if (!cmdline) {
        printf("*** ERROR *** Malloc failed for command line buffer\n");
        return NULL;
    }
    cmdline[0] = '\0'; // Start with empty string
    size_t current_pos = 0;

    // Add any prefix
    if (prefix1)
    {
        int needs_quotes = (strchr(prefix1, ' ') != NULL || strchr(prefix1, '\t') != NULL || *prefix1 == '\0'); // Quote if space, tab, or empty
        if (needs_quotes) strcat(cmdline, "\"");
        strcat(cmdline, prefix1);
        if (needs_quotes) strcat(cmdline, "\"");
        strcat(cmdline, " ");
        current_pos =  strlen(cmdline);
    }
    if (prefix2)
    {
        int needs_quotes = (strchr(prefix2, ' ') != NULL || strchr(prefix2, '\t') != NULL || *prefix2 == '\0');
        if (needs_quotes) strcat(cmdline, "\"");
        strcat(cmdline, prefix2);
        if (needs_quotes) strcat(cmdline, "\"");
        strcat(cmdline, " ");
        current_pos =  strlen(cmdline);
    }

    for (int i = from; i < argc; ++i) {
        const char* arg = argv[i];
        size_t arg_len = strlen(arg);
        int needs_quotes = (strchr(arg, ' ') != NULL || strchr(arg, '\t') != NULL || *arg == '\0'); // Quote if space, tab, or empty

        // Add quote if needed
        if (needs_quotes) {
             if (current_pos < total_len - 1) {
                cmdline[current_pos++] = '"';
             } else goto overflow;
        }

        // Copy argument - simplistic approach (doesn't handle internal quotes/backslashes rigorously)
        // For truly robust quoting, see CommandLineToArgvW documentation examples.
        if (current_pos + arg_len < total_len) {
             memcpy(cmdline + current_pos, arg, arg_len);
             current_pos += arg_len;
        } else {
             goto overflow;
        }

        // Add closing quote if needed
        if (needs_quotes) {
            if (current_pos < total_len - 1) {
                 cmdline[current_pos++] = '"';
            } else goto overflow;
        }

        // Add space separator (except for the argument)
        if (i < argc - 1) {
            if (current_pos < total_len - 1) {
                cmdline[current_pos++] = ' ';
            } else goto overflow;
        }
    }

    cmdline[current_pos] = '\0'; // Null terminate
    return cmdline;

overflow:
    printf("*** ERROR *** Command line buffer overflow detected during construction (calculated size: %zu).\n", total_len);
    free(cmdline);
    return NULL;
}

static BOOL WINAPI ignore_test_event(DWORD event) {
    return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}

static BOOL send_event(DWORD event, DWORD pid) {
    if (event != CTRL_CLOSE_EVENT) return GenerateConsoleCtrlEvent(event, 0);

    /* The console window belongs to its host, not necessarily to the VM.
     * Attach only to look up the hidden VM console, then leave before close. */
    if (!FreeConsole() || !AttachConsole(pid)) return FALSE;
    HWND window = GetConsoleWindow();
    if (!FreeConsole()) return FALSE;
    if (!window) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    return PostMessage(window, WM_CLOSE, 0, 0);
}

/* Both layers read to pipe EOF before checking the process status. The
 * wrapper only forwards output. The inner layer owns delivery and checks. */
static int run_child(char *command, signal_protocol *test, DWORD event) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE reader = NULL, writer = NULL;
    HANDLE input = INVALID_HANDLE_VALUE;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD flags = test ? 0 : CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP;
    DWORD status = 1;
    int failed = 0;
    ZeroMemory(&si, sizeof(si));
    if (test && event == CTRL_CLOSE_EVENT) flags = CREATE_NEW_CONSOLE;

    if (!CreatePipe(&reader, &writer, &sa, 0) ||
        !SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0)) goto launch_error;
    input = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        &sa, OPEN_EXISTING, 0, NULL);
    if (input == INVALID_HANDLE_VALUE) goto launch_error;
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = input;
    si.hStdOutput = writer;
    si.hStdError = writer;
    if (!CreateProcessA(NULL, command, NULL, NULL, TRUE, flags, NULL, NULL,
                        &si, &pi)) goto launch_error;
    CloseHandle(input);
    CloseHandle(writer);
    CloseHandle(pi.hThread);

    for (;;) {
        char data[4096];
        DWORD size;
        if (!ReadFile(reader, data, sizeof(data), &size, NULL)) {
            DWORD error = GetLastError();
            if (error != ERROR_BROKEN_PIPE) {
                fprintf(stderr, "ReadFile failed (%lu)\n", error);
                failed = 1;
            }
            break;
        }
        if (!size) break;
        if (!test) {
            if (fwrite(data, 1, size, stdout) != size || fflush(stdout) != 0) failed = 1;
            continue;
        }
        int ready = accept_output(test, data, size);
        if (ready < 0) {
            failed = 1;
            break;
        }
        if (ready) {
            if (!send_event(event, pi.dwProcessId)) {
                fprintf(stderr, "Console event delivery failed (%lu)\n", GetLastError());
                failed = 1;
                break;
            }
            test->sent = 1;
        }
    }
    CloseHandle(reader);
    if (failed && test && !TerminateProcess(pi.hProcess, 1) && GetLastError() != ERROR_ACCESS_DENIED)
        fprintf(stderr, "TerminateProcess failed (%lu)\n", GetLastError());
    if (WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(pi.hProcess, &status)) {
        fprintf(stderr, "Cannot determine process status (%lu)\n", GetLastError());
        failed = 1;
    }
    CloseHandle(pi.hProcess);
    if (failed) return 1;
    return test ? check_result(test, status) : (int)status;

launch_error:
    fprintf(stderr, "Cannot launch %s (%lu)\n", command, GetLastError());
    if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
    if (reader) CloseHandle(reader);
    if (writer) CloseHandle(writer);
    return 1;
}

int main(int argc, char **argv) {
    int inner = argc > 1 && !strcmp(argv[1], "++layer2++");
    signal_protocol test = {0};
    if (!init_protocol(&test, argc - inner, argv + inner)) return 2;
    DWORD event = signal_name_to_windows(argv[1 + inner]);
    if (event == (DWORD)-1) {
        fprintf(stderr, "Unsupported signal: %s\n", argv[1 + inner]);
        return 2;
    }
    if (inner && (!SetConsoleCtrlHandler(ignore_test_event, TRUE) ||
                  !SetHandleInformation(GetStdHandle(STD_OUTPUT_HANDLE), HANDLE_FLAG_INHERIT, 0))) {
        fprintf(stderr, "Cannot isolate signal fixture (%lu)\n", GetLastError());
        return 1;
    }
    char *command = inner ? build_windows_command_line(argc, argv, 5, NULL, NULL)
                          : build_windows_command_line(argc, argv, 1, argv[0], "++layer2++");
    if (!command) return 1;
    int result = run_child(command, inner ? &test : NULL, event);
    free(command);
    return result;
}
