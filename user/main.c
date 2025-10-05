#include "stm32f10x.h"
#include <string.h>
#include <stdio.h>
#include "Delay.h"


#define ESP8266_WIFI_INFO		"AT+CWJAP=\"12345\",\"88888888\"\r\n"					//连接wifi real WiFi名 12345678WiFi密码
#define ESP8266_ONENET_INFO      "AT+MQTTCONN=0,\"mqtts.heclouds.com\",1883,1\r\n"     // 配置OneNet MQTT服务器连接信息
#define ESP8266_USERCFG_INFO     "AT+MQTTUSERCFG=0,1,\"test1\",\"Z5O1v5W8YU\",\"version=2018-10-31&res=products%2FZ5O1v5W8YU%2Fdevices%2Ftest1&et=1790070639&method=md5&sign=o3%2FLW372qBuxv%2FLZuMDW3w%3D%3D\",0,0,\"\"\r\n" // 用户账号配置信息
#define REV_OK		0	//接收完成标志
#define REV_WAIT	1	//接收未完成标志
unsigned char esp8266_buf[512];
const char* pubtopic="$sys/Z5O1v5W8YU/test1/thing/property/post";  //同样的将自己的设备名称和设备id进行替换
unsigned short esp8266_cnt = 0, esp8266_cntPre = 0;


/* ------------------- USART2 初始化 ------------------- */
void USART2_Init(uint32_t baudrate)///串口二初始化
{
    GPIO_InitTypeDef GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    /* 打开 USART2 和 GPIOA 时钟 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

    /* 配置 PA2 (USART2_TX) 为复用推挽输出 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* 配置 PA3 (USART2_RX) 为浮空输入 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    /* USART 参数配置 */
    USART_InitStructure.USART_BaudRate = baudrate;
    USART_InitStructure.USART_WordLength = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits = USART_StopBits_1;
    USART_InitStructure.USART_Parity = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART2, &USART_InitStructure);

    /* 使能 USART2 接收中断 */
    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);

    /* NVIC 配置 */
    NVIC_InitStructure.NVIC_IRQChannel = USART2_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    /* 使能 USART2 */
    USART_Cmd(USART2, ENABLE);
}
void App_ADC1_Init(void)//ADC初始化
{
	// #1. 初始化PA0引脚，模拟模式
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStruct = {0};
	GPIO_InitStruct.GPIO_Pin = GPIO_Pin_7;
	GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AIN;
	GPIO_Init(GPIOA, &GPIO_InitStruct);
	
	// #2. 配置ADC模块的时钟
	RCC_ADCCLKConfig(RCC_PCLK2_Div6); // 六分频
	
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
	
	// #3. 初始化ADC的基本参数
	
	ADC_InitTypeDef ADC_InitStruct = {0};
	
	ADC_InitStruct.ADC_ContinuousConvMode = DISABLE; // 关闭连续模式
	ADC_InitStruct.ADC_DataAlign = ADC_DataAlign_Right; // 右对齐
	ADC_InitStruct.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None; // 软件启动
	ADC_InitStruct.ADC_Mode = ADC_Mode_Independent; // 独立模式
	ADC_InitStruct.ADC_NbrOfChannel = 1; // 常规序列1个通道
	ADC_InitStruct.ADC_ScanConvMode = DISABLE;
	
	ADC_Init(ADC1, &ADC_InitStruct);
	
	// #4. 配置常规序列
	ADC_RegularChannelConfig(ADC1, ADC_Channel_7, 1, ADC_SampleTime_13Cycles5);
	
	ADC_ExternalTrigConvCmd(ADC1, ENABLE);
	
	// #5. 闭合ADC的总开关
	ADC_Cmd(ADC1, ENABLE);
}
void ESP8266_Clear(void)
{

	memset(esp8266_buf, 0, sizeof(esp8266_buf));
	esp8266_cnt = 0;

}

