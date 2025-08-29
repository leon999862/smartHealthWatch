/*作    者:粤嵌.温工*/
#ifndef __INCLUDES_H__
#define __INCLUDES_H__

/* 标准C库函数头文件 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#include "stm32f4xx.h"
#include "stm32f4xx_it.h"

#include "sys.h"
#include "usart.h"
#include "delay.h"

/* 外部模块的头文件 */
#include "led.h"
#include "beep.h"
#include "key.h"
#include "tim.h"
#include "tft.h"
#include "bmp.h"
#include "touch.h"
#include "ble.h"
#include "dht11.h"
#include "rtc.h"

// max30102的相关头文件
#include "max30102.h"
#include "algorithm.h"
#include "i2c.h"

// mpu6050相关的头文件
#include "mpu6050.h"
#include "inv_mpu.h"
#include "mpu_i2c.h"
#include "inv_mpu_dmp_motion_driver.h"
#include "dmpKey.h"
#include "dmpmap.h"

/* LVGL相关头文件 */
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lv_demo_widgets.h"

/* squareline studio相关头文件 */
#include "ui.h"
#include "ui_helpers.h"
#include "ui_events.h"

// #include "lv_demo_benchmark.h"

/* freeRTOS相关头文件 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "event_groups.h"

//一个用于调试打印的宏函数
#define DEBUG_PRINT printf("file : [ %s ]   func : [ %s ]   line : [ %d ].\r\n", __FILE__, __FUNCTION__, __LINE__)
//DEBUG_PRINT;

extern GPIO_InitTypeDef GPIO_InitStructure;
extern NVIC_InitTypeDef NVIC_InitStructure;
extern SPI_InitTypeDef SPI_InitStructure;

extern SemaphoreHandle_t g_mutex_printf;
extern QueueHandle_t g_queue_usart;

extern void usart_recv_data_process(uint8_t *buf);

extern lv_disp_drv_t *g_disp_drvp;

#endif
