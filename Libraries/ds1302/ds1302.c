/**
 * @file    ds1302.c
 * @brief   DS1302 实时时钟芯片驱动:基于 GPIO 软件时序模拟三线协议
 *          (CE/SCLK/IO),提供寄存器读写、BCD 码转换、时间设置/读取,
 *          以及基于 RtcTime 结构的带校验接口与内置 RAM 读写。
 */
#include "ds1302.h"
#include "app_time.h"
/* 全局当前时间(旧版绘图代码使用) */
volatile TIMEData Time_now;
/* DS1302 读出的 7 个寄存器原始值(BCD 码) */
uint8_t read_time[7];
/* 编译时间与当前时间的差值(分钟),供 ds1032_init 判断是否按编译时间初始化 */
int64_t temp_diff_min;

/**
 * @brief  微秒级延时(基于 DWT 周期计数器,精度高且不受中断影响)
 * @param  microseconds: 延时微秒数
 */
static void ds1302_delay_us(uint32_t microseconds)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0u) {
        DWT->CYCCNT = 0u;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
    const uint32_t cycles = (SystemCoreClock / 1000000u) * microseconds;
    const uint32_t started = DWT->CYCCNT;
    while ((DWT->CYCCNT - started) < cycles) {
        __NOP();
    }
}

/**
 * @brief  配置 DS1302 双向 I/O 端口为输出态
 * @note   数据线 DS1302_DATA_Pin 在写入时序前须切换为输出
 */
void ds1032_DATAOUT_init() //配置双向I/O端口为输出态
{
	GPIO_InitTypeDef GPIO_InitStruct = { 0 };
	__HAL_RCC_GPIOB_CLK_ENABLE();
	/*Configure GPIO pin Output Level */
//	HAL_GPIO_WritePin(GPIOB, DS1302_DATA_Pin, GPIO_PIN_RESET);

	GPIO_InitStruct.Pin = DS1302_DATA_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
}

/**
 * @brief  配置 DS1302 双向 I/O 端口为输入态
 * @note   读取时序中数据线须切换为输入,以接收 DS1302 输出的数据
 */
void ds1032_DATAINPUT_init() //配置双向I/O端口为输入态
{
	GPIO_InitTypeDef GPIO_InitStruct = { 0 };
	__HAL_RCC_GPIOB_CLK_ENABLE();
	GPIO_InitStruct.Pin = DS1302_DATA_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	HAL_GPIO_Init(DS1302_DATA_GPIO_Port, &GPIO_InitStruct);
}

/**
 * @brief  向 DS1302 发送一字节数据(LSB 先行)
 * @param  data: 待发送字节
 * @note   每个位:先在时钟低电平期间设置数据线,再拉高时钟完成发送
 */
void ds1302_write_onebyte(uint8_t data) //向DS1302发送一字节数据
{
	ds1032_DATAOUT_init();
	uint8_t count = 0;
	SCLK_L;
	for (count = 0; count < 8; count++) {
		SCLK_L;
		if (data & 0x01) {
			DATA_H;
		} else {
			DATA_L;
		} //先准备好数据再发送
		SCLK_H; //拉高时钟线，发送数据
		data >>= 1;
	}
}

/**
 * @brief  向指定寄存器地址写入一字节数据
 * @param  address: 寄存器地址(含读写位,如写秒寄存器 0x80)
 * @param  data:    待写入数据
 * @note   写入前需关闭写保护(0x8E 寄存器写 0x00)
 */
void ds1302_wirte_rig(uint8_t address, uint8_t data) //向指定寄存器地址发送数据
{
	uint8_t temp1 = address;
	uint8_t temp2 = data;
	CE_L;
	SCLK_L;
	ds1302_delay_us(1);
	CE_H;
	ds1302_delay_us(2);
	ds1302_write_onebyte(temp1);
	ds1302_write_onebyte(temp2);
	CE_L;
	SCLK_L;
	ds1302_delay_us(2);
}

