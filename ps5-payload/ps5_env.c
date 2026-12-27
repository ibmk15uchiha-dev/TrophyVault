#include "ps5_env.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LOG_RING_CAP 16384
static char g_log_ring[LOG_RING_CAP];
static size_t g_log_ring_pos = 0;
static size_t g_log_ring_len = 0;

static void log_ring_reset(void) {
    g_log_ring_pos = 0;
    g_log_ring_len = 0;
    g_log_ring[0] = '\0';
}

static void log_ring_append(const char *line) {
    if (!line) return;
    size_t n = strlen(line);
    for (size_t i = 0; i < n; i++) {
        g_log_ring[g_log_ring_pos] = line[i];
        g_log_ring_pos = (g_log_ring_pos + 1) % LOG_RING_CAP;
        if (g_log_ring_len < LOG_RING_CAP) g_log_ring_len++;
    }
    g_log_ring[g_log_ring_pos] = '\n';
    g_log_ring_pos = (g_log_ring_pos + 1) % LOG_RING_CAP;
    if (g_log_ring_len < LOG_RING_CAP) g_log_ring_len++;
}

size_t ps5_env_read_logs(char *out, size_t max_len) {
    if (!out || max_len == 0) return 0;
    size_t avail = g_log_ring_len;
    size_t take = avail < max_len - 1 ? avail : max_len - 1;
    size_t start = (g_log_ring_pos + LOG_RING_CAP - take) % LOG_RING_CAP;
    for (size_t i = 0; i < take; i++) {
        out[i] = g_log_ring[(start + i) % LOG_RING_CAP];
    }
    out[take] = '\0';
    return take;
}

#ifdef __PS5__
#include <arpa/inet.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/klog.h>

#define SCE_USER_SERVICE_ERROR_ALREADY_INITIALIZED ((int)0x80960002u)
#define LOG_PATH "/data/ps5_trophy_unlocker.log"

typedef struct notify_request {
    char useless1[45];
    char message[3075];
} notify_request_t;

extern int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

/* Dynamically resolved via dlopen so DT_NEEDED stays strictly minimal */
static void *g_lib_user = NULL;
static void *g_lib_sys  = NULL;

static int (*fn_UserServiceInitialize)(void *) = NULL;
static int (*fn_UserServiceTerminate)(void) = NULL;
static int (*fn_UserServiceGetUserName)(int32_t, char *, size_t) = NULL;
static int (*fn_UserServiceGetHomeDirectory)(int32_t, char *, size_t) = NULL;
static int (*fn_UserServiceGetRegisteredUserIdList)(void *) = NULL;
static int (*fn_UserServiceGetInitialUser)(int32_t *) = NULL;
static int (*fn_UserServiceGetNpAccountId)(int32_t, uint64_t *) = NULL;
static int (*fn_SystemServiceLaunchWebBrowser)(const char *, void *) = NULL;

typedef struct {
    int32_t uid;
    char home_hex[16];
    char name[128];
} cached_user_t;

static int g_user_svc_inited = 0;
static int g_user_svc_ready = 0;
static int g_rootdir_changed = 0;
static intptr_t g_saved_rootdir = 0;
static cached_user_t g_cached[32];
static size_t g_cached_count = 0;

void ps5_env_log_reset(void) {
    log_ring_reset();
    FILE *fp = fopen(LOG_PATH, "w");
    if (fp) fclose(fp);
}

void ps5_env_log(const char *fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    log_ring_append(msg);
    klog_printf("[trophy] %s\n", msg);
    printf("[trophy] %s\n", msg);
    fflush(stdout);

    FILE *fp = fopen(LOG_PATH, "a");
    if (fp) {
        fprintf(fp, "%s\n", msg);
        fclose(fp);
    }
}

void ps5_env_set_proc_name(const char *name) {
    if (!name || !name[0]) return;
    syscall(SYS_thr_set_name, -1, name);
}

