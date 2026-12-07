// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/gpio.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/spinlock.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "k11c_servo_uapi.h"

#define DRV_NAME "k11c_servo"

/* 默认使用 Pin 10 (GPIO3_C7 = 3*32 + 2*8 + 7 = 119, vccio6 3.3V 域) */
static int servo_gpio = 119;
module_param(servo_gpio, int, 0444);
MODULE_PARM_DESC(servo_gpio, "3.3V GPIO number for SG90 PWM (default 119 = Pin 10 GPIO3_C7)");

struct k11c_servo_dev {
struct device *dev;
struct miscdevice miscdev;
struct hrtimer timer;
struct mutex io_lock;
spinlock_t hw_lock;
int gpio;
int cur_angle;
unsigned int cur_duty_ns;
bool enabled;
bool pin_high;
};

static unsigned int angle_to_duty_ns(int angle)
{
return SERVO_MIN_DUTY_NS +
       ((unsigned int)angle * (SERVO_MAX_DUTY_NS - SERVO_MIN_DUTY_NS)) /
       SERVO_MAX_ANGLE;
}

static int duty_ns_to_angle(unsigned int duty_ns)
{
return (int)(((duty_ns - SERVO_MIN_DUTY_NS) * SERVO_MAX_ANGLE) /
     (SERVO_MAX_DUTY_NS - SERVO_MIN_DUTY_NS));
}

/* 纳秒级高精度定时器回调：输出无抖动 50 Hz 3.3 V PWM 方波 */
static enum hrtimer_restart servo_hrtimer_cb(struct hrtimer *t)
{
struct k11c_servo_dev *priv = container_of(t, struct k11c_servo_dev, timer);
unsigned long flags;
u64 next_ns;

spin_lock_irqsave(&priv->hw_lock, flags);
if (!priv->enabled || priv->cur_duty_ns == 0) {
gpio_set_value(priv->gpio, 0);
priv->pin_high = false;
spin_unlock_irqrestore(&priv->hw_lock, flags);
return HRTIMER_NORESTART;
}

if (priv->pin_high) {
gpio_set_value(priv->gpio, 0);
priv->pin_high = false;
next_ns = (u64)(SERVO_PERIOD_NS - priv->cur_duty_ns);
} else {
gpio_set_value(priv->gpio, 1);
priv->pin_high = true;
next_ns = (u64)priv->cur_duty_ns;
}
spin_unlock_irqrestore(&priv->hw_lock, flags);

hrtimer_forward_now(t, ns_to_ktime(next_ns));
return HRTIMER_RESTART;
}

/* 调用方必须持有 io_lock */
static void k11c_servo_apply_hw(struct k11c_servo_dev *priv,
unsigned int duty_ns, int angle, bool enable)
{
unsigned long flags;

if (!enable) {
spin_lock_irqsave(&priv->hw_lock, flags);
priv->enabled = false;
priv->cur_duty_ns = 0;
priv->cur_angle = -1;
spin_unlock_irqrestore(&priv->hw_lock, flags);

/* 在释放自旋锁后安全取消定时器，彻底规避中断互锁 */
hrtimer_cancel(&priv->timer);
gpio_set_value(priv->gpio, 0);
priv->pin_high = false;
return;
}

spin_lock_irqsave(&priv->hw_lock, flags);
if (!priv->enabled) {
priv->cur_duty_ns = duty_ns;
priv->cur_angle = angle;
priv->enabled = true;
priv->pin_high = true;
gpio_set_value(priv->gpio, 1);
hrtimer_start(&priv->timer, ns_to_ktime(duty_ns), HRTIMER_MODE_REL);
} else {
/* 已在输出中：仅平滑更新下一周期脉宽，避免中途重置引起毛刺 */
priv->cur_duty_ns = duty_ns;
priv->cur_angle = angle;
}
spin_unlock_irqrestore(&priv->hw_lock, flags);
}

