/**
  ******************************************************************************
  * @file    board.h
  * @brief   板级引脚与参数（项目 27 · 断网恐龙自动跳）
  *
  * 接线：
  *   光敏模块 AO   -> PA4   （ADC1_IN4，贴屏幕检测暗块）
  *   舵机 橙线     -> PA0   （TIM2_CH1，50Hz PWM，敲空格）
  *   编码器 A/B/C  -> PA1/PA2/GND（调按压延时）
  *   触摸 OUT      -> PA3   （手动敲一次 / 长按清零）
  *   OLED SCL/SDA  -> PB10/PB11
  *   蜂鸣器 IN     -> PB5   （可选，触发提示）
  ******************************************************************************
  */
#ifndef BOARD_H
#define BOARD_H

#include "main.h"

/* ---------------------------- 舵机（敲空格） ---------------------------- */
#define SERVO_TIM_CHANNEL       TIM_CHANNEL_1
#define SERVO_PULSE_MIN_US      500u
#define SERVO_PULSE_MAX_US      2500u
#define SERVO_ANGLE_MAX         180u
#define SERVO_REST_ANGLE        95u     /* 静止：杆离键 5mm（方向反了，改成大角度） */
#define SERVO_PRESS_ANGLE       5u      /* 按下：压住空格（幅度 90°） */
#define SERVO_HOLD_MS           80u     /* 按压保持时间 */

/* ---------------------------- 光敏（贴屏） ---------------------------- */
#define LDR_ADC_CHANNEL         ADC_CHANNEL_4   /* PA4 */
#define LDR_TRIGGER_DELTA       450u            /* 比白底高多少算暗块（300 会误触，退回 450） */
#define LDR_RELEASE_DELTA       150u            /* 回落多少算离开 */
#define LDR_DEBOUNCE            2u              /* 连续几次确认 */

/* ---------------------------- 编码器（调延时） ---------------------------- */
#define ENC_A_PORT              GPIOA
#define ENC_A_PIN               GPIO_PIN_1
#define ENC_B_PORT              GPIOA
#define ENC_B_PIN               GPIO_PIN_2
#define ENC_COUNTS_PER_STEP     4
#define ENC_REVERSE             0

/* ---------------------------- 触摸 ---------------------------- */
#define TOUCH_PORT              GPIOA
#define TOUCH_PIN               GPIO_PIN_3
#define TOUCH_ACTIVE_LEVEL      GPIO_PIN_SET

/* ---------------------------- 蜂鸣器 ---------------------------- */
#define BUZZER_PORT             GPIOB
#define BUZZER_PIN              GPIO_PIN_5
#define BUZZER_ON_LEVEL         GPIO_PIN_RESET
#define BUZZER_OFF_LEVEL        ((BUZZER_ON_LEVEL == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET)

/* ---------------------------- LED ---------------------------- */
#define LED_PORT                GPIOC
#define LED_PIN                 GPIO_PIN_13
#define LED_ON_LEVEL            GPIO_PIN_RESET
#define LED_OFF_LEVEL           ((LED_ON_LEVEL == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET)

/* ---------------------------- 参数 ---------------------------- */
#define APP_DELAY_DEFAULT       120u    /* 检测到暗块后多久敲空格（ms） */
#define APP_DELAY_STEP          10u
#define APP_DELAY_MAX           300u
#define APP_COOLDOWN_MS         250u    /* 两次跳跃最小间隔 */

#endif /* BOARD_H */
