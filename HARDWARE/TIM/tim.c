#include "includes.h"

static TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
static NVIC_InitTypeDef NVIC_InitStructure;
static TIM_OCInitTypeDef TIM_OCInitStructure;

void tim2_init(void)
{
	// 使能定时器2的硬件时钟，对定时器2供电
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

	// 配置定时器2相关的参数
	// 配置定时器2相关的参数
	// 定时器2时钟 = 84MHz / 8400 = 10kHz，即输入给定时器2的时钟周期是10khz
	// 那么，计数、统计10万次脉冲，就是1秒时间到达，计数10000 / 1000 = 10个脉冲，就是1ms时间到达
	// 所以，定时器2的中断会1ms触发一次
	TIM_TimeBaseStructure.TIM_Period = 10000 / 1000 - 1;		// 定时器2的定时时间
	TIM_TimeBaseStructure.TIM_Prescaler = 8400 - 1;				// 进行8400的分频
	TIM_TimeBaseStructure.TIM_ClockDivision = 0;				// 该时钟分频是不存在，不需要对它赋值
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up; // 向上计数
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseStructure);

	// 设置定时器2的中断触发方式
	TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);

	/* 使能定时器2的全局中断 */
	NVIC_InitStructure.NVIC_IRQChannel = TIM2_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0x00;
	//NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY; // 抢占优先级配置为configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY这个宏对应的值
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0x01;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	// 启动定时器2
	TIM_Cmd(TIM2, ENABLE);
}

// 定时器3中断用于检测串口接收是否完成（判断BLE数据接收是否结束）。
void tim3_init(void)
{
	// 打开TIM3硬件时钟
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	// 定时器时钟 = 84MHz / 8400 = 10kHz，即输入给定时器的时钟周期是10khz
	//  那么，计数、统计10万次脉冲，就是1秒时间到达，计数10000 / 1000 = 10个脉冲，就是1ms时间到达
	// 所以，定时器3的中断会1ms触发一次
	TIM_TimeBaseStructure.TIM_Period = 10000 / 1000 - 1;		// 计数值，用于定时时间的设置
	TIM_TimeBaseStructure.TIM_Prescaler = 8400 - 1;				// 预分频值的配置
	TIM_TimeBaseStructure.TIM_ClockDivision = 0;				// F407没有，不需要配置
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up; // 向上计数，就是0 -> TIM_Period，然后就会触发时间更新中断
	TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

	/* 定时器时间更新中断使能 */
	TIM_ITConfig(TIM3, TIM_IT_Update, ENABLE);

	// 配置NVIC，用于打开TIM3的中断请求通道
	NVIC_InitStructure.NVIC_IRQChannel = TIM3_IRQn;				 // TIM3的请求通道
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0x03; // 抢占优先级0xF
	//NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY; // 抢占优先级配置为configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY这个宏对应的值
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0x03;		 // 响应优先级0xF
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;				 // 打开其请求通道
	NVIC_Init(&NVIC_InitStructure);

	/* 使能TIM3工作 */
	TIM_Cmd(TIM3, ENABLE);
}

