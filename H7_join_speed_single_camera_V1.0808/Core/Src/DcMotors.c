/*
 * DcMotors.c - Final Version: Position Control + 135° Bending Limit 
 *              + 0.3s Confirm + Synchronized M1/M2 Move + Power-on Zero Record
 * Created on: Jun 3, 2024
 * Author: Bunny (Modified by Grok)
 */
#include "main.h"
#include "DcMotors.h"
#include "printf.h"
#include "ad.h"
#include "joy.h"
#include <stdlib.h>

xMotors M1;
xMotors M2;

uint32_t whole_dis = 0;
uint32_t Inspire_buf = 0;
uint8_t Inspire_flag = 0;

uint16_t motor_homeing_n = 0;
uint16_t distal_homeing_n;
uint8_t button_home_flag = 0;
uint16_t button_home_time = 0;

float distal_rotating_angle = 0;
float distal_bending_circle = 0;
uint8_t distal_status = 0;

uint8_t distal_rotating_en = 0;
uint8_t distal_bending_en = 0;

// 上电零位记录
int64_t M1_zero_pos = 0;
int64_t M2_zero_pos = 0;
uint8_t zero_pos_recorded = 0;

// ==================== 新增功能相关变量 ====================
float target_rotating_angle = 0;
float target_bending_circle = 0;
uint8_t move_confirmed = 0;
uint32_t joystick_stable_time = 0;
float last_joy_a = 0;
float last_joy_r = 0;

#define MAX_BENDING_CIRCLE 6.0f     // 对应135°最大弯曲角
// ========================================================

void xM_init(xMotors *xM)
{
    xM->overflow = 0;
    xM->enc_now_total = 0;
    xM->enc_now_total_last = 0;
    xM->enc_Target = 0;
    xM->enc_Difference = 0;
    xM->busy = 0;
    xM->rpm_Target = 0;
    xM->PWM = 0;
    xM->state = 0;
}

void motor_init(void)
{
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, PWM_val_stop);
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, PWM_val_stop);
    HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2);

    __HAL_TIM_CLEAR_IT(&htim1, TIM_IT_UPDATE);
    __HAL_TIM_CLEAR_IT(&htim2, TIM_IT_UPDATE);
    HAL_TIM_Encoder_Start(&htim1, TIM_CHANNEL_1 | TIM_CHANNEL_2);
    HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_1 | TIM_CHANNEL_2);
    HAL_TIM_Base_Start_IT(&htim1);
    HAL_TIM_Base_Start_IT(&htim2);

    M1.GPIOx = M1_DIR_OUT_GPIO_Port;
    M1.GPIO_Pin = M1_DIR_OUT_Pin;
    M1.PWM_CHANNEL = TIM_CHANNEL_1;
    M1_enc = 0;

    M2.GPIOx = M2_DIR_OUT_GPIO_Port;
    M2.GPIO_Pin = M2_DIR_OUT_Pin;
    M2.PWM_CHANNEL = TIM_CHANNEL_2;
    M2_enc = 0;

    xM_init(&M1);
    xM_init(&M2);

    __HAL_TIM_SET_COUNTER(&htim1, enc_default);
    __HAL_TIM_SET_COUNTER(&htim2, enc_default);

    // 上电记录当前机械零位
    M1_zero_pos = M1.enc_now_total;
    M2_zero_pos = M2.enc_now_total;
    zero_pos_recorded = 1;

    printf1("=== Power-on Zero Position Recorded ===\r\n");
    printf1("M1_zero = %lld, M2_zero = %lld\r\n", M1_zero_pos, M2_zero_pos);

    distal_rotating_angle = 0;
    distal_bending_circle = 0;
    distal_rotating_en = 0;
    distal_bending_en = 0;

    M1.rpm_max_Target = Mx_rpm_max;
    M2.rpm_max_Target = Mx_rpm_max;

    M1.mode = 2;
    M2.mode = 2;
    M1.error = 0;
    M2.error = 0;

    PID_param_init(&M1.pid_speed, 0.1, 2.5, 0.1);
    PID_param_init(&M2.pid_speed, 0.1, 2.5, 0.1);
    PID_param_init(&M1.pid_position, 0.2, 0.015, 5);
    PID_param_init(&M2.pid_position, 0.2, 0.015, 5);
}

