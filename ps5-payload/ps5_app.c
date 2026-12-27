#include "ps5_app.h"
#include "app_eboot.h"
#include "app_icon.h"
#include "ps5_env.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __PS5__
#include <dlfcn.h>

static int g_installed = 0;

static int mkdir_p_app(const char *path) {
    char tmp[256];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int write_raw_mode(const char *path, const void *data, size_t len, mode_t mode) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -2;
    }
    fflush(fp);
    int fd = fileno(fp);
    if (fd >= 0) fsync(fd);
    fclose(fp);
    chmod(path, mode);
    return 0;
}

static int write_raw(const char *path, const void *data, size_t len) {
    return write_raw_mode(path, data, len, 0644);
}

static void build_param_json(char *buf, size_t len, uint16_t port) {
    snprintf(buf, len,
        "{\n"
        "  \"applicationCategoryType\": 65536,\n"
        "  \"applicationDrmType\": \"free\",\n"
        "  \"attribute\": 0,\n"
        "  \"contentBadgeType\": 2,\n"
        "  \"contentId\": \"IV9999-" PS5_APP_TITLE_ID "_00-TROPHYVAULTAPP01\",\n"
        "  \"contentVersion\": \"03.000.000\",\n"
        "  \"deeplinkUri\": \"http://127.0.0.1:%u/\",\n"
        "  \"localizedParameters\": {\n"
        "    \"defaultLanguage\": \"en-US\",\n"
        "    \"en-US\": {\n"
        "      \"titleName\": \"" PS5_APP_TITLE "\"\n"
        "    }\n"
        "  },\n"
        "  \"masterVersion\": \"01.00\",\n"
        "  \"requiredSystemSoftwareVersion\": \"0x0000000000000000\",\n"
        "  \"titleId\": \"" PS5_APP_TITLE_ID "\",\n"
        "  \"versionFileUri\": \"\"\n"
        "}\n",
        (unsigned)port);
}

static void sync_tile_assets(const char *param) {
    mkdir_p_app("/user/app/" PS5_APP_TITLE_ID "/sce_sys");
    write_raw("/user/app/" PS5_APP_TITLE_ID "/sce_sys/param.json", param, strlen(param));
    write_raw("/user/app/" PS5_APP_TITLE_ID "/sce_sys/icon0.png", APP_ICON_PNG, APP_ICON_PNG_LEN);
    write_raw_mode("/user/app/" PS5_APP_TITLE_ID "/eboot.bin", APP_EBOOT_BIN, APP_EBOOT_BIN_LEN, 0755);

    if (access("/user/appmeta/" PS5_APP_TITLE_ID, F_OK) == 0 || access("/user/appmeta", W_OK) == 0) {
        mkdir_p_app("/user/appmeta/" PS5_APP_TITLE_ID);
        write_raw("/user/appmeta/" PS5_APP_TITLE_ID "/param.json", param, strlen(param));
        write_raw("/user/appmeta/" PS5_APP_TITLE_ID "/icon0.png", APP_ICON_PNG, APP_ICON_PNG_LEN);
    }

    if (access("/system_ex/app", W_OK) == 0) {
        if (mkdir_p_app("/system_ex/app/" PS5_APP_TITLE_ID "/sce_sys") == 0) {
            write_raw("/system_ex/app/" PS5_APP_TITLE_ID "/sce_sys/param.json", param, strlen(param));
            write_raw("/system_ex/app/" PS5_APP_TITLE_ID "/sce_sys/icon0.png", APP_ICON_PNG, APP_ICON_PNG_LEN);
            write_raw_mode("/system_ex/app/" PS5_APP_TITLE_ID "/eboot.bin", APP_EBOOT_BIN, APP_EBOOT_BIN_LEN, 0755);
        }
    }
}

static void *open_sprx_global(const char *name) {
    char full[128];
    void *h = dlopen(name, RTLD_LAZY | RTLD_GLOBAL);
    if (!h) {
        snprintf(full, sizeof(full), "/system/common/lib/%s", name);
        h = dlopen(full, RTLD_LAZY | RTLD_GLOBAL);
    }
    return h;
}