static int servo_open(struct inode *inode, struct file *filp)
{
struct miscdevice *mdev = filp->private_data;
struct k11c_servo_dev *priv =
container_of(mdev, struct k11c_servo_dev, miscdev);

filp->private_data = priv;
return 0;
}

static ssize_t servo_read(struct file *filp, char __user *buf,
  size_t count, loff_t *ppos)
{
struct k11c_servo_dev *priv = filp->private_data;
unsigned long flags;
bool en;
int angle;
unsigned int duty;
char kbuf[112];
int len;

spin_lock_irqsave(&priv->hw_lock, flags);
en = priv->enabled;
angle = priv->cur_angle;
duty = priv->cur_duty_ns;
spin_unlock_irqrestore(&priv->hw_lock, flags);

len = scnprintf(kbuf, sizeof(kbuf),
"gpio=%d enabled=%d angle=%d duty_ns=%u period_ns=%u\n",
priv->gpio, en ? 1 : 0, angle, duty, SERVO_PERIOD_NS);

return simple_read_from_buffer(buf, count, ppos, kbuf, len);
}

static ssize_t servo_write(struct file *filp, const char __user *buf,
   size_t count, loff_t *ppos)
{
struct k11c_servo_dev *priv = filp->private_data;
char kbuf[32];
char *s;
int angle, ret = 0;
unsigned int duty;

if (count == 0)
return 0;
if (count >= sizeof(kbuf))
return -EINVAL;

if (copy_from_user(kbuf, buf, count))
return -EFAULT;
kbuf[count] = '\0';
s = strim(kbuf);

mutex_lock(&priv->io_lock);
if (!strcmp(s, "off") || !strcmp(s, "stop")) {
k11c_servo_apply_hw(priv, 0, -1, false);
dev_info(priv->dev, "[write] PWM disabled (gpio=%d)\n", priv->gpio);
} else {
ret = kstrtoint(s, 10, &angle);
if (ret || angle < SERVO_MIN_ANGLE || angle > SERVO_MAX_ANGLE) {
ret = -EINVAL;
} else {
duty = angle_to_duty_ns(angle);
k11c_servo_apply_hw(priv, duty, angle, true);
dev_info(priv->dev,
 "[write] gpio=%d angle=%d deg -> duty=%u ns\n",
 priv->gpio, angle, duty);
}
}
mutex_unlock(&priv->io_lock);

return ret ? ret : count;
}

static long servo_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
struct k11c_servo_dev *priv = filp->private_data;
unsigned long flags;
int angle, ret = 0;
unsigned int duty;
struct k11c_servo_state st;

if (_IOC_TYPE(cmd) != K11C_SERVO_MAGIC)
return -ENOTTY;

mutex_lock(&priv->io_lock);

