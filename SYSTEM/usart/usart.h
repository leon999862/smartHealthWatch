#ifndef __USART_H__
#define __USART_H__

#define USART_MSG_MAX 256

extern volatile uint8_t  g_usart1_rx_buf[USART_MSG_MAX];//串口1接收到的字符串
extern volatile uint32_t g_usart1_rx_cnt;//串口1接收到的字节的计数值
extern volatile uint32_t g_usart_rx_end;//串口接收完成标志位

extern void usart1_init(uint32_t baud);
extern void usart3_init(uint32_t baud);

extern void usart3_send_str(char *str);
extern void usart3_send_bytes(uint8_t *buf,uint32_t len);
extern void usart1_send_bytes(uint8_t *buf,uint32_t len);
extern void safe_printf(const char *format, ...);

#endif