void motor_run(void)
{
    if (motor_homeing_n) {
        motor_homeing();
        return;
    }

    if (!(M1.error || M2.error)) {
        if (joy_button) {
            if (button_home_time < 5000) button_home_time++;

            if (button_home_time == 5000) {
                __set_FAULTMASK(1);
                NVIC_SystemReset();
            }
            else if (button_home_time >= 300) {
                if (zero_pos_recorded) {
                    M1.enc_Target = M1_zero_pos;
                    M2.enc_Target = M2_zero_pos;
                    M1.mode = 1;
                    M2.mode = 1;
                    printf1("Returning to power-on zero position.\r\n");
                }
            }
        }
        else {
            if (button_home_flag && M1.busy == 0 && M2.busy == 0) {
                button_home_flag = 0;
            }
            button_home_time = 0;

            // ==================== 0.3秒确认 + 同步移动逻辑 ====================
            if (joy_en) {
                if (fabs(joy_a - last_joy_a) < 8 && fabs(joy_r - last_joy_r) < 80) {
                    joystick_stable_time++;
                } else {
                    joystick_stable_time = 0;
                    last_joy_a = joy_a;
                    last_joy_r = joy_r;
                    move_confirmed = 0;
                }

                if (joystick_stable_time >= 300 && !move_confirmed) {
                    target_rotating_angle = distal_rotating_angle + (joy_a * 0.3f);
                    target_bending_circle = distal_bending_circle_n * (last_joy_r / (float)joy_rMax);

                    if (target_bending_circle > MAX_BENDING_CIRCLE) target_bending_circle = MAX_BENDING_CIRCLE;
                    if (target_bending_circle < -MAX_BENDING_CIRCLE) target_bending_circle = -MAX_BENDING_CIRCLE;

                    move_confirmed = 1;
                    printf1("Target confirmed! Rot=%.1f, Bend=%.2f\r\n", 
                            target_rotating_angle, target_bending_circle);
                }

                if (!move_confirmed) {
                    M1.mode = 2;
                    M2.mode = 2;
                    distal_rotating(joy_a);
                    distal_bending(joy_a, joy_r, joy_rMax);
                    distal_status = 1;
                }
            } 
            else {
                joystick_stable_time = 0;
                move_confirmed = 0;

                if (distal_status) {
                    distal_status = 0;
                    distal_rotating_angle = -distal_rotating_angle_now;
                    distal_bending_circle = distal_bending_circle_now;
                }
            }
            // ============================================================
        }
    }
}

void motor_run_speed_50ms(xMotors *Mx)
{
    uint16_t PWM;
    Mx->pid_speed.target_val = Mx->rpm_Target;
    addPID_realize(&(Mx->pid_speed), Mx->rpm);
    Mx->PWM = Mx->pid_speed.output_val;

    if (Mx->PWM > PWM_val_max) Mx->PWM = PWM_val_max;
    else if (Mx->PWM < -PWM_val_max) Mx->PWM = -PWM_val_max;

    if (Mx->rpm_Target == 0) {
        Mx->PWM = 0;
        __HAL_TIM_SetCompare(&M1234_tim, Mx->PWM_CHANNEL, PWM_val_stop);
    }
    else {
        if (Mx->PWM > 0)
            HAL_GPIO_WritePin(Mx->GPIOx, Mx->GPIO_Pin, GPIO_PIN_RESET);
        else
            HAL_GPIO_WritePin(Mx->GPIOx, Mx->GPIO_Pin, GPIO_PIN_SET);

        PWM = abs((int16_t)Mx->PWM);
        __HAL_TIM_SetCompare(&M1234_tim, Mx->PWM_CHANNEL, PWM);
    }
}

