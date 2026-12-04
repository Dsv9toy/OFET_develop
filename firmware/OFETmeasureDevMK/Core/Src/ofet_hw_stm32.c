/* Реализация тонкого слоя ofet_hw.h на HAL для платы OFET (STM32F407ZET6).
 * Выводы и периферия: CLAUDE.md, п. 3.1; настройка CubeMX: firmware/CUBEMX_SETUP.md.
 * Отправка строк на ПК (hw_send_line) реализована в net_server.c. */
#include "ofet_hw_stm32.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "adc.h"
#include "i2c.h"
#include "main.h"
#include "ofet_hw.h"
#include "tim.h"
#include "usart.h"

/* ------------------------------------------------------------ время */

uint32_t hw_millis(void)
{
    return HAL_GetTick();
}

/* ------------------------------------------------------------ I2C: ЦАП AD5693R */

static uint32_t s_i2c_fail;             /* число неудачных записей с последнего отчёта */
static uint32_t s_i2c_last_err;
static uint8_t  s_i2c_last_addr;
static uint32_t s_i2c_recover;          /* число восстановлений шины */

static void delay_us(uint32_t us)
{
    uint32_t n = us * (SystemCoreClock / 4000000u);   /* около 4 тактов на проход */
    while (n--)
        __NOP();
}

/* Восстановление зависшей шины I2C. Если запись прервалась на середине (помеха, дребезг
 * контакта), ЦАП может держать SDA в нуле, а модуль I2C МК считает шину занятой (BUSY)
 * и сам из этого не выходит. Выводы временно переводятся в GPIO: до 9 импульсов SCL,
 * пока ЦАП не отпустит SDA, затем условие STOP; после этого I2C2 настраивается заново. */
static void i2c_bus_recover(void)
{
    s_i2c_recover++;
    HAL_I2C_DeInit(&hi2c2);

    GPIO_InitTypeDef g = { 0 };
    g.Pin = GPIO_PIN_0 | GPIO_PIN_1;              /* PF0 = SDA, PF1 = SCL */
    g.Mode = GPIO_MODE_OUTPUT_OD;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_SET);
    HAL_GPIO_Init(GPIOF, &g);
    delay_us(10);

    for (int i = 0; i < 9 && HAL_GPIO_ReadPin(GPIOF, GPIO_PIN_0) == GPIO_PIN_RESET; ++i) {
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_RESET);
        delay_us(5);
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_SET);
        delay_us(5);
    }
    /* STOP: SDA 0 -> 1 при SCL = 1 */
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_RESET);
    delay_us(5);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_RESET);
    delay_us(5);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_SET);
    delay_us(5);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_SET);
    delay_us(5);

    /* Программный сброс модуля I2C, затем обычная настройка (выводы снова в режим I2C) */
    __HAL_RCC_I2C2_CLK_ENABLE();
    I2C2->CR1 |= I2C_CR1_SWRST;
    I2C2->CR1 &= ~I2C_CR1_SWRST;
    MX_I2C2_Init();
}

static bool i2c_try(uint8_t addr7, const uint8_t *data, uint16_t len)
{
    return HAL_I2C_Master_Transmit(&hi2c2, (uint16_t)(addr7 << 1), (uint8_t *)data, len, 5) == HAL_OK;
}

bool hw_i2c_write(uint8_t addr7, const uint8_t *data, uint16_t len)
{
    if (i2c_try(addr7, data, len))
        return true;
    s_i2c_fail++;
    s_i2c_last_err = hi2c2.ErrorCode;
    s_i2c_last_addr = addr7;
    /* Любая ошибка, кроме простого NACK (ЦАП не подключён), означает сбой шины:
     * восстановить шину и повторить запись один раз */
    if (hi2c2.ErrorCode != HAL_I2C_ERROR_AF || __HAL_I2C_GET_FLAG(&hi2c2, I2C_FLAG_BUSY)) {
        i2c_bus_recover();
        if (i2c_try(addr7, data, len))
            return true;
        s_i2c_last_err = hi2c2.ErrorCode;
    }
    return false;
}

