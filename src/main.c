/**
 * STM32F401CCU6 — light sensor → LED
 *
 * Hardware:
 *   PA0  — ADC1_IN0 ← light sensor
 *   PA3  — LED (1 when light ADC on PA0 > 600)
 *   PA9  — USART1_TX → USB-UART RX
 *   PA10 — USART1_RX ← USB-UART TX (optional; GND common)
 *
 * Serial: 115200 8N1 — prints raw ADC when it changes by more than 10.
 */

#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <string.h>

#define ADC_PIN         GPIO_PIN_0
#define ADC_PORT        GPIOA
#define ADC_CHANNEL     ADC_CHANNEL_0

#define LED_PIN         GPIO_PIN_3
#define LED_PORT        GPIOA

#define LIGHT_THRESHOLD 600U
#define PRINT_DELTA     10U
#define VREF_MV         3300U   /* assume VDDA = 3.3 V */
#define SAMPLE_PERIOD_MS 100U

static ADC_HandleTypeDef hadc1;
static UART_HandleTypeDef huart1;

static void SystemClock_Config(void);
static void gpio_init(void);
static void adc_init(void);
static void uart_init(void);
static uint16_t adc_read(void);
static void led_set(int on);
static void uart_print(const char *s);
static void uart_print_sample(uint16_t raw);
void Error_Handler(void);

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    gpio_init();
    adc_init();
    uart_init();

    uart_print("Light sensor PA0, LED PA3 = 1 if ADC > 600\r\n");

    uint16_t last_raw = 0xFFFFU; /* force first print */

    while (1) {
        uint16_t raw = adc_read();
        led_set(raw > LIGHT_THRESHOLD);
        uint16_t diff = (raw > last_raw) ? (raw - last_raw) : (last_raw - raw);
        if (diff > PRINT_DELTA) {
            last_raw = raw;
            uart_print_sample(raw);
        }
        HAL_Delay(SAMPLE_PERIOD_MS);
    }
}

/* ---------- GPIO: PA0 analog, PA3 LED ---------- */

static void gpio_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = ADC_PIN;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(ADC_PORT, &gpio);

    gpio.Pin = LED_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_PORT, &gpio);
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
}

static void led_set(int on)
{
    HAL_GPIO_WritePin(LED_PORT, LED_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* ---------- ADC1 single conversion, polling ---------- */

static void adc_init(void)
{
    __HAL_RCC_ADC1_CLK_ENABLE();

    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4; /* APB2=84 MHz → ADC clk ~21 MHz */
    hadc1.Init.Resolution = ADC_RESOLUTION_12B;
    hadc1.Init.ScanConvMode = DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1;
    hadc1.Init.DMAContinuousRequests = DISABLE;
    hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    ADC_ChannelConfTypeDef ch = {0};
    ch.Channel = ADC_CHANNEL;
    ch.Rank = 1;
    ch.SamplingTime = ADC_SAMPLETIME_84CYCLES; /* pot is slow; longer sample = quieter */
    if (HAL_ADC_ConfigChannel(&hadc1, &ch) != HAL_OK) {
        Error_Handler();
    }
}

static uint16_t adc_read(void)
{
    if (HAL_ADC_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }
    if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK) {
        Error_Handler();
    }
    uint16_t value = (uint16_t)HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return value;
}

/* ---------- UART monitor (115200 on USART1 / PA9 TX) ---------- */

static void uart_init(void)
{
    __HAL_RCC_USART1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &gpio);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        Error_Handler();
    }
}

static void uart_print(const char *s)
{
    HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 100);
}

static void uart_print_sample(uint16_t raw)
{
    /* mV = raw * Vref / 4095  (12-bit full scale) */
    uint32_t mv = ((uint32_t)raw * VREF_MV) / 4095U;
    char line[48];
    int n = snprintf(line, sizeof(line), "ADC=%4u  %4lu mV\r\n",
                     (unsigned)raw, (unsigned long)mv);
    if (n > 0) {
        HAL_UART_Transmit(&huart1, (const uint8_t *)line, (uint16_t)n, 100);
    }
}

/* ---------- Clock: HSI 16 MHz → PLL → 84 MHz ---------- */

static void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM = 16;
    osc.PLL.PLLN = 336;
    osc.PLL.PLLP = RCC_PLLP_DIV4; /* 84 MHz */
    osc.PLL.PLLQ = 7;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        while (1) {
        }
    }

    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                  | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) {
        while (1) {
        }
    }
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void Error_Handler(void)
{
    __disable_irq();
    while (1) {
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;
}
#endif