/**
 * @brief  从指定寄存器地址读取一字节数据
 * @param  address: 寄存器地址(含读写位,如读秒寄存器 0x81)
 * @return 读取到的字节
 * @note   发送地址后数据线切换为输入,每个时钟上升沿读 1 位(MSB 先行)
 */
uint8_t ds1302_read_rig(uint8_t address) //从指定地址读取一字节数据
{
	uint8_t temp3 = address;
	uint8_t count = 0;
	uint8_t return_data = 0x00;
	CE_L;
	SCLK_L;
	ds1302_delay_us(3);
	CE_H;
	ds1302_delay_us(3);
	ds1302_write_onebyte(temp3);
	ds1032_DATAINPUT_init(); //配置I/O口为输入
	ds1302_delay_us(2);
	for (count = 0; count < 8; count++) {
		ds1302_delay_us(2); //使电平持续一段时间
		return_data >>= 1;
		SCLK_H;
		ds1302_delay_us(4); //使高电平持续一段时间
		SCLK_L;
		ds1302_delay_us(5); //延时14us后再去读取电压，更加准确
		if (HAL_GPIO_ReadPin(DS1302_DATA_GPIO_Port, DS1302_DATA_Pin)) {
			return_data = return_data | 0x80;
		}

	}
	ds1302_delay_us(2);
	CE_L;
	DATA_L;
	return return_data;
}

/**
 * @brief  DS1302 初始化:若 RTC 时间异常(落后于编译时间或年代过久),
 *         则用编译时间(COMPILE_DATE/COMPILE_TIME)写回芯片
 * @note   旧版兼容入口,新架构由 bootstrap_task 调用
 *         app_time_from_compile_strings 代替
 */
void ds1032_init() {

    // 解析日期
    int day, month, year;
    parse_date(COMPILE_DATE, &day, &month, &year);

    // 解析时间
    int hour, min, sec;
    parse_time(COMPILE_TIME, &hour, &min, &sec);

    /* 计算编译时间与当前 RTC 时间的分钟差 */
    temp_diff_min=time_diff_minutes(
    		year, month, day, hour, min,(int)Time_now.year, (int)Time_now.month, (int)Time_now.day,(int)Time_now.hour, (int)Time_now.minute
    );
    /* 编译时间比当前时间新,或当前年份比编译年份早超过 20 年 → 用编译时间更新 */
    if((temp_diff_min>0)||((Time_now.year-year)>20)){
    	printf("按照编译时间更新时间\n");
    	//更新Time_now
    	Time_now.second = sec;
    	Time_now.minute = min;
    	Time_now.hour = hour;
    	Time_now.day = day;
    	Time_now.month = month;
    	Time_now.week = 7;
    	Time_now.year = year;
        // 转换数据格式
        uint8_t bcd_sec = int_to_bcd(sec);
        uint8_t bcd_min = int_to_bcd(min);
        uint8_t bcd_hour = int_to_bcd(hour);
        uint8_t bcd_day = int_to_bcd(day);
        uint8_t bcd_month = int_to_bcd(month);
        uint8_t bcd_year = int_to_bcd(year % 100); // 取年份后两位

        // 初始化DS1302
        ds1302_wirte_rig(0x8e, 0x00);  // 关闭写保护


        ds1302_wirte_rig(0x80, bcd_sec);    // 秒
        ds1302_wirte_rig(0x82, bcd_min);    // 分
        ds1302_wirte_rig(0x84, bcd_hour);   // 时（24小时制）
        ds1302_wirte_rig(0x86, bcd_day);    // 日
        ds1302_wirte_rig(0x88, bcd_month);  // 月
        ds1302_wirte_rig(0x8a, 0x07);       // 星期（需额外填入，这里使用日）
        ds1302_wirte_rig(0x8c, bcd_year);   // 年

        ds1302_wirte_rig(0x8e, 0x80);  // 启用写保护
    }

}

/**
 * @brief  将给定时间整体写入 DS1302(旧版接口)
 * @param  time: 待写入的时间
 * @note   先关写保护,依次写秒/分/时/日/月/星期/年,再开写保护
 */
