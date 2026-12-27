#ifndef CATALOG_H
#define CATALOG_H

#include "trophy_file.h"

/* Lists available tropmeta_<lang>.json language codes inside TROPHY.UCP */
size_t catalog_list_languages(const char *ucp_path, char langs[][32], size_t max_langs);

/* Loads trophy names, descriptions, and hidden flags using preferred language (or NULL for default en-US) */
int catalog_load_names_lang(trophy_file_t *tf, const char *ucp_path, const char *lang,
                            char out_used_lang[32]);

/* Loads trophy names and descriptions from /user/trophy2/nobackup/conf/<set>/TROPHY.UCP */
int catalog_load_names(trophy_file_t *tf, const char *ucp_path);

/* Extracts a PNG/JPEG trophy icon (trophy_id >= 0) or game/group icon (trophy_id < 0) from TROPHY.UCP.
 * Returns 0 on success with malloc'd *out_data and *out_mime ("image/png" or "image/jpeg"). */
int catalog_extract_icon(const char *ucp_path, int trophy_id,
                         uint8_t **out_data, size_t *out_len,
                         const char **out_mime);

/* Parses titleName from a param.json buffer; returns malloc'd string or NULL */
char *param_json_title(const uint8_t *data, size_t len);

/* Parses NPWRxxxxx_xx from npbind.dat; returns 0 on success */
int npbind_extract_set(const uint8_t *data, size_t len, char out_set[16]);

#endif
