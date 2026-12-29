/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/* Android shows a service notification instead of a tray icon. */
#include "platform/tc_platform.h"

tc_tray *tc_tray_open(const char *ipc_path) { (void)ipc_path; return NULL; }
int tc_tray_fd(const tc_tray *tray) { (void)tray; return -1; }
const char *tc_tray_dispatch(tc_tray *tray) { (void)tray; return NULL; }
void tc_tray_close(tc_tray *tray) { (void)tray; }