static const char *i2c_err_text(uint32_t e)
{
    if (e & HAL_I2C_ERROR_AF)      return "NACK: no answer at this address (power, GND, A0, SDA/SCL swapped)";
    if (e & HAL_I2C_ERROR_TIMEOUT) return "TIMEOUT/BUSY: line held low, no pull-up or bus hung";
    if (e & HAL_I2C_ERROR_BERR)    return "BUS ERROR: noise or bad contact";
    if (e & HAL_I2C_ERROR_ARLO)    return "ARBITRATION LOST: noise or line held low";
    return "other";
}

/* Раз в 2 с, если были ошибки I2C: уровни линий и опрос обоих адресов ЦАП */
void hw_stm32_i2c_report(void)
{
    static uint32_t t;
    if (HAL_GetTick() - t < 2000)
        return;
    t = HAL_GetTick();
    if (s_i2c_fail == 0)
        return;
    int sda = HAL_GPIO_ReadPin(GPIOF, GPIO_PIN_0) == GPIO_PIN_SET;
    int scl = HAL_GPIO_ReadPin(GPIOF, GPIO_PIN_1) == GPIO_PIN_SET;
    dbg_printf("I2C: %lu errors, last addr 0x%02X err 0x%02lX (%s)\r\n", (unsigned long)s_i2c_fail,
               s_i2c_last_addr, (unsigned long)s_i2c_last_err, i2c_err_text(s_i2c_last_err));
    dbg_printf("I2C: idle levels SDA(PF0)=%d SCL(PF1)=%d (must be 1 and 1), BUSY=%d, bus recoveries %lu\r\n",
               sda, scl, __HAL_I2C_GET_FLAG(&hi2c2, I2C_FLAG_BUSY) ? 1 : 0, (unsigned long)s_i2c_recover);
    for (uint8_t a = 0x4C; a <= 0x4F; ++a) {
        HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(&hi2c2, (uint16_t)(a << 1), 2, 5);
        dbg_printf("I2C: addr 0x%02X %s%s\r\n", a, st == HAL_OK ? "ACK" : "no answer",
                   a == 0x4C ? " (gate DAC, A0=GND)" : a == 0x4E ? " (drain DAC, A0=VDD)" : "");
        if (st != HAL_OK && hi2c2.ErrorCode != HAL_I2C_ERROR_AF)
            i2c_bus_recover();
    }
    s_i2c_fail = 0;
}

/* ------------------------------------------------------------ реле */

typedef struct { GPIO_TypeDef *port; uint16_t pin; } pin_t;

/* Коммутатор транзисторов, каналы 1...6 (CLAUDE.md, п. 3.5) */
static const pin_t k_sel[7] = {
    { 0, 0 },
    { SEL_CH1_GPIO_Port, SEL_CH1_Pin },   /* SET реле 1 и 4 */
    { SEL_CH2_GPIO_Port, SEL_CH2_Pin },   /* RESET реле 1 и 4 */
    { SEL_CH3_GPIO_Port, SEL_CH3_Pin },   /* SET реле 2 */
    { SEL_CH4_GPIO_Port, SEL_CH4_Pin },   /* RESET реле 2 */
    { SEL_CH5_GPIO_Port, SEL_CH5_Pin },   /* SET реле 3 */
    { SEL_CH6_GPIO_Port, SEL_CH6_Pin },   /* RESET реле 3 */
};

/* Реле диапазонов ТИА: FB1 = диапазон 1 (1 кОм) ... FB7 = диапазон 7 (около 1 ГОм) */
static const pin_t k_fb_set[8] = {
    { 0, 0 },
    { FB1_SET_GPIO_Port, FB1_SET_Pin }, { FB2_SET_GPIO_Port, FB2_SET_Pin },
    { FB3_SET_GPIO_Port, FB3_SET_Pin }, { FB4_SET_GPIO_Port, FB4_SET_Pin },
    { FB5_SET_GPIO_Port, FB5_SET_Pin }, { FB6_SET_GPIO_Port, FB6_SET_Pin },
    { FB7_SET_GPIO_Port, FB7_SET_Pin },
};
static const pin_t k_fb_rst[8] = {
    { 0, 0 },
    { FB1_RST_GPIO_Port, FB1_RST_Pin }, { FB2_RST_GPIO_Port, FB2_RST_Pin },
    { FB3_RST_GPIO_Port, FB3_RST_Pin }, { FB4_RST_GPIO_Port, FB4_RST_Pin },
    { FB5_RST_GPIO_Port, FB5_RST_Pin }, { FB6_RST_GPIO_Port, FB6_RST_Pin },
    { FB7_RST_GPIO_Port, FB7_RST_Pin },
};

