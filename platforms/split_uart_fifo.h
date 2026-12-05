/* Shared polling transport. The platform supplies the UART FIFO operations. */
void split_transport_send_packet(const split_packet_t *packet) {
    const uint8_t *bytes = (const uint8_t *)packet;
    for (size_t i = 0; i < sizeof(*packet); ++i) {
        while (!SPLIT_UART_TX_READY()) {
            vTaskDelay(1);
        }
        SPLIT_UART_WRITE(bytes[i]);
    }
    // Hold the local sender until the master has had its reply slot.
    if (!is_master())
        vTaskDelay(pdMS_TO_TICKS(12));
}

void split_transport_reply_packet(const split_packet_t *packet) {
    split_transport_send_packet(packet);
}

void split_task(void *pvParameters) {
    (void)pvParameters;
    for (;;) {
        if (SPLIT_UART_RX_READY()) {
            split_process_received_byte(SPLIT_UART_READ());
        } else {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }
}