void motor_position(xMotors *Mx, int16_t speed)
{
    Mx->enc_Difference = Mx->enc_now_total - Mx->enc_Target;
    Mx->pid_position.target_val = 0;
    PosionPID_realize(&(Mx->pid_position), Mx->enc_Difference);
    Mx->rpm_Target = Mx->pid_position.output_val;

    if (Mx->rpm_Target > speed) Mx->rpm_Target = speed;
    else if (Mx->rpm_Target < -speed) Mx->rpm_Target = -speed;

    if (labs(Mx->enc_Difference) > 150) Mx->busy = 200;
    else if (Mx->busy) Mx->busy--;
}

void motor_run_position(void)
{
    float joy_speed = 1.0 - 0.7 * JOY_S / AD_max;

    if (move_confirmed) {
        // ==================== M1/M2 时间同步运动 ====================
        float m1_target = (target_rotating_angle * distal_rotating_b) + 
                          (target_bending_circle * rotating_circle_64);
        float m2_target = target_rotating_angle * distal_rotating_b;

        float m1_delta = m1_target - M1.enc_now_total;
        float m2_delta = m2_target - M2.enc_now_total;

        float m1_max_speed = joy_speed * Mx_rpm_max;
        if (m1_max_speed < 20) m1_max_speed = 20;

        float move_time_sec = fabs(m1_delta) / (m1_max_speed * 16.67f);

        float m2_max_speed = 0;
        if (move_time_sec > 0.05f) {
            m2_max_speed = fabs(m2_delta) / move_time_sec / 16.67f;
        }

        M1.rpm_max_Target = m1_max_speed;
        M2.rpm_max_Target = m2_max_speed;

        M1.enc_Target = m1_target;
        M2.enc_Target = m2_target;

        M1.mode = 2;
        M2.mode = 2;

        if (fabs(M1.enc_now_total - M1.enc_Target) < 40 && 
            fabs(M2.enc_now_total - M2.enc_Target) < 40) {
            move_confirmed = 0;
            printf1("Synchronized move completed.\r\n");
        }
    } 
    else {
        // 正常位置控制 + 最大弯曲限制
        if (distal_bending_circle > MAX_BENDING_CIRCLE) distal_bending_circle = MAX_BENDING_CIRCLE;
        if (distal_bending_circle < -MAX_BENDING_CIRCLE) distal_bending_circle = -MAX_BENDING_CIRCLE;

        if (M1.mode >= 2)
            M1.enc_Target = (distal_rotating_angle * distal_rotating_b) + 
                            (distal_bending_circle * rotating_circle_64);

        if (M2.mode >= 2)
            M2.enc_Target = distal_rotating_angle * distal_rotating_b;

        M1.rpm_max_Target = 0.1 + (0.5 + 0.4) * joy_speed * M1.speed * Mx_rpm_max;
        M2.rpm_max_Target = 0.1 + (0.5 * joy_speed) * Mx_rpm_max;
    }

    motor_position(&M1, M1.rpm_max_Target);
    motor_position(&M2, M2.rpm_max_Target);
}

void current_errror(void)
{
    if (M1.current >= 110) M1.error = 1;
    if (M2.current >= 110) M2.error = 1;

    if (M1.error == 1 || M2.error == 1) {
        M1.rpm_Target = 0;
        M2.rpm_Target = 0;
        M1.mode = 0;
        M2.mode = 0;
    }
}

void enc_errror(void)
{
    if (M1.PWM >= 1000 && M1.rpm <= 5) M1.error = 2;
    if (M2.PWM >= 1000 && M2.rpm <= 5) M2.error = 2;

    if (M1.error == 2 || M2.error == 2) {
        M1.rpm_Target = 0;
        M2.rpm_Target = 0;
        M1.mode = 0;
        M2.mode = 0;
    }
}

