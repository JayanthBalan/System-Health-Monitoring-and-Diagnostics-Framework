
#ifndef _PROC_REG_H
#define _PROC_REG_H

#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/mutex.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/printk.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/slab.h>

// #define DEBUG_MODE
#define MAX_PID_IDX 128

extern int pr_major;
extern int pr_minor;
extern struct file_operations pr_fops;

int pr_setup_cdev(struct cdev *dev);

#endif