void ds1032_update(TIMEData time) {
	ds1302_wirte_rig(0x8e, 0x00); //关闭写保护
	ds1302_wirte_rig(0x80, int_to_bcd(time.second)); //seconds秒
	ds1302_wirte_rig(0x82, int_to_bcd(time.minute)); //minutes分
	ds1302_wirte_rig(0x84, int_to_bcd(time.hour)); //hours时
	ds1302_wirte_rig(0x86, int_to_bcd(time.day)); //date日
	ds1302_wirte_rig(0x88, int_to_bcd(time.month)); //months月
	ds1302_wirte_rig(0x8a, 0x07); //days
	ds1302_wirte_rig(0x8c, int_to_bcd(time.year%100)); //year年
	ds1302_wirte_rig(0x8e, 0x80); //关闭写保护
	ds1302_delay_us(10);
}

/**
 * @brief  读取 DS1302 全部时间寄存器(BCD 码)存入全局数组 read_time
 * @note   read_time[0..6] 依次为:秒/分/时/日/月/星期/年
 */
void ds1032_read_time() {
	read_time[0] = ds1302_read_rig(0x81); //读秒
	read_time[1] = ds1302_read_rig(0x83); //读分
	read_time[2] = ds1302_read_rig(0x85); //读时
	read_time[3] = ds1302_read_rig(0x87); //读日
	read_time[4] = ds1302_read_rig(0x89); //读月
	read_time[5] = ds1302_read_rig(0x8B); //读星期
	read_time[6] = ds1302_read_rig(0x8D); //读年
}

/**
 * @brief  读取实时时间并将 BCD 码转换为十进制,存入全局 Time_now
 * @note   旧版接口;新代码建议使用 ds1302_read_checked
 */
void ds1032_read_realTime() {
	ds1032_read_time();  //BCD码转换为10进制
	Time_now.second = (read_time[0] >> 4) * 10 + (read_time[0] & 0x0f);
	Time_now.minute = ((read_time[1] >> 4) & (0x07)) * 10
			+ (read_time[1] & 0x0f);
	Time_now.hour = (read_time[2] >> 4) * 10 + (read_time[2] & 0x0f);
	Time_now.day = (read_time[3] >> 4) * 10 + (read_time[3] & 0x0f);
	Time_now.month = (read_time[4] >> 4) * 10 + (read_time[4] & 0x0f);
	Time_now.week = read_time[5];
	Time_now.year = (read_time[6] >> 4) * 10 + (read_time[6] & 0x0f) + 2000;
}

/**
 * @brief  十进制数转 BCD 码
 * @param  num: 0~99 的十进制数
 * @return 对应的 BCD 字节(如 26 → 0x26)
 */
uint8_t int_to_bcd(int num) {
    // 提取十位和个位
	uint8_t tens = num / 10;
	uint8_t units = num % 10;
    // 将十位和个位转换为4位BCD码并组合
    uint8_t bcd = (tens << 4) | units;
    return bcd;
}

/**
 * @brief  月份字符串转数字的辅助函数
 * @param  month: 三字母英文月份缩写("Jan"~"Dec")
 * @return 1~12;无法识别时默认返回 1
 */
uint8_t month_str_to_num(const char* month) {
    const char* months[] = {"Jan","Feb","Mar","Apr","May","Jun",
                            "Jul","Aug","Sep","Oct","Nov","Dec"};
    for (int i = 0; i < 12; i++) {
        if (strncmp(month, months[i], 3) == 0) {
            return i + 1; // 月份从1开始
        }
    }
    return 1; // 默认1月
}

/**
 * @brief  从日期字符串中提取日、月、年
 * @param  date_str: 形如 "Aug  9 2026" 的日期字符串
 * @param  day/month/year: 输出提取结果
 * @note   格式与编译器宏 __DATE__ 一致
 */
void parse_date(const char* date_str, int* day, int* month, int* year) {
    char month_str[4];
    // 提取月份
    month_str[0] = date_str[0];
    month_str[1] = date_str[1];
    month_str[2] = date_str[2];
    month_str[3] = '\0';
    *month = month_str_to_num(month_str);

    // 提取日
    *day = (date_str[4] - '0') * 10 + (date_str[5] - '0');

    // 提取年
    *year = (date_str[7] - '0') * 1000 + (date_str[8] - '0') * 100 +
            (date_str[9] - '0') * 10 + (date_str[10] - '0');
}

