/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body (Simplified: Only Distal M1/M2)
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "bdma.h"
#include "dma.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdlib.h>
#include "printf.h"
#include "ad.h"
#include "DcMotors.h"
#include "joy.h"
#include "vofa.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void PeriphCommonClock_Config(void);
/* USER CODE BEGIN PFP */
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    static uint32_t htim6_i = 0;
    static uint32_t htim7_i = 0;

    if (htim == (&htim1)) {
        __HAL_TIM_SET_COUNTER(&htim1, enc_default);
        if (__HAL_TIM_IS_TIM_COUNTING_DOWN(&htim1)) M1.overflow--;
        else M1.overflow++;
    }
    else if (htim == (&htim2)) {
        __HAL_TIM_SET_COUNTER(&htim2, enc_default);
        if (__HAL_TIM_IS_TIM_COUNTING_DOWN(&htim2)) M2.overflow--;
        else M2.overflow++;
    }
    else if (htim->Instance == htim6.Instance) {  // 0.1ms
        M1.enc_now_total = (int64_t)M1.overflow * overflow_enc + M1_enc - enc_default;
        M2.enc_now_total = (int64_t)M2.overflow * overflow_enc + M2_enc - enc_default;

        if (htim6_i % 500 == 0) {  // 50ms
            M1.enc_now_speed = (M1.enc_now_total - M1.enc_now_total_last);
            M2.enc_now_speed = (M2.enc_now_total - M2.enc_now_total_last);

            M1.rpm = M1_rpm;
            M2.rpm = M2_rpm;

            M1.enc_now_total_last = M1.enc_now_total;
            M2.enc_now_total_last = M2.enc_now_total;

            motor_run_speed_50ms(&M1);
            motor_run_speed_50ms(&M2);
        }

        if (htim6_i++ >= 50000 - 1) htim6_i = 0;
    }
    else if (htim->Instance == htim7.Instance) {  // 1ms
        M1.current = M1.current * 0.9 + M1_current * 0.1;
        M2.current = M2.current * 0.9 + M2_current * 0.1;

        joy_xy(JOY_X, JOY_Y);
        motor_run();

        if (!motor_homeing_n) {
            // current_errror();
            // enc_errror();
        }

        motor_run_position();

        // 只保留 Distal 的使能清除
        if (distal_rotating_en && M2.busy == 0) distal_rotating_en = 0;
        else if (distal_bending_en && M1.busy == 0) distal_bending_en = 0;
        if (labs(labs(M1.enc_now_total - M1.enc_Target) - labs(M2.enc_now_total - M2.enc_Target) / 4) < 10)
            distal_bending_en = 0;

        if (M1.mode == 0) {
            if (M1.state == 1 && M1.rpm_Target > 0) M1.state = 0;
            else if (M1.current > 150 && M1.rpm_Target > 0) M1.state = 1;
            else if (M1.state == 1 && M1.rpm_Target > 0) M1.rpm_Target = 0;
        }

        if (htim7_i % 25 == 0 && !motor_homeing_n) {
            if (Inspire_flag == 0) {
                whole_dis = interval_Inspire_Motor - interval_Inspire_Motor * Ins / AD_max;
                if (whole_dis > interval_Inspire_Motor) whole_dis = interval_Inspire_Motor;
                else if (whole_dis < 0) whole_dis = 0;
                if (Inspire_buf != whole_dis) {
                    Inspire_buf = whole_dis;
                }
            }
            UART_DRV_DMA_SendCmd(0x01, CMD_SEEKPOS_SERVO, Min_Inspire_Motor + Inspire_buf);
        }

        if (htim7_i % printf_cnt_time == 0) {
            if (printf_cnt <= 10) printf_cnt++;
        }
        if (htim7_i % 1000 == 0) {
            printf_time++;
        }
        if (htim7_i % 100 == 0) {
            if (M1.error || M2.error) {
                HAL_GPIO_WritePin(LED0_GPIO_Port, LED0_Pin, GPIO_PIN_RESET);
                HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, GPIO_PIN_RESET);
            }
            else {
                HAL_GPIO_TogglePin(LED0_GPIO_Port, LED0_Pin);
                HAL_GPIO_TogglePin(LED1_GPIO_Port, LED1_Pin);
            }
        }

        if (htim7_i++ >= 1000 - 1) htim7_i = 0;
    }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
    /* USER CODE BEGIN 1 */
    uint8_t i;
    /* USER CODE END 1 */

    /* MCU Configuration--------------------------------------------------------*/
    HAL_Init();

    /* USER CODE BEGIN Init */
    /* USER CODE END Init */

    /* Configure the system clock */
    SystemClock_Config();

    /* Configure the peripherals common clocks */
    PeriphCommonClock_Config();

    /* USER CODE BEGIN SysInit */
    /* USER CODE END SysInit */

    /* Initialize all configured peripherals */
    MX_GPIO_Init();
    MX_DMA_Init();
    MX_BDMA_Init();
    MX_ADC2_Init();
    MX_ADC1_Init();
    MX_ADC3_Init();
    MX_TIM1_Init();
    MX_TIM2_Init();
    MX_TIM4_Init();     // 只保留需要的 TIM
    MX_TIM6_Init();
    MX_TIM7_Init();
    MX_TIM15_Init();
    MX_USART1_UART_Init();
    MX_USART2_UART_Init();
    MX_USART3_UART_Init();

    /* USER CODE BEGIN 2 */
    printf_init();
    adc_init();
    motor_init();

    __HAL_TIM_CLEAR_IT(&htim6, TIM_IT_UPDATE);
    __HAL_TIM_CLEAR_IT(&htim7, TIM_IT_UPDATE);

    HAL_TIM_Base_Start_IT(&htim7);
    HAL_TIM_Base_Start_IT(&htim6);

    motor_homeing_n = 1;
    /* USER CODE END 2 */

    /* Infinite loop */
    /* USER CODE BEGIN WHILE */
    while (1) {
        if (printf_cnt) {
            printf_cnt--;
            printf_mode = 1;

            switch (printf_mode) {
                case 0:
                    printf1("JOY: %d, %d, %d, %f,%d\r\n", joy_x, joy_y, joy_r, joy_a, joy_en);
                    printf1("joy_key  %d   %d    \r\n", joy_key3_button, joy_button);
                    break;
                case 1:
                    printf1("%f %f  \r\n", distal_bending_circle, distal_bending_circle_now);
                    printf1("%d \r\n", distal_status);
                    break;
                case 2:
                    printf1("current:%f,%f \n", M1.current, M2.current);
                    break;
                case 3:
                    printf1("distal_rotating_angle %f ", distal_rotating_angle);
                    printf1("joy_speed %f ", 1 - 0.7 * JOY_S / AD_max);
                    printf1("rpm_max_Target %f ", M1.rpm_max_Target);
                    break;
                case 4:
                    printf1("distal bending_angle:%f, circle:%f angle:%f \r\n",
                            distal_bending_angle_now, distal_bending_circle_now, distal_rotating_angle);
                    break;
                case 5:
                    printf1("AD: ");
                    for (i = 0; i < 7 * 2; i++) {
                        printf1("%d,", *ADC1_data[i]);
                    }
                    printf1("\r\n");
                    break;
                case 6:
                    printf1("%f,%f\r\n", -distal_bending_angle_now, -distal_rotating_angle);
                    break;
                case 7:
                    printf1("distal_homeing_n = %d \r\n", distal_homeing_n);
                    break;
            }
        }
        /* USER CODE END WHILE */

        /* USER CODE BEGIN 3 */
    }
    /* USER CODE END 3 */
}

/* System Clock and Periph Clock Config (保持不变) */
void SystemClock_Config(void) { /* ... 原代码不变 ... */ }
void PeriphCommonClock_Config(void) { /* ... 原代码不变 ... */ }

void Error_Handler(void)
{
    __disable_irq();
    while (1) {}
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) {}
#endif /* USE_FULL_ASSERT */