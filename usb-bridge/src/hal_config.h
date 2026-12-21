/* SAMD11 pins on the XIAO nRF54LM20A V1.0 (Seeed schematic sheet 04). SWD and UART go to the nRF54. */
#ifndef HAL_CONFIG_H
#define HAL_CONFIG_H

#include "samd11.h"
#include "hal_gpio.h"

HAL_GPIO_PIN(SWDIO_TMS, A, 2)
HAL_GPIO_PIN(SWCLK_TCK, A, 3)
/* Gate of a transistor that pulls the nRF54's nRESET low: high means reset. */
HAL_GPIO_PIN(RESET_CTL, A, 4)
HAL_GPIO_PIN(UART_RX, A, 5) /* SERCOM0 pad 1 */
HAL_GPIO_PIN(UART_TX, A, 8) /* SERCOM0 pad 2 */

#endif
