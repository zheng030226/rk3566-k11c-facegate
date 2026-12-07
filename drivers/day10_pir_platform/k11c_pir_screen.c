// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <linux/workqueue.h>
#include <linux/spinlock.h>
#include <linux/backlight.h>
#include <linux/fb.h>
#include <linux/device.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

#define DRV_NAME "k11c_pir_screen"

/* 零全局变量：每个 platform 设备实例独立管理自己的状态 */
struct pir_screen_dev {
struct device *dev;
struct gpio_desc *pir_gpiod;
int irq;
u32 timeout_sec;

struct backlight_device *bl;
struct timer_list off_timer;
struct work_struct bl_work;
struct miscdevice miscdev;
spinlock_t lock;

/* 由 spinlock 保护的跨上下文共享状态 */
bool target_on;
unsigned long irq_count;
unsigned long off_count;

/* 仅在 workqueue / probe / remove 进程上下文访问 */
bool hw_on;
int saved_brightness;
};

/* 进程上下文（kworker）：安全操作可能休眠的 pwm-backlight */
static void pir_bl_work_fn(struct work_struct *work)
{
struct pir_screen_dev *priv = container_of(work, struct pir_screen_dev, bl_work);
unsigned long flags;
bool want_on;
u32 sec = READ_ONCE(priv->timeout_sec);

spin_lock_irqsave(&priv->lock, flags);
want_on = priv->target_on;
spin_unlock_irqrestore(&priv->lock, flags);

if (!priv->bl || want_on == priv->hw_on)
return;

if (want_on) {
priv->bl->props.power = FB_BLANK_UNBLANK;
priv->bl->props.brightness = priv->saved_brightness > 0 ?
     priv->saved_brightness : 200;
backlight_update_status(priv->bl);
priv->hw_on = true;
dev_info(priv->dev, "Motion detected -> SCREEN ON (brightness=%d)\n",
 priv->bl->props.brightness);
} else {
if (priv->bl->props.brightness > 0)
priv->saved_brightness = priv->bl->props.brightness;
priv->bl->props.brightness = 0;
priv->bl->props.power = FB_BLANK_POWERDOWN;
backlight_update_status(priv->bl);
priv->hw_on = false;
dev_info(priv->dev, "No motion for %us -> SCREEN OFF (saved_brightness=%d)\n",
 sec, priv->saved_brightness);
}
}

/* 软中断上下文（内核定时器）：禁止休眠 */
static void pir_timer_cb(struct timer_list *t)
{
struct pir_screen_dev *priv = from_timer(priv, t, off_timer);
unsigned long flags;
u32 sec = READ_ONCE(priv->timeout_sec);

/* 适配 H 档持续高电平：若人仍站在传感器前则自动续命 */
if (gpiod_get_value(priv->pir_gpiod)) {
mod_timer(&priv->off_timer, jiffies + msecs_to_jiffies(sec * 1000));
dev_info(priv->dev, "Timer check: PIR still HIGH, extend %us\n", sec);
return;
}

spin_lock_irqsave(&priv->lock, flags);
if (priv->target_on) {
priv->target_on = false;
priv->off_count++;
schedule_work(&priv->bl_work);
}
spin_unlock_irqrestore(&priv->lock, flags);
}

/* 硬中断上下文（外部 GPIO 双边沿中断）：禁止休眠 */
static irqreturn_t pir_irq_handler(int irq, void *dev_id)
{
struct pir_screen_dev *priv = (struct pir_screen_dev *)dev_id;
unsigned long flags;
int val = gpiod_get_value(priv->pir_gpiod);
u32 sec = READ_ONCE(priv->timeout_sec);
bool need_wake = false;

spin_lock_irqsave(&priv->lock, flags);
if (val) {
priv->irq_count++;
if (!priv->target_on) {
priv->target_on = true;
need_wake = true;
}
}
spin_unlock_irqrestore(&priv->lock, flags);

mod_timer(&priv->off_timer, jiffies + msecs_to_jiffies(sec * 1000));

if (need_wake)
schedule_work(&priv->bl_work);

return IRQ_HANDLED;
}

