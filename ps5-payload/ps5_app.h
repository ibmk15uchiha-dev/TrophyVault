#ifndef PS5_APP_H
#define PS5_APP_H

#include <stddef.h>
#include <stdint.h>

#define PS5_APP_TITLE_ID "TRVT00001"
#define PS5_APP_TITLE    "TrophyVault"

/* Registers a Media-tab shortcut tile (applicationCategoryType 65536) with icon0.png
 * pointing to http://127.0.0.1:<port>/ via deeplinkUri.
 * Returns 0 on success (or already installed), negative error code on failure. */
int ps5_app_install_shortcut(uint16_t port, char *status_out, size_t status_len);

/* Returns 1 if shortcut tile is registered/installed, 0 otherwise. */
int ps5_app_is_installed(void);

#endif
