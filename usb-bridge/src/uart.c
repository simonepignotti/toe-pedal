/* Based on free-dap's platform/samd11/uart.c, Copyright (c) 2017-2022 Alex Taradov, BSD-3-Clause. */
#include "uart.h"

#include "hal_config.h"
#include "samd11.h"
#include "serial_link.h"

/* 256 entries, so the 8-bit positions wrap by themselves. One side writes each position. */
static volatile uint8_t rx_data[256], tx_data[256];
static volatile uint8_t rx_wr, rx_rd, tx_wr, tx_rd;

void uart_init(void)
{
	/* 16x oversampling with the fractional divider: F_CPU / (16 * (baud + fp / 8)) */
	const int baud = F_CPU / (16 * LINK_BAUD);
	const int fp = (F_CPU / LINK_BAUD - 16 * baud) / 2;

	HAL_GPIO_UART_TX_out();
	HAL_GPIO_UART_TX_set(); /* idle level */
	HAL_GPIO_UART_TX_pmuxen(PORT_PMUX_PMUXE_D_Val);
	HAL_GPIO_UART_RX_in();
	HAL_GPIO_UART_RX_pullup();
	HAL_GPIO_UART_RX_pmuxen(PORT_PMUX_PMUXE_D_Val);

	PM->APBCMASK.reg |= PM_APBCMASK_SERCOM0;
	GCLK->CLKCTRL.reg = GCLK_CLKCTRL_ID(SERCOM0_GCLK_ID_CORE) | GCLK_CLKCTRL_CLKEN | GCLK_CLKCTRL_GEN(0);

	SERCOM0->USART.CTRLA.reg = SERCOM_USART_CTRLA_SWRST;
	while (SERCOM0->USART.CTRLA.bit.SWRST) {
	}

	SERCOM0->USART.CTRLA.reg = SERCOM_USART_CTRLA_DORD | SERCOM_USART_CTRLA_MODE_USART_INT_CLK |
				   SERCOM_USART_CTRLA_SAMPR(1) | SERCOM_USART_CTRLA_RXPO(1) |
				   SERCOM_USART_CTRLA_TXPO(1);
	SERCOM0->USART.CTRLB.reg = SERCOM_USART_CTRLB_RXEN | SERCOM_USART_CTRLB_TXEN;
	SERCOM0->USART.BAUD.reg = SERCOM_USART_BAUD_FRACFP_BAUD(baud) | SERCOM_USART_BAUD_FRACFP_FP(fp);
	SERCOM0->USART.CTRLA.reg |= SERCOM_USART_CTRLA_ENABLE;
	SERCOM0->USART.INTENSET.reg = SERCOM_USART_INTENSET_RXC;
	NVIC_EnableIRQ(SERCOM0_IRQn);
}

int uart_tx_room(void)
{
	return 255 - (uint8_t)(tx_wr - tx_rd);
}

void uart_write(uint8_t b)
{
	tx_data[tx_wr] = b;
	tx_wr++;
	SERCOM0->USART.INTENSET.reg = SERCOM_USART_INTENSET_DRE;
}

bool uart_read(uint8_t *b)
{
	if (rx_rd == rx_wr) {
		return false;
	}
	*b = rx_data[rx_rd];
	rx_rd++;
	return true;
}

void irq_handler_sercom0(void)
{
	int flags = SERCOM0->USART.INTFLAG.reg & SERCOM0->USART.INTENSET.reg;

	if (flags & SERCOM_USART_INTFLAG_RXC) {
		int status = SERCOM0->USART.STATUS.reg;
		uint8_t b = SERCOM0->USART.DATA.reg;

		SERCOM0->USART.STATUS.reg = status; /* clears the errors */
		if (!(status & SERCOM_USART_STATUS_FERR) && (uint8_t)(rx_wr + 1) != rx_rd) {
			rx_data[rx_wr] = b;
			rx_wr++;
		}
	}
	if (flags & SERCOM_USART_INTFLAG_DRE) {
		if (tx_rd == tx_wr) {
			SERCOM0->USART.INTENCLR.reg = SERCOM_USART_INTENCLR_DRE;
		} else {
			SERCOM0->USART.DATA.reg = tx_data[tx_rd];
			tx_rd++;
		}
	}
}