//定时器4用于输出PWM波形控制lcd屏幕的亮度，只是输出PWM波形的话，定时器4对应的中断服务函数TIM4_IRQHandler可以不写
void tim4_init(void)
{	
	//打开TIM4硬件时钟
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
	
	// 使能端口B的硬件时钟
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOB, ENABLE);

    // 配置GPIOB的6号引脚为复用功能模式
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6; // 指定6号引脚
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF;           // 设置为复用功能模式
    GPIO_InitStructure.GPIO_OType = GPIO_OType_PP;          // 设置为推挽输出类型（PP：Push Pull，OD：Open Drain）
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;        // 设置引脚工作速度，速度越高，功耗越高
    GPIO_InitStructure.GPIO_PuPd = GPIO_PuPd_NOPULL;        // 不使能内部的上下拉电阻
    // 初始化GPIOB端口
    GPIO_Init(GPIOB, &GPIO_InitStructure);           

    // 指定PB6引脚连接到定时器4
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource6, GPIO_AF_TIM4);
	
	TIM_TimeBaseStructure.TIM_Period = 100000/1000-1;//计数值，用于定时时间的设置
	TIM_TimeBaseStructure.TIM_Prescaler = 840-1;//预分频值的配置
	TIM_TimeBaseStructure.TIM_ClockDivision = 0;//F407没有，不需要配置
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;//向上计数，就是0 -> TIM_Period，然后就会触发时间更新中断
	TIM_TimeBaseInit(TIM4, &TIM_TimeBaseStructure);
	
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;//PWM1工作模式 即计数值小于比较值时是有效状态 大于比较值是失效状态
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;//允许输出脉冲
	TIM_OCInitStructure.TIM_Pulse = 50; //初始化CCR的值
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High; //有效状态低电平
	TIM_OC1Init(TIM4, &TIM_OCInitStructure);
	
	/* 使能TIM4工作 */
	TIM_Cmd(TIM4, ENABLE);	
}

// 定时器2用于LVGL的tick的increase，即心跳增长
void TIM2_IRQHandler(void)
{

	// 检测标志位
	if (TIM_GetITStatus(TIM2, TIM_IT_Update) == SET)
	{
		// 用户代码
		lv_tick_inc(1); // lvgl内部定时器

		// 清空标志位
		TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
	}
}

// 参考代码的版本
// 定时器3中断用于检测串口接收是否完成（判断BLE数据接收是否结束）。
//  这个中断函数会1ms触发一次
void TIM3_IRQHandler(void)
{
	static uint32_t irq_cnt = 0; // 静态变量，记录中断进入次数（用于超时判断）
	// 静态变量，记录上一次的串口接收数据长度（用于判断数据是否接收完成）
	static uint32_t usart_rx_cnt_last = 0;

	// 检测时间更新中断的标志bit位是否置位为数值1，（即是否触发中断）
	if (TIM_GetITStatus(TIM3, TIM_IT_Update) == SET)
	{
		irq_cnt++; // 中断计数+1（每进入一次本中断都自增1次）

		// 如果中断计数 >= 20（即20ms）并且BLE_Cnt > 0（表示有数据在接收）
		if (irq_cnt >= 20 && BLE_Cnt)
		{
			// 如果当前接收数据长度和上次一样，说明数据已经稳定（接收完成）
			if (BLE_Cnt == usart_rx_cnt_last)
			{
				g_usart_rx_end = 1; // 标记串口接收完成
			}
			else // 串口3仍在接收新数据，尚未达到稳定状态
			{
				usart_rx_cnt_last = BLE_Cnt; // 更新最后一次接收长度
			}

			irq_cnt = 0; // 重置中断计数
		}
		
		// 如果接收缓冲区已满（BLE_Cnt >= BLE_Buf大小）或接收完成（g_usart_rx_end）
		if ((BLE_Cnt >= sizeof(BLE_Buf)) || g_usart_rx_end)
		{
			BLE_Buf[BLE_Cnt - 1] = '\0'; // 添加字符串结束符（防止越界）
			// 打印接收数据,不要在中断任何printf相关的中断打印！！！！！！！
			//safe_printf("ble recv: %s len: %d\r\n", BLE_Buf,strlen((const char *)BLE_Buf));
			// 处理接收到的数据，即开发者编写的处理逻辑，
			usart_recv_data_process((uint8_t *)BLE_Buf);        
			BLE_Cnt = 0;                                        // 重置接收计数器
			g_usart_rx_end = 0;                                 // 清除接收完成标志
			memset((uint8_t *)BLE_Buf, 0, sizeof(BLE_Buf));     // 清空接收缓冲区
		}

		// 清空标志位
		TIM_ClearITPendingBit(TIM3, TIM_IT_Update);
	}
}
