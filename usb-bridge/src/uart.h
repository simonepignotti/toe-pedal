/* The serial line to the nRF54: LINK_BAUD, 8N1, always on. */
#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stdint.h>

void uart_init(void);
/* Room for more bytes to send, 0-255. */
int uart_tx_room(void);
/* Only when there is room. */
void uart_write(uint8_t b);
bool uart_read(uint8_t *b);

#endif
