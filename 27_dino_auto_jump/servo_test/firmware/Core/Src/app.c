/**
  ******************************************************************************
  * @file    app.c
  * @brief   舵机最小测试：PA0 输出 50Hz PWM，0° 和 180° 来回，每秒一次
  *
  * 只依赖 PA0（TIM2_CH1）+ PC13 心跳灯，不初始化 OLED / 触摸 / ADC，
  * 用来单独确认「舵机 + 接线 + 供电」是不是正常。
  ******************************************************************************
  */
#include "app.h"
#include "board.h"
#include "pwm.h"
#include <stdio.h>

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

void app_init(void)
{
  (void)setvbuf(stdout, NULL, _IONBF, 0);

  led_init();
  pwm_init();

  printf("=== Servo test: PA0 TIM2_CH1 50Hz ===\r\n");
  printf("[SYS] HCLK=%lu Hz\r\n", (unsigned long)HAL_RCC_GetHCLKFreq());
  printf("[STEP] 0 -> 90 -> 180 -> 90 -> 0 ...\r\n");
}

void app_task(void)
{
  static const uint8_t seq[] = {0u, 90u, 180u, 90u};
  static uint8_t idx = 0u;
  static uint32_t last = 0u;
  uint32_t now = HAL_GetTick();

  /* 心跳灯 2Hz，证明程序在跑 */
  led_set((now % 500u) < 250u ? 1u : 0u);

  if ((now - last) >= 1000u)
  {
    last = now;
    servo_set_angle(seq[idx]);
    printf("[SERVO] %u deg\r\n", (unsigned int)seq[idx]);
    idx = (uint8_t)((idx + 1u) % (sizeof(seq) / sizeof(seq[0])));
  }

  HAL_Delay(2);
}
