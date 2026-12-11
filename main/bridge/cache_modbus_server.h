#pragma once

#include "esp_err.h"

// Default TCP port for the cache Modbus server.
#define CACHE_MODBUS_SERVER_PORT 504

// How many clients the cache server takes at once. Every client holds a socket and a receiver task;
// the server answers from memory without waiting for the bus, so it serves more masters at once than
// a gateway port. The socket budget for it is checked in main.c.
#define CACHE_MODBUS_SERVER_MAX_CLIENTS 8

/**
 * @brief Initialize and start the cache Modbus TCP server.
 *
 * Starts a TCP server on the given port that answers FC01/FC02/FC03/FC04
 * read requests directly from the in-memory register cache without touching
 * the RS-485 bus.  Multiple simultaneous clients are supported via the
 * tcp_server acceptor/receiver task model.
 *
 * @param port TCP port to listen on (typically CACHE_MODBUS_SERVER_PORT).
 * @return ESP_OK on success.
 */
esp_err_t cache_modbus_server_init(int port);

/**
 * @brief Deinitialize the cache Modbus TCP server.
 *
 * Stops the TCP listener and frees all associated resources.
 *
 * @return ESP_OK on success.
 */
esp_err_t cache_modbus_server_deinit(void);

/**
 * @brief Return the TCP port the cache Modbus server is currently listening on.
 *        Returns 0 if the server has not been initialized.
 */
int cache_modbus_server_get_port(void);
