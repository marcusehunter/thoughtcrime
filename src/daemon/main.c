/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_version.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc > 1) {
        if (strcmp(argv[1], "--version") == 0) {
            puts(TC_MOART_NAME " " TC_VERSION);
            return 0;
        }
        if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
            puts("Usage: " TC_MOART_NAME " [--version|--help]");
            puts(TC_APP_NAME " Ministry of Acoustic Reasoning Truth (daemon stub).");
            return 0;
        }
        fprintf(stderr, "%s: unknown option: %s\n", TC_MOART_NAME, argv[1]);
        return 1;
    }
    puts(TC_MOART_NAME " " TC_VERSION " (Stage 0 stub)");
    return 0;
}
