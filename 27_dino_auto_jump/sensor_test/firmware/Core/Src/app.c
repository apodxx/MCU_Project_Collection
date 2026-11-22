/**
  ******************************************************************************
  * @file    app.c
  * @brief   光敏电阻贴屏检测测试（项目 27 前置实验）
  *
  * 接线：光敏模块 AO -> PA4（ADC1_IN4），VCC -> 3V3，GND -> GND
  *       OLED：SCL -> PB10，SDA -> PB11（不变）
  *       舵机可以不动，本测试不使用 PA0 的 PWM
  *
  * 屏幕显示：AO 当前原始值 / MIN 窗口最小 / MAX 窗口最大 / DROP 差值
  * 串口 500ms 打印一次，方便直接看数
  ******************************************************************************
  */
#include "app.h"
#include "adc.h"
#include "board.h"
#include "i2c.h"
#include "oled.h"
#include <stdio.h>

#define LDR_ADC_CHANNEL     ADC_CHANNEL_4   /* PA4 */
#define SAMPLE_MS           2u              /* 500Hz 采样，抓瞬时变化 */
#define UI_MS               100u
#define WINDOW_MS           3000u           /* 3 秒统计窗口 */
#define DROP_THRESHOLD      250u            /* 掉多少算“看到了” */

static uint16_t s_raw;
static uint16_t s_win_min;
static uint16_t s_win_max;
static uint8_t  s_hit;

static uint32_t s_last_sample;
static uint32_t s_last_ui;
static uint32_t s_window_start;
static uint32_t s_last_log;

/* ------------------------------ 基础 ------------------------------ */

static void led_set(uint8_t on)
{
  HAL_GPIO_WritePin(LED_PORT, LED_PIN, (on != 0u) ? LED_ON_LEVEL : LED_OFF_LEVEL);
}

static void led_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  gpio.Pin = LED_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_PORT, &gpio);
  led_set(0);
}

static void ldr_pin_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  gpio.Pin = GPIO_PIN_4;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &gpio);
}

/* ------------------------------ 采样 ------------------------------ */

static void sample_task(void)
{
  uint32_t now = HAL_GetTick();
  uint16_t v;

  if ((now - s_last_sample) < SAMPLE_MS)
  {
    return;
  }
  s_last_sample = now;

  v = adc_read_channel(LDR_ADC_CHANNEL);

  if ((now - s_window_start) >= WINDOW_MS)
  {
    s_window_start = now;
    s_win_min = v;
    s_win_max = v;
    s_hit = 0;
  }

  s_raw = v;
  if (v < s_win_min) { s_win_min = v; }
  if (v > s_win_max) { s_win_max = v; }

  /* 相对窗口最大值掉了 250 以上，认为“看到暗块” */
  if ((s_win_max > DROP_THRESHOLD) && ((uint16_t)(s_win_max - v) >= DROP_THRESHOLD))
  {
    s_hit = 1;
  }

  led_set(s_hit);
}

/* ------------------------------ 显示 ------------------------------ */

static void render(void)
{
  char buf[20];
  uint16_t drop = (uint16_t)(s_win_max - s_win_min);

  oled_clear();
  (void)snprintf(buf, sizeof(buf), "AO  %4u", (unsigned int)s_raw);
  oled_draw_text(0, 0, buf);
  (void)snprintf(buf, sizeof(buf), "MIN %4u", (unsigned int)s_win_min);
  oled_draw_text(0, 16, buf);
  (void)snprintf(buf, sizeof(buf), "MAX %4u", (unsigned int)s_win_max);
  oled_draw_text(0, 32, buf);
  (void)snprintf(buf, sizeof(buf), "D %4u %s", (unsigned int)drop, (s_hit != 0u) ? "HIT" : "---");
  oled_draw_text(0, 48, buf);
  oled_flush();
}

static void ui_task(void)
{
  uint32_t now = HAL_GetTick();

  if ((now - s_last_ui) < UI_MS)
  {
    return;
  }
  s_last_ui = now;
  render();

  if ((now - s_last_log) >= 500u)
  {
    s_last_log = now;
    printf("[LDR] ao=%u min=%u max=%u drop=%u %s\r\n",
           (unsigned int)s_raw, (unsigned int)s_win_min, (unsigned int)s_win_max,
           (unsigned int)(s_win_max - s_win_min), (s_hit != 0u) ? "HIT" : "-");
  }
}

/* ------------------------------ 对外 ------------------------------ */

void app_init(void)
{
  (void)setvbuf(stdout, NULL, _IONBF, 0);

  led_init();
  ldr_pin_init();
  adc_init();

  s_window_start = HAL_GetTick();
  s_win_min = 4095u;
  s_win_max = 0u;

  printf("=== LDR screen test: AO -> PA4 (ADC1_IN4) ===\r\n");
  printf("[SYS] HCLK=%lu Hz\r\n", (unsigned long)HAL_RCC_GetHCLKFreq());

  if (oled_init() != 0u)
  {
    printf("[OLED] ok, %s addr=0x%02X\r\n", oled_bus_name(), (unsigned int)oled_i2c_addr());
  }
  else
  {
    printf("[OLED] not found, check VCC/GND/SCL/SDA\r\n");
  }
}

void app_task(void)
{
  sample_task();
  ui_task();
  HAL_Delay(1);
}