switch (cmd) {
case K11C_SERVO_SET_ANGLE:
if (copy_from_user(&angle, (int __user *)arg, sizeof(angle))) {
ret = -EFAULT;
break;
}
if (angle < SERVO_MIN_ANGLE || angle > SERVO_MAX_ANGLE) {
ret = -EINVAL;
break;
}
duty = angle_to_duty_ns(angle);
k11c_servo_apply_hw(priv, duty, angle, true);
dev_info(priv->dev,
 "[ioctl] gpio=%d SET_ANGLE=%d deg -> duty=%u ns\n",
 priv->gpio, angle, duty);
break;

case K11C_SERVO_GET_ANGLE:
spin_lock_irqsave(&priv->hw_lock, flags);
angle = priv->enabled ? priv->cur_angle : -1;
spin_unlock_irqrestore(&priv->hw_lock, flags);
if (copy_to_user((int __user *)arg, &angle, sizeof(angle)))
ret = -EFAULT;
break;

case K11C_SERVO_DISABLE:
k11c_servo_apply_hw(priv, 0, -1, false);
dev_info(priv->dev, "[ioctl] gpio=%d DISABLE PWM\n", priv->gpio);
break;

case K11C_SERVO_SET_DUTY_NS:
if (copy_from_user(&duty, (unsigned int __user *)arg, sizeof(duty))) {
ret = -EFAULT;
break;
}
if (duty < SERVO_MIN_DUTY_NS || duty > SERVO_MAX_DUTY_NS) {
ret = -EINVAL;
break;
}
angle = duty_ns_to_angle(duty);
k11c_servo_apply_hw(priv, duty, angle, true);
dev_info(priv->dev,
 "[ioctl] gpio=%d SET_DUTY=%u ns (~%d deg)\n",
 priv->gpio, duty, angle);
break;

case K11C_SERVO_GET_STATE:
spin_lock_irqsave(&priv->hw_lock, flags);
st.angle = priv->enabled ? priv->cur_angle : -1;
st.duty_ns = priv->cur_duty_ns;
st.period_ns = SERVO_PERIOD_NS;
st.enabled = priv->enabled ? 1 : 0;
spin_unlock_irqrestore(&priv->hw_lock, flags);
if (copy_to_user((struct k11c_servo_state __user *)arg,
 &st, sizeof(st)))
ret = -EFAULT;
break;

default:
ret = -ENOTTY;
break;
}

mutex_unlock(&priv->io_lock);
return ret;
}

static const struct file_operations servo_fops = {
.owner          = THIS_MODULE,
.open           = servo_open,
.read           = servo_read,
.write          = servo_write,
.unlocked_ioctl = servo_ioctl,
.compat_ioctl   = compat_ptr_ioctl,
};

static int k11c_servo_probe(struct platform_device *pdev)
{
struct k11c_servo_dev *priv;
int ret;

if (!gpio_is_valid(servo_gpio)) {
dev_err(&pdev->dev, "invalid servo_gpio=%d\n", servo_gpio);
return -EINVAL;
}

priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
if (!priv)
return -ENOMEM;

priv->dev = &pdev->dev;
priv->gpio = servo_gpio;
priv->cur_angle = -1;
mutex_init(&priv->io_lock);
spin_lock_init(&priv->hw_lock);
hrtimer_init(&priv->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
priv->timer.function = servo_hrtimer_cb;

ret = gpio_request_one(priv->gpio, GPIOF_OUT_INIT_LOW, DRV_NAME);
if (ret) {
dev_err(&pdev->dev,
"gpio_request_one(%d) failed: %d (if -16/-EBUSY, unbind leds-gpio first)\n",
priv->gpio, ret);
return ret;
}

priv->miscdev.minor  = MISC_DYNAMIC_MINOR;
priv->miscdev.name   = DRV_NAME;
priv->miscdev.fops   = &servo_fops;
priv->miscdev.parent = &pdev->dev;

ret = misc_register(&priv->miscdev);
if (ret) {
dev_err(&pdev->dev, "misc_register failed: %d\n", ret);
gpio_free(priv->gpio);
return ret;
}

platform_set_drvdata(pdev, priv);
dev_info(&pdev->dev,
 "probed 180-deg 3.3V hrtimer servo! gpio=%d node=/dev/%s (minor=%d)\n",
 priv->gpio, DRV_NAME, priv->miscdev.minor);
return 0;
}

static int k11c_servo_remove(struct platform_device *pdev)
{
struct k11c_servo_dev *priv = platform_get_drvdata(pdev);

misc_deregister(&priv->miscdev);
mutex_lock(&priv->io_lock);
k11c_servo_apply_hw(priv, 0, -1, false);
mutex_unlock(&priv->io_lock);
gpio_free(priv->gpio);

dev_info(&pdev->dev, "removed 3.3V hrtimer servo driver cleanly!\n");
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
MODULE_DESCRIPTION("RK3566 K11C 180-deg SG90 3.3V hrtimer PWM Driver with ioctl");
