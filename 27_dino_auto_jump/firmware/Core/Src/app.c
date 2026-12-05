/**
  ******************************************************************************
  * @file    app.c
  * @brief   断网恐龙自动跳：光敏贴屏检测暗块 -> 舵机敲空格
  *
  * 检测：光敏贴在屏幕上，白底约 1389，仙人掌经过约 2393（你的实测值）。
  *       固件跟踪白底基线，比基线高 450 就认为是障碍。
  *
  * 交互：
  *   编码器：调「检测到障碍 → 敲空格」的延时（0~300ms，10ms 一档）
  *   触摸短按：手动敲一次空格（测试用）
  *   触摸长按：计数清零、基线重新采样
  ******************************************************************************
  */
#include "app.h"
#include "adc.h"
#include "board.h"
#include "encoder.h"
#include "i2c.h"
#include "oled.h"
#include "pwm.h"
#include <stdio.h>

#define SAMPLE_MS          2u
#define UI_MS              120u
#define BTN_DEBOUNCE_MS    20u
#define BTN_LONG_MS        800u

static uint16_t s_raw;
static uint16_t s_baseline;
static uint8_t  s_obstacle;
static uint8_t  s_high_cnt;

static uint16_t s_count;
static uint16_t s_delay = APP_DELAY_DEFAULT;
static uint32_t s_cooldown_end;
static uint32_t s_dev_since;
static uint32_t s_press_at;
static uint32_t s_release_at;
static uint8_t  s_jumping;

static uint32_t s_last_sample;
static uint32_t s_last_ui;
static uint32_t s_beep_until;

static uint8_t  s_touch_level;
static uint8_t  s_touch_raw;
static uint32_t s_touch_raw_tick;
static uint32_t s_touch_press_tick;
static uint8_t  s_touch_long_fired;
static uint8_t  s_touch_active_level = TOUCH_ACTIVE_LEVEL;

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

static void buzzer_set(uint8_t on)
{
  HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN,
                    (on != 0u) ? BUZZER_ON_LEVEL : BUZZER_OFF_LEVEL);
}

static void buzzer_task(void)
{
  buzzer_set((HAL_GetTick() < s_beep_until) ? 1u : 0u);
}

static void beep(uint32_t ms)
{
  s_beep_until = HAL_GetTick() + ms;
}

/* ------------------------------ 动作 ------------------------------ */

static void schedule_press(uint32_t delay_ms)
{
  s_press_at = HAL_GetTick() + delay_ms;
}

static void press_task(void)
{
  uint32_t now = HAL_GetTick();

  if ((s_press_at != 0u) && (now >= s_press_at))
  {
    s_press_at = 0u;
    s_jumping = 1;
    servo_set_angle(SERVO_PRESS_ANGLE);
    s_release_at = now + SERVO_HOLD_MS;
  }

  if ((s_release_at != 0u) && (now >= s_release_at))
  {
    s_release_at = 0u;
    servo_set_angle(SERVO_REST_ANGLE);
    s_jumping = 0;
    s_cooldown_end = now + APP_COOLDOWN_MS;
  }
}

/* ------------------------------ 检测 ------------------------------ */

static void ldr_task(void)
{
  uint32_t now = HAL_GetTick();
  uint16_t v;

  if ((now - s_last_sample) < SAMPLE_MS)
  {
    return;
  }
  s_last_sample = now;

  v = adc_read_channel(LDR_ADC_CHANNEL);
  s_raw = v;

  if (s_baseline == 0u)
  {
    s_baseline = v;
    return;
  }

  if (s_obstacle == 0u)
  {
    /* 只在没有障碍时跟踪白底基线，避免被暗块拉高 */
    s_baseline = (uint16_t)(((uint32_t)s_baseline * 63u + v) / 64u);
  }

  /* 有符号偏差：白天仙人掌变“暗”（值变大），黑夜模式整体反色后变“亮”（值变小），
     所以用绝对值判断，白天/黑夜都能触发。 */
  {
    int16_t  dev = (int16_t)v - (int16_t)s_baseline;
    uint16_t adev = (uint16_t)((dev < 0) ? -dev : dev);

    if (adev > LDR_TRIGGER_DELTA)
    {
      if (s_dev_since == 0u)
      {
        s_dev_since = now;
      }

      /* 偏差持续 500ms 以上：不是仙人掌，是白天/黑夜切换，直接重设基线 */
      if ((now - s_dev_since) > 500u)
      {
        s_baseline = v;
        s_dev_since = 0u;
        s_obstacle = 0u;
        s_high_cnt = 0u;
        printf("[CAL] global brightness -> base=%u\r\n", (unsigned int)v);
        return;
      }

      if (s_high_cnt < 250u)
      {
        s_high_cnt++;
      }
      if ((s_high_cnt >= LDR_DEBOUNCE) && (s_obstacle == 0u))
      {
        s_obstacle = 1u;
        s_high_cnt = 0u;

        if ((s_press_at == 0u) && (now >= s_cooldown_end))
        {
          s_count++;
          schedule_press(s_delay);
          printf("[TRIG] #%u delay=%ums raw=%u base=%u\r\n",
                 (unsigned int)s_count, (unsigned int)s_delay,
                 (unsigned int)v, (unsigned int)s_baseline);
        }
      }
    }
    else
    {
      s_dev_since = 0u;
      if (adev < LDR_RELEASE_DELTA)
      {
        s_obstacle = 0u;
        s_high_cnt = 0u;
      }
    }
  }
}

/* ------------------------------ 编码器 ------------------------------ */

