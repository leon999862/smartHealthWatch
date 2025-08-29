/****************************************************************
*名    称:LVGL8.3测试程序（1.69英寸屏）
*作    者:粤嵌.yes
*创建日期:2024/5/14
*知 识 点:
	1.硬件SPI+DMA方式驱动tft屏显示
	2.支持触摸控制

*说  明:
	1.显示驱动芯片为ST7796S
	2.触摸驱动芯片为CST816T
	3.tft.c使能了DMA，该代码优化等级只能为-O0，使用其他等级优化会运行异常。

*注  意:
	1.lv_conf.h
	（1）使用DMA时注意16位色高低字节交换，设置宏 LV_COLOR_16_SWAP 1
	（2）颜色深度为16色，设置宏 LV_COLOR_DEPTH 16
	（3）LVGL内存大小48Kbytes，设置宏LV_MEM_SIZE (48 * 1024U)
	（4）帧率，设置 LV_DISP_DEF_REFR_PERIOD
	（5）触摸灵敏度，设置 LV_INDEV_DEF_READ_PERIOD
	（6）实时显示帧率，设置 LV_USE_PERF_MONITOR 1
	（7）默认字体，设置 LV_FONT_DEFAULT &lv_font_montserrat_14
		 字体小点，代码体积随之减小
	（8）由于触摸 IC 就会每隔 10ms 左右拉一次中断，主控根据中断读取实时坐标
		 LV_INDEV_DEF_READ_PERIOD 值需设置为10，即10ms轮询一次触摸IC事件，避免丢失坐标值
*****************************************************************/

#include "includes.h"

GPIO_InitTypeDef GPIO_InitStructure;
NVIC_InitTypeDef NVIC_InitStructure;
SPI_InitTypeDef SPI_InitStructure;

QueueHandle_t g_queue_usart;	  // 串口接收的消息队列
EventGroupHandle_t g_event_group; // 事件任务标志组
SemaphoreHandle_t g_mutex_printf; // 打印互斥信号量
SemaphoreHandle_t g_mutex_LVGL;	  // LVGL互斥信号量

uint32_t LCD_touch_cnt = 0; // 触摸屏计数

/* 血氧模块的全局变量 */
static uint32_t aun_ir_buffer[500];	 // 存储红外LED传感器的数据。
static int32_t n_ir_buffer_length;	 // 记录红外LED传感器数据的长度或数量。
static uint32_t aun_red_buffer[500]; // 存储红色LED传感器的数据。
static int32_t n_sp02;				 // 存储计算出的SPO2值。
static int8_t ch_spo2_valid;		 // 指示SPO2值计算是否有效。
static int32_t n_heart_rate;		 // 存储计算出的心率值。
static int8_t ch_hr_valid;			 // 指示心率值计算是否有效。

// 屏幕亮度宏
#define MAX_BRIGHTNESS 255

/* 任务句柄 */
static TaskHandle_t app_task_init_handle = NULL;
static TaskHandle_t app_task_dht11_handle = NULL;
static TaskHandle_t app_task_printf_test_handle = NULL;
static TaskHandle_t app_task_rtc_handle = NULL;
static TaskHandle_t app_task_max30102_handle = NULL;
static TaskHandle_t app_task_usart_handle = NULL;
static TaskHandle_t app_task_adc_handle = NULL;
static TaskHandle_t app_task_mpu6050_handle = NULL;
static TaskHandle_t app_task_lvgl_handle = NULL;

/* 任务函数 */
static void app_task_init(void *pvParameters);
static void app_task_dht11(void *pvParameters);
static void app_task_printf_test(void *pvParameters);
static void app_task_rtc(void *pvParameters);
static void app_task_max30102(void *pvParameters);
static void app_task_usart(void *pvParameters);
static void app_task_adc(void *pvParameters);
static void app_task_mpu6050(void *pvParameters);
static void app_task_lvgl(void *pvParameters);

void tim3_init(void);

// 封装printf，带互斥锁保护
void safe_printf(const char *format, ...)
{
	// 获取互斥锁
	xSemaphoreTake(g_mutex_printf, portMAX_DELAY);

	// 使用可变参数实现printf功能
	va_list args;
	va_start(args, format);
	vprintf(format, args);
	va_end(args);

	// 释放互斥锁
	xSemaphoreGive(g_mutex_printf);
}

