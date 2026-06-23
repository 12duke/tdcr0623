/*
 * DcMotors.h
 * Simplified version: Only M1 and M2 (Distal) + Power-on Zero Record
 * Created on: Jun 3, 2024
 * Author: Bunny (Modified)
 */
#ifndef INC_DCMOTORS_H_
#define INC_DCMOTORS_H_

#include "pid.h"

#define DRV_SEND_QUEUE_LENGTH 256

// DRV Communication Commands
#define CMD_RD 						0x01
#define CMD_WR 						0x02
#define CMD_WR_NR 					0x03
#define CMD_WR_R 					0x21
#define CMD_MC 						0x04
#define CMD_WR_SERVO_NR 			0x19
#define CMD_WR_SERVO_R				0x20
#define TAG_POSITION_2B				0X37

// Electric Cylinder Commands
#define CMD_MOTOR_BIT      			0x22
#define CMD_MOTOR_RUN				0x04
#define CMD_MOTOR_POS_HOLD			0x23
#define CMD_MOTOR_POS_PAUSE			0x14
#define CMD_MOTOR_WRITE_FLASH		0x20
#define CMD_MOTOR_DELETE_FAUSEH		0x1E
#define CMD_MOTOR_SPEED0_STOP		1
#define CMD_SEEKPOS_SERVO 		    5
#define CMD_SEEKPOS 				1
#define CMD_READ_CURPOS 			2
#define CMD_POSHOLD			 		3
#define CMD_MOTORRUN				4

/* USER CODE BEGIN Private defines */
#define FRAME_HEAD1_DRV  			0x55
#define FRAME_HEAD2_DRV  			0xAA

// Inspire Motor (Electric Cylinder)
#define Min_Inspire_Motor 550
#define Max_Inspire_Motor 1650
#define interval_Inspire_Motor (Max_Inspire_Motor - Min_Inspire_Motor)

// Timer & PWM
extern TIM_HandleTypeDef htim1;
extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim4;
extern TIM_HandleTypeDef htim6;
extern TIM_HandleTypeDef htim7;

#define M1234_tim htim4                  // PWM Timer for DC Motors

#define Mx_rpm_max 250
#define Mx_rpm_mid 150
#define Mx_homeing_speed 50

#define enc_default 0x7FFF
#define overflow_enc 0x8000

#define M1_enc __HAL_TIM_GET_COUNTER(&htim1)
#define M2_enc __HAL_TIM_GET_COUNTER(&htim2)

#define sectors 60
#define rotating_cir_limit 0.25

#define time6_minute 20*60
#define Motors_encoder 4
#define Motors_wire 12
#define Reduction_ratio_64 64
#define Gear_A 20
#define Gear_B 17
#define screw 0.5

#define PI 3.14159265
#define API 180
#define A2PI 360

// Distal parameters
#define coefficientd (2.4+2.2)
#define distal_b_init_compensation 5000
#define distal_p_init_compensation -120
#define distal_b_a 130
#define distal_bending_circle_n -6.0

#define distal_maxscope 360*5

#define M1_rpm ( (float)M1.enc_now_speed*time6_minute*Gear_B/Motors_wire/Reduction_ratio_64/Gear_A/Motors_encoder)
#define M2_rpm ( (float)M2.enc_now_speed*time6_minute*Gear_B/Motors_wire/Reduction_ratio_64/Gear_A/Motors_encoder)

#define rotating_circle_64   ((float)Motors_wire*Reduction_ratio_64*Motors_encoder*Gear_A/Gear_B)
#define distal_rotating_b    ((float)Motors_wire*Reduction_ratio_64*Motors_encoder*Gear_A/Gear_B/360)

#define PWM_val_stop 0
#define PWM_val_max 1000

typedef struct
{
    volatile int32_t overflow;
    volatile int64_t enc_now_total;
    volatile int64_t enc_now_total_last;
    volatile int64_t enc_Target;
    int32_t enc_Difference;
    int32_t enc_now_speed;
    uint16_t busy;
    PID pid_speed;
    float speed;
    PID pid_position;
    uint8_t mode;
    uint8_t error;
    float current;
    float rpm;
    float rpm_Target;
    float rpm_max_Target;
    float PWM;
    uint8_t state;
    uint32_t PWM_CHANNEL;
    GPIO_TypeDef *GPIOx;
    uint16_t GPIO_Pin;
} xMotors;

// Angle & Circle Calculation (Only Distal)
#define distal_bending_angle_now (double)Gear_B*API*(M1.enc_now_total - M2.enc_now_total)*screw/Motors_wire/Reduction_ratio_64/Motors_encoder/Gear_A/coefficientd/PI
#define distal_bending_circle_now (double)Gear_B*(M1.enc_now_total - M2.enc_now_total)/Motors_wire/Reduction_ratio_64/Motors_encoder/Gear_A
#define distal_rotating_angle_now (double)Gear_B*A2PI*(-M2.enc_now_total)/Motors_wire/Reduction_ratio_64/Motors_encoder/Gear_A

// External Variables
extern xMotors M1;
extern xMotors M2;

extern uint32_t whole_dis;
extern uint32_t Inspire_buf;
extern uint8_t Inspire_flag;

extern uint16_t motor_homeing_n;
extern uint16_t distal_homeing_n;
extern uint8_t button_home_flag;
extern uint16_t button_home_time;

extern float distal_rotating_angle;
extern float distal_bending_circle;
extern uint8_t distal_status;

extern uint8_t distal_rotating_en;
extern uint8_t distal_bending_en;

// 新增：上电零位记录
extern int64_t M1_zero_pos;
extern int64_t M2_zero_pos;
extern uint8_t zero_pos_recorded;   // 0=未记录，1=已记录

// Function Prototypes
void xM_init(xMotors *xM);
void motor_init(void);
void motor_run_speed_50ms(xMotors *Mx);
void motor_position(xMotors *Mx, int16_t speed);
void motor_run_position(void);
void motor_homeing(void);
void current_errror(void);
void enc_errror(void);
void distal_rotating(float angle);
void distal_bending(float angle, float R, uint16_t Rmax);
void motor_run(void);
void UART_DRV_DMA_SendCmd(uint8_t board_id, int16_t cmd, int16_t val);

#endif /* INC_DCMOTORS_H_ */