// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/string.h>

#define DEV_NAME "k11c_demo"
#define BUF_SIZE 64

/* 内核里的“小黑板”，用来存应用层写入的数据，并用互斥锁防并发踩踏 */
static char kbuf[BUF_SIZE] = "Hello from RK3566 K11C kernel!\n";
static size_t data_len;
static DEFINE_MUTEX(kbuf_lock);

static int demo_open(struct inode *inode, struct file *filp)
{
pr_info("[%s] device opened by pid=%d (%s)\n",
DEV_NAME, current->pid, current->comm);
return 0;
}

static int demo_release(struct inode *inode, struct file *filp)
{
pr_info("[%s] device closed\n", DEV_NAME);
return 0;
}

static ssize_t demo_read(struct file *filp, char __user *ubuf,
 size_t count, loff_t *ppos)
{
size_t to_copy;

/* 关键细节：处理文件偏移 *ppos，否则 cat 命令会无限循环读取 */
if (*ppos >= data_len)
return 0;

mutex_lock(&kbuf_lock);
to_copy = min(count, data_len - (size_t)*ppos);
if (copy_to_user(ubuf, kbuf + *ppos, to_copy)) {
mutex_unlock(&kbuf_lock);
return -EFAULT;
}
*ppos += to_copy;
mutex_unlock(&kbuf_lock);

pr_info("[%s] read %zu bytes\n", DEV_NAME, to_copy);
return to_copy;
}

static ssize_t demo_write(struct file *filp, const char __user *ubuf,
  size_t count, loff_t *ppos)
{
size_t to_copy = min(count, (size_t)(BUF_SIZE - 1));

mutex_lock(&kbuf_lock);
memset(kbuf, 0, BUF_SIZE);
if (copy_from_user(kbuf, ubuf, to_copy)) {
mutex_unlock(&kbuf_lock);
return -EFAULT;
}
kbuf[to_copy] = '\0';
data_len = to_copy;
mutex_unlock(&kbuf_lock);

pr_info("[%s] write %zu bytes: %s", DEV_NAME, to_copy, kbuf);
return count;
}

/* 把应用层的 open/read/write/close 绑定到上面 4 个内核函数 */
static const struct file_operations demo_fops = {
.owner   = THIS_MODULE,
.open    = demo_open,
.release = demo_release,
.read    = demo_read,
.write   = demo_write,
};

/* 注册成杂项字符设备，自动在 /dev/k11c_demo 生成节点 */
static struct miscdevice demo_miscdev = {
.minor = MISC_DYNAMIC_MINOR,
.name  = DEV_NAME,
.fops  = &demo_fops,
};

static int __init demo_init(void)
{
int ret;

data_len = strlen(kbuf);
ret = misc_register(&demo_miscdev);
if (ret) {
pr_err("[%s] misc_register failed: %d\n", DEV_NAME, ret);
return ret;
}

pr_info("[%s] module loaded! node: /dev/%s (minor=%d)\n",
DEV_NAME, DEV_NAME, demo_miscdev.minor);
return 0;
}

static void __exit demo_exit(void)
{
misc_deregister(&demo_miscdev);
pr_info("[%s] module unloaded! bye.\n", DEV_NAME);
}

module_init(demo_init);
module_exit(demo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("K11C-Learner");
MODULE_DESCRIPTION("Day 8 K11C Out-of-Tree Char Device Demo");
