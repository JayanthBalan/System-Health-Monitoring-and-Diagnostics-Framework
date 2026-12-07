
#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/mutex.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/of.h>
#include <linux/gpio/consumer.h>
#include <linux/version.h>
#include <linux/errno.h>

#define PROC_REG_DRIVER_NAME "process-register"
#define PROC_REG_DEVICE_NAME "process-register"

MODULE_AUTHOR("Jayanth Balan");
MODULE_DESCRIPTION("process register driver");
MODULE_LICENSE("GPL");

struct file_operations pr_fops = {
    .owner = THIS_MODULE,
    .read = pr_read,
    .write = pr_write,
    .open = pr_open,
    .release = pr_release
};