static void encoder_apply(int8_t dir)
{
  int16_t d = (int16_t)s_delay + (int16_t)dir * (int16_t)APP_DELAY_STEP;

  if (d < 0)
  {
    d = 0;
  }
  if (d > (int16_t)APP_DELAY_MAX)
  {
    d = (int16_t)APP_DELAY_MAX;
  }
  if ((uint16_t)d != s_delay)
  {
    s_delay = (uint16_t)d;
    printf("[DELAY] %ums\r\n", (unsigned int)s_delay);
  }
}

/* ------------------------------ 触摸 ------------------------------ */

static void on_short_press(void)
{
  s_count++;
  schedule_press(0u);
  beep(40);
  printf("[MANUAL] press #%u\r\n", (unsigned int)s_count);
}

static void on_long_press(void)
{
  s_count = 0u;
  s_baseline = 0u;
  s_obstacle = 0u;
  s_high_cnt = 0u;
  beep(150);
  printf("[RESET] count=0, baseline resample\r\n");
}

static void button_poll(void)
{
  uint32_t now = HAL_GetTick();
  uint8_t raw = (HAL_GPIO_ReadPin(TOUCH_PORT, TOUCH_PIN) == s_touch_active_level) ? 1u : 0u;

  if (raw != s_touch_raw)
  {
    s_touch_raw = raw;
    s_touch_raw_tick = now;
  }

  if (((now - s_touch_raw_tick) >= BTN_DEBOUNCE_MS) && (raw != s_touch_level))
  {
    s_touch_level = raw;
    if (s_touch_level != 0u)
    {
      s_touch_press_tick = now;
      s_touch_long_fired = 0;
    }
    else if ((s_touch_long_fired == 0u) && ((now - s_touch_press_tick) < BTN_LONG_MS))
    {
      on_short_press();
    }
    else
    {
      /* 长按已在按下期间处理 */
    }
  }

  if ((s_touch_level != 0u) && (s_touch_long_fired == 0u) &&
      ((now - s_touch_press_tick) >= BTN_LONG_MS))
  {
    s_touch_long_fired = 1;
    on_long_press();
  }
}

/* ------------------------------ 显示 ------------------------------ */

static void render(void)
{
  char buf[20];

  oled_clear();

  oled_draw_text(0, 0, "延时");
  (void)snprintf(buf, sizeof(buf), "%ums", (unsigned int)s_delay);
  oled_draw_text(40, 0, buf);

  oled_draw_text(0, 16, "触发");
  (void)snprintf(buf, sizeof(buf), "%u次", (unsigned int)s_count);
  oled_draw_text(40, 16, buf);

  oled_draw_text(0, 32, "光度");
  (void)snprintf(buf, sizeof(buf), "%u", (unsigned int)s_raw);
  oled_draw_text(40, 32, buf);

  oled_draw_text(0, 48, "状态");
  oled_draw_text(40, 48, (s_jumping != 0u) ? "跳跃" : "就绪");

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

  if (oled_ready() == 0u)
  {
    (void)oled_init();
    return;
  }
  render();
}

/* ------------------------------ 对外 ------------------------------ */

void app_init(void)
{
  GPIO_InitTypeDef gpio = {0};
  uint32_t high_cnt = 0;
  uint8_t i;

  (void)setvbuf(stdout, NULL, _IONBF, 0);

  led_init();
  buzzer_set(0);

  /* 触摸：下拉 */
  gpio.Pin = TOUCH_PIN;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLDOWN;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(TOUCH_PORT, &gpio);

  /* 光敏 AO：PA4 模拟输入 */
  gpio.Pin = GPIO_PIN_4;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &gpio);

  /* 触摸极性自检（此时别碰触摸板） */
  for (i = 0; i < 50u; i++)
  {
    if (HAL_GPIO_ReadPin(TOUCH_PORT, TOUCH_PIN) == GPIO_PIN_SET)
    {
      high_cnt++;
    }
    HAL_Delay(4);
  }
  s_touch_active_level = (high_cnt >= 40u) ? GPIO_PIN_RESET : GPIO_PIN_SET;

  encoder_init();
  pwm_init();

  /* 上电自检：舵机来回动两下，方便确认接线和供电 */
  servo_set_angle(SERVO_REST_ANGLE);
  HAL_Delay(300);
  servo_set_angle(SERVO_PRESS_ANGLE);
  HAL_Delay(450);
  servo_set_angle(SERVO_REST_ANGLE);
  HAL_Delay(300);
  servo_set_angle(SERVO_PRESS_ANGLE);
  HAL_Delay(450);
  servo_set_angle(SERVO_REST_ANGLE);

  adc_init();

  printf("=== Project 27: Chrome Dino Auto Jump ===\r\n");
  printf("[SYS] HCLK=%lu Hz\r\n", (unsigned long)HAL_RCC_GetHCLKFreq());
  printf("[CFG] delay=%ums trigger=+%u release=+%u hold=%ums\r\n",
         (unsigned int)s_delay, (unsigned int)LDR_TRIGGER_DELTA,
         (unsigned int)LDR_RELEASE_DELTA, (unsigned int)SERVO_HOLD_MS);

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
  int8_t dir;

  led_set((HAL_GetTick() % 1000u) < 500u ? 1u : 0u);

  ldr_task();
  button_poll();

  dir = encoder_poll();
  if (dir != 0)
  {
    encoder_apply(dir);
  }

  press_task();
  buzzer_task();
  ui_task();

  HAL_Delay(1);
}
