#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <stdint.h>

/* Creates, binds (0.0.0.0:port), and listens. Returns socket fd >= 0 or negative error. */
int http_server_bind(uint16_t port);

/* Serves requests on an already-bound listening socket until /api/shutdown or http_server_stop(). */
int http_server_serve(int srv_fd, const char *ip, uint16_t port);

/* Sends POST /api/shutdown to a running instance on 127.0.0.1:port. Returns 0 if sent. */
int http_server_request_shutdown(uint16_t port);

/* Signals http_server_serve() loop to exit cleanly. */
void http_server_stop(void);

#endif