// 主函数
int main(void)
{
	/* 设置系统中断优先级分组4，默认FreeRTOS的配置 */
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

	/* 系统定时器中断频率为configTICK_RATE_HZ */
	SysTick_Config(SystemCoreClock / configTICK_RATE_HZ);

	// 串口1初始化波特率为115200bps
	usart1_init(115200);

	/* 创建初始化函数任务 */
	xTaskCreate((TaskFunction_t)app_task_init,			/* 任务入口函数 */
				(const char *)"app_task_init",			/* 任务名字 */
				(uint16_t)512,							/* 任务栈大小 */
				(void *)NULL,							/* 任务入口函数参数 */
				(UBaseType_t)1,							/* 任务的优先级，空闲任务的优先级为0，那么这里要填写1 */
				(TaskHandle_t *)&app_task_init_handle); /* 任务控制块指针 */

	/* 创建事件标志组 */
	g_event_group = xEventGroupCreate();

	// 创建打印互斥锁
	g_mutex_printf = xSemaphoreCreateMutex();

	// 创建LVGL互斥锁
	g_mutex_LVGL = xSemaphoreCreateMutex();

	// 程序开始提示打印
	// safe_printf("main start（safe_printf）...\r\n"); // 调度器还没启动，不能使用互斥锁保护的相关函数，即不能使用safe_printf
	// printf_reserve("main start(printf_reserve)...\r\n");

	/* 开启任务调度 */
	vTaskStartScheduler();

	// 如果执行到这里，说明调度器启动失败
	safe_printf("Scheduler failed to start!\r\n");

	while (1)
		;
}

// 初始化各种硬件的任务，这个任务只执行一次
static void app_task_init(void *pvParameters)
{
	safe_printf("\r\n\r\n[app_task_init][info]: create success\r\n");

	// 创建互斥锁之后，才能使用safe_printf函数
	// g_mutex_printf = xSemaphoreCreateMutex();

	// 创建消息队列，队列长度为7，元素大小为32字节
	g_queue_usart = xQueueCreate(7, 32);

	//------------------------------------硬件模块的初始化------------------------------------
	/* led初始化 */
	led_init();

	/* 温湿度模块的初始化 */
	dht11_init();

	/* rtc初始化 */
	rtc_init();

	/* adc模块初始化 */
	adc1_init();

	// 初始化max30102
	max30102_init();

	// 定时器初始化

	tim2_init(); // 定时器2用于LVGL的tick的increase，LVGL的心跳增长
	tim3_init(); // 定时器3中断用于检测串口接收是否完成（判断BLE数据接收是否结束）。
	tim4_init(); // 定时器4用于输出PWM波形达到调整屏幕亮度的作用

	// 陀螺仪初始化
	MPU_Init();

	/* mpu6050dmp初始化*/
	while (mpu_dmp_init())
	{
		printf("mpu6050 dmp init... \r\n");
		vTaskDelay(500);
	}
	
	/* 设置步数初值为0*/
	while (dmp_set_pedometer_step_count(0))
	{
		printf("%d",dmp_set_pedometer_step_count);
		printf("mpu6050 step init... \r\n");
		vTaskDelay(500);
	}

	//------------------------------------UI界面相关的一些初始化函数------------------------------------
	// 初始化lvgl
	lv_init();

	// 初始化lvgl底层屏幕驱动
	lv_port_disp_init();

	// lvgl输入接口初始化
	lv_port_indev_init();

	// 运行这个lvgl的demo测试一下程序
	// lv_demo_widgets();

	// 满屏填充蓝色测试屏幕是否显示
	// lcd_fill(0,0,240,280,0xFF);//结果能显示

	// sqareline软件绘制的UI显示的初始化
	xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
	ui_init();
	xSemaphoreGive(g_mutex_LVGL);

	// 刚刚开机的情况下，没有蓝牙连接时候蓝牙图标是隐藏的
	lv_obj_add_flag(ui_ImageBLE, LV_OBJ_FLAG_HIDDEN);

	//----------------------------------------创建多个被freeRTOS管理的任务---------------------------------------------------------
#if 1																							  // 为什么优先级3和4就能跑？
	xTaskCreate(app_task_dht11, "app_task_dht11", 512, NULL, 3, &app_task_dht11_handle);		  // 温湿度模块
																								  //  xTaskCreate(app_task_printf_test, "app_task_printf_test", 512, NULL, 4, &app_task_printf_test_handle); // 串口打印测试
	xTaskCreate(app_task_rtc, "app_task_rtc", 512, NULL, 1, &app_task_rtc_handle);				  // 时间模块
	xTaskCreate(app_task_lvgl, "app_task_lvgl", 512, NULL, 2, &app_task_lvgl_handle);			  // lvgl心跳任务
	xTaskCreate(app_task_max30102, "app_task_max30102", 512, NULL, 1, &app_task_max30102_handle); // 心率模块
	xTaskCreate(app_task_adc, "app_task_adc", 512, NULL, 1, &app_task_adc_handle);				  // adc模块模拟电量的函数
	xTaskCreate(app_task_usart, "app_task_usart", 512, NULL, 7, &app_task_usart_handle);		  // 串口3(蓝牙)接收任务
	xTaskCreate(app_task_mpu6050, "app_task_mpu6050", 1024, NULL, 6, &app_task_mpu6050_handle);	  // 陀螺仪计步任务，堆栈给1024，因为mpu6050会让dma搬运大量数据
#else																							  // 为什么优先级6和7就不能跑？
	xTaskCreate(app_task_dht11, "app_task_dht11", 512, NULL, 7, &app_task_dht11_handle);				   // 温湿度模块
	xTaskCreate(app_task_printf_test, "app_task_printf_test", 512, NULL, 6, &app_task_printf_test_handle); // 串口打印测试
#endif

	// 当初始化所有完毕，当前任务要删除、自毁，释放占用的内存空间
	vTaskDelete(NULL);
}

