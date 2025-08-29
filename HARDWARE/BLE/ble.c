/*
 *@file :ble.c
*/

#include "includes.h"

static USART_InitTypeDef USART_InitStructure;
static GPIO_InitTypeDef GPIO_InitStructure;
static NVIC_InitTypeDef NVIC_InitStructure;

// 蓝牙接收数组
volatile uint8_t BLE_Buf[USART_MSG_MAX] = {0};

// 蓝牙接收数组下标
volatile uint32_t BLE_Cnt = 0;

void usart3_init(uint32_t baud)
{

	// 使能GPIO端口硬件时钟
	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);

	// 使能USART3的硬件时钟
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

	// 配置GPIOB的10 11号引脚，复用功能模式
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10 | GPIO_Pin_11; // 10 11号引脚
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF;			 // 复用功能模式，该引脚的控制可以由外设定时器控制
	GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;			 // 推挽类型
	GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_NOPULL;		 // 不使能上下拉电阻
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;		 // 按需选择速度，速度越高，功耗越高，响应时间越短
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	// 将PB10 PB11引脚连接到串口3
	GPIO_PinAFConfig(GPIOB, GPIO_PinSource10, GPIO_AF_USART3);
	GPIO_PinAFConfig(GPIOB, GPIO_PinSource11, GPIO_AF_USART3);

	// 配置串口3相关参数：波特率、数据位、校验位、停止位....
	USART_InitStructure.USART_BaudRate = baud;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART3, &USART_InitStructure);

	// 配置串口3中断触发方式：接收到一个字节就触发中断
	USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);

	// 配置串口3中断优先级：抢占优先级、子优先级
	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	// 使能串口3工作
	USART_Cmd(USART3, ENABLE);
}

// 串口3发送AT指令，AT指令事实上就是一个以AT开头、以\r\n结束的字符串
void usart3_send_string(const char *str)
{
	const char *p = str;

	while (p && (*p != '\0'))
	{
		// 向串口的数据寄存器写入发送的一个字节
		// 一个字节其实是8个bit位，USART_SendData函数里面的本质就是
		// 把一个一个bit位通过移位寄存器移位到tx线上
		USART_SendData(USART3, *p);

		// 等待发送移位寄存器发送完所有的bit位，即等待8个比特位都发送出去
		while (USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET)
			;

		p++;
	}
}

// 蓝牙初始化，stm32通过串口3、调用usart3_send_string函数，向蓝牙模块发送AT指令
void BLE_Config(uint32_t baud)
{
	usart3_init(baud);
	delay_ms(500);

	// 测试AT指令
	usart3_send_string("AT\r\n");
	delay_ms(500);

	// 设置蓝牙模块的名字
	usart3_send_string("AT+NAMEyes-bt\r\n");
	delay_ms(500);

	//`AT+NOTI1` 是蓝牙模块的指令，用于启用串口通知功能（1=开启），
	// 模块会主动发送事件和状态信息（如连接状态、数据接收等）到串口。
	//`\r\n` 是回车换行，表示指令结束。
	usart3_send_string("AT+NOTI1\r\n");
	delay_ms(500);

	// 设置完名字，复位模块
	usart3_send_string("AT+RESET\r\n");
	delay_ms(500);

	// 查询蓝牙模块的名字，验证是否已经修改名字成功
	usart3_send_string("AT+NAME\r\n");
	delay_ms(500);
}

// 串口3中断服务函数
void USART3_IRQHandler(void)
{
	static uint8_t d = 0;

	// 检查是否接收到字节
	// 如果接收寄存器非空标志位 = 1，表示接收寄存器里面有8个bit的数据
	if (USART_GetITStatus(USART3, USART_IT_RXNE) == SET)
	{
		// 读取8bit位长度的接收寄存器里面的8个bit位数据，
		// 即读取接收到的一个字节，并存储在d变量里面
		d = USART_ReceiveData(USART3);
		
		// 判断为真：没有超过缓冲区数组的长度
		if (BLE_Cnt < sizeof(BLE_Buf))
			// 把变量d，即把一个字节存储到缓冲区数组，然后计数值加1，即索引加1
			BLE_Buf[BLE_Cnt++] = d;

		// 清空标志位，清空就是置0
		USART_ClearITPendingBit(USART3, USART_IT_RXNE);
	}
}