static int signal_matching_procs(const char *name, int sig) {
    if (!name || !name[0]) return 0;
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t buf_size = 0;
    if (sysctl(mib, 4, NULL, &buf_size, NULL, 0) != 0 || buf_size == 0) {
        return 0;
    }

    uint8_t *buf = (uint8_t *)malloc(buf_size);
    if (!buf) return 0;
    if (sysctl(mib, 4, buf, &buf_size, NULL, 0) != 0) {
        free(buf);
        return 0;
    }

    pid_t mypid = getpid();
    int count = 0;
    for (uint8_t *ptr = buf; ptr + sizeof(int) <= buf + buf_size;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)ptr;
        if (ki->ki_structsize <= 0) break;
        if (ptr + ki->ki_structsize > buf + buf_size) break;
        if (ki->ki_pid != mypid && strcmp(ki->ki_tdname, name) == 0) {
            ps5_env_log("signaling existing pid=%d (%s) with sig=%d", (int)ki->ki_pid, ki->ki_tdname, sig);
            kill(ki->ki_pid, sig);
            count++;
        }
        ptr += ki->ki_structsize;
    }
    free(buf);
    return count;
}

void ps5_env_kill_existing(const char *name) {
    int n = signal_matching_procs(name, SIGTERM);
    if (n > 0) {
        usleep(250000);
        signal_matching_procs(name, SIGKILL);
    }
}

void ps5_env_detach_stdio(void) {
    fflush(stdout);
    fflush(stderr);
    int fd = open("/dev/null", O_RDWR);
    if (fd >= 0) {
        dup2(fd, 0);
        dup2(fd, 1);
        dup2(fd, 2);
        if (fd > 2) close(fd);
    } else {
        close(0);
        close(1);
        close(2);
    }
}

static void *open_sprx(const char *name) {
    char full[128];
    void *h = dlopen(name, RTLD_LAZY);
    if (!h) {
        snprintf(full, sizeof(full), "/system/common/lib/%s", name);
        h = dlopen(full, RTLD_LAZY);
    }
    if (!h) {
        const char *err = dlerror();
        ps5_env_log("dlopen(%s) failed: %s", name, err ? err : "unknown");
    }
    return h;
}

static void extract_last_segment(const char *path, char out[16]) {
    out[0] = '\0';
    if (!path || !path[0]) return;
    size_t len = strlen(path);
    while (len > 0 && path[len - 1] == '/') len--;
    size_t start = len;
    while (start > 0 && path[start - 1] != '/') start--;
    size_t n = len - start;
    if (n > 0 && n < 16) {
        memcpy(out, path + start, n);
        out[n] = '\0';
    }
}

static int fetch_user_name(int32_t uid, char out[128]) {
    if (!fn_UserServiceGetUserName) return -1;
    char buf[128];
    memset(buf, 0, sizeof(buf));
    /* Try generous buffer first (PS5 UTF-8 display names), then exact 17-byte Orbis limit */
    if (fn_UserServiceGetUserName(uid, buf, 65) == 0 && buf[0] != '\0') {
        snprintf(out, 128, "%s", buf);
        return 0;
    }
    memset(buf, 0, sizeof(buf));
    if (fn_UserServiceGetUserName(uid, buf, 17) == 0 && buf[0] != '\0') {
        snprintf(out, 128, "%s", buf);
        return 0;
    }
    memset(buf, 0, sizeof(buf));
    if (fn_UserServiceGetUserName(uid, buf, sizeof(buf)) == 0 && buf[0] != '\0') {
        snprintf(out, 128, "%s", buf);
        return 0;
    }
    return -1;
}

static void cache_registered_users(void) {
    g_cached_count = 0;
    if (!g_user_svc_ready || !fn_UserServiceGetRegisteredUserIdList) return;

    int32_t list_buf[64];
    memset(list_buf, 0xFF, sizeof(list_buf));
    int rc = fn_UserServiceGetRegisteredUserIdList(list_buf);
    if (rc != 0) {
        ps5_env_log("sceUserServiceGetRegisteredUserIdList returned 0x%08x", (unsigned)rc);
        return;
    }

    for (size_t i = 0; i < 20 && g_cached_count < 32; i++) {
        int32_t uid = list_buf[i];
        if (uid == -1 || uid == 0) continue;

        int dup = 0;
        for (size_t j = 0; j < g_cached_count; j++) {
            if (g_cached[j].uid == uid) { dup = 1; break; }
        }
        if (dup) continue;

        char name[128];
        if (fetch_user_name(uid, name) != 0) continue;

        cached_user_t *cu = &g_cached[g_cached_count++];
        cu->uid = uid;
        snprintf(cu->name, sizeof(cu->name), "%s", name);
        cu->home_hex[0] = '\0';

        if (fn_UserServiceGetHomeDirectory) {
            char hpath[256];
            memset(hpath, 0, sizeof(hpath));
            if (fn_UserServiceGetHomeDirectory(uid, hpath, sizeof(hpath) - 1) == 0 && hpath[0] != '\0') {
                extract_last_segment(hpath, cu->home_hex);
            }
        }
        if (cu->home_hex[0] == '\0') {
            snprintf(cu->home_hex, sizeof(cu->home_hex), "%08x", (unsigned)uid);
        }
        ps5_env_log("user 0x%08x (%s) -> '%s'", (unsigned)uid, cu->home_hex, cu->name);
    }
}