/* /dev/k11c_pir_screen 只读状态接口（通过 private_data 反推实例指针） */
static ssize_t pir_status_read(struct file *filp, char __user *ubuf,
       size_t count, loff_t *ppos)
{
struct miscdevice *mdev = filp->private_data;
struct pir_screen_dev *priv = container_of(mdev, struct pir_screen_dev, miscdev);
char buf[256];
unsigned long flags;
bool scr_on;
unsigned long irqs, offs;
int cur_val, len;

if (*ppos > 0)
return 0;

cur_val = gpiod_get_value(priv->pir_gpiod);
spin_lock_irqsave(&priv->lock, flags);
scr_on = priv->target_on;
irqs = priv->irq_count;
offs = priv->off_count;
spin_unlock_irqrestore(&priv->lock, flags);

len = scnprintf(buf, sizeof(buf),
"irq=%d value=%d screen=%s timeout=%us irq_count=%lu auto_off_count=%lu\n",
priv->irq, cur_val, scr_on ? "ON" : "OFF",
READ_ONCE(priv->timeout_sec), irqs, offs);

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

/* sysfs 动态调参接口：/sys/devices/platform/k11c-pir-screen/timeout_sec */
static ssize_t timeout_sec_show(struct device *dev,
struct device_attribute *attr, char *buf)
{
struct pir_screen_dev *priv = dev_get_drvdata(dev);

return scnprintf(buf, PAGE_SIZE, "%u\n", READ_ONCE(priv->timeout_sec));
}

static ssize_t timeout_sec_store(struct device *dev,
 struct device_attribute *attr,
 const char *buf, size_t count)
{
struct pir_screen_dev *priv = dev_get_drvdata(dev);
u32 val;
int ret;

ret = kstrtou32(buf, 10, &val);
if (ret || val < 3 || val > 3600)
return -EINVAL;

WRITE_ONCE(priv->timeout_sec, val);
mod_timer(&priv->off_timer, jiffies + msecs_to_jiffies(val * 1000));
dev_info(dev, "timeout_sec updated dynamically to %us\n", val);
return count;
}
static DEVICE_ATTR_RW(timeout_sec);

static struct attribute *k11c_pir_attrs[] = {
&dev_attr_timeout_sec.attr,
NULL,
};
ATTRIBUTE_GROUPS(k11c_pir);

static int k11c_pir_probe(struct platform_device *pdev)
{
struct device *dev = &pdev->dev;
struct pir_screen_dev *priv;
struct device_node *bl_np;
int ret;

priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
if (!priv)
return -ENOMEM;

priv->dev = dev;
platform_set_drvdata(pdev, priv);

/* 1. 从设备树读取 timeout-sec（默认 10 秒） */
if (of_property_read_u32(dev->of_node, "timeout-sec", &priv->timeout_sec) ||
    priv->timeout_sec < 3)
priv->timeout_sec = 10;

/* 2. 通过设备树 phandle 获取背光设备，兼容回退查找 pwm-backlight */
bl_np = of_parse_phandle(dev->of_node, "backlight", 0);
if (!bl_np)
bl_np = of_find_compatible_node(NULL, NULL, "pwm-backlight");
if (!bl_np) {
dev_err(dev, "backlight DT node not found\n");
return -ENODEV;
}
priv->bl = of_find_backlight_by_node(bl_np);
of_node_put(bl_np);
if (!priv->bl) {
dev_err(dev, "backlight device not ready, deferring probe\n");
return -EPROBE_DEFER;
}

/* 3. 使用现代 gpiod 子系统申请设备树里的 pir-gpios */
priv->pir_gpiod = devm_gpiod_get(dev, "pir", GPIOD_IN);
if (IS_ERR(priv->pir_gpiod)) {
ret = PTR_ERR(priv->pir_gpiod);
dev_err(dev, "failed to get pir-gpios: %d\n", ret);
goto err_put_bl;
}

priv->irq = gpiod_to_irq(priv->pir_gpiod);
if (priv->irq < 0) {
ret = priv->irq;
dev_err(dev, "gpiod_to_irq failed: %d\n", ret);
goto err_put_bl;
}

/* 4. 初始化锁、工作队列与定时器 */
spin_lock_init(&priv->lock);
priv->target_on = true;
priv->hw_on = true;
priv->saved_brightness = priv->bl->props.brightness > 0 ?
 priv->bl->props.brightness : 200;
INIT_WORK(&priv->bl_work, pir_bl_work_fn);
timer_setup(&priv->off_timer, pir_timer_cb, 0);

/* 5. 注册字符设备状态节点 /dev/k11c_pir_screen */
priv->miscdev.minor = MISC_DYNAMIC_MINOR;
priv->miscdev.name = DRV_NAME;
priv->miscdev.fops = &pir_fops;
priv->miscdev.parent = dev;
ret = misc_register(&priv->miscdev);
if (ret) {
dev_err(dev, "misc_register failed: %d\n", ret);
goto err_put_bl;
}

/*
 * 6. 刻意使用 request_irq 而非 devm_request_irq：
 *    保证 remove() 中先彻底断开中断源，再执行 del_timer_sync / cancel_work_sync，
 *    避免 devm 延后释放中断导致卸载瞬间定时器或工作队列重入引发 Use-After-Free。
 */
ret = request_irq(priv->irq, pir_irq_handler,
  IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
  DRV_NAME, priv);
if (ret) {
dev_err(dev, "request_irq(%d) failed: %d\n", priv->irq, ret);
goto err_dereg_misc;
}

mod_timer(&priv->off_timer,
  jiffies + msecs_to_jiffies(priv->timeout_sec * 1000));

dev_info(dev, "probed via DT! irq=%d timeout=%us saved_bl=%d\n",
 priv->irq, priv->timeout_sec, priv->saved_brightness);
return 0;

err_dereg_misc:
misc_deregister(&priv->miscdev);
err_put_bl:
put_device(&priv->bl->dev);
return ret;
}

static int k11c_pir_remove(struct platform_device *pdev)
{
struct pir_screen_dev *priv = platform_get_drvdata(pdev);

/* 严格卸载次序：断中断 -> 停定时器 -> 同步取消工作队列 */
free_irq(priv->irq, priv);
del_timer_sync(&priv->off_timer);
cancel_work_sync(&priv->bl_work);

if (priv->bl && !priv->hw_on) {
priv->bl->props.power = FB_BLANK_UNBLANK;
priv->bl->props.brightness = priv->saved_brightness > 0 ?
     priv->saved_brightness : 200;
backlight_update_status(priv->bl);
}

misc_deregister(&priv->miscdev);
if (priv->bl)
put_device(&priv->bl->dev);

dev_info(priv->dev, "removed cleanly! total_irqs=%lu total_offs=%lu\n",
 priv->irq_count, priv->off_count);
return 0;
}

static const struct of_device_id k11c_pir_of_match[] = {
{ .compatible = "kickpi,k11c-pir-screen" },
{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, k11c_pir_of_match);

static struct platform_driver k11c_pir_driver = {
.probe  = k11c_pir_probe,
.remove = k11c_pir_remove,
.driver = {
.name           = DRV_NAME,
.of_match_table = k11c_pir_of_match,
.dev_groups     = k11c_pir_groups,
},
};
module_platform_driver(k11c_pir_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("K11C-Learner");
MODULE_DESCRIPTION("RK3566 K11C HC-SR501 PIR Auto Screen-Off Platform Driver");