void USART2_SendChar(uint8_t c)
{
    /* 等待发送寄存器为空 */
    while (USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
    USART_SendData(USART2, c);
}

void USART2_SendString(const char *str)
{
    while (*str)
    {
        USART2_SendChar(*str++);
    }
}
_Bool ESP8266_WaitRecive(void)
{

	if(esp8266_cnt == 0) 							//如果接收计数为0 则说明没有处于接收数据中，所以直接跳出，结束函数
		return REV_WAIT;
		
	if(esp8266_cnt == esp8266_cntPre)				//如果上一次的值和这次相同，则说明接收完毕
	{
		esp8266_cnt = 0;							//清0接收计数
			
		return REV_OK;								//返回接收完成标志
	}
		
	esp8266_cntPre = esp8266_cnt;					//置为相同
	
	return REV_WAIT;								//返回接收未完成标志

}
void Usart_SendString(USART_TypeDef* USARTx, unsigned char *str, unsigned short len)
{
    unsigned short i;
    for (i = 0; i < len; i++)
    {
        while (USART_GetFlagStatus(USARTx, USART_FLAG_TXE) == RESET);
        USART_SendData(USARTx, str[i]);
    }
}

_Bool ESP8266_SendCmd(char *cmd, char *res)
{
	
	unsigned char timeOut = 200;

	Usart_SendString(USART2, (unsigned char *)cmd, strlen((const char *)cmd));
	
	while(timeOut--)
	{
		if(ESP8266_WaitRecive() == REV_OK)							//如果收到数据
		{
			if(strstr((const char *)esp8266_buf, res) != NULL)		//如果检索到关键词
			{
				ESP8266_Clear();									//清空缓存
				
				return 0;
			}
		}
		Delay(10);
		
	}
	
	return 1;

}
void ESP8266_SendData2(float temp1)
{
    char cmdBuf[512];  // 定义字符串缓冲区以存储浮点数转换后的字符串
  
    ESP8266_Clear(); // 清空缓冲区

		sprintf(cmdBuf,"AT+MQTTPUB=0,\"%s\",\"{\\\"id\\\":\\\"123\\\"\\,\\\"params\\\":{\\\"Light\\\":{\\\"value\\\":%.2f}}}\",0,0\r\n",pubtopic, temp1);
		//此处需要根据自己的云平台设备物模型的标识符来进行修改，或者在创建物模型的标识符的时候与本程序一致，来进行测试。
		while(ESP8266_SendCmd(cmdBuf, "OK"))
		Delay(500);
		memset(cmdBuf,0,sizeof(cmdBuf));  
}

void ESP8266_Init(void)
{
	ESP8266_Clear();
	

//	printf("0. AT\r\n");
	while(ESP8266_SendCmd("AT\r\n", "OK"))	//发送AT指令，与传输的"OK对比"，如果8266给的也是OK，则返回0，跳出循环
		Delay(500);
		//DelayXms(500);
	
	
//	printf("1. AT+RST\r\n");
	while(ESP8266_SendCmd("AT+RST\r\n", ""))
		Delay(500);

	
while(ESP8266_SendCmd("AT+CWMODE=1\r\n", "OK"))//AT+CWCOME =1 是设置成station模式，连接WiFi
	

//	printf( "3. AT+CWDHCP\r\n");
	while(ESP8266_SendCmd("AT+CWDHCP=1,1\r\n", "OK"))//开启DHCP，可以自动获取IP 那些
		Delay(500);
		//DelayXms(500);
	

	while(ESP8266_SendCmd(ESP8266_WIFI_INFO, "GOT IP"))//我们在上面已经写好了，就是AT连接WiFi的命令 +WiFi名称和密码
		Delay(500);
	
	
  while (ESP8266_SendCmd(ESP8266_USERCFG_INFO, "OK"))
        Delay(500);



	while(ESP8266_SendCmd(ESP8266_ONENET_INFO, "CONNECT"))
		Delay(500);

	
	while (ESP8266_SendCmd("AT+MQTTSUB=0,\"$sys/Z5O1v5W8YU/test1/thing/property/post/reply\",0\r\n", "OK"))	//需要修改，将CYG78o72y7修改成自己的产品id，11修改成自己的设备名称
        Delay(100);

	
	
	 while (ESP8266_SendCmd("AT+MQTTSUB=0,\"$sys/Z5O1v5W8YU/test1/thing/property/set\",0\r\n", "OK"))    //需要修改，将CYG78o72y7修改成自己的产品id，11修改成自己的设备名称
        Delay(100);


}

void USART2_IRQHandler(void)
{

	if(USART_GetITStatus(USART2, USART_IT_RXNE) != RESET) //接收中断
	{
		if(esp8266_cnt >= sizeof(esp8266_buf))	esp8266_cnt = 0; //防止串口被刷爆
		esp8266_buf[esp8266_cnt++] = USART2->DR;
		
		USART_ClearFlag(USART2, USART_FLAG_RXNE);
	}

}

int main(void)
{
    /* 初始化串口2，波特率 115200 */
    USART2_Init(115200);
	App_ADC1_Init();
    /* 初始化 ESP8266 */
    ESP8266_Init();

    while(1)
    {
			
			// #1. 清除EOC标志位
		ADC_ClearFlag(ADC1, ADC_FLAG_EOC);
		
		// #2. 通过软件启动的方式发送脉冲
		ADC_SoftwareStartConvCmd(ADC1, ENABLE);
		
		// #3. 等待常规序列转换完成
		while(ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET);
		
		// #4. 读取转换的结果
		uint16_t dr = ADC_GetConversionValue(ADC1);
		
		// #5. 把结果转换成电压
		float voltage = dr * (3.3f / 4095);
        // 你的逻辑
			ESP8266_SendData2(voltage);
    }
}