int ps5_env_init(void) {
    pid_t pid = getpid();
    if (access("/user/home", R_OK | X_OK) != 0) {
        ps5_env_log("/user/home not accessible, switching rootdir");
        intptr_t root = kernel_get_root_vnode();
        if (root) {
            g_saved_rootdir = kernel_get_proc_rootdir(pid);
            kernel_set_proc_rootdir(pid, root);
            g_rootdir_changed = 1;
        }
    }

    g_lib_sys = open_sprx("libSceSystemService.sprx");
    if (g_lib_sys) {
        fn_SystemServiceLaunchWebBrowser = dlsym(g_lib_sys, "sceSystemServiceLaunchWebBrowser");
        ps5_env_log("LaunchWebBrowser=%p", (void *)fn_SystemServiceLaunchWebBrowser);
    }

    g_lib_user = open_sprx("libSceUserService.sprx");
    if (g_lib_user) {
        fn_UserServiceInitialize            = dlsym(g_lib_user, "sceUserServiceInitialize");
        fn_UserServiceTerminate             = dlsym(g_lib_user, "sceUserServiceTerminate");
        fn_UserServiceGetUserName           = dlsym(g_lib_user, "sceUserServiceGetUserName");
        fn_UserServiceGetHomeDirectory      = dlsym(g_lib_user, "sceUserServiceGetHomeDirectory");
        fn_UserServiceGetRegisteredUserIdList = dlsym(g_lib_user, "sceUserServiceGetRegisteredUserIdList");
        fn_UserServiceGetInitialUser        = dlsym(g_lib_user, "sceUserServiceGetInitialUser");
        fn_UserServiceGetNpAccountId        = dlsym(g_lib_user, "sceUserServiceGetNpAccountId");

        if (fn_UserServiceInitialize) {
            int rc = fn_UserServiceInitialize(0);
            ps5_env_log("sceUserServiceInitialize -> 0x%08x", (unsigned)rc);
            if (rc == 0) {
                g_user_svc_inited = 1;
                g_user_svc_ready = 1;
            } else if (rc == SCE_USER_SERVICE_ERROR_ALREADY_INITIALIZED) {
                g_user_svc_ready = 1;
            }
        } else {
            ps5_env_log("sceUserServiceInitialize symbol missing");
        }
    }

    cache_registered_users();
    return 0;
}

void ps5_env_shutdown(void) {
    if (g_user_svc_inited && fn_UserServiceTerminate) {
        fn_UserServiceTerminate();
        g_user_svc_inited = 0;
        g_user_svc_ready = 0;
    }
    if (g_lib_user) { dlclose(g_lib_user); g_lib_user = NULL; }
    if (g_lib_sys)  { dlclose(g_lib_sys);  g_lib_sys  = NULL; }
    if (g_rootdir_changed) {
        kernel_set_proc_rootdir(getpid(), g_saved_rootdir);
        g_rootdir_changed = 0;
    }
}

int ps5_env_users_ready(void) {
    return g_user_svc_ready;
}

int ps5_env_get_initial_user(int32_t *out_uid) {
    if (!g_user_svc_ready || !fn_UserServiceGetInitialUser || !out_uid) return -1;
    int32_t uid = -1;
    if (fn_UserServiceGetInitialUser(&uid) == 0 && uid != -1 && uid != 0) {
        *out_uid = uid;
        return 0;
    }
    return -1;
}