static void pin_write(const pin_t *p, bool on)
{
    HAL_GPIO_WritePin(p->port, p->pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void hw_sel_line(int ch, bool on)
{
    if (ch >= 1 && ch <= 6)
        pin_write(&k_sel[ch], on);
}

void hw_range_coil(int range, int coil, bool on)
{
    if (range < 1 || range > 7)
        return;
    pin_write(coil == 0 ? &k_fb_set[range] : &k_fb_rst[range], on);
}

/* Линии включения ±18 В на плате нет: питание формирователей включается вручную */
void hw_pwr18(bool on)
{
    (void)on;
}

/* ------------------------------------------------------------ АЦП: усреднение в окне
 *
 * TIM3 запускает ADC3 5000 раз в секунду, ADC3 по очереди измеряет Rank 1 = IN4 (PF6, Uсм,
 * если подключено) и Rank 2 = IN5 (PF7, Uтиа). DMA по кругу складывает пары отсчётов в буфер.
 * Прерывания DMA (половина и конец буфера, каждые 10 мс) прибавляют отсчёты к суммам, пока
 * не наберётся нужное для окна число пар. Окно начинается с границы половины буфера, его длина
 * равна window_ms * 5 пар, то есть кратна 20 мс при окне, кратном 20 мс. */

#define ADC_VREF        3.3f
#define ADC_FULL        4096.0f
#define ADC_RATE_HZ     5000u
#define ADC_PAIRS       100u                    /* 20 мс на весь буфер */
static uint16_t s_buf[2 * ADC_PAIRS];

static volatile uint32_t s_sum_tia, s_sum_bias, s_count, s_target;
static volatile bool s_active, s_done;

void hw_stm32_start_adc(void)
{
    HAL_ADC_Start_DMA(&hadc3, (uint32_t *)s_buf, 2 * ADC_PAIRS);
    HAL_TIM_Base_Start(&htim3);
}

static void accumulate(const uint16_t *p, uint32_t pairs)
{
    if (!s_active || s_done)
        return;
    uint32_t need = s_target - s_count;
    if (pairs > need)
        pairs = need;
    uint32_t st = 0, sb = 0;
    for (uint32_t i = 0; i < pairs; ++i) {
        sb += p[2 * i];         /* Rank 1: IN4, PF6 */
        st += p[2 * i + 1];     /* Rank 2: IN5, PF7 */
    }
    s_sum_bias += sb;
    s_sum_tia += st;
    s_count += pairs;
    if (s_count >= s_target)
        s_done = true;
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == &hadc3)
        accumulate(&s_buf[0], ADC_PAIRS / 2);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == &hadc3)
        accumulate(&s_buf[ADC_PAIRS], ADC_PAIRS / 2);
}

void hw_adc_begin(uint32_t window_ms)
{
    uint32_t target = window_ms * ADC_RATE_HZ / 1000u;
    if (target == 0)
        target = 1;
    __disable_irq();
    s_sum_tia = s_sum_bias = s_count = 0;
    s_target = target;
    s_done = false;
    s_active = true;
    __enable_irq();
}

bool hw_adc_poll(float *utia, float *ubias)
{
    if (!s_active || !s_done)
        return false;
    __disable_irq();
    uint32_t st = s_sum_tia, sb = s_sum_bias, n = s_count;
    s_active = false;
    __enable_irq();
    *utia = (float)st / (float)n * (ADC_VREF / ADC_FULL);
    *ubias = (float)sb / (float)n * (ADC_VREF / ADC_FULL);
    return true;
}

/* ------------------------------------------------------------ отладочный UART */

void dbg_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof buf - 1)
        n = sizeof buf - 1;
    HAL_UART_Transmit(&huart6, (uint8_t *)buf, (uint16_t)n, 50);
}