// 初始化各种硬件的任务，这个任务只执行一次
static void app_task_printf_test(void *pvParameters)
{
	while (1) // 必须添加循环！
	{
		safe_printf("safe_printf_test...\r\n"); // 补全换行符
		vTaskDelay(pdMS_TO_TICKS(3000));		// 使用 FreeRTOS 延时
	}
}

// 获取温湿度的实现函数
static void app_task_dht11(void *pvParameters)
{
	safe_printf("[app_task_dht11][info]: create success\r\n");

	uint8_t dht11_data[5] = {0}; // 存储温湿度数据的数组
	uint8_t Temp[16] = {0};
	uint8_t Humi[16] = {0};
	int32_t rt; // 获取温湿度函数的返回值存在rt这个变量
	int32_t Temp_value = 0;
	int32_t Humi_value = 0;

	while (1)
	{
		memset(Temp, 0, sizeof Temp);	  // 清空存储温度值的缓冲区
		memset(Humi, 0, sizeof Humi);	  // 清空存储湿度值的缓冲区
		rt = dht11_read_data(dht11_data); // 读取温湿度数据

		if (rt == 0)
		{
			sprintf((char *)Temp, "%02d.%d", dht11_data[2], dht11_data[3]);
			sprintf((char *)Humi, "%02d.%d%%", dht11_data[0], dht11_data[1]);
			safe_printf("[app_task_dht11][info]: H:%s T:%s\r\n", Temp, Humi);

			// 获取LCD互斥锁
			xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);

			// 更新lvgl界面元素
			// 设置文本
			lv_label_set_text(ui_LabelTempVal, (const char *)Temp);
			lv_label_set_text(ui_LabelHumiVal, (const char *)Humi);

			Temp_value = (int32_t)atof((const char *)Temp);
			Humi_value = (int32_t)(atof((const char *)Humi));

			// 设置进度长度
			lv_bar_set_value(ui_BarTemp, Temp_value, LV_ANIM_ON);
			lv_bar_set_value(ui_BarHumi, Humi_value, LV_ANIM_ON);

			// 释放LCD互斥锁
			xSemaphoreGive(g_mutex_LVGL);
		}
		else
		{
			safe_printf("[app_task_dht11][info]: dht11_read_data error %d\r\n", rt);
		}

		delay_ms(6000);
	}
}

// 获取时间日期的实现函数
static void app_task_rtc(void *pvParameters)
{
	RTC_TimeTypeDef RTC_TimeStructure;
	RTC_DateTypeDef RTC_DateStructure;

	uint8_t TimBuf[16] = {0};
	uint8_t DateBuf[16] = {0};

	safe_printf("[app_task_rtc][info]: create success\r\n");
	while (1)
	{
		memset(TimBuf, 0, sizeof TimBuf);
		memset(DateBuf, 0, sizeof DateBuf);
		RTC_GetTime(RTC_Format_BIN, &RTC_TimeStructure);
		RTC_GetDate(RTC_Format_BIN, &RTC_DateStructure);

		/* 格式化字符串 */
		sprintf((char *)TimBuf, "%02d:%02d", RTC_TimeStructure.RTC_Hours,
				RTC_TimeStructure.RTC_Minutes);

		sprintf((char *)DateBuf, "20%02d-%02d-%02d", RTC_DateStructure.RTC_Year,
				RTC_DateStructure.RTC_Month,
				RTC_DateStructure.RTC_Date);

		safe_printf("[app_task_rtc][info]: %s\r\n", TimBuf);

		// 获取LCD互斥锁
		xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);

		lv_label_set_text(ui_LabelTime, (const char *)TimBuf);
		lv_label_set_text(ui_LabelDate, (const char *)DateBuf);

		// 设置星期标签
		switch (RTC_DateStructure.RTC_WeekDay)
		{
		case 1:
			// lv_label_set_text(ui_Labelweek, "星期一");
			lv_label_set_text(ui_LabelWeek, "Monday");
			break;
		case 2:
			// lv_label_set_text(ui_Labelweek, "星期二");
			lv_label_set_text(ui_LabelWeek, "Tuesday");
			break;
		case 3:
			// lv_label_set_text(ui_Labelweek, "星期三");
			lv_label_set_text(ui_LabelWeek, "Wednesday");
			break;
		case 4:
			// lv_label_set_text(ui_Labelweek, "星期四");
			lv_label_set_text(ui_LabelWeek, "Thursday");
			break;
		case 5:
			// lv_label_set_text(ui_Labelweek, "星期五");
			lv_label_set_text(ui_LabelWeek, "Friday");
			break;
		case 6:
			// lv_label_set_text(ui_Labelweek, "星期六");
			lv_label_set_text(ui_LabelWeek, "Saturday");
			break;
		case 7:
			// lv_label_set_text(ui_Labelweek, "星期天");
			lv_label_set_text(ui_LabelWeek, "Sunday");
			break;
		default:
			break;
		}

		// 释放LCD互斥锁
		xSemaphoreGive(g_mutex_LVGL);

		/* 亮度每秒递增10% */
		//		lcd_set_brightness(g_brightness);
		//		if(g_brightness >= 100)
		//		{
		//			g_brightness = 1;
		//		}
		//
		//		g_brightness += 10;

		delay_ms(1000); // 每秒更新一次时间、日期、星期
	}
}

