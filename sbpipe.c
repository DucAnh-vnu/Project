// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe - pipe-like character device (/dev/sbpipe0, /dev/sbpipe1)
 *
 * Build switches (for the "test must catch a real bug" requirement):
 *   -DSB_BUG_NOLOCK  write path runs without the lock
 *   -DSB_BUG_SLEEP   write path sleeps (msleep) while holding the lock
 */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/delay.h>

#define SB_NDEVS      2
#define SB_MAX_ATOMIC 64   /* writes up to this size are stored in one piece */

static unsigned int capacity = 4096;
module_param(capacity, uint, 0444);
MODULE_PARM_DESC(capacity, "Ring buffer size in bytes per device (>= 64, default 4096)");

struct sbpipe_dev {
	char *buf;
	size_t head;            /* index of the oldest byte              */
	size_t count;           /* bytes stored; invariant 0<=count<=cap */
	size_t capacity;
	struct mutex lock;      /* protects head, count, nwriters, nopen, buf */
	wait_queue_head_t rq, wq;
	int nwriters;           /* open file descriptors with FMODE_WRITE */
	int nopen;
	struct cdev cdev;
};

static struct sbpipe_dev devs[SB_NDEVS];
static dev_t dev_num;
static struct class *sb_class;

/* The write path locks through these so the bug builds can disable them. */
#ifdef SB_BUG_NOLOCK
#define SB_WLOCK(d)   do { } while (0)
#define SB_WUNLOCK(d) do { } while (0)
#else
#define SB_WLOCK(d)   mutex_lock(&(d)->lock)
#define SB_WUNLOCK(d) mutex_unlock(&(d)->lock)
#endif

static inline size_t sb_free(const struct sbpipe_dev *dev)
{
	return dev->capacity - dev->count;
}

static int sb_open(struct inode *inode, struct file *file)
{
	struct sbpipe_dev *dev = container_of(inode->i_cdev, struct sbpipe_dev, cdev);
	int ret;

	ret = stream_open(inode, file);
	if (ret)
		return ret;

	file->private_data = dev;

	mutex_lock(&dev->lock);
	dev->nopen++;
	if (file->f_mode & FMODE_WRITE)
		dev->nwriters++;
	mutex_unlock(&dev->lock);

	return 0;
}

static int sb_release(struct inode *inode, struct file *file)
{
	struct sbpipe_dev *dev = file->private_data;

	mutex_lock(&dev->lock);
	dev->nopen--;
	if (file->f_mode & FMODE_WRITE)
		dev->nwriters--;
	mutex_unlock(&dev->lock);

	/* last writer gone -> blocked readers must see EOF */
	wake_up_interruptible(&dev->rq);
	wake_up_interruptible(&dev->wq);
	return 0;
}

static ssize_t sb_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
	struct sbpipe_dev *dev = f->private_data;
	size_t len, first;
	int ret;

	if (n == 0)
		return 0;

	for (;;) {
		mutex_lock(&dev->lock);

		if (dev->count > 0)
			break;                      /* lock still held */

		if (dev->nwriters == 0) {           /* empty + no writers: EOF */
			mutex_unlock(&dev->lock);
			return 0;
		}

		if (f->f_flags & O_NONBLOCK) {
			mutex_unlock(&dev->lock);
			return -EAGAIN;
		}

		/* never sleep while holding the lock */
		mutex_unlock(&dev->lock);

		ret = wait_event_interruptible(dev->rq,
				READ_ONCE(dev->count) > 0 ||
				READ_ONCE(dev->nwriters) == 0);
		if (ret)
			return ret;                 /* -ERESTARTSYS */
	}

	/* lock held, count > 0 */
	len = min_t(size_t, n, dev->count);
	first = min_t(size_t, len, dev->capacity - dev->head);

	/* Copy first, consume afterwards: on -EFAULT the buffer is unchanged. */
	if (copy_to_user(ubuf, dev->buf + dev->head, first) ||
	    (len > first && copy_to_user(ubuf + first, dev->buf, len - first))) {
		mutex_unlock(&dev->lock);
		return -EFAULT;
	}

	dev->head = (dev->head + len) % dev->capacity;
	dev->count -= len;
	mutex_unlock(&dev->lock);

	wake_up_interruptible(&dev->wq);        /* space was freed */
	return len;
}

