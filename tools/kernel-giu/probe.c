// SPDX-License-Identifier: GPL-2.0-only
#include <linux/init.h>
#include <linux/module.h>

static int __init probe_start(void)
{
	pr_info("GIU MODULE loaded\n");
	return 0;
}

static void __exit probe_stop(void)
{
	pr_info("GIU MODULE unloaded\n");
}

module_init(probe_start);
module_exit(probe_stop);
MODULE_LICENSE("GPL");
