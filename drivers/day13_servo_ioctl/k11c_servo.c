// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/pwm.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/string.h>

#include "k11c_servo_uapi.h"

#define DRV_NAME "k11c_servo"

struct k11c_servo_dev {
struct device *dev;
struct pwm_device *pwm;
struct miscdevice miscdev;
struct mutex lock;
int cur_angle;
unsigned int cur_duty_ns;
bool enabled;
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

static int k11c_servo_apply_hw(struct k11c_servo_dev *priv,
       unsigned int duty_ns, bool enable)
{
struct pwm_state state;
int ret;

pwm_init_state(priv->pwm, &state);
state.period = SERVO_PERIOD_NS;
state.duty_cycle = enable ? duty_ns : 0;
state.enabled = enable;

ret = pwm_apply_state(priv->pwm, &state);
if (ret) {
dev_err(priv->dev, "pwm_apply_state failed: %d\n", ret);
return ret;
}

priv->enabled = enable;
priv->cur_duty_ns = enable ? duty_ns : 0;
if (!enable)
priv->cur_angle = -1;

return 0;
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
char kbuf[96];
int len;

mutex_lock(&priv->lock);
len = scnprintf(kbuf, sizeof(kbuf),
"enabled=%d angle=%d duty_ns=%u period_ns=%u\n",
priv->enabled ? 1 : 0, priv->cur_angle,
priv->cur_duty_ns, SERVO_PERIOD_NS);
mutex_unlock(&priv->lock);

return simple_read_from_buffer(buf, count, ppos, kbuf, len);
}

static ssize_t servo_write(struct file *filp, const char __user *buf,
   size_t count, loff_t *ppos)
{
struct k11c_servo_dev *priv = filp->private_data;
char kbuf[32];
char *s;
int angle, ret;
unsigned int duty;

if (count == 0)
return 0;
if (count >= sizeof(kbuf))
return -EINVAL;

if (copy_from_user(kbuf, buf, count))
return -EFAULT;
kbuf[count] = '\0';
s = strim(kbuf);

mutex_lock(&priv->lock);
if (!strcmp(s, "off") || !strcmp(s, "stop")) {
ret = k11c_servo_apply_hw(priv, 0, false);
if (!ret)
dev_info(priv->dev, "[write] PWM disabled\n");
} else {
ret = kstrtoint(s, 10, &angle);
if (ret || angle < SERVO_MIN_ANGLE || angle > SERVO_MAX_ANGLE) {
ret = -EINVAL;
} else {
duty = angle_to_duty_ns(angle);
ret = k11c_servo_apply_hw(priv, duty, true);
if (!ret) {
priv->cur_angle = angle;
dev_info(priv->dev,
 "[write] angle=%d deg -> duty=%u ns\n",
 angle, duty);
}
}
}
mutex_unlock(&priv->lock);

return ret ? ret : count;
}

static long servo_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
struct k11c_servo_dev *priv = filp->private_data;
int angle, ret = 0;
unsigned int duty;
struct k11c_servo_state st;

if (_IOC_TYPE(cmd) != K11C_SERVO_MAGIC)
return -ENOTTY;

mutex_lock(&priv->lock);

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
ret = k11c_servo_apply_hw(priv, duty, true);
if (!ret) {
priv->cur_angle = angle;
dev_info(priv->dev,
 "[ioctl] SET_ANGLE=%d deg -> duty=%u ns\n",
 angle, duty);
}
break;

case K11C_SERVO_GET_ANGLE:
angle = priv->enabled ? priv->cur_angle : -1;
if (copy_to_user((int __user *)arg, &angle, sizeof(angle)))
ret = -EFAULT;
break;

case K11C_SERVO_DISABLE:
ret = k11c_servo_apply_hw(priv, 0, false);
if (!ret)
dev_info(priv->dev, "[ioctl] DISABLE PWM\n");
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
ret = k11c_servo_apply_hw(priv, duty, true);
if (!ret) {
priv->cur_angle = duty_ns_to_angle(duty);
dev_info(priv->dev,
 "[ioctl] SET_DUTY=%u ns (~%d deg)\n",
 duty, priv->cur_angle);
}
break;

case K11C_SERVO_GET_STATE:
st.angle = priv->enabled ? priv->cur_angle : -1;
st.duty_ns = priv->cur_duty_ns;
st.period_ns = SERVO_PERIOD_NS;
st.enabled = priv->enabled ? 1 : 0;
if (copy_to_user((struct k11c_servo_state __user *)arg,
 &st, sizeof(st)))
ret = -EFAULT;
break;

default:
ret = -ENOTTY;
break;
}

mutex_unlock(&priv->lock);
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

priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
if (!priv)
return -ENOMEM;

priv->dev = &pdev->dev;
priv->cur_angle = -1;
mutex_init(&priv->lock);

priv->pwm = devm_pwm_get(&pdev->dev, NULL);
if (IS_ERR(priv->pwm)) {
dev_err(&pdev->dev, "failed to get pwm: %ld\n", PTR_ERR(priv->pwm));
return PTR_ERR(priv->pwm);
}

/* 探测阶段保持停振，避免开机或加载模块瞬间舵机抖动 */
k11c_servo_apply_hw(priv, 0, false);

priv->miscdev.minor = MISC_DYNAMIC_MINOR;
priv->miscdev.name  = DRV_NAME;
priv->miscdev.fops  = &servo_fops;
priv->miscdev.parent = &pdev->dev;

ret = misc_register(&priv->miscdev);
if (ret) {
dev_err(&pdev->dev, "misc_register failed: %d\n", ret);
return ret;
}

platform_set_drvdata(pdev, priv);
dev_info(&pdev->dev,
 "probed 180-deg servo via DT! node=/dev/%s (minor=%d)\n",
 DRV_NAME, priv->miscdev.minor);
return 0;
}

static int k11c_servo_remove(struct platform_device *pdev)
{
struct k11c_servo_dev *priv = platform_get_drvdata(pdev);

misc_deregister(&priv->miscdev);

mutex_lock(&priv->lock);
k11c_servo_apply_hw(priv, 0, false);
mutex_unlock(&priv->lock);

dev_info(&pdev->dev, "removed 180-deg servo driver cleanly!\n");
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
MODULE_DESCRIPTION("RK3566 K11C 180-deg SG90 Servo PWM Driver with ioctl");
