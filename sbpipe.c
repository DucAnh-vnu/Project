
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>

#define BUFFER_SIZE 128

static dev_t dev_num;
static struct cdev sb_cdev;
static struct class *sb_class;

static char buf[BUFFER_SIZE];
static size_t len;

static DEFINE_MUTEX(buffer_lock);

static ssize_t sb_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
	ssize_t ret = 0;

	mutex_lock(&buffer_lock);
	if (*pos < len) {
		n = min_t(size_t, n, len - *pos);
		if (copy_to_user(ubuf, buf + *pos, n)) {
			ret = -EFAULT;
		} else {
			*pos += n;
			ret = n;
		}
	}
	mutex_unlock(&buffer_lock);
	return ret;
}

static ssize_t sb_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	ssize_t ret = 0;

	mutex_lock(&buffer_lock);
	if (*pos >= BUFFER_SIZE) {
		ret = -ENOSPC;
		goto out;
	}
	n = min_t(size_t, n, BUFFER_SIZE - *pos);
	if (copy_from_user(buf + *pos, ubuf, n)) {
		ret = -EFAULT;
		goto out;
	}
	*pos += n;
	if (*pos > len)
		len = *pos;
	ret = n;
out:
	mutex_unlock(&buffer_lock);
	return ret;
}

static const struct file_operations sb_fops = {
	.owner  = THIS_MODULE,
	.read   = sb_read,
	.write  = sb_write,
	.llseek = default_llseek,
};

static int __init sb_init(void)
{
	struct device *dev;
	int ret;
	pr_info("Hello world");
	ret = alloc_chrdev_region(&dev_num, 0, 1, "simplebuf");
	if (ret)
		return ret;

	cdev_init(&sb_cdev, &sb_fops);
	sb_cdev.owner = THIS_MODULE;
	ret = cdev_add(&sb_cdev, dev_num, 1);
	if (ret)
		goto err_region;

	sb_class = class_create("simplebuf");
	if (IS_ERR(sb_class)) {
		ret = PTR_ERR(sb_class);
		goto err_cdev;
	}

	dev = device_create(sb_class, NULL, dev_num, NULL, "simplebuf");
	if (IS_ERR(dev)) {
		ret = PTR_ERR(dev);
		goto err_class;
	}
	return 0;

err_class:
	class_destroy(sb_class);
err_cdev:
	cdev_del(&sb_cdev);
err_region:
	unregister_chrdev_region(dev_num, 1);
	return ret;
}

static void __exit sb_exit(void)
{
	device_destroy(sb_class, dev_num);
	class_destroy(sb_class);
	cdev_del(&sb_cdev);
	unregister_chrdev_region(dev_num, 1);
}

module_init(sb_init);
module_exit(sb_exit);
MODULE_LICENSE("GPL");
