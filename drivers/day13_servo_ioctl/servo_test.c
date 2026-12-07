#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "k11c_servo_uapi.h"

#define SERVO_DEV_PATH "/dev/k11c_servo"

static void print_usage(const char *prog)
{
printf("Usage:\n"
       "  %s angle <0-180>          Set servo angle via ioctl\n"
       "  %s duty <500000-2500000>  Set pulse width (ns) via ioctl\n"
       "  %s status                 Read full state struct via ioctl\n"
       "  %s off                    Disable PWM output (release torque)\n"
       "  %s gate [hold_sec]        Simulate access-control open/close cycle\n"
       "  %s selftest               Run automated ioctl & boundary test suite\n",
       prog, prog, prog, prog, prog, prog);
}

static int parse_int(const char *s, int *out)
{
char *end = NULL;
long v;

errno = 0;
v = strtol(s, &end, 10);
if (errno != 0 || end == s || *end != '\0')
return -1;
*out = (int)v;
return 0;
}

static int print_state(int fd, const char *tag)
{
struct k11c_servo_state st;

memset(&st, 0, sizeof(st));
if (ioctl(fd, K11C_SERVO_GET_STATE, &st) < 0) {
perror("ioctl(K11C_SERVO_GET_STATE)");
return -1;
}
printf("[%s] enabled=%d  angle=%d deg  duty=%u ns  period=%u ns\n",
       tag, st.enabled, st.angle, st.duty_ns, st.period_ns);
return 0;
}

static int run_gate_cycle(int fd, int hold_sec)
{
int angle;

if (hold_sec < 1 || hold_sec > 30) {
fprintf(stderr, "hold_sec must be between 1 and 30\n");
return -1;
}

printf("=== Access-Control Gate Cycle (hold=%ds) ===\n", hold_sec);

/* 1. 确保初始关闸位 (0 deg) */
angle = 0;
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &angle) < 0) {
perror("SET_ANGLE(0)");
return -1;
}
print_state(fd, "1. INIT CLOSE ");
sleep(1);

/* 2. 模拟人脸比对通过 -> 开闸 (90 deg) */
angle = 90;
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &angle) < 0) {
perror("SET_ANGLE(90)");
return -1;
}
print_state(fd, "2. GATE OPEN  ");
printf("   -> Gate holding open for %d seconds...\n", hold_sec);
sleep((unsigned int)hold_sec);

/* 3. 延时结束 -> 关闸复位 (0 deg) */
angle = 0;
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &angle) < 0) {
perror("SET_ANGLE(0)");
return -1;
}
print_state(fd, "3. GATE CLOSE ");
sleep(1);

/* 4. 关停 PWM 泄力，防止舵机堵转发热 */
if (ioctl(fd, K11C_SERVO_DISABLE) < 0) {
perror("DISABLE");
return -1;
}
print_state(fd, "4. PWM OFF    ");
printf("=== Gate Cycle Completed ===\n");
return 0;
}

static int run_selftest(int fd)
{
int angles[] = {0, 90, 180};
unsigned int expected_duty[] = {500000U, 1500000U, 2500000U};
struct k11c_servo_state st;
int i, val, rd, pass = 0, total = 0;
unsigned int bad_duty = 300000U;
unsigned int invalid_cmd = _IO(K11C_SERVO_MAGIC, 99);

printf("=== Running K11C Servo ioctl Self-Test ===\n");

/* Test 1~3: 合法角度与精确脉宽核对 */
for (i = 0; i < 3; i++) {
total++;
val = angles[i];
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &val) == 0 &&
    ioctl(fd, K11C_SERVO_GET_ANGLE, &rd) == 0 &&
    ioctl(fd, K11C_SERVO_GET_STATE, &st) == 0 &&
    rd == val && st.enabled == 1 &&
    st.duty_ns == expected_duty[i]) {
printf("[PASS] angle=%3d deg -> duty=%u ns (readback OK)\n",
       val, st.duty_ns);
pass++;
} else {
printf("[FAIL] angle=%3d deg (rd=%d duty=%u errno=%d)\n",
       val, rd, st.duty_ns, errno);
}
}

/* Test 4: 非法角度 200 -> 应返回 -EINVAL */
total++;
val = 200;
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &val) < 0 && errno == EINVAL) {
printf("[PASS] invalid angle=200 rejected with EINVAL\n");
pass++;
} else {
printf("[FAIL] invalid angle=200 not rejected properly (errno=%d)\n", errno);
}

