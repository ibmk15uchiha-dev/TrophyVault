#include "http_server.h"
#include "ps5_app.h"
#include "ps5_env.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SERVER_PORT 8088
#define PROC_NAME   "trophyvault"

static void on_stop_signal(int sig) {
    (void)sig;
    http_server_stop();
}

int main(void) {
    char ip[64];
    char url[128];
    char shortcut_msg[192] = "";

    ps5_env_log_reset();
    signal(SIGPIPE, SIG_IGN);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* Do NOT set SA_RESTART so select() breaks cleanly on SIGTERM/SIGINT */
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    ps5_env_set_proc_name(PROC_NAME);
    ps5_env_log("=== TrophyVault 3.0 starting (port %u, pid=%d) ===",
                (unsigned)SERVER_PORT, (int)getpid());

    /* 1. Bind & listen FIRST; if port is already held by a previous instance, replace it cleanly */
    int srv = http_server_bind(SERVER_PORT);
    if (srv < 0) {
        ps5_env_log("Port %u busy; requesting existing instance to shut down...", (unsigned)SERVER_PORT);
        http_server_request_shutdown(SERVER_PORT);
        for (int i = 0; i < 8 && srv < 0; i++) {
            usleep(200000);
            srv = http_server_bind(SERVER_PORT);
        }
    }
    if (srv < 0) {
        ps5_env_log("Port %u still busy; signaling any existing '%s' process...", (unsigned)SERVER_PORT, PROC_NAME);
        ps5_env_kill_existing(PROC_NAME);
        for (int i = 0; i < 10 && srv < 0; i++) {
            usleep(200000);
            srv = http_server_bind(SERVER_PORT);
        }
    }
    if (srv < 0) {
        ps5_env_notify("TrophyVault failed to open port %u (err=%d)",
                       (unsigned)SERVER_PORT, srv);
        fflush(stdout);
        fflush(stderr);
        ps5_env_detach_stdio();
        return EXIT_FAILURE;
    }

    ps5_env_get_ip(ip, sizeof(ip));
    snprintf(url, sizeof(url), "http://%s:%u/", ip, (unsigned)SERVER_PORT);

    /* Confirm readiness to elfldr / Payload Manager and detach stdio so it gets clean EOF immediately */
    printf("TrophyVault listening on %s\n", url);
    fflush(stdout);
    ps5_env_detach_stdio();

    ps5_env_notify("TrophyVault LIVE!\nOpen: %s", url);

    /* 2. Dynamically load UserService + SystemService (non-fatal) */
    ps5_env_init();

    /* 3. Register Media-tab shortcut tile with TrophyVault icon (non-fatal, reports result) */
    int sc = ps5_app_install_shortcut(SERVER_PORT, shortcut_msg, sizeof(shortcut_msg));
    if (shortcut_msg[0]) {
        ps5_env_notify("%s", shortcut_msg);
    }
    (void)sc;

    /* 4. Open PS5 web browser now that port 8088 is ALREADY listening */
    char local_url[64];
    snprintf(local_url, sizeof(local_url), "http://127.0.0.1:%u/", (unsigned)SERVER_PORT);
    if (ps5_env_launch_browser(url) != 0) {
        ps5_env_launch_browser(local_url);
    }

    /* 5. Serve requests until /api/shutdown or SIGTERM/SIGINT */
    http_server_serve(srv, ip, SERVER_PORT);
    ps5_env_notify("TrophyVault stopped.");
    ps5_env_shutdown();
    return EXIT_SUCCESS;
}
