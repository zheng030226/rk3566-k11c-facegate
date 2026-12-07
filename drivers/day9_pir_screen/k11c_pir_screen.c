// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <linux/workqueue.h>
#include <linux/spinlock.h>
#include <linux/backlight.h>
#include <linux/fb.h>
#include <linux/of.h>
#include <linux/device.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

#define DRV_NAME "k11c_pir_screen"

/* 可在 insmod 时灵活传参：insmod k11c_pir_screen.ko pir_gpio=118 timeout_sec=10 */
static int pir_gpio = 118;       /* K11C Pin 8 = GPIO3_C6 = 3*32 + 2*8 + 6 */
module_param(pir_gpio, int, 0444);
MODULE_PARM_DESC(pir_gpio, "GPIO number connected to HC-SR501 OUT (default: 118)");

static int timeout_sec = 10;     /* 调试默认 10 秒无人灭屏，量产可设 30~60 秒 */
module_param(timeout_sec, int, 0644);
MODULE_PARM_DESC(timeout_sec, "Auto screen-off timeout in seconds (default: 10)");

struct pir_screen_dev {
int gpio;
int irq;
struct backlight_device *bl;
struct timer_list off_timer;
struct work_struct bl_work;
spinlock_t lock;

/* 以下共享状态由 spinlock 保护 */
bool target_on;
unsigned long irq_count;
unsigned long off_count;
int last_gpio_val;

/* 以下仅在 workqueue / init / exit 进程上下文访问 */
bool hw_on;
int saved_brightness;
};

static struct pir_screen_dev pir_dev;

/* 进程上下文（workqueue）：允许休眠，安全操作 pwm-backlight */
static void pir_bl_work_fn(struct work_struct *work)
{
struct pir_screen_dev *dev = container_of(work, struct pir_screen_dev, bl_work);
unsigned long flags;
bool want_on;

/* 先在自旋锁保护下快照目标状态，操作背光前必须先解锁 */
spin_lock_irqsave(&dev->lock, flags);
want_on = dev->target_on;
spin_unlock_irqrestore(&dev->lock, flags);

if (!dev->bl || want_on == dev->hw_on)
return;

if (want_on) {
dev->bl->props.power = FB_BLANK_UNBLANK;
dev->bl->props.brightness = dev->saved_brightness > 0 ?
    dev->saved_brightness : 200;
backlight_update_status(dev->bl);
dev->hw_on = true;
pr_info("[%s] Motion detected -> SCREEN ON (brightness=%d)\n",
DRV_NAME, dev->bl->props.brightness);
} else {
if (dev->bl->props.brightness > 0)
dev->saved_brightness = dev->bl->props.brightness;
dev->bl->props.brightness = 0;
dev->bl->props.power = FB_BLANK_POWERDOWN;
backlight_update_status(dev->bl);
dev->hw_on = false;
pr_info("[%s] No motion for %ds -> SCREEN OFF (saved_brightness=%d)\n",
DRV_NAME, timeout_sec, dev->saved_brightness);
}
}

/* 软中断上下文（内核定时器）：禁止休眠 */
static void pir_timer_cb(struct timer_list *t)
{
struct pir_screen_dev *dev = from_timer(dev, t, off_timer);
unsigned long flags;
int val = gpio_get_value(dev->gpio);
int sec = timeout_sec > 0 ? timeout_sec : 10;

/* 若 H 档下人一直站在传感器前，电平仍为 1，直接续命不灭屏 */
if (val) {
mod_timer(&dev->off_timer, jiffies + msecs_to_jiffies(sec * 1000));
pr_info("[%s] Timer check: PIR still HIGH, extend %ds\n", DRV_NAME, sec);
return;
}

spin_lock_irqsave(&dev->lock, flags);
dev->last_gpio_val = 0;
if (dev->target_on) {
dev->target_on = false;
dev->off_count++;
schedule_work(&dev->bl_work);
}
spin_unlock_irqrestore(&dev->lock, flags);
}

/* 硬中断上下文（外部 GPIO 边沿中断）：禁止休眠，速战速决 */
static irqreturn_t pir_irq_handler(int irq, void *dev_id)
{
struct pir_screen_dev *dev = (struct pir_screen_dev *)dev_id;
unsigned long flags;
int val = gpio_get_value(dev->gpio);
int sec = timeout_sec > 0 ? timeout_sec : 10;
bool need_wake = false;

spin_lock_irqsave(&dev->lock, flags);
dev->last_gpio_val = val;
if (val) {
/* 上升沿：检测到人体靠近/移动，立刻置亮屏并重置倒计时 */
dev->irq_count++;
if (!dev->target_on) {
dev->target_on = true;
need_wake = true;
}
}
spin_unlock_irqrestore(&dev->lock, flags);

/* 无论上升沿（有人来）还是下降沿（刚离开），都刷新无人倒计时 */
mod_timer(&dev->off_timer, jiffies + msecs_to_jiffies(sec * 1000));

if (need_wake)
schedule_work(&dev->bl_work);

return IRQ_HANDLED;
}

