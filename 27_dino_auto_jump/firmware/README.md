# 固件工程说明（STM32CubeIDE）

STM32F103C8T6 · 72MHz · HAL 库 · STM32CubeIDE 2.1.1

## 目录结构

```
firmware/
├─ 27_dino_auto_jump.ioc   # CubeMX 配置（PA0 舵机、PA4 模拟、I2C、USART）
├─ Core/
│  ├─ Inc/
│  │  ├─ board.h        # 引脚、阈值、延时、舵机角度
│  │  ├─ adc.h          # ADC 采集
│  │  ├─ encoder.h      # 编码器解码
│  │  ├─ oled.h / oled_font.h
│  │  └─ app.h
│  ├─ Src/
│  │  ├─ app.c          # 检测 / 触发 / 舵机按压 / 界面
│  │  ├─ adc.c          # ADC1 手工初始化
│  │  ├─ pwm.c          # TIM2_CH1 50Hz
│  │  ├─ encoder.c      # A/B 状态表解码
│  │  ├─ oled.c / oled_font_*.c / retarget.c
│  │  └─ gpio.c / i2c.c / usart.c（CubeMX 生成）
│  └─ Startup/
├─ Drivers/
├─ tools/gen_font.py
└─ STM32F103C8TX_FLASH.ld
```

## 引脚

| 功能 | 引脚 | 说明 |
| :-- | :-- | :-- |
| 光敏 AO | PA4 | ADC1_IN4，模拟输入 |
| 舵机信号 | PA0 | TIM2_CH1，50Hz |
| 编码器 A / B | PA1 / PA2 | 上拉输入 |
| 触摸 OUT | PA3 | 下拉输入，极性自检 |
| 蜂鸣器 IN | PB5 | 低电平触发 |
| OLED SCL / SDA | PB10 / PB11 | I2C2 |
| 调试串口 | PA9 / PA10 | USART1，115200 |
| ST-Link | PA13 / PA14 | SWDIO / SWCLK |

## 关键逻辑

```c
/* 每 2ms 采一次 */
v = adc_read_channel(ADC_CHANNEL_4);

/* 无障碍时慢速跟踪白底基线 */
if (!obstacle) baseline = (baseline * 63 + v) / 64;

/* 比基线高 450，连续 2 次 → 触发 */
if (v > baseline + 450 && ++high_cnt >= 2 && !obstacle) {
    obstacle = 1;
    schedule_press(delay);      /* delay 由编码器调，0~300ms */
}

/* 回落到基线 +150 以内算离开 */
if (v < baseline + 150) { obstacle = 0; high_cnt = 0; }

/* 到点：舵机压下，保持 70ms，回位，冷却 250ms */
```

## 编译 / 烧录

```text
File > Open Projects from File System... -> 选本目录 -> Ctrl+B -> ▶ 烧录
```

已附编译产物：`Debug/27_dino_auto_jump.hex`（可用 STM32CubeProgrammer 直接烧）。

## 字库

中文只提取 13 个字（延时触发次光度状态就绪跳跃）。改提示语后：

```powershell
python tools/gen_font.py --preview docs/ui-preview.png
```

## 串口输出

```text
=== Project 27: Chrome Dino Auto Jump ===
[SYS] HCLK=72000000 Hz
[CFG] delay=120ms trigger=+450 release=+150 hold=70ms
[OLED] ok, I2C2 addr=0x3C
[DELAY] 130ms
[TRIG] #1 delay=130ms raw=2380 base=1389
[MANUAL] press #2
[RESET] count=0, baseline resample
```