/* Test 5: 非法负角度 -10 -> 应返回 -EINVAL */
total++;
val = -10;
if (ioctl(fd, K11C_SERVO_SET_ANGLE, &val) < 0 && errno == EINVAL) {
printf("[PASS] invalid angle=-10 rejected with EINVAL\n");
pass++;
} else {
printf("[FAIL] invalid angle=-10 not rejected properly (errno=%d)\n", errno);
}

/* Test 6: 非法脉宽 300000ns -> 应返回 -EINVAL */
total++;
if (ioctl(fd, K11C_SERVO_SET_DUTY_NS, &bad_duty) < 0 && errno == EINVAL) {
printf("[PASS] invalid duty=300000ns rejected with EINVAL\n");
pass++;
} else {
printf("[FAIL] invalid duty=300000ns not rejected (errno=%d)\n", errno);
}

/* Test 7: 未知命令码 -> 应返回 -ENOTTY */
total++;
if (ioctl(fd, invalid_cmd) < 0 && errno == ENOTTY) {
printf("[PASS] unknown ioctl cmd rejected with ENOTTY\n");
pass++;
} else {
printf("[FAIL] unknown ioctl cmd not rejected (errno=%d)\n", errno);
}

/* Test 8: DISABLE 泄力 -> angle=-1, enabled=0, duty=0 */
total++;
if (ioctl(fd, K11C_SERVO_DISABLE) == 0 &&
    ioctl(fd, K11C_SERVO_GET_ANGLE, &rd) == 0 &&
    ioctl(fd, K11C_SERVO_GET_STATE, &st) == 0 &&
    rd == -1 && st.enabled == 0 && st.duty_ns == 0) {
printf("[PASS] DISABLE -> enabled=0 angle=-1 duty=0 ns\n");
pass++;
} else {
printf("[FAIL] DISABLE check failed (rd=%d enabled=%d duty=%u)\n",
       rd, st.enabled, st.duty_ns);
}

printf("=== Result: %d / %d PASSED ===\n", pass, total);
return (pass == total) ? 0 : -1;
}

int main(int argc, char **argv)
{
int fd, ret = 0, val;
unsigned int duty;

if (argc < 2) {
print_usage(argv[0]);
return 1;
}

fd = open(SERVO_DEV_PATH, O_RDWR);
if (fd < 0) {
fprintf(stderr, "Failed to open %s: %s (errno=%d)\n",
SERVO_DEV_PATH, strerror(errno), errno);
return 1;
}

if (!strcmp(argv[1], "angle") && argc == 3) {
if (parse_int(argv[2], &val) < 0) {
fprintf(stderr, "Invalid angle: %s\n", argv[2]);
ret = -1;
} else if (ioctl(fd, K11C_SERVO_SET_ANGLE, &val) < 0) {
perror("ioctl(K11C_SERVO_SET_ANGLE)");
ret = -1;
} else {
print_state(fd, "SET_ANGLE");
}
} else if (!strcmp(argv[1], "duty") && argc == 3) {
if (parse_int(argv[2], &val) < 0 || val < 0) {
fprintf(stderr, "Invalid duty_ns: %s\n", argv[2]);
ret = -1;
} else {
duty = (unsigned int)val;
if (ioctl(fd, K11C_SERVO_SET_DUTY_NS, &duty) < 0) {
perror("ioctl(K11C_SERVO_SET_DUTY_NS)");
ret = -1;
} else {
print_state(fd, "SET_DUTY ");
}
}
} else if (!strcmp(argv[1], "status") && argc == 2) {
ret = print_state(fd, "STATUS   ");
} else if (!strcmp(argv[1], "off") && argc == 2) {
if (ioctl(fd, K11C_SERVO_DISABLE) < 0) {
perror("ioctl(K11C_SERVO_DISABLE)");
ret = -1;
} else {
print_state(fd, "DISABLE  ");
}
} else if (!strcmp(argv[1], "gate") && (argc == 2 || argc == 3)) {
val = 3;
if (argc == 3 && parse_int(argv[2], &val) < 0) {
fprintf(stderr, "Invalid hold_sec: %s\n", argv[2]);
ret = -1;
} else {
ret = run_gate_cycle(fd, val);
}
} else if (!strcmp(argv[1], "selftest") && argc == 2) {
ret = run_selftest(fd);
} else {
print_usage(argv[0]);
ret = -1;
}

close(fd);
return ret ? 1 : 0;
}
