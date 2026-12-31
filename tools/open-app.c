// open-app.elf: opens one PS5 app (TITLE, set when compiling) and ends. Does nothing if a game or app is already open.
#include <ps5/klog.h>
#include <stdint.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
struct lnc_app_param { uint32_t size; int user_id, app_opt; uint64_t crash_report; uint32_t check_flag; };     // from nexHEN's sdk_defs.h
int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(int *);
int sceSystemServiceGetAppIdOfRunningBigApp(void);
int sceLncUtilLaunchApp(const char *title, const char *argv[], struct lnc_app_param *);
int main(void) {
    syscall(SYS_thr_set_name, -1, "open-app.elf");
    sceUserServiceInitialize(0);        // an error here only means it was done before
    int user = 0, rc = sceUserServiceGetForegroundUser(&user), open = sceSystemServiceGetAppIdOfRunningBigApp();
    if (rc) { klog_printf("[OpenApp] no user is logged in (%x)\n", rc); return 1; }
    if (open > 0) { klog_printf("[OpenApp] another app is open (%x), leaving it alone\n", open); return 1; }
    struct lnc_app_param p;
    memset(&p, 0, sizeof p);
    p.size = sizeof p; p.user_id = user;
    rc = sceLncUtilLaunchApp(TITLE, NULL, &p);
    klog_printf("[OpenApp] %s: %x\n", TITLE, rc);
    return rc < 0;
}
