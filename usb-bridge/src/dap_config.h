/* Settings for free-dap's dap.c: SWD only, on the pins in hal_config.h. */
#ifndef DAP_CONFIG_H
#define DAP_CONFIG_H

#include "samd11.h"
#include "hal_config.h"

#define DAP_CONFIG_DEFAULT_PORT DAP_PORT_SWD
#define DAP_CONFIG_DEFAULT_CLOCK 1000000 /* Hz */
#define DAP_CONFIG_PACKET_SIZE 64
#define DAP_CONFIG_PACKET_COUNT 2

#define DAP_CONFIG_VENDOR_STR "Toe Pedal"
#define DAP_CONFIG_PRODUCT_STR "Toe Pedal CMSIS-DAP"
#define DAP_CONFIG_SER_NUM_STR usb_serial_number
#define DAP_CONFIG_CMSIS_DAP_VER_STR "2.0.0"

#define DAP_CONFIG_PERFORMANCE_ATTR __attribute__((section(".ramfunc")))
/* free-dap's measurements for the SAMD11 at 48 MHz. */
#define DAP_CONFIG_DELAY_CONSTANT 7700
#define DAP_CONFIG_FAST_CLOCK 2400000 /* Hz */

extern char usb_serial_number[16];

static inline void DAP_CONFIG_SWCLK_TCK_write(int value) { HAL_GPIO_SWCLK_TCK_write(value); }
static inline void DAP_CONFIG_SWDIO_TMS_write(int value) { HAL_GPIO_SWDIO_TMS_write(value); }
static inline void DAP_CONFIG_TDI_write(int value) { (void)value; }
static inline void DAP_CONFIG_TDO_write(int value) { (void)value; }
static inline void DAP_CONFIG_nTRST_write(int value) { (void)value; }
static inline void DAP_CONFIG_nRESET_write(int value) { HAL_GPIO_RESET_CTL_write(!value); }

static inline int DAP_CONFIG_SWCLK_TCK_read(void) { return HAL_GPIO_SWCLK_TCK_read(); }
static inline int DAP_CONFIG_SWDIO_TMS_read(void) { return HAL_GPIO_SWDIO_TMS_read(); }
static inline int DAP_CONFIG_TDO_read(void) { return 0; }
static inline int DAP_CONFIG_TDI_read(void) { return 0; }
static inline int DAP_CONFIG_nTRST_read(void) { return 0; }
static inline int DAP_CONFIG_nRESET_read(void) { return !HAL_GPIO_RESET_CTL_read(); }

static inline void DAP_CONFIG_SWCLK_TCK_set(void) { HAL_GPIO_SWCLK_TCK_set(); }
static inline void DAP_CONFIG_SWCLK_TCK_clr(void) { HAL_GPIO_SWCLK_TCK_clr(); }
static inline void DAP_CONFIG_SWDIO_TMS_in(void) { HAL_GPIO_SWDIO_TMS_in(); }
static inline void DAP_CONFIG_SWDIO_TMS_out(void) { HAL_GPIO_SWDIO_TMS_out(); }

static inline void DAP_CONFIG_DISCONNECT(void)
{
	HAL_GPIO_SWCLK_TCK_in();
	HAL_GPIO_SWDIO_TMS_in();
	HAL_GPIO_RESET_CTL_clr(); /* never leave the nRF54 in reset */
	HAL_GPIO_RESET_CTL_out();
}

static inline void DAP_CONFIG_SETUP(void) { DAP_CONFIG_DISCONNECT(); }

static inline void DAP_CONFIG_CONNECT_SWD(void)
{
	HAL_GPIO_SWDIO_TMS_out();
	HAL_GPIO_SWDIO_TMS_set();
	HAL_GPIO_SWCLK_TCK_out();
	HAL_GPIO_SWCLK_TCK_set();
	HAL_GPIO_RESET_CTL_clr();
	HAL_GPIO_RESET_CTL_out();
}

static inline void DAP_CONFIG_CONNECT_JTAG(void) {}

static inline void DAP_CONFIG_LED(int index, int state)
{
	(void)index;
	(void)state;
}

__attribute__((always_inline)) static inline void DAP_CONFIG_DELAY(uint32_t cycles)
{
	asm volatile("1: sub %[cycles], %[cycles], #1 \n"
		     "   bne 1b \n"
		     : [cycles] "+l"(cycles));
}

#endif