void ps5_env_resolve_user(const char *id_hex, ps5_user_t *out_user) {
    memset(out_user, 0, sizeof(*out_user));
    snprintf(out_user->id_hex, sizeof(out_user->id_hex), "%s", id_hex ? id_hex : "");
    out_user->user_id = (int32_t)strtoul(out_user->id_hex, NULL, 16);
    snprintf(out_user->display_name, sizeof(out_user->display_name), "%s", out_user->id_hex);

    for (size_t i = 0; i < g_cached_count; i++) {
        if (strcasecmp(g_cached[i].home_hex, out_user->id_hex) == 0 ||
            g_cached[i].uid == out_user->user_id) {
            out_user->user_id = g_cached[i].uid;
            snprintf(out_user->display_name, sizeof(out_user->display_name), "%s", g_cached[i].name);
            out_user->has_display_name = 1;
            break;
        }
    }

    if (!out_user->has_display_name && g_user_svc_ready) {
        char name[128];
        if (fetch_user_name(out_user->user_id, name) == 0) {
            snprintf(out_user->display_name, sizeof(out_user->display_name), "%s", name);
            out_user->has_display_name = 1;
        }
    }

    int32_t init_uid = -1;
    if (ps5_env_get_initial_user(&init_uid) == 0 && init_uid == out_user->user_id) {
        out_user->is_initial = 1;
    }

    if (g_user_svc_ready && fn_UserServiceGetNpAccountId) {
        uint64_t acct[2] = {0, 0};
        if (fn_UserServiceGetNpAccountId(out_user->user_id, &acct[0]) == 0 && acct[0] != 0) {
            out_user->has_np_account = 1;
        }
    }
}

void ps5_env_get_ip(char *buf, size_t len) {
    snprintf(buf, len, "127.0.0.1");
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) != 0 || !ifap) {
        ps5_env_log("getifaddrs failed, using 127.0.0.1");
        return;
    }

    char fallback[64] = "";
    for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        if (ifa->ifa_flags & IFF_LOOPBACK) continue;
        if (!(ifa->ifa_flags & IFF_UP)) continue;

        struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
        char ip[64];
        if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) continue;
        if (strcmp(ip, "0.0.0.0") == 0) continue;
        if (strncmp(ip, "169.254.", 8) == 0) {
            snprintf(fallback, sizeof(fallback), "%s", ip);
            continue;
        }
        snprintf(buf, len, "%s", ip);
        freeifaddrs(ifap);
        return;
    }
    if (fallback[0]) snprintf(buf, len, "%s", fallback);
    freeifaddrs(ifap);
}

