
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

#define MAX_PID_IDX 128

MODULE_AUTHOR("Jayanth Balan");
MODULE_DESCRIPTION("process register driver");
MODULE_LICENSE("GPL");

int pr_major = 0;
int pr_minor = 0;

pid_t *pid_circ_buff;
int8_t rd_idx, wr_idx;

struct cdev cdev_pr;
struct mutex lock;

int pr_open(struct inode *inode, struct file *filp)
{
    printk(KERN_INFO "proc-reg opened\n");
    filp->private_data = container_of(inode->i_cdev, struct cdev, cdev_pr);
    return 0;
}

int pr_release(struct inode *inode, struct file *filp)
{
    printk(KERN_INFO "proc-reg closed\n");
    
    return 0;
}

ssize_t pr_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos) {
    ssize_t retval = 0;
    struct cdev *cdev = filp->private_data;
    printk(KERN_INFO "write %zu bytes with offset %lld", count, *f_pos);
    if(count == 0) {
        retval = 0;
        goto out_wr;
    }

    mutex_lock(&lock);

    if(copy_from_user(&pid_circ_buff[wr_idx], buf, sizeof(pid_t))) {
        printk(KERN_ERR "Failed to copy data from user space");
        mutex_unlock(&lock);
        retval = -EFAULT;
        goto out_wr;
    }

    wr_idx++;
    if(wr_idx >= MAX_PID_IDX) {
        wr_idx = 0;
    }

    mutex_unlock(&lock);

out_wr:
    return retval;
}

ssize_t pr_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos) {
    ssize_t retval = 0;
    struct cdev *cdev = filp->private_data;
    printk(KERN_INFO "read %zu bytes with offset %lld", count, *f_pos);
    if(count == 0) {
        retval = 0;
        goto out_rd;
    }

    mutex_lock(&lock);

    if(rd_idx == wr_idx || rd_idx < 0) {
        printk(KERN_WARNING "No data to read");
        mutex_unlock(&lock);
        retval = 0;
        goto out_rd;
    }

    if(copy_to_user(buf, &pid_circ_buff[rd_idx], sizeof(pid_t))) {
        printk(KERN_ERR "Failed to copy data to user space");
        mutex_unlock(&lock);
        retval = -EFAULT;
        goto out_rd;
    }
    
    rd_idx++;
    if(rd_idx >= MAX_PID_IDX) {
        rd_idx = 0;
    }

    mutex_unlock(&lock);

out_rd:
    return retval;
}

static int pr_setup_cdev(struct cdev *dev) {
    int devno = MKDEV(pr_major, pr_minor);

    cdev_init(&dev->cdev, &pr_fops);
    dev->cdev.owner = THIS_MODULE;
    dev->cdev.ops = &pr_fops;

    int err = cdev_add(&dev->cdev, devno, 1);
    if(err) {
        printk(KERN_ERR "Error %d adding proc-reg cdev", err);
    }
    return err;
}

int pr_init_module(void) {
    dev_t dev = 0;
    int result = alloc_chrdev_region(&dev, pr_minor, 1, "proc-reg");
    if (result < 0) {
        printk(KERN_WARNING "Can't get major %d\n", pr_major);
        return result;
    }
    pr_major = MAJOR(dev);

    memset(&cdev_pr, 0, sizeof(struct cdev));
    pid_circ_buff = kzalloc(sizeof(pid_t)*MAX_PID_IDX, GFP_KERNEL);
    if (!pid_circ_buff) {
        printk(KERN_ERR "Failed to allocate PID circular buffer\n");
        return -ENOMEM;
    }
    memset(pid_circ_buff, -1, sizeof(pid_t)*MAX_PID_IDX);
    rd_idx = -1;
    wr_idx = 0;

    mutex_init(&lock);

    result = pr_setup_cdev(&cdev_pr);
    if(result) {
        unregister_chrdev_region(dev, 1);
    }
    return result;
}

void pr_cleanup_module(void) {
    dev_t devno = MKDEV(pr_major, pr_minor);

    cdev_del(&cdev_pr);

    kfree(pid_circ_buff);

    unregister_chrdev_region(devno, 1);
}

struct file_operations pr_fops = {
    .owner = THIS_MODULE,
    .read = pr_read,
    .write = pr_write,
    .open = pr_open,
    .release = pr_release
};

module_init(pr_init_module);
module_exit(pr_cleanup_module);