int ps5_app_install_shortcut(uint16_t port, char *status_out, size_t status_len) {
    char param[1024];
    build_param_json(param, sizeof(param), port);

    if (mkdir_p_app("/user/app/" PS5_APP_TITLE_ID "/sce_sys") != 0) {
        ps5_env_log("shortcut: mkdir /user/app/" PS5_APP_TITLE_ID " failed (errno=%d)", errno);
        if (status_out) snprintf(status_out, status_len, "Cannot create /user/app/" PS5_APP_TITLE_ID " (errno %d)", errno);
        return -1;
    }

    if (write_raw("/user/app/" PS5_APP_TITLE_ID "/sce_sys/param.json", param, strlen(param)) != 0 ||
        write_raw("/user/app/" PS5_APP_TITLE_ID "/sce_sys/icon0.png", APP_ICON_PNG, APP_ICON_PNG_LEN) != 0) {
        ps5_env_log("shortcut: failed writing param.json or icon0.png");
        if (status_out) snprintf(status_out, status_len, "Failed to write param.json or icon0.png");
        return -2;
    }
    sync_tile_assets(param);

    /* Match ps5-payload-sdk install_app sample: load libSceIpmi before libSceAppInstUtil */
    void *ipmi = open_sprx_global("libSceIpmi.sprx");
    void *lib = open_sprx_global("libSceAppInstUtil.sprx");
    if (!lib) {
        const char *e = dlerror();
        ps5_env_log("shortcut: dlopen(libSceAppInstUtil.sprx) failed: %s", e ? e : "unknown");
        if (ipmi) dlclose(ipmi);
        if (status_out) snprintf(status_out, status_len, "AppInstUtil unavailable");
        return -3;
    }

    int (*fn_init)(void) = dlsym(lib, "sceAppInstUtilInitialize");
    int (*fn_term)(void) = dlsym(lib, "sceAppInstUtilTerminate");
    int (*fn_exists)(const char *, int *) = dlsym(lib, "sceAppInstUtilAppExists");
    int (*fn_install)(const char *, const char *, void *) = dlsym(lib, "sceAppInstUtilAppInstallTitleDir");

    if (!fn_init || !fn_install) {
        ps5_env_log("shortcut: AppInstUtil symbols missing");
        dlclose(lib);
        if (ipmi) dlclose(ipmi);
        if (status_out) snprintf(status_out, status_len, "AppInstUtil symbols missing");
        return -4;
    }

    int err = fn_init();
    if (err != 0) {
        ps5_env_log("shortcut: sceAppInstUtilInitialize -> 0x%08x", (unsigned)err);
        dlclose(lib);
        if (ipmi) dlclose(ipmi);
        if (status_out) snprintf(status_out, status_len, "AppInstUtil init failed (0x%08x)", (unsigned)err);
        return err;
    }

    int exists = 0;
    if (fn_exists && fn_exists(PS5_APP_TITLE_ID, &exists) == 0 && exists) {
        /* Refresh assets in appmeta so updated TrophyVault icon/name always show */
        sync_tile_assets(param);
        g_installed = 1;
        if (fn_term) fn_term();
        dlclose(lib);
        if (ipmi) dlclose(ipmi);
        ps5_env_log("shortcut: already registered & assets refreshed (" PS5_APP_TITLE_ID ")");
        if (status_out) snprintf(status_out, status_len, PS5_APP_TITLE " ready on Media tab (" PS5_APP_TITLE_ID ")");
        return 0;
    }

    err = fn_install(PS5_APP_TITLE_ID, "/user/app/", 0);
    if (err != 0 && access("/system_ex/app/" PS5_APP_TITLE_ID "/sce_sys/param.json", F_OK) == 0) {
        ps5_env_log("shortcut: /user/app/ install returned 0x%08x, trying /system_ex/app/", (unsigned)err);
        err = fn_install(PS5_APP_TITLE_ID, "/system_ex/app/", 0);
    }
    if (fn_term) fn_term();
    dlclose(lib);
    if (ipmi) dlclose(ipmi);

    if (err != 0) {
        ps5_env_log("shortcut: sceAppInstUtilAppInstallTitleDir -> 0x%08x", (unsigned)err);
        if (status_out) snprintf(status_out, status_len, "Media tab install failed (0x%08x)", (unsigned)err);
        return err;
    }

    sync_tile_assets(param);
    g_installed = 1;
    ps5_env_log("shortcut: installed on Media tab (" PS5_APP_TITLE_ID ")");
    if (status_out) snprintf(status_out, status_len, PS5_APP_TITLE " added to Media tab!");
    return 0;
}

int ps5_app_is_installed(void) {
    return g_installed;
}

#else

int ps5_app_install_shortcut(uint16_t port, char *status_out, size_t status_len) {
    (void)port;
    if (status_out) snprintf(status_out, status_len, "Host stub build");
    return -1;
}

int ps5_app_is_installed(void) {
    return 0;
}

#endif