/**
 * @brief  从时间字符串中提取时、分、秒
 * @param  time_str: 形如 "07:05:03" 的时间字符串
 * @param  hour/min/sec: 输出提取结果
 * @note   格式与编译器宏 __TIME__ 一致
 */
void parse_time(const char* time_str, int* hour, int* min, int* sec) {
    *hour = (time_str[0] - '0') * 10 + (time_str[1] - '0');
    *min  = (time_str[3] - '0') * 10 + (time_str[4] - '0');
    *sec  = (time_str[6] - '0') * 10 + (time_str[7] - '0');
}

/**
 * @brief  读取 DS1302 时间并转换为 RtcTime(带校验)
 * @param  time: 输出时间
 * @return DRIVER_OK 成功;读取失败或 BCD 码非法时返回 DRIVER_INVALID_DATA
 * @note   新架构推荐接口,由 rtc_task 周期调用
 */
DriverStatus ds1302_read_checked(RtcTime *time)
{
    if (time == NULL) return DRIVER_INVALID_DATA;
    ds1032_read_time();
    return app_time_from_ds1302_bcd(read_time, time) ? DRIVER_OK : DRIVER_INVALID_DATA;
}

/**
 * @brief  将 RtcTime 写入 DS1302(带合法性校验)
 * @param  time: 待写入时间
 * @return DRIVER_OK 成功;时间非法时返回 DRIVER_INVALID_DATA
 * @note   新架构推荐接口,由 rtc_task 处理 RTC_REQ_SET_TIME 请求时调用
 */
DriverStatus ds1302_write_checked(const RtcTime *time)
{
    if (!app_time_is_valid(time)) return DRIVER_INVALID_DATA;
    TIMEData legacy = {time->year, time->month, time->day, time->hour,
                       time->minute, time->second, time->weekday};
    ds1032_update(legacy);
    return DRIVER_OK;
}

/**
 * @brief  从 DS1302 内置 RAM 读取数据(掉电保持)
 * @param  offset: RAM 起始偏移(0~30)
 * @param  data:   输出缓冲区
 * @param  length: 读取字节数
 * @return DRIVER_OK 成功;参数越界时返回 DRIVER_INVALID_DATA
 * @note   31 字节 RAM 的地址映射:读地址 = 0xC1 + offset*2
 */
DriverStatus ds1302_ram_read(uint8_t offset, uint8_t *data, uint8_t length)
{
    if (data == NULL || length == 0u || offset >= 31u || (uint16_t)offset + length > 31u) {
        return DRIVER_INVALID_DATA;
    }
    for (uint8_t i = 0u; i < length; ++i) {
        data[i] = ds1302_read_rig((uint8_t)(0xc1u + (uint8_t)((offset + i) * 2u)));
    }
    return DRIVER_OK;
}

/**
 * @brief  向 DS1302 内置 RAM 写入数据(掉电保持)
 * @param  offset: RAM 起始偏移(0~30)
 * @param  data:   待写入数据
 * @param  length: 写入字节数
 * @return DRIVER_OK 成功;参数越界时返回 DRIVER_INVALID_DATA
 * @note   写地址 = 0xC0 + offset*2;写入期间临时关闭写保护
 */
DriverStatus ds1302_ram_write(uint8_t offset, const uint8_t *data, uint8_t length)
{
    if (data == NULL || length == 0u || offset >= 31u || (uint16_t)offset + length > 31u) {
        return DRIVER_INVALID_DATA;
    }
    ds1302_wirte_rig(0x8eu, 0x00u);
    for (uint8_t i = 0u; i < length; ++i) {
        ds1302_wirte_rig((uint8_t)(0xc0u + (uint8_t)((offset + i) * 2u)), data[i]);
    }
    ds1302_wirte_rig(0x8eu, 0x80u);
    return DRIVER_OK;
}