static ssize_t sb_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	struct sbpipe_dev *dev = f->private_data;
	char tmp[SB_MAX_ATOMIC];
	size_t len, tail, first;
	int ret;

	if (n == 0)
		return 0;

	len = min_t(size_t, n, SB_MAX_ATOMIC);
	len = min_t(size_t, len, dev->capacity);

	/* Fault-prone copy done before taking the lock: -EFAULT stores nothing. */
	if (copy_from_user(tmp, ubuf, len))
		return -EFAULT;

	for (;;) {
		SB_WLOCK(dev);

		if (sb_free(dev) >= len)
			break;                      /* lock still held */

		if (f->f_flags & O_NONBLOCK) {
			SB_WUNLOCK(dev);
			return -EAGAIN;
		}

		SB_WUNLOCK(dev);

		/* wait until the WHOLE chunk fits, otherwise we would spin */
		ret = wait_event_interruptible(dev->wq,
				dev->capacity - READ_ONCE(dev->count) >= len);
		if (ret)
			return ret;                 /* -ERESTARTSYS */
	}

	/* lock held, enough room for all len bytes: one atomic store */
	tail = (dev->head + dev->count) % dev->capacity;
	first = min_t(size_t, len, dev->capacity - tail);
	memcpy(dev->buf + tail, tmp, first);
	memcpy(dev->buf, tmp + first, len - first);
#ifdef SB_BUG_SLEEP
	msleep(1);                                  /* deliberate bug */
#endif
	dev->count += len;
	SB_WUNLOCK(dev);

	wake_up_interruptible(&dev->rq);            /* data is available */
	return len;
}

static __poll_t sb_poll(struct file *f, poll_table *wait)
{
	struct sbpipe_dev *dev = f->private_data;
	__poll_t mask = 0;

	poll_wait(f, &dev->rq, wait);
	poll_wait(f, &dev->wq, wait);

	mutex_lock(&dev->lock);
	if (dev->count > 0 || dev->nwriters == 0)
		mask |= EPOLLIN | EPOLLRDNORM;
	if (sb_free(dev) > 0)
		mask |= EPOLLOUT | EPOLLWRNORM;
	mutex_unlock(&dev->lock);

	return mask;
}

static const struct file_operations sb_fops = {
	.owner   = THIS_MODULE,
	.open    = sb_open,
	.release = sb_release,
	.read    = sb_read,
	.write   = sb_write,
	.poll    = sb_poll,
	.llseek  = noop_llseek,           /* with stream_open(): lseek -> ESPIPE */
};

static int __init sb_init(void)
{
	int ret, i;

	if (capacity < SB_MAX_ATOMIC) {
		pr_err("sbpipe: capacity must be >= %d\n", SB_MAX_ATOMIC);
		return -EINVAL;
	}

	ret = alloc_chrdev_region(&dev_num, 0, SB_NDEVS, "sbpipe");
	if (ret)
		return ret;

	sb_class = class_create("sbpipe");
	if (IS_ERR(sb_class)) {
		ret = PTR_ERR(sb_class);
		goto err_region;
	}

	for (i = 0; i < SB_NDEVS; i++) {
		struct sbpipe_dev *dev = &devs[i];
		struct device *d;

		dev->capacity = capacity;
		dev->buf = kzalloc(dev->capacity, GFP_KERNEL);
		if (!dev->buf) {
			ret = -ENOMEM;
			goto err_devices;
		}

		dev->head = 0;
		dev->count = 0;
		dev->nwriters = 0;
		dev->nopen = 0;
		mutex_init(&dev->lock);
		init_waitqueue_head(&dev->rq);
		init_waitqueue_head(&dev->wq);

		cdev_init(&dev->cdev, &sb_fops);
		dev->cdev.owner = THIS_MODULE;

		ret = cdev_add(&dev->cdev, dev_num + i, 1);
		if (ret) {
			kfree(dev->buf);
			dev->buf = NULL;
			goto err_devices;
		}

		d = device_create(sb_class, NULL, dev_num + i, NULL, "sbpipe%d", i);
		if (IS_ERR(d)) {
			ret = PTR_ERR(d);
			cdev_del(&dev->cdev);
			kfree(dev->buf);
			dev->buf = NULL;
			goto err_devices;
		}
	}

	pr_info("sbpipe: loaded, capacity=%u, major=%d\n", capacity, MAJOR(dev_num));
	return 0;

err_devices:
	while (--i >= 0) {
		device_destroy(sb_class, dev_num + i);
		cdev_del(&devs[i].cdev);
		kfree(devs[i].buf);
		devs[i].buf = NULL;
	}
	class_destroy(sb_class);
err_region:
	unregister_chrdev_region(dev_num, SB_NDEVS);
	return ret;
}

static void __exit sb_exit(void)
{
	int i;

	for (i = 0; i < SB_NDEVS; i++) {
		device_destroy(sb_class, dev_num + i);
		cdev_del(&devs[i].cdev);
		kfree(devs[i].buf);
		devs[i].buf = NULL;
	}
	class_destroy(sb_class);
	unregister_chrdev_region(dev_num, SB_NDEVS);
	pr_info("sbpipe: unloaded\n");
}

module_init(sb_init);
module_exit(sb_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("sbpipe: pipe-like character device");