void distal_rotating(float angle)
{
    float rotating_angle_buf;
    float distal_rotating_angle_vangle;
    float distal_rotating_angle_target;

    distal_rotating_angle_target = fmod(distal_rotating_angle, 360);
    if (distal_rotating_angle_target < 0) 
        distal_rotating_angle_target = 360 + distal_rotating_angle_target;

    distal_rotating_angle_vangle = 360 - angle - distal_rotating_angle_target;

    if (distal_rotating_angle_vangle < -180) 
        distal_rotating_angle_vangle += 360;
    else if (distal_rotating_angle_vangle > 180) 
        distal_rotating_angle_vangle -= 360;

    rotating_angle_buf = distal_rotating_angle + distal_rotating_angle_vangle;

    if (rotating_angle_buf >= -rotating_cir_limit * A2PI && rotating_angle_buf <= rotating_cir_limit * A2PI) {
        distal_rotating_angle = rotating_angle_buf;
        distal_rotating_en = 1;
    }
}

void distal_bending(float angle, float R, uint16_t Rmax)
{
    distal_bending_circle = distal_bending_circle_n * (R / (float)Rmax);

    // 最大弯曲限制（135度保护）
    if (distal_bending_circle > MAX_BENDING_CIRCLE) 
        distal_bending_circle = MAX_BENDING_CIRCLE;
    if (distal_bending_circle < -MAX_BENDING_CIRCLE) 
        distal_bending_circle = -MAX_BENDING_CIRCLE;
}

void motor_homeing(void)
{
    static uint16_t AD_min[1];
    static int64_t enc_buf[4];

    if (motor_homeing_n == 1) {
        motor_homeing_n = 2;
        distal_homeing_n = 1;
    }
    else if (distal_homeing_n == 0) {
        motor_homeing_n = 0;
    }

    switch (distal_homeing_n) {
        case 1:
            M1_enc = 0;
            xM_init(&M1);
            __HAL_TIM_SET_COUNTER(&htim1, enc_default);
            distal_homeing_n++;
            break;
        case 2:
            M1.mode = 0;
            M1.rpm_Target = Mx_rpm_mid;
            M1.state = 3;
            distal_homeing_n++;
            break;
        case 3:
            if (M1.state == 1) M1.rpm_Target = 0;
            distal_homeing_n++;
            break;
        case 4:
            M1.enc_Target = M1.enc_now_total;
            M1.enc_Target -= distal_b_init_compensation;
            M1.busy = 500;
            M1.rpm_max_Target = Mx_rpm_max;
            M1.mode = 1;
            distal_homeing_n++;
            break;
        case 5:
            if (M1.busy == 0) distal_homeing_n++;
            break;
        case 6:
            M1.mode = 3;
            M1_enc = 0;
            xM_init(&M1);
            __HAL_TIM_SET_COUNTER(&htim1, enc_default);
            distal_homeing_n = 15;
            break;
        case 7:
            AD_min[0] = 0xFFFF;
            M1.rpm_max_Target = Mx_homeing_speed;
            M2.rpm_max_Target = Mx_homeing_speed;
            distal_rotating_angle += 180;
            distal_rotating_en = 1;
            M1.mode = 2;
            M2.mode = 2;
            distal_homeing_n++;
            break;
        case 8:
            if (AD_min[0] > diatal_rotating_AD) {
                enc_buf[0] = M2.enc_now_total + distal_p_init_compensation * distal_rotating_b;
                enc_buf[1] = M1.enc_now_total + distal_p_init_compensation * distal_rotating_b;
                AD_min[0] = diatal_rotating_AD;
            }
            if (distal_rotating_en == 0) distal_homeing_n++;
            break;
        case 9:
            distal_rotating_angle -= 360;
            distal_rotating_en = 1;
            M1.mode = 2;
            M2.mode = 2;
            distal_homeing_n++;
            break;
        case 10:
            if (AD_min[0] > diatal_rotating_AD) {
                enc_buf[0] = M2.enc_now_total + distal_p_init_compensation * distal_rotating_b;
                enc_buf[1] = M1.enc_now_total + distal_p_init_compensation * distal_rotating_b;
                AD_min[0] = diatal_rotating_AD;
            }
            if (distal_rotating_en == 0) distal_homeing_n++;
            break;
        case 11:
            M1.mode = 1;
            M2.mode = 1;
            M2.enc_Target = enc_buf[0];
            M1.enc_Target = enc_buf[1];
            distal_homeing_n++;
            break;
        case 12:
            if (M1.busy == 0 && M2.busy == 0) distal_homeing_n++;
            break;
        case 13:
            M1.mode = 2;
            M2.mode = 2;
            distal_rotating_angle = 0;
            M1.rpm_max_Target = Mx_rpm_mid;
            M2.rpm_max_Target = Mx_rpm_mid;
            M1_enc = 0;
            M2_enc = 0;
            xM_init(&M1);
            __HAL_TIM_SET_COUNTER(&htim1, enc_default);
            xM_init(&M2);
            __HAL_TIM_SET_COUNTER(&htim2, enc_default);
            distal_homeing_n++;
            break;
        case 14:
            distal_bending_circle = -1;
            distal_homeing_n++;
            break;
        case 15:
            if (M1.busy == 0 && M2.busy == 0) distal_homeing_n++;
            break;
        case 16:
            distal_bending_circle = 0;
            distal_homeing_n++;
            break;
        case 17:
            if (M1.busy == 0 && M2.busy == 0) distal_homeing_n++;
            break;
        case 18:
            M1.mode = 3;
            M2.mode = 3;
            distal_homeing_n = 0;
            break;
    }
}

