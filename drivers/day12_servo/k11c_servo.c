// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/pwm.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
#include <linux/string.h>
#include <linux/compat.h>

#include "k11c_servo_uapi.h"

#define DRV_NAME "k11c_servo"

struct k11c_servo_dev {
struct device *dev;
struct pwm_device *pwm;
struct pwm_state pwm_state;
struct miscdevice miscdev;
struct mutex lock;
struct delayed_work stop_work;

int cur_speed;
bool enabled;
bool auto_stop_armed;
unsigned long stop_jiffies;
};

static inline u32 speed_to_duty_ns(int speed)
{
/* speed in [-100, +100] -> [500000, 2500000] ns */
return (u32)((int)SERVO_NEUTRAL_DUTY_NS + speed * 10000);
}

static int servo_stop_locked(struct k11c_servo_dev *priv)
{
int ret;

priv->auto_stop_armed = false;
priv->pwm_state.period = SERVO_PERIOD_NS;
priv->pwm_state.duty_cycle = 0;
priv->pwm_state.polarity = PWM_POLARITY_NORMAL;
priv->pwm_state.enabled = false;

ret = pwm_apply_state(priv->pwm, &priv->pwm_state);
if (ret) {
dev_err(priv->dev, "pwm stop failed: %d\n", ret);
return ret;
}

priv->cur_speed = 0;
priv->enabled = false;
dev_info(priv->dev, "servo STOPPED (pwm disabled, duty=0 ns)\n");
return 0;
}

static int servo_apply_duty_locked(struct k11c_servo_dev *priv, u32 duty_ns, int speed)
{
int ret;

if (duty_ns < SERVO_MIN_DUTY_NS || duty_ns > SERVO_MAX_DUTY_NS)
return -EINVAL;

priv->pwm_state.period = SERVO_PERIOD_NS;
priv->pwm_state.duty_cycle = duty_ns;
priv->pwm_state.polarity = PWM_POLARITY_NORMAL;
priv->pwm_state.enabled = true;

ret = pwm_apply_state(priv->pwm, &priv->pwm_state);
if (ret) {
dev_err(priv->dev, "pwm_apply_state failed: %d\n", ret);
return ret;
}

priv->cur_speed = speed;
priv->enabled = true;
return 0;
}

/* 进程上下文延迟工作项：定时脉冲到期后自动切断 PWM，防用户态崩溃导致失控狂转 */
static void servo_auto_stop_work_fn(struct work_struct *work)
{
struct delayed_work *dwork = to_delayed_work(work);
struct k11c_servo_dev *priv = container_of(dwork, struct k11c_servo_dev, stop_work);

mutex_lock(&priv->lock);
/* 若已被新指令取消或顺延了截止时间，则本次回调安全忽略 */
if (!priv->auto_stop_armed || time_before(jiffies, priv->stop_jiffies)) {
mutex_unlock(&priv->lock);
return;
}

dev_info(priv->dev, "auto-stop timer expired -> braking servo\n");
servo_stop_locked(priv);
mutex_unlock(&priv->lock);
}

static int servo_set_speed_locked(struct k11c_servo_dev *priv, int speed)
{
u32 duty_ns;
int ret;

if (speed < SERVO_MIN_SPEED || speed > SERVO_MAX_SPEED)
return -EINVAL;

priv->auto_stop_armed = false;
cancel_delayed_work(&priv->stop_work);

if (speed == 0)
return servo_stop_locked(priv);

duty_ns = speed_to_duty_ns(speed);
ret = servo_apply_duty_locked(priv, duty_ns, speed);
if (!ret)
dev_info(priv->dev, "continuous speed=%d%% duty=%u ns\n", speed, duty_ns);
return ret;
}

