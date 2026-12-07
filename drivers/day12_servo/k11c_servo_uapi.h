#ifndef _K11C_SERVO_UAPI_H_
#define _K11C_SERVO_UAPI_H_

#include <linux/ioctl.h>

#define K11C_SERVO_MAGIC        'S'

/* 360° 舵机核心指令：以指定速度旋转 duration_ms 毫秒后由内核自动刹停 */
struct k11c_servo_pulse {
int speed;                  /* -100 ~ +100（负=反转，正=正转，0=立即停转） */
unsigned int duration_ms;   /* 20 ~ 5000 ms（单帧 20ms 起步，最长 5s 防失控） */
};

/* 查询驱动实时硬件状态 */
struct k11c_servo_state {
int enabled;                /* 1=正在输出 PWM，0=已停转关断 */
int speed;                  /* 当前速度 -100 ~ +100 */
unsigned int duty_ns;       /* 当前高电平脉宽（ns） */
};

/* 门禁主力命令：定时旋转并由内核自动刹停 */
#define K11C_SERVO_RUN_PULSE    _IOW(K11C_SERVO_MAGIC, 1, struct k11c_servo_pulse)
/* 连续调速测试：参数 int* (-100 ~ +100，0=停转) */
#define K11C_SERVO_SET_SPEED    _IOW(K11C_SERVO_MAGIC, 2, int)
/* 读取当前运行状态 */
#define K11C_SERVO_GET_STATE    _IOR(K11C_SERVO_MAGIC, 3, struct k11c_servo_state)
/* 紧急/立即刹停并取消待执行的自动停转任务 */
#define K11C_SERVO_STOP         _IO(K11C_SERVO_MAGIC, 4)
/* 底层标定：直接输出原始脉宽 unsigned int* (500000 ~ 2500000 ns) */
#define K11C_SERVO_SET_DUTY_NS  _IOW(K11C_SERVO_MAGIC, 5, unsigned int)

#define SERVO_MIN_SPEED         (-100)
#define SERVO_MAX_SPEED         100
#define SERVO_MIN_DURATION_MS   20U         /* 至少 1 个完整 50Hz PWM 周期 */
#define SERVO_MAX_DURATION_MS   5000U       /* 内核失控保护上限 5 秒 */

#define SERVO_PERIOD_NS         20000000U   /* 50 Hz = 20 ms */
#define SERVO_MIN_DUTY_NS       500000U     /* 0.5 ms -> speed = -100 */
#define SERVO_NEUTRAL_DUTY_NS   1500000U    /* 1.5 ms -> 理论中点 */
#define SERVO_MAX_DUTY_NS       2500000U    /* 2.5 ms -> speed = +100 */

#endif /* _K11C_SERVO_UAPI_H_ */
