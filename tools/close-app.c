// close-app.elf: closes the PS5 app TITLE (set when compiling) and ends. Any other open app is left alone.
#include <ps5/klog.h>
#include <stdint.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
int sceLncUtilGetAppIdOfRunningBigApp(void);
int sceLncUtilGetAppTitleId(uint32_t app_id, char *title);
int sceLncUtilKillApp(uint32_t app_id);
int main(void) {
    syscall(SYS_thr_set_name, -1, "close-app.elf");
    char title[64] = "";
    const int app = sceLncUtilGetAppIdOfRunningBigApp();
    if (app <= 0) { klog_printf("[OpenApp] nothing is open (%x)\n", app); return 0; }
    const int rc = sceLncUtilGetAppTitleId((uint32_t)app, title);
    title[sizeof title - 1] = 0;
    if (rc || strcmp(title, TITLE)) { klog_printf("[OpenApp] %s is open (%x), not " TITLE ": leaving it alone\n", title, rc); return 1; }
    const int done = sceLncUtilKillApp((uint32_t)app);
    klog_printf("[OpenApp] closing " TITLE ": %x\n", done);
    return done < 0;
}