static int servo_run_pulse_locked(struct k11c_servo_dev *priv, int speed, u32 duration_ms)
{
u32 duty_ns;
unsigned long delay_jiffies;
int ret;

if (speed < SERVO_MIN_SPEED || speed > SERVO_MAX_SPEED)
return -EINVAL;

if (speed == 0) {
cancel_delayed_work(&priv->stop_work);
return servo_stop_locked(priv);
}

if (duration_ms < SERVO_MIN_DURATION_MS || duration_ms > SERVO_MAX_DURATION_MS)
return -EINVAL;

duty_ns = speed_to_duty_ns(speed);
ret = servo_apply_duty_locked(priv, duty_ns, speed);
if (ret)
return ret;

delay_jiffies = msecs_to_jiffies(duration_ms);
if (delay_jiffies == 0)
delay_jiffies = 1;

priv->stop_jiffies = jiffies + delay_jiffies;
priv->auto_stop_armed = true;
mod_delayed_work(system_wq, &priv->stop_work, delay_jiffies);

dev_info(priv->dev, "pulse speed=%d%% duty=%u ns duration=%u ms (auto-stop armed)\n",
 speed, duty_ns, duration_ms);
return 0;
}

static int servo_open(struct inode *inode, struct file *filp)
{
struct miscdevice *mdev = filp->private_data;
struct k11c_servo_dev *priv = container_of(mdev, struct k11c_servo_dev, miscdev);

filp->private_data = priv;
return 0;
}

static ssize_t servo_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
struct k11c_servo_dev *priv = filp->private_data;
char kbuf[128];
int len;

if (*ppos > 0)
return 0;

mutex_lock(&priv->lock);
len = scnprintf(kbuf, sizeof(kbuf),
"mode=360_continuous enabled=%d speed=%d period_ns=%llu duty_ns=%llu auto_stop=%d\n",
priv->enabled ? 1 : 0,
priv->cur_speed,
(unsigned long long)priv->pwm_state.period,
(unsigned long long)priv->pwm_state.duty_cycle,
priv->auto_stop_armed ? 1 : 0);
mutex_unlock(&priv->lock);

return simple_read_from_buffer(buf, count, ppos, kbuf, len);
}

/*
 * 支持 3 种便捷调试写入格式：
 *   1) echo "50 300" > /dev/k11c_servo   -> 正向 50% 速度转 300ms 后自动刹停
 *   2) echo "-50 300" > /dev/k11c_servo  -> 反向 50% 速度转 300ms 后自动刹停
 *   3) echo "stop" / "0" > /dev/k11c_servo -> 立即停转
 *   4) echo "50" > /dev/k11c_servo       -> 持续以 50% 速度旋转（直到写 stop）
 */
static ssize_t servo_write(struct file *filp, const char __user *buf, size_t count, loff_t *ppos)
{
struct k11c_servo_dev *priv = filp->private_data;
char kbuf[48];
char *trimmed;
int speed = 0;
unsigned int duration_ms = 0;
int parsed, ret;
size_t copy_len = min(count, sizeof(kbuf) - 1);

if (copy_from_user(kbuf, buf, copy_len))
return -EFAULT;
kbuf[copy_len] = '\0';
trimmed = strim(kbuf);

mutex_lock(&priv->lock);
if (strcmp(trimmed, "stop") == 0 || strcmp(trimmed, "off") == 0) {
cancel_delayed_work(&priv->stop_work);
ret = servo_stop_locked(priv);
} else {
parsed = sscanf(trimmed, "%d %u", &speed, &duration_ms);
if (parsed == 2)
ret = servo_run_pulse_locked(priv, speed, duration_ms);
else if (parsed == 1)
ret = servo_set_speed_locked(priv, speed);
else
ret = -EINVAL;
}
mutex_unlock(&priv->lock);

return ret ? ret : count;
}

static long servo_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
struct k11c_servo_dev *priv = filp->private_data;
struct k11c_servo_pulse pulse;
struct k11c_servo_state state;
int speed;
unsigned int duty_ns;
int ret = 0;

if (_IOC_TYPE(cmd) != K11C_SERVO_MAGIC)
return -ENOTTY;

