
#include "proc-reg.h"

int pr_setup_cdev(struct cdev *dev) {
    int devno = MKDEV(pr_major, pr_minor);
    int err;

    cdev_init(dev, &pr_fops);
    dev->owner = THIS_MODULE;
    dev->ops = &pr_fops;

    err = cdev_add(dev, devno, 1);
    if(err) {
        printk(KERN_ERR "Error %d adding proc-reg cdev", err);
    }
    return err;
}