void ps5_env_notify(const char *fmt, ...) {
    notify_request_t req;
    memset(&req, 0, sizeof(req));
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(req.message, sizeof(req.message), fmt, ap);
    va_end(ap);
    ps5_env_log("NOTIFY: %s", req.message);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

int ps5_env_launch_browser(const char *url) {
    if (!url || !url[0]) return -1;
    if (!fn_SystemServiceLaunchWebBrowser) {
        ps5_env_log("LaunchWebBrowser unavailable");
        return -1;
    }
    int rc = fn_SystemServiceLaunchWebBrowser(url, 0);
    ps5_env_log("LaunchWebBrowser(%s) -> 0x%08x", url, (unsigned)rc);
    return rc;
}

uint32_t ps5_env_fw_version(void) {
    return kernel_get_fw_version();
}

static int find_ppsa_token(const char *s, size_t len, char out[16]) {
    if (!s || len < 9) return 0;
    for (size_t i = 0; i + 9 <= len; i++) {
        if (s[i] == 'P' && s[i+1] == 'P' && s[i+2] == 'S' && s[i+3] == 'A' &&
            isdigit((unsigned char)s[i+4]) && isdigit((unsigned char)s[i+5]) &&
            isdigit((unsigned char)s[i+6]) && isdigit((unsigned char)s[i+7]) &&
            isdigit((unsigned char)s[i+8])) {
            memcpy(out, s + i, 9);
            out[9] = '\0';
            return 1;
        }
    }
    return 0;
}

static int scan_running_game(const char *target_ppsa, char out_ppsa[16], char out_name[64]) {
    if (out_ppsa) out_ppsa[0] = '\0';
    if (out_name) out_name[0] = '\0';

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t buf_size = 0;
    if (sysctl(mib, 4, NULL, &buf_size, NULL, 0) != 0 || buf_size == 0) {
        return 0;
    }

    uint8_t *buf = (uint8_t *)malloc(buf_size);
    if (!buf) return 0;
    if (sysctl(mib, 4, buf, &buf_size, NULL, 0) != 0) {
        free(buf);
        return 0;
    }

    pid_t mypid = getpid();
    int found_any = 0;
    int found_target = 0;

    for (uint8_t *ptr = buf; ptr + sizeof(int) <= buf + buf_size;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)ptr;
        if (ki->ki_structsize <= 0) break;
        if (ptr + ki->ki_structsize > buf + buf_size) break;

        if (ki->ki_pid != mypid) {
            char ppsa[16] = "";
            int is_eboot = (strcasecmp(ki->ki_comm, "eboot.bin") == 0 ||
                            strcasecmp(ki->ki_tdname, "eboot.bin") == 0 ||
                            strstr(ki->ki_comm, "eboot") != NULL);
            int has_ppsa = find_ppsa_token(ki->ki_comm, strlen(ki->ki_comm), ppsa) ||
                           find_ppsa_token(ki->ki_tdname, strlen(ki->ki_tdname), ppsa);

            if (!has_ppsa && is_eboot) {
                char args[512];
                size_t alen = sizeof(args) - 1;
                int amib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ARGS, ki->ki_pid};
                memset(args, 0, sizeof(args));
                if (sysctl(amib, 4, args, &alen, NULL, 0) == 0 && alen > 0) {
                    for (size_t i = 0; i < alen; i++) {
                        if (args[i] == '\0') args[i] = ' ';
                    }
                    has_ppsa = find_ppsa_token(args, alen, ppsa);
                }
            }

            if (has_ppsa || is_eboot) {
                if (target_ppsa && target_ppsa[0]) {
                    if (has_ppsa && strcasecmp(ppsa, target_ppsa) == 0) {
                        found_target = 1;
                        if (out_ppsa) snprintf(out_ppsa, 16, "%s", ppsa);
                        if (out_name) snprintf(out_name, 64, "%s", ki->ki_comm);
                        break;
                    }
                } else if (!found_any || has_ppsa) {
                    found_any = 1;
                    if (out_ppsa && ppsa[0]) snprintf(out_ppsa, 16, "%s", ppsa);
                    if (out_name) snprintf(out_name, 64, "%s", ki->ki_comm);
                    if (has_ppsa) break;
                }
            }
        }
        ptr += ki->ki_structsize;
    }

    free(buf);
    return (target_ppsa && target_ppsa[0]) ? found_target : found_any;
}

int ps5_env_get_running_game(char out_ppsa[16], char out_name[64]) {
    return scan_running_game(NULL, out_ppsa, out_name);
}

int ps5_env_is_game_running(const char *ppsa) {
    if (!ppsa || !ppsa[0]) return 0;
    return scan_running_game(ppsa, NULL, NULL);
}

#else /* Host stub build */

void ps5_env_log_reset(void) { log_ring_reset(); }
void ps5_env_log(const char *fmt, ...) {
    char msg[512];
    va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof(msg), fmt, ap); va_end(ap);
    log_ring_append(msg);
    fprintf(stderr, "%s\n", msg);
}
void ps5_env_set_proc_name(const char *name) { (void)name; }
void ps5_env_kill_existing(const char *name) { (void)name; }
void ps5_env_detach_stdio(void) {}
int ps5_env_init(void) { return 0; }
void ps5_env_shutdown(void) {}
int ps5_env_users_ready(void) { return 0; }
int ps5_env_get_initial_user(int32_t *out_uid) { (void)out_uid; return -1; }
void ps5_env_resolve_user(const char *id_hex, ps5_user_t *out_user) {
    memset(out_user, 0, sizeof(*out_user));
    snprintf(out_user->id_hex, sizeof(out_user->id_hex), "%s", id_hex ? id_hex : "");
    out_user->user_id = (int32_t)strtoul(out_user->id_hex, NULL, 16);
    snprintf(out_user->display_name, sizeof(out_user->display_name), "%s", out_user->id_hex);
}
void ps5_env_get_ip(char *buf, size_t len) { snprintf(buf, len, "127.0.0.1"); }
void ps5_env_notify(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n"); va_end(ap);
}
int ps5_env_launch_browser(const char *url) { (void)url; return -1; }
uint32_t ps5_env_fw_version(void) { return 0; }
int ps5_env_get_running_game(char out_ppsa[16], char out_name[64]) {
    if (out_ppsa) out_ppsa[0] = '\0';
    if (out_name) out_name[0] = '\0';
    return 0;
}
int ps5_env_is_game_running(const char *ppsa) { (void)ppsa; return 0; }

#endif