switch (cmd) {
case K11C_SERVO_RUN_PULSE:
if (copy_from_user(&pulse, (struct k11c_servo_pulse __user *)arg, sizeof(pulse)))
return -EFAULT;
mutex_lock(&priv->lock);
ret = servo_run_pulse_locked(priv, pulse.speed, pulse.duration_ms);
mutex_unlock(&priv->lock);
break;

case K11C_SERVO_SET_SPEED:
if (copy_from_user(&speed, (int __user *)arg, sizeof(speed)))
return -EFAULT;
mutex_lock(&priv->lock);
ret = servo_set_speed_locked(priv, speed);
mutex_unlock(&priv->lock);
break;

case K11C_SERVO_GET_STATE:
mutex_lock(&priv->lock);
state.enabled = priv->enabled ? 1 : 0;
state.speed = priv->cur_speed;
state.duty_ns = (unsigned int)priv->pwm_state.duty_cycle;
mutex_unlock(&priv->lock);
if (copy_to_user((struct k11c_servo_state __user *)arg, &state, sizeof(state)))
return -EFAULT;
break;

case K11C_SERVO_STOP:
mutex_lock(&priv->lock);
cancel_delayed_work(&priv->stop_work);
ret = servo_stop_locked(priv);
mutex_unlock(&priv->lock);
break;

case K11C_SERVO_SET_DUTY_NS:
if (copy_from_user(&duty_ns, (unsigned int __user *)arg, sizeof(duty_ns)))
return -EFAULT;
speed = ((int)duty_ns - (int)SERVO_NEUTRAL_DUTY_NS) / 10000;
mutex_lock(&priv->lock);
priv->auto_stop_armed = false;
cancel_delayed_work(&priv->stop_work);
ret = servo_apply_duty_locked(priv, duty_ns, speed);
if (!ret)
dev_info(priv->dev, "raw duty=%u ns (est speed=%d%%)\n", duty_ns, speed);
mutex_unlock(&priv->lock);
break;

default:
return -ENOTTY;
}

return ret;
}

#ifdef CONFIG_COMPAT
static long servo_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
return servo_ioctl(filp, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static const struct file_operations k11c_servo_fops = {
.owner          = THIS_MODULE,
.open           = servo_open,
.read           = servo_read,
.write          = servo_write,
.unlocked_ioctl = servo_ioctl,
#ifdef CONFIG_COMPAT
.compat_ioctl   = servo_compat_ioctl,
#endif
.llseek         = noop_llseek,
};

static int k11c_servo_probe(struct platform_device *pdev)
{
struct k11c_servo_dev *priv;
int ret;

priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
if (!priv)
return -ENOMEM;

priv->dev = &pdev->dev;
mutex_init(&priv->lock);
INIT_DELAYED_WORK(&priv->stop_work, servo_auto_stop_work_fn);

priv->pwm = devm_pwm_get(&pdev->dev, NULL);
if (IS_ERR(priv->pwm)) {
ret = PTR_ERR(priv->pwm);
if (ret != -EPROBE_DEFER)
dev_err(&pdev->dev, "failed to get pwm from DT: %d\n", ret);
return ret;
}

pwm_init_state(priv->pwm, &priv->pwm_state);
ret = servo_stop_locked(priv);
if (ret)
return ret;

priv->miscdev.minor = MISC_DYNAMIC_MINOR;
priv->miscdev.name  = DRV_NAME;
priv->miscdev.fops  = &k11c_servo_fops;

ret = misc_register(&priv->miscdev);
if (ret) {
dev_err(&pdev->dev, "misc_register failed: %d\n", ret);
return ret;
}

platform_set_drvdata(pdev, priv);
dev_info(&pdev->dev, "probed 360-deg servo via DT! node=/dev/%s period=%llu ns\n",
 DRV_NAME, (unsigned long long)priv->pwm_state.period);
return 0;
}

static int k11c_servo_remove(struct platform_device *pdev)
{
struct k11c_servo_dev *priv = platform_get_drvdata(pdev);

/* 严格按序无锁回收：先断用户态入口 -> 等延迟工作彻底结束 -> 关断 PWM */
misc_deregister(&priv->miscdev);
cancel_delayed_work_sync(&priv->stop_work);

mutex_lock(&priv->lock);
servo_stop_locked(priv);
mutex_unlock(&priv->lock);

dev_info(&pdev->dev, "removed cleanly!\n");
return 0;
}

static const struct of_device_id k11c_servo_of_match[] = {
{ .compatible = "kickpi,k11c-servo" },
{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, k11c_servo_of_match);

static struct platform_driver k11c_servo_driver = {
.probe  = k11c_servo_probe,
.remove = k11c_servo_remove,
.driver = {
.name           = DRV_NAME,
.of_match_table = k11c_servo_of_match,
},
};

module_platform_driver(k11c_servo_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("K11C-Learner");
MODULE_DESCRIPTION("RK3566 K11C 360-Degree Continuous Servo PWM Driver with Failsafe Auto-Stop");