// 获取、计算血氧值的实现函数
// 血氧模块每一秒会测100次，一次得到6个数据，要用一次iic时序一次性读出这6个数据并放在temp这个数组里面
static void app_task_max30102(void *pvParameters)
{
	/* 血氧模块的全局变量 */
	//前缀解释：aun：array-数组、u：unsigned-无符号、n：int整数
	//ch：check-检查
	//uint32_t aun_ir_buffer[500];	 // 数组存储红外LED传感器的数据。存500个
	//int32_t n_ir_buffer_length;	 // 记录红外LED传感器数据的长度或数量。
	//uint32_t aun_red_buffer[500];  // 数组存储红色LED传感器的数据。
	//int32_t n_sp02;				 // 存储算法函数计算出的SPO2值（血氧值）。
	//int8_t ch_spo2_valid;			 // 指示SPO2值计算是否有效。
	//int32_t n_heart_rate;			 // 存储算法函数计算出的心率值。
	//int8_t ch_hr_valid;			 // 指示心率值计算是否有效。

	
	// EventBits_t event_bits;
	safe_printf("[app_task_max30102][info]: create success\r\n");
	// 用于计算反映心跳的板载LED亮度的变量
	uint32_t un_min, un_max, un_prev_data;//最大值和最小值后面是用于比较的，变量un_prev_data是用于存储上一个数据
	int32_t i;//用于循环的临时变量
	int32_t n_brightness;//亮度值

	float f_temp; // 这个f_temp变量是用来计算n_brightness这个变量的中间临时变量

	uint8_t temp[6];//这个数组作为参数传递给max30102_FIFO_ReadBytes函数

	un_min = 0x3FFFF;//最小值却设置了一个很大的值
	un_max = 0;//最大值却设置为0

	n_ir_buffer_length = 500; // 缓冲区长度为100，可存储以100sps运行的5秒样本

	/* 以下变量存储算法计算后得到的心率、血氧值 */
	uint32_t Heart_rate, SpO2;
	
	uint8_t buf[6] = {0}; // 这个buf存储的是要在LVGL控件里面显示的值

	// for循环读取前500个样本，并确定信号范围,n_ir_buffer_length = 500
	for (i = 0; i < n_ir_buffer_length; i++)
	{
		while (MAX30102_INT == 1)//判断值等于1表示一直卡在这个循环里面
			; // 等待中断引脚断言
		
		//max30102_FIFO_ReadBytes这个函数其实就是iic通信的stm32主机从血氧模块
		//连续读取n个字节的数据并存储到temp这个数组里面
		//回忆：stm32发送开始信号-》发送设备地址device address（bit0 = 0表示写模式）-》发送字节地址word address（表示从word address这个起始地址开始读取字节）
		//stm32再次发送开始信号-》发送设备地址device address（bit0 = 1表示度模式）-》主机开始接收、读取血氧模块发来的字节数
		//因为temp数组的大小是6,所以本次iic时序读取了6个字节的数据
		max30102_FIFO_ReadBytes(REG_FIFO_DATA, temp);//这个函数在本for循环调用了500次
		//以下2行作用是将值合并并得到实际数字，然后存储在红外数组或者红灯数组对应的索引位置
		aun_red_buffer[i] = (long)((long)((long)temp[0] & 0x03) << 16) | (long)temp[1] << 8 | (long)temp[2]; // Combine values to get the actual number
		aun_ir_buffer[i] = (long)((long)((long)temp[3] & 0x03) << 16) | (long)temp[4] << 8 | (long)temp[5];	 // Combine values to get the actual number

		if (un_min > aun_red_buffer[i])
			//判断为真即un_min小于aun_red_buffer[i]，则更新最小值为数组索引对应的值
			un_min = aun_red_buffer[i]; // 更新信号最小值
		if (un_max < aun_red_buffer[i])
			//同理，也是更新最大值
			un_max = aun_red_buffer[i]; // 更新信号最大值
	}
	
	//i是本函数内的变量，上一个for循环结束后，i = 499
	//下面这一行的实际是：un_prev_data = aun_red_buffer[499];
	//即变量un_prev_data存储的是数组索引499位置的值
	un_prev_data = aun_red_buffer[i];
	
	// 在前500个样本（样本的前5秒）后计算心率和SpO2
	// 得到500个（索引0~499）存储在红外数据数组和红灯数据数组的变量后计算心率和SpO2
	// 这个maxim_heart_rate_and_oxygen_saturation函数是血氧厂商提供的算法函数
	// 不需要管内部实现，只需要知道传几个参数、每个参数代表什么就好了
	maxim_heart_rate_and_oxygen_saturation(aun_ir_buffer, n_ir_buffer_length, aun_red_buffer, &n_sp02, &ch_spo2_valid, &n_heart_rate, &ch_hr_valid);

	for (;;)
	{
		i = 0;
		un_min = 0x3FFFF;
		un_max = 0;
		n_ir_buffer_length = 500;

		//本for循环的作用是舍弃红外数据数组和红灯数据数组的前100个数据,即[0]~[99]
		//然后将原来的[100]~[499]这400个数据前移100个位置，即覆盖前100个数据，腾出后100索引的空间
		for (i = 100; i < 500; i++)
		{
			aun_red_buffer[i - 100] = aun_red_buffer[i];
			aun_ir_buffer[i - 100] = aun_ir_buffer[i];

			/*
				更新信号最小值和最大值，这段代码与上面的同理
			*/
			if (un_min > aun_red_buffer[i])
				un_min = aun_red_buffer[i];

			if (un_max < aun_red_buffer[i])
				un_max = aun_red_buffer[i];
		}

		/*
		   在调用maxim_heart_rate_and_oxygen_saturation函数
		   计算心率之前采集100组样本，这100个数据放到上面代码逻辑中腾出的数组
		   的后面100个索引的空间
		*/
		for (i = 400; i < 500; i++) //i的范围是400~499，即一百个数据
		{
			//第一次进入for循环的时候，un_prev_data = aun_red_buffer[400 - 1];
			un_prev_data = aun_red_buffer[i - 1];

			while (MAX30102_INT == 1)
				;

			max30102_FIFO_ReadBytes(REG_FIFO_DATA, temp);

			/* 组合值以获得实际数字 */
			//第一次进入for循环的时候，aun_red_buffer[i]其实就是aun_red_buffer[400]
			aun_red_buffer[i] = ((temp[0] & 0x03) << 16) | (temp[1] << 8) | temp[2];
			aun_ir_buffer[i] = ((temp[3] & 0x03) << 16) | (temp[4] << 8) | temp[5];

			//第一次进入for循环的时候因为 un_prev_data = aun_red_buffer[400 - 1];
			//那么这个if判断为真的情况就是aun_red_buffer[400] 大于 aun_red_buffer[399]
			//即当前值 大于 上一个值（信号上升）
			if (aun_red_buffer[i] > un_prev_data) // 后一个索引对应的值 大于 前一个索引对应的值
			{
				//这段if-else代码利用红光传感器数据的变化率，动态控制一个LED的亮度，实现“心跳灯”效果。
				//它通过计算信号变化的归一化值，调整亮度增减的幅度，使LED闪烁与脉搏同步，
				//提供直观的心跳视觉指示。
				// 这个f_temp变量是用来计算得到n_brightness这个变量的中间临时变量
				f_temp = aun_red_buffer[i] - un_prev_data; // 后一个值 减去 前一个值

				f_temp /= (un_max - un_min);

				f_temp *= MAX_BRIGHTNESS;

				n_brightness -= (int32_t)f_temp; // 这里是减等于，即减小亮度

				if (n_brightness < 0) // 亮度小于零就判断为真，下面就重置为0，因为亮度不能小于零
					n_brightness = 0;
			}
			//当前值 小于 上一个值（信号下降）
			else // 那么进入这个else的情况就是aun_red_buffer[400] 小于 aun_red_buffer[399]
			{
				// 这个f_temp变量是用来计算得到n_brightness这个变量的中间临时变量
				f_temp = un_prev_data - aun_red_buffer[i]; // 前一个值 减去 后一个值

				f_temp /= (un_max - un_min);

				f_temp *= MAX_BRIGHTNESS;

				n_brightness += (int32_t)f_temp; //  这里是加等于，即增加亮度

				if (n_brightness > MAX_BRIGHTNESS) // 亮度大于亮度最大值的宏的值
					n_brightness = MAX_BRIGHTNESS; // 重置为亮度最大值
			}
		}

		/* 计算心率和血氧饱和度 */
		//因为这个函数的是传参（经典C题目），即&n_sp02和&n_heart_rate，那么计算得到的结果就放在这2个地址对应的内存空间
		maxim_heart_rate_and_oxygen_saturation(aun_ir_buffer, n_ir_buffer_length, aun_red_buffer, &n_sp02, &ch_spo2_valid, &n_heart_rate, &ch_hr_valid);

		if ((ch_hr_valid == 1) && (n_heart_rate >= 60) && (n_heart_rate <= 100))
		{
			if (Heart_rate != n_heart_rate) // 旧的值 不等于 新的值
			{
				Heart_rate = n_heart_rate; // 新的值 覆盖 旧的值
				memset(buf, 0, sizeof(buf));
				sprintf((char *)buf, "%d", Heart_rate);
				safe_printf("heart rate=%d\r\n", n_heart_rate);

				// 获取LCD互斥锁
				xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
				lv_label_set_text(ui_LabelHeartRateVal, (const char *)buf);
				lv_arc_set_value(ui_ArcHeartRate, n_heart_rate);

				// 释放LCD互斥锁
				xSemaphoreGive(g_mutex_LVGL);
			}
		}

		if ((ch_spo2_valid == 1) && (n_sp02 >= 95) && (n_sp02 <= 100))
		{
			if (SpO2 != n_sp02) // 旧的值 不等于 新的值
			{
				SpO2 = n_sp02; // 新的值 覆盖 旧的值
				memset(buf, 0, sizeof(buf));
				sprintf((char *)buf, "%d%%", SpO2);
				safe_printf("blood oxygenation=%d\r\n", n_sp02);

				// 获取LCD互斥锁
				xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
				lv_label_set_text(ui_LabelBloodOxgenationVal, (const char *)buf);
				lv_arc_set_value(ui_ArcBloodOxygenation, n_sp02);

				// 释放LCD互斥锁
				xSemaphoreGive(g_mutex_LVGL);
			}
		}
		// delay_ms(100);
	}
}

