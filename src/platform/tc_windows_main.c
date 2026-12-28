/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdlib.h>

int tc_program_main(int argc, char **argv);

int wmain(int argc, wchar_t **argv) {
    char **args;
    int i, result = 1;
    args = (char **)calloc((size_t)argc + 1, sizeof(*args));
    if (args == NULL) return 1;
    for (i = 0; i < argc; i++) {
        int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i],
                                    -1, NULL, 0, NULL, NULL);
        if (n <= 0) goto done;
        args[i] = (char *)malloc((size_t)n);
        if (args[i] == NULL ||
            !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i],
                                 -1, args[i], n, NULL, NULL)) goto done;
    }
    result = tc_program_main(argc, args);
done:
    for (i = 0; i < argc; i++) free(args[i]);
    free(args);
    return result;
}
