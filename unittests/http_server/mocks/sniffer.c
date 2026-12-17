#include "bridge/sniffer.h"
#include "esp_http_server.h"

esp_err_t sniffer_init(void) { return ESP_OK; }
esp_err_t sniffer_register_handlers(httpd_handle_t server) { (void)server; return ESP_OK; }
void sniffer_attach(unsigned port_index, serial_desc_t *serial_desc) { (void)port_index; (void)serial_desc; }
void sniffer_enable(unsigned port_index, sniff_reason_t reason) { (void)port_index; (void)reason; }
void sniffer_disable(unsigned port_index, sniff_reason_t reason) { (void)port_index; (void)reason; }

// How often the sniffer was told to forget the server, and how many httpd_stop() calls had been made
// by the last time.
int mock_sniffer_forget_server_called = 0;
int mock_sniffer_forget_server_stops_before = -1;

void sniffer_forget_server(void)
{
    mock_sniffer_forget_server_called++;
    mock_sniffer_forget_server_stops_before = mock_httpd_stop_call_count;
}