// 蓝牙，即串口3的相关实现函数
static void app_task_usart(void *pvParameters)
{
	uint8_t buf[32] = {0};

	// 初始化蓝牙，手册要求的是9600波特率，蓝牙连接的是串口3
	BLE_Config(9600);

	safe_printf("[app_task_usart(BLE)][info]: create success\r\n");
	while (1)
	{
		// 无限期地阻塞（等待），直到从名为 g_queue_usart 的消息队列中成功
		// 接收到一条消息，并将其复制到 buf 中。
		xQueueReceive(g_queue_usart, buf, portMAX_DELAY);

		// 串口接收到的数据在这处理
		usart_recv_data_process(buf);
	}
}

// 串口数据处理函数，手机连接蓝牙，蓝牙连接串口3，stm32通过串口3接收到手机发来的数据
void usart_recv_data_process(uint8_t *buf)
{
	RTC_TimeTypeDef RTC_TimeStructure;
	RTC_DateTypeDef RTC_DateStructure;

	char *p = NULL;

	printf("%s\r\n", buf); // 打印蓝牙通过串口3从手机接收到字符串

	if (strstr((const char *)buf, "TIME SET")) // “TIME SET-10-20-30#”
	{

		p = strtok((char *)buf, "-"); // TIME SET
		p = strtok(NULL, "-");		  // 10

		RTC_TimeStructure.RTC_Hours = atoi(p);

		if (RTC_TimeStructure.RTC_Hours >= 12)
			RTC_TimeStructure.RTC_H12 = RTC_H12_PM;
		else
			RTC_TimeStructure.RTC_H12 = RTC_H12_AM;

		p = strtok(NULL, "-"); // 20
		RTC_TimeStructure.RTC_Minutes = atoi(p);

		p = strtok(NULL, "-"); // 30#
		RTC_TimeStructure.RTC_Seconds = atoi(p);

		RTC_SetTime(RTC_Format_BIN, &RTC_TimeStructure);
		printf("[app_task_usart][info]: TIME SET success\r\n");
	}
	else if (strstr((const char *)buf, "DATE SET"))
	{
		p = strtok((char *)buf, "-"); // DATE SET
		p = strtok(NULL, "-");
		RTC_DateStructure.RTC_Year = DecToBcd(atoi(p) % 100);

		p = strtok(NULL, "-");
		RTC_DateStructure.RTC_Month = DecToBcd(atoi(p));

		p = strtok(NULL, "-");
		RTC_DateStructure.RTC_Date = DecToBcd(atoi(p));

		p = strtok(NULL, "-");
		RTC_DateStructure.RTC_WeekDay = DecToBcd(atoi(p));

		RTC_SetDate(RTC_Format_BCD, &RTC_DateStructure);
		printf("[app_task_usart][info]: DATE SET success\r\n");
	}
	else if (strstr((const char *)buf, "OK+CONN"))
	{
		// 当蓝牙任务正在处理数据时，如果LVGL任务正在执行 lv_task_handler()，
		// lvgl任务会持有互斥锁，导致蓝牙任务无限期在这里被阻塞。所以这里不加锁
		//  获取LCD互斥锁
		// xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);

		// 连接蓝牙成功则显示蓝牙图标
		lv_obj_clear_flag(ui_ImageBLE, LV_OBJ_FLAG_HIDDEN);

		// 释放LCD互斥锁
		// xSemaphoreGive(g_mutex_LVGL);

		printf("[app_task_usart][info]: Bluetooth connection success\r\n");
	}
	else if (strstr((const char *)buf, "OK+LOST"))
	{
		// 当蓝牙任务正在处理数据时，如果LVGL任务正在执行 lv_task_handler()，
		// lvgl任务会持有互斥锁，导致蓝牙任务无限期在这里被阻塞。所以这里不加锁
		// 获取LCD互斥锁
		// xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);

		// 断开蓝牙则隐藏蓝牙图标
		lv_obj_add_flag(ui_ImageBLE, LV_OBJ_FLAG_HIDDEN);

		// 释放LCD互斥锁
		// xSemaphoreGive(g_mutex_LVGL);

		printf("[app_task_usart][info]: Bluetooth disconnection\r\n");
	}
	else if (strstr((const char *)buf, "LCD ON"))
	{
		xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
		lcd_display_on(1);
		xSemaphoreGive(g_mutex_LVGL);
		printf("[app_task_usart][info]: LCD ON!\r\n");
	}
	else if (strstr((const char *)buf, "LCD OFF"))
	{
		xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
		lcd_display_on(0);
		xSemaphoreGive(g_mutex_LVGL);
		printf("[app_task_usart][info]: LCD OFF!\r\n");
	}
	else
		printf("[app_task_usart][info]: %s\r\n", buf);
}

// 这个lvgl任务是每1ms跑一次
static void app_task_lvgl(void *pvParameters)
{
	uint32_t t = 0;

	printf("[app_task_lvgl][info]: create success\r\n");
	for (;;)
	{
		// 定期检查与执行lvgl所有已注册的周期性任务(诸如界面元素动画更新、定时数据刷新、系统状态监测等操作)
		lv_task_handler();

		// 息屏计时依赖于app_task_lvgl任务循环中的 vTaskDelay(5) 和计数 t
		t++;
		vTaskDelay(5);
		// if (t >= 10000) // 当 5 * 10000ms = 50s 秒内无触摸，屏幕关闭，进入低功耗模式
		if (t >= 1000) // 当 5 * 1000ms = 5s 秒内无触摸，屏幕关闭，进入低功耗模式
		{
			if (LCD_touch_cnt == 0)
			{
				xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
				lcd_display_on(0);
				xSemaphoreGive(g_mutex_LVGL);
			}
			else
			{
				LCD_touch_cnt = 0;
				t = 0;
			}
		}
		if (LCD_touch_cnt > 0) // 屏幕唤醒
		{
			xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);
			lcd_display_on(1);
			xSemaphoreGive(g_mutex_LVGL);
		}
	}
}

// adc_模拟电量
static void app_task_adc(void *pvParameters)
{
	uint16_t adc_val;
	uint16_t adc_vol;
	uint8_t vol_buf[16] = {0};
	uint8_t t = 0; // 用于打印

	safe_printf("[app_task_adc][info]: create success\r\n");

	while (1)
	{
		// 开始ADC转换
		ADC_SoftwareStartConv(ADC1);

		// 等待ADC转换完毕
		while (ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET)
			;

		// 清空标志
		ADC_ClearFlag(ADC1, ADC_FLAG_EOC);

		// 获取转换结果
		adc_val = ADC_GetConversionValue(ADC1);

		// 将12位ADC值(0-4095)映射到0-100
		adc_vol = (adc_val * 100) / 4095;
		adc_vol = (adc_val * 100) / 4000; // 硬件误差原因，本来值是4095，调成4050才能方便显示100%电量值

		// 变量t自增
		t++;

		// 测试输出,每10秒才打印一次
		if (t % 100 == 0)
		{
			safe_printf("adc_val=%hd\r\n", adc_val);
			safe_printf("adc_vol=%hd%%\r\n", adc_vol);
			t = 0; // 变量t清零
		}

		// 获取LCD互斥锁
		xSemaphoreTake(g_mutex_LVGL, portMAX_DELAY);

		// 更新进度条长度和标签文本
		lv_label_set_text_fmt(ui_LabelBatteryVal, "%d%", adc_vol);
		lv_bar_set_value(ui_Barbattery, adc_vol, LV_ANIM_ON);

		// 释放LCD互斥锁
		xSemaphoreGive(g_mutex_LVGL);

		// 等待100ms，提高响应速度
		vTaskDelay(100);
	}
}

/**
 * MPU6050传感器处理任务函数
 * 负责初始化MPU6050、使用iic通信周期性读取加速度数据、实现步数检测和抬手唤醒屏幕功能
 * @param pvParameters 任务参数（未使用）
 */
static void app_task_mpu6050(void *pvParameters)
{
	uint8_t res;										// 用于存储MPU6050初始化结果
	unsigned long step_count = 0;						// 当前步数计数
	step_count = 12011;									// 设置为一个演示值，方便演示，正常来说值应该为0
	unsigned long step_count_last = 0;					// 上一次更新UI的步数（用于避免重复刷新）
	uint8_t step_value[6] = {0};						// 用于格式化步数的字符串数组
	short ax, ay, az;									// 当前读取的加速度计X、Y、Z轴数据
	static short ax_last = 0, ay_last = 0, az_last = 0; // 上一次读取的加速度数据（用于计算变化量）
	static uint32_t motion_counter = 0;					// 运动连续计数（用于步数检测的滤波）

	// 初始化MPU6050传感器
	res = MPU_Init();
	
	if (res != 0)
	{
		printf("[app_task_mpu6050][error]: MPU6050硬件初始化失败 %d\r\n", res);
		vTaskDelete(NULL); // 初始化失败，删除当前任务
		return;
	}

	// 配置MPU6050工作模式
	MPU_Set_Rate(50);						 // 设置采样率为50Hz（每20ms一次）
	MPU_Write_Byte(MPU_FIFO_EN_REG, 0x00);	 // 禁用FIFO功能（使用原始数据模式）
	MPU_Write_Byte(MPU_USER_CTRL_REG, 0x00); // 禁用用户控制功能（基础模式）

	// 延迟500ms等待传感器稳定，然后读取初始加速度值作为基准
	vTaskDelay(pdMS_TO_TICKS(500));
	MPU_Get_Accelerometer(&ax_last, &ay_last, &az_last);

	// 任务主循环（周期性处理传感器数据）
	for (;;)
	{
		vTaskDelay(pdMS_TO_TICKS(100)); // 每100ms执行一次（降低CPU占用）

		// 读取加速度计数据（返回0表示成功）
		if (MPU_Get_Accelerometer(&ax, &ay, &az) == 0)
		{
			// 计算当前与上一次加速度的差值绝对值（用于检测运动强度）
			int16_t delta_ax = abs(ax - ax_last);
			int16_t delta_ay = abs(ay - ay_last);
			int16_t delta_az = abs(az - az_last);
			int16_t total_delta = delta_ax + delta_ay + delta_az; // 总变化量（综合三轴运动）

			// 更新上一次的加速度值，作为下一次比较的基准
			ax_last = ax;
			ay_last = ay;
			az_last = az;

			// 步数检测逻辑（通过连续运动判断）
			if (total_delta > 2500) // 运动强度超过阈值（表示有明显动作）
			{
				motion_counter++;		 // 连续运动计数递增
				if (motion_counter >= 3) // 连续3次检测到运动（避免误判）
				{
					step_count++;		// 步数加1
					motion_counter = 0; // 重置运动计数器

					// 当步数变化时，更新UI显示（进度条和数字标签）
					if (step_count != step_count_last)
					{
						// 打印更新后的步数值
                        printf("[app_task_mpu6050][info]: step update: %lu\r\n", step_count);

						lv_bar_set_value(ui_BarStep, (int32_t)step_count, LV_ANIM_ON); // 更新步数进度条
						sprintf((char *)step_value, "%lu", step_count);				   // 格式化步数为字符串
						lv_label_set_text(ui_LabelStepVal, (const char *)step_value);  // 更新步数标签
						step_count_last = step_count;								   // 记录当前步数，避免重复刷新
					}
				}
			}
			else if (motion_counter > 0) // 未检测到足够运动，但之前有计数
			{
				motion_counter--; // 递减运动计数器（降低误判概率）
			}

			// 抬手检测逻辑（简化判断：Z轴加速度较小或整体运动剧烈时唤醒屏幕）
			// az < 5000：Z轴加速度小（可能是抬手动作）；total_delta > 3000：整体运动剧烈
			if (az < 5000 || total_delta > 3000)
			{
				LCD_touch_cnt = 1; // 设置触摸计数（用于屏幕唤醒计时）
				lcd_display_on(1); // 开启LCD显示（唤醒屏幕）
			}
		}
	}
}

/*-----------------------------------------------------------*/

void vApplicationMallocFailedHook(void)
{
	/* vApplicationMallocFailedHook() will only be called if
	configUSE_MALLOC_FAILED_HOOK is set to 1 in FreeRTOSConfig.h.  It is a hook
	function that will get called if a call to pvPortMalloc() fails.
	pvPortMalloc() is called internally by the kernel whenever a task, queue,
	timer or semaphore is created.  It is also called by various parts of the
	demo application.  If heap_1.c or heap_2.c are used, then the size of the
	heap available to pvPortMalloc() is defined by configTOTAL_HEAP_SIZE in
	FreeRTOSConfig.h, and the xPortGetFreeHeapSize() API function can be used
	to query the size of free heap space that remains (although it does not
	provide information on how the remaining heap might be fragmented). */
	taskDISABLE_INTERRUPTS();
	for (;;)
		;
}
/*-----------------------------------------------------------*/

void vApplicationIdleHook(void)
{
	/* vApplicationIdleHook() will only be called if configUSE_IDLE_HOOK is set
	to 1 in FreeRTOSConfig.h.  It will be called on each iteration of the idle
	task.  It is essential that code added to this hook function never attempts
	to block in any way (for example, call xQueueReceive() with a block time
	specified, or call vTaskDelay()).  If the application makes use of the
	vTaskDelete() API function (as this demo application does) then it is also
	important that vApplicationIdleHook() is permitted to return to its calling
	function, because it is the responsibility of the idle task to clean up
	memory allocated by the kernel to any task that has since been deleted. */
}
/*-----------------------------------------------------------*/

void vApplicationStackOverflowHook(TaskHandle_t pxTask, char *pcTaskName)
{
	(void)pcTaskName;
	(void)pxTask;

	/* Run time stack overflow checking is performed if
	configCHECK_FOR_STACK_OVERFLOW is defined to 1 or 2.  This hook
	function is called if a stack overflow is detected. */
	taskDISABLE_INTERRUPTS();
	for (;;)
		;
}

void vApplicationTickHook(void)
{
}