/* 字符设备读接口：cat /dev/k11c_pir_screen 实时查看驱动状态 */
static ssize_t pir_status_read(struct file *filp, char __user *ubuf,
       size_t count, loff_t *ppos)
{
char buf[256];
unsigned long flags;
bool scr_on;
unsigned long irqs, offs;
int cur_val, len;

if (*ppos > 0)
return 0;

cur_val = gpio_get_value(pir_dev.gpio);
spin_lock_irqsave(&pir_dev.lock, flags);
scr_on = pir_dev.target_on;
irqs = pir_dev.irq_count;
offs = pir_dev.off_count;
spin_unlock_irqrestore(&pir_dev.lock, flags);

len = scnprintf(buf, sizeof(buf),
"gpio=%d value=%d screen=%s timeout=%ds irq_count=%lu auto_off_count=%lu\n",
pir_dev.gpio, cur_val, scr_on ? "ON" : "OFF",
timeout_sec, irqs, offs);

if (count < len)
len = count;
if (copy_to_user(ubuf, buf, len))
return -EFAULT;

*ppos += len;
return len;
}

static const struct file_operations pir_fops = {
.owner = THIS_MODULE,
.read  = pir_status_read,
};

static struct miscdevice pir_miscdev = {
.minor = MISC_DYNAMIC_MINOR,
.name  = DRV_NAME,
.fops  = &pir_fops,
};

static int __init k11c_pir_init(void)
{
struct device_node *bl_np;
int ret, sec;

if (!gpio_is_valid(pir_gpio)) {
pr_err("[%s] invalid gpio %d\n", DRV_NAME, pir_gpio);
return -EINVAL;
}

/* 1. 通过设备树查找 MIPI 屏背光设备（compatible = "pwm-backlight"） */
bl_np = of_find_compatible_node(NULL, NULL, "pwm-backlight");
if (!bl_np) {
pr_err("[%s] pwm-backlight DT node not found\n", DRV_NAME);
return -ENODEV;
}
pir_dev.bl = of_find_backlight_by_node(bl_np);
of_node_put(bl_np);
if (!pir_dev.bl) {
pr_err("[%s] backlight device not ready\n", DRV_NAME);
return -EPROBE_DEFER;
}

/* 2. 初始化自旋锁、状态变量、工作队列与定时器 */
spin_lock_init(&pir_dev.lock);
pir_dev.gpio = pir_gpio;
pir_dev.target_on = true;
pir_dev.hw_on = true;
pir_dev.irq_count = 0;
pir_dev.off_count = 0;
pir_dev.saved_brightness = pir_dev.bl->props.brightness > 0 ?
   pir_dev.bl->props.brightness : 200;
INIT_WORK(&pir_dev.bl_work, pir_bl_work_fn);
timer_setup(&pir_dev.off_timer, pir_timer_cb, 0);

/* 3. 申请 GPIO 并映射为外部中断号 */
ret = gpio_request_one(pir_dev.gpio, GPIOF_IN, DRV_NAME);
if (ret) {
pr_err("[%s] gpio_request(%d) failed: %d (unbind leds-gpio & unexport first!)\n",
       DRV_NAME, pir_dev.gpio, ret);
goto err_put_bl;
}

pir_dev.irq = gpio_to_irq(pir_dev.gpio);
if (pir_dev.irq < 0) {
pr_err("[%s] gpio_to_irq(%d) failed: %d\n", DRV_NAME, pir_dev.gpio, pir_dev.irq);
ret = pir_dev.irq;
goto err_free_gpio;
}

/* 4. 注册状态查看节点 /dev/k11c_pir_screen */
ret = misc_register(&pir_miscdev);
if (ret) {
pr_err("[%s] misc_register failed: %d\n", DRV_NAME, ret);
goto err_free_gpio;
}

/* 5. 注册双边沿外部中断（确保前面所有结构体已就绪再开中断） */
ret = request_irq(pir_dev.irq, pir_irq_handler,
  IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
  DRV_NAME, &pir_dev);
if (ret) {
pr_err("[%s] request_irq(%d) failed: %d\n", DRV_NAME, pir_dev.irq, ret);
goto err_dereg_misc;
}

/* 6. 启动首次倒计时：加载后若无人经过 timeout_sec 秒即自动灭屏 */
sec = timeout_sec > 0 ? timeout_sec : 10;
mod_timer(&pir_dev.off_timer, jiffies + msecs_to_jiffies(sec * 1000));

pr_info("[%s] loaded! gpio=%d irq=%d timeout=%ds saved_bl=%d\n",
DRV_NAME, pir_dev.gpio, pir_dev.irq, sec, pir_dev.saved_brightness);
return 0;

err_dereg_misc:
misc_deregister(&pir_miscdev);
err_free_gpio:
gpio_free(pir_dev.gpio);
err_put_bl:
put_device(&pir_dev.bl->dev);
return ret;
}

static void __exit k11c_pir_exit(void)
{
/* 严格按序回收：先断中断源 -> 再停定时器 -> 再等工作队列执行完 */
free_irq(pir_dev.irq, &pir_dev);
del_timer_sync(&pir_dev.off_timer);
cancel_work_sync(&pir_dev.bl_work);

/* 卸载前若处于熄屏状态，主动恢复亮屏 */
if (pir_dev.bl && !pir_dev.hw_on) {
pir_dev.bl->props.power = FB_BLANK_UNBLANK;
pir_dev.bl->props.brightness = pir_dev.saved_brightness > 0 ?
       pir_dev.saved_brightness : 200;
backlight_update_status(pir_dev.bl);
}

misc_deregister(&pir_miscdev);
gpio_free(pir_dev.gpio);
if (pir_dev.bl)
put_device(&pir_dev.bl->dev);

pr_info("[%s] unloaded cleanly! total_irqs=%lu total_offs=%lu\n",
DRV_NAME, pir_dev.irq_count, pir_dev.off_count);
}

module_init(k11c_pir_init);
module_exit(k11c_pir_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("K11C-Learner");
MODULE_DESCRIPTION("RK3566 K11C HC-SR501 PIR Auto Screen-Off Driver");
