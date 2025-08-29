#include "stm32f4xx.h"
#include "sys.h"
#include "usart.h"
#include "includes.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static USART_InitTypeDef USART_InitStructure;
static GPIO_InitTypeDef GPIO_InitStructure;
static NVIC_InitTypeDef NVIC_InitStructure;

volatile uint8_t  g_usart1_rx_buf[USART_MSG_MAX];//串口1接收到的字符串
volatile uint32_t g_usart1_rx_cnt=0;//串口1接收到的字节的计数值
volatile uint32_t g_usart_rx_end=0;//串口接收完成标志位

#pragma import(__use_no_semihosting_swi)

struct __FILE
{
	int handle; /* Add whatever you need here */
};
FILE __stdout;
FILE __stdin;

int fputc(int ch, FILE *f)
{
	USART_SendData(USART1, ch);

	// 等待数据发送成功
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
		;
	USART_ClearFlag(USART1, USART_FLAG_TXE);

	return ch;
}

void _sys_exit(int return_code)
{
}

void usart1_init(uint32_t baud)
{
	// 使能端口A硬件时钟
	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);

	// 使能串口1硬件时钟
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);

	// 配置PA9、PA10为复用功能引脚
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9 | GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF;
	GPIO_InitStructure.GPIO_Speed = GPIO_High_Speed;
	GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;
	GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_NOPULL;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	// 将PA9、PA10连接到USART1的硬件
	GPIO_PinAFConfig(GPIOA, GPIO_PinSource9, GPIO_AF_USART1);
	GPIO_PinAFConfig(GPIOA, GPIO_PinSource10, GPIO_AF_USART1);

	// 配置USART1的相关参数：波特率、数据位、校验位
	USART_InitStructure.USART_BaudRate = baud;										// 波特率
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;						// 8位数据位
	USART_InitStructure.USART_StopBits = USART_StopBits_1;							// 1位停止位
	USART_InitStructure.USART_Parity = USART_Parity_No;								// 无奇偶校验
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None; // 无硬件流控制
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;					// 允许串口发送和接收数据
	USART_Init(USART1, &USART_InitStructure);
	
	//清楚串口1的发送完成标志位
	USART_ClearFlag(USART1, USART_FLAG_TC);

	// 使能串口接收到数据触发中断
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
//	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
//	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 6;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 3;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	// 使能串口1工作
	USART_Cmd(USART1, ENABLE);
}

//通过串口1发送一个字节的实现函数
void usart1_send_bytes(uint8_t *buf, uint32_t len)
{
	uint8_t *p = buf;

	while (len--)
	{
		USART_SendData(USART1, *p);

		p++;

		// 等待数据发送成功
		while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
			;
		USART_ClearFlag(USART1, USART_FLAG_TXE);
	}
}

// 参考代码的版本
static uint8_t g_usart1_buf[32]={0};

//串口1的接收中断服务程序，该函数用于串口接收一个函数
void USART1_IRQHandler(void)                	
{
	uint8_t d=0;
	
	//检测是否接收到数据
	if (USART_GetITStatus(USART1, USART_IT_RXNE) == SET)
	{
		d=USART_ReceiveData(USART1);
		
		g_usart1_rx_buf[g_usart1_rx_cnt++]=d;
		
		//不要在调用任何printf相关的中断打印函数！！！！！！！
	
		if(d=='#' ||g_usart1_rx_cnt >= sizeof g_usart1_rx_buf)
		{
			// g_usart1_rx_end=1;

			xQueueSendFromISR(g_queue_usart,(uint8_t *)g_usart1_rx_buf,NULL);
			
			g_usart1_rx_cnt=0;
			
			memset((uint8_t *)g_usart1_rx_buf,0,sizeof g_usart1_rx_buf);
		}			
	
		//清空标志位，可以响应新的中断请求
		USART_ClearITPendingBit(USART1, USART_IT_RXNE);
	}
}