void UART_DRV_DMA_SendCmd(uint8_t board_id, int16_t cmd, int16_t val)
{
    uint8_t i = 0;
    uint8_t checksum = 0;
    uint16_t send_num = 0;

    xUSART2.TransmitTemp[0] = FRAME_HEAD1_DRV;
    xUSART2.TransmitTemp[1] = FRAME_HEAD2_DRV;
    xUSART2.TransmitTemp[3] = board_id;

    switch (cmd) {
        case CMD_SEEKPOS:
            send_num = 9;
            xUSART2.TransmitTemp[2] = send_num - 5;
            xUSART2.TransmitTemp[4] = CMD_WR_NR;
            xUSART2.TransmitTemp[5] = TAG_POSITION_2B;
            xUSART2.TransmitTemp[6] = (val & 0xFF);
            xUSART2.TransmitTemp[7] = ((val >> 8) & 0xFF);
            break;
        case CMD_SEEKPOS_SERVO:
            send_num = 9;
            xUSART2.TransmitTemp[2] = send_num - 5;
            xUSART2.TransmitTemp[4] = CMD_WR_SERVO_NR;
            xUSART2.TransmitTemp[5] = TAG_POSITION_2B;
            xUSART2.TransmitTemp[6] = (val & 0xFF);
            xUSART2.TransmitTemp[7] = ((val >> 8) & 0xFF);
            break;
        case CMD_READ_CURPOS:
            send_num = 8;
            xUSART2.TransmitTemp[2] = send_num - 5;
            xUSART2.TransmitTemp[4] = CMD_MC;
            xUSART2.TransmitTemp[5] = 0;
            xUSART2.TransmitTemp[6] = CMD_MOTOR_BIT;
            break;
        case CMD_POSHOLD:
            send_num = 8;
            xUSART2.TransmitTemp[2] = send_num - 5;
            xUSART2.TransmitTemp[4] = CMD_MC;
            xUSART2.TransmitTemp[5] = 0;
            xUSART2.TransmitTemp[6] = CMD_MOTOR_POS_HOLD;
            break;
        case CMD_MOTORRUN:
            send_num = 8;
            xUSART2.TransmitTemp[2] = send_num - 5;
            xUSART2.TransmitTemp[4] = CMD_MC;
            xUSART2.TransmitTemp[5] = 0;
            xUSART2.TransmitTemp[6] = CMD_MOTOR_RUN;
            break;
        default:
            return;
    }

    for (i = 2; i < (send_num - 1); i++) {
        checksum += xUSART2.TransmitTemp[i];
    }
    xUSART2.TransmitTemp[send_num - 1] = checksum & 0xFF;

    HAL_UART_Transmit_DMA(&huart2, (uint8_t*)xUSART2.TransmitTemp, send_num);
}