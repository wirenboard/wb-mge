#pragma once

#include "esp_err.h"
#include "serial.h"
#include "setting_items.h"
#include "tcp_desc.h"
#include "bridge.h"
#include "packet_queue.h"

// How many clients a gateway port takes at once. Every client holds a socket and a receiver task, and
// more masters than this would only queue up behind one another on the RS-485 bus. The socket budget
// for it is checked in main.c.
#define MODBUS_TCP_MAX_CLIENTS 4

// How many clients the gateway ports and the cache server take together. Every client holds a task
// with a 4 KB stack, about 4.5 KB of RAM in all, and the device has about 77 KB free. With this many,
// a transparent bridge on the other port and 12 idle web connections, the device was measured to
// keep about 40 KB free for the web interface, a firmware update and saving the settings; at 14 the
// web interface stopped answering.
#define MODBUS_TCP_CLIENT_POOL_SIZE 10

// The client pool the gateway ports share with the cache server.
tcp_server_pool_t *modbus_tcp_client_pool(void);

// Initialize port in Modbus TCP mode
esp_err_t modbus_tcp_init_port(unsigned index, serial_config_t *config,
                                bridge_mode_t mode, int port, uint32_t ip,
                                serial_desc_t **serial_desc, tcp_desc_t **tcp_desc);

// Deinitialize previously initialized port
esp_err_t modbus_tcp_deinit_port(unsigned index);
