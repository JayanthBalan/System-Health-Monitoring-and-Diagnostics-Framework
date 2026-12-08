
#include "proc-reg.h"

int pr_setup_cdev(struct cdev *dev) {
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
