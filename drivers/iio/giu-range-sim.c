// SPDX-License-Identifier: GPL-2.0-only
#include <linux/iio/iio.h>
#include <linux/init.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/string.h>

#define GIU_RANGE_MIN_MM 20
#define GIU_RANGE_MAX_MM 4000
#define GIU_SAMPLE_TTL_MS 1000

struct giu_range {
	struct mutex lock;
	ktime_t expires;
	unsigned int distance_mm;
	bool sampled;
};

static struct iio_dev *range_device;

static int giu_range_read(struct iio_dev *indio_dev, const struct iio_chan_spec *chan,
			  int *value, int *fraction, long mask)
{
	struct giu_range *range = iio_priv(indio_dev);
	int ret;

	if (mask == IIO_CHAN_INFO_SCALE) {
		*value = 0;
		*fraction = 1000;
		return IIO_VAL_INT_PLUS_MICRO;
	}
	if (mask != IIO_CHAN_INFO_RAW)
		return -EINVAL;

	mutex_lock(&range->lock);
	if (!range->sampled)
		ret = -ENODATA;
	else if (ktime_compare(ktime_get_boottime(), range->expires) >= 0)
		ret = -ETIMEDOUT;
	else {
		*value = range->distance_mm;
		ret = IIO_VAL_INT;
	}
	mutex_unlock(&range->lock);
	return ret;
}

static ssize_t giu_range_inject(struct iio_dev *indio_dev, uintptr_t private,
				const struct iio_chan_spec *chan,
				const char *buf, size_t len)
{
	struct giu_range *range = iio_priv(indio_dev);
	unsigned int distance;
	int ret;

	if (memchr(buf, '\0', len))
		return -EINVAL;

	ret = kstrtouint(buf, 10, &distance);
	if (ret)
		return ret;
	if (distance < GIU_RANGE_MIN_MM || distance > GIU_RANGE_MAX_MM)
		return -ERANGE;

	mutex_lock(&range->lock);
	range->distance_mm = distance;
	range->expires = ktime_add_ms(ktime_get_boottime(), GIU_SAMPLE_TTL_MS);
	range->sampled = true;
	mutex_unlock(&range->lock);
	return len;
}

static const struct iio_chan_spec_ext_info giu_range_ext[] = {
	{ .name = "inject_mm", .shared = IIO_SEPARATE, .write = giu_range_inject },
	{ }
};

static const struct iio_chan_spec giu_range_channel = {
	.type = IIO_DISTANCE,
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW) | BIT(IIO_CHAN_INFO_SCALE),
	.ext_info = giu_range_ext,
	.scan_index = -1,
};

static const struct iio_info giu_range_info = {
	.read_raw = giu_range_read,
};

static int __init giu_range_init(void)
{
	struct giu_range *range;
	int ret;

	range_device = iio_device_alloc(NULL, sizeof(*range));
	if (!range_device)
		return -ENOMEM;
	range = iio_priv(range_device);
	mutex_init(&range->lock);
	range_device->name = "giu-range-sim";
	range_device->modes = INDIO_DIRECT_MODE;
	range_device->info = &giu_range_info;
	range_device->channels = &giu_range_channel;
	range_device->num_channels = 1;

	ret = iio_device_register(range_device);
	if (ret)
		iio_device_free(range_device);
	return ret;
}

static void __exit giu_range_exit(void)
{
	iio_device_unregister(range_device);
	iio_device_free(range_device);
}

module_init(giu_range_init);
module_exit(giu_range_exit);
MODULE_DESCRIPTION("Kernel-Giu virtual range sensor with sample expiry");
MODULE_LICENSE("GPL");
