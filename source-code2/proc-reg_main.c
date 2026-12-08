
#include "proc-reg.h"

MODULE_AUTHOR("Jayanth Balan");
MODULE_DESCRIPTION("process register driver");
MODULE_LICENSE("GPL");

int pr_major = 0;
int pr_minor = 0;

static pid_t *pid_circ_buff;
static int rd_idx, wr_idx;

struct cdev cdev_pr;
static struct mutex lock;

int pr_open(struct inode *inode, struct file *filp)
{
#ifdef DEBUG_MODE
    printk(KERN_INFO "proc-reg opened\n");
#endif
    filp->private_data = inode->i_cdev;
    return 0;
}

int pr_release(struct inode *inode, struct file *filp)
{
#ifdef DEBUG_MODE
    printk(KERN_INFO "proc-reg closed\n");
#endif
    
    return 0;
}

ssize_t pr_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos) {
    ssize_t retval = 0;
    struct cdev *cdev = filp->private_data;
#ifdef DEBUG_MODE
    printk(KERN_INFO "write %zu bytes with offset %lld", count, *f_pos);
#endif
    if(count == 0) {
        retval = 0;
        goto out_wr;
    }

    mutex_lock(&lock);

    if(copy_from_user(&pid_circ_buff[wr_idx], buf, sizeof(pid_t))) {
#ifdef DEBUG_MODE
        printk(KERN_ERR "Failed to copy data from user space");
#endif
        mutex_unlock(&lock);
        retval = -EFAULT;
        goto out_wr;
    }

    wr_idx++;
    if(wr_idx >= MAX_PID_IDX) {
        wr_idx = 0;
    }
    if(rd_idx < 0) {
        rd_idx = 0;
    }
    retval = sizeof(pid_t);

    mutex_unlock(&lock);

out_wr:
    return retval;
}

ssize_t pr_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos) {
    ssize_t retval = 0;
    struct cdev *cdev = filp->private_data;
#ifdef DEBUG_MODE
    printk(KERN_INFO "read %zu bytes with offset %lld", count, *f_pos);
#endif
    if(count == 0) {
        retval = 0;
        goto out_rd;
    }

    mutex_lock(&lock);

    if(rd_idx == wr_idx || rd_idx < 0) {
#ifdef DEBUG_MODE
        printk(KERN_WARNING "No data to read");
#endif
        mutex_unlock(&lock);
        retval = 0;
        goto out_rd;
    }

    if(copy_to_user(buf, &pid_circ_buff[rd_idx], sizeof(pid_t))) {
#ifdef DEBUG_MODE
        printk(KERN_ERR "Failed to copy data to user space");
#endif
        mutex_unlock(&lock);
        retval = -EFAULT;
        goto out_rd;
    }
    
    rd_idx++;
    if(rd_idx >= MAX_PID_IDX) {
        rd_idx = 0;
    }
    retval = sizeof(pid_t);

    mutex_unlock(&lock);

out_rd:
    return retval;
}

int pr_init_module(void) {
    dev_t dev = 0;
    int result = alloc_chrdev_region(&dev, pr_minor, 1, "proc-reg");
    if (result < 0) {
#ifdef DEBUG_MODE
        printk(KERN_WARNING "Can't get major %d\n", pr_major);
#endif
        return result;
    }
    pr_major = MAJOR(dev);

    memset(&cdev_pr, 0, sizeof(struct cdev));
    pid_circ_buff = kzalloc(sizeof(pid_t)*MAX_PID_IDX, GFP_KERNEL);
    if (!pid_circ_buff) {
#ifdef DEBUG_MODE
        printk(KERN_ERR "Failed to allocate PID circular buffer\n");
#endif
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
