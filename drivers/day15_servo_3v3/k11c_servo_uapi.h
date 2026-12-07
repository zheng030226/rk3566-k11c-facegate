#ifndef _K11C_SERVO_UAPI_H_
#define _K11C_SERVO_UAPI_H_

#include <linux/ioctl.h>

#define K11C_SERVO_MAGIC        'S'

/* 结构体状态回读（16 字节自然对齐，32/64 位兼容） */
struct k11c_servo_state {
int angle;              /* 当前角度 0~180，未使能时为 -1 */
unsigned int duty_ns;   /* 当前高电平脉宽 (ns) */
unsigned int period_ns; /* PWM 周期 (20000000 ns = 50 Hz) */
int enabled;            /* 1 = 输出使能，0 = 已停振泄力 */
};

/* 设置目标角度: 参数为 int* (0 ~ 180) */
#define K11C_SERVO_SET_ANGLE    _IOW(K11C_SERVO_MAGIC, 1, int)
/* 读取当前角度: 参数为 int* (0 ~ 180，停振返回 -1) */
#define K11C_SERVO_GET_ANGLE    _IOR(K11C_SERVO_MAGIC, 2, int)
/* 停止 PWM 输出泄力（防堵转过热与省电） */
#define K11C_SERVO_DISABLE      _IO(K11C_SERVO_MAGIC, 3)
/* 高级微调: 直接设置脉宽，参数为 unsigned int* (500000 ~ 2500000 ns) */
#define K11C_SERVO_SET_DUTY_NS  _IOW(K11C_SERVO_MAGIC, 4, unsigned int)
/* 一次性读取完整硬件状态: 参数为 struct k11c_servo_state* */
#define K11C_SERVO_GET_STATE    _IOR(K11C_SERVO_MAGIC, 5, struct k11c_servo_state)

#define SERVO_MIN_ANGLE         0
#define SERVO_MAX_ANGLE         180
#define SERVO_PERIOD_NS         20000000U   /* 50 Hz = 20 ms */
#define SERVO_MIN_DUTY_NS       500000U     /* 0.5 ms -> 0 deg */
#define SERVO_MAX_DUTY_NS       2500000U    /* 2.5 ms -> 180 deg */

#endif /* _K11C_SERVO_UAPI_H_ */
