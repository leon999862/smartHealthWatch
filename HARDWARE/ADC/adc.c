#include "includes.h"

static ADC_InitTypeDef       ADC_InitStructure;
static ADC_CommonInitTypeDef ADC_CommonInitStructure;
static GPIO_InitTypeDef  GPIO_InitStructure;

void adc1_init(void)
{
    //启用ADC1的硬件时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
    //启用A端口的硬件时钟
    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA, ENABLE);

    //PA5引脚设置为模拟模式
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5; //指定5号引脚
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AN; //模拟模式，使能内部的电阻
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    //ADC通用配置
    ADC_CommonInitStructure.ADC_Mode = ADC_Mode_Independent;
    ADC_CommonInitStructure.ADC_Prescaler = ADC_Prescaler_Div2;//预分频值为2分频，84MHz/2=42MHz
    ADC_CommonInitStructure.ADC_DMAAccessMode = ADC_DMAAccessMode_Disabled;//关闭DMA功能使用
    ADC_CommonInitStructure.ADC_TwoSamplingDelay = ADC_TwoSamplingDelay_5Cycles;//两个采样点之间的等待周期
    ADC_CommonInit(&ADC_CommonInitStructure);

    //ADC1初始化
    ADC_InitStructure.ADC_Resolution = ADC_Resolution_12b;//转换分辨率，能够转换的最小值为2^12-1=4095
    ADC_InitStructure.ADC_ScanConvMode = DISABLE;//单通道模式
    ADC_InitStructure.ADC_ContinuousConvMode = DISABLE;//单次转换模式
    ADC_InitStructure.ADC_ExternalTrigConvEdge = ADC_ExternalTrigConvEdge_None;//不需要外部触发转换
    ADC_InitStructure.ADC_DataAlign = ADC_DataAlign_Right;//转换后数值的对齐方式为右对齐
    ADC_InitStructure.ADC_NbrOfConversion = 1;//指定扫描的通道数
    ADC_Init(ADC1, &ADC_InitStructure);

    //ADC1的通道5的扫描顺序为1，采样时间设置为更长的周期以提高精度
    ADC_RegularChannelConfig(ADC1, ADC_Channel_5, 1, ADC_SampleTime_480Cycles);

    //启用ADC1工作
    ADC_Cmd(ADC1, ENABLE);
}

#include "stm32f4xx.h"
#include "sys.h"
#include "delay.h"
#include "FreeRTOS.h"
#include "task.h"

void adc_init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	ADC_InitTypeDef       ADC_InitStructure;
	ADC_CommonInitTypeDef ADC_CommonInitStructure;
	
	//打开端口A的硬件时钟，就是对端口A进行供电
	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOF,ENABLE);
	
	//使能ADC1的硬件时钟，对ADC1供电
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC3,ENABLE);		

	//配置GPIOA的5号引脚
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_7;//5号引脚
	GPIO_InitStructure.GPIO_Mode=GPIO_Mode_AN;//模拟信号模式
//	GPIO_InitStructure.GPIO_OType=GPIO_OType_PP;//推挽类型
//	GPIO_InitStructure.GPIO_PuPd=GPIO_PuPd_NOPULL;//不使能上下拉电阻
//	GPIO_InitStructure.GPIO_Speed=GPIO_Speed_2MHz;//按需选择速度，速度越高，功耗越高，响应时间越短
	GPIO_Init(GPIOF,&GPIO_InitStructure);	
	
	
	//针对ADC1~ADC3的统一初始化
	ADC_CommonInitStructure.ADC_Mode = ADC_Mode_Independent;//使能ADC独立工作
	ADC_CommonInitStructure.ADC_Prescaler = ADC_Prescaler_Div2;//ADC硬件时钟频率=84MHz/2=42MHz
	ADC_CommonInitStructure.ADC_DMAAccessMode = ADC_DMAAccessMode_Disabled;//关闭DMA的访问
	//ADC_CommonInitStructure.ADC_TwoSamplingDelay = ADC_TwoSamplingDelay_5Cycles;//面向于双重或三重ADC交错模式的采样间隔
	ADC_CommonInit(&ADC_CommonInitStructure);
	
	
	/* ADC1的初始化*/
	ADC_InitStructure.ADC_Resolution = ADC_Resolution_12b;//分辨率为12bit，输出的转换结果值为12bit的数据
	ADC_InitStructure.ADC_ScanConvMode = DISABLE;//DISABLE，只转换一个通道；ENABLE，轮流转换多个通道
	ADC_InitStructure.ADC_ContinuousConvMode = DISABLE;//ENABLE：连续转换，不停止；DISABLE，转换一次就停止
	ADC_InitStructure.ADC_ExternalTrigConvEdge = ADC_ExternalTrigConvEdge_None;//ADC的触发工作不依赖外部触发边沿
	ADC_InitStructure.ADC_ExternalTrigConv = ADC_ExternalTrigConv_T1_CC1;//若ADC_ExternalTrigConvEdge指定了边压触发，该ADC_ExternalTrigConv才生效
	ADC_InitStructure.ADC_DataAlign = ADC_DataAlign_Right;//输出的12bit的转换结果值以右对齐的方式进行存储
	ADC_InitStructure.ADC_NbrOfConversion = 1;//若ADC_ScanConvMode是ENABLE，ADC_NbrOfConversion指定扫描多少个通道；
	ADC_Init(ADC3, &ADC_InitStructure);
	
	//指定ADC1转换通道5，规则序号为1，采样时间=3*(1/42MHz),时间越长，采样的精度越高，但是会增加下一个采样的延迟，面向于高速变化的信号，建议使用更短的采样时间
	ADC_RegularChannelConfig(ADC3, ADC_Channel_5, 1, ADC_SampleTime_3Cycles);
	
	//使能ADC1工作
	ADC_Cmd(ADC3, ENABLE);
}





