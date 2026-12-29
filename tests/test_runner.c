/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"

#include <stdio.h>

extern int test_platform_all(void);
extern int test_library_all(void);
extern int test_audio_engine_all(void);
extern int test_protocol_all(void);
extern int test_smart_all(void);
extern int test_ui_model_all(void);
extern int test_views_all(void);
extern int test_settings_all(void);
extern int test_app_all(void);

int main(void) {
    int failures = 0;

    failures += test_platform_all();
    failures += test_library_all();
    failures += test_audio_engine_all();
    failures += test_protocol_all();
    failures += test_smart_all();
    failures += test_ui_model_all();
    failures += test_views_all();
    failures += test_settings_all();
    failures += test_app_all();

    if (failures > 0) {
        fprintf(stderr, "FAILED: %d test(s)\n", failures);
        return 1;
    }
    puts("PASS: all tests passed");
    return 0;
}
