#ifndef __BLE_H
#define __BLE_H

void usart3_init(uint32_t baud);
void usart3_send_string(const char *str);
void BLE_Config(uint32_t baud);

// 蓝牙接收数组
extern volatile uint8_t BLE_Buf[USART_MSG_MAX];

// 蓝牙接收数组下标
extern volatile uint32_t BLE_Cnt;

#endif
