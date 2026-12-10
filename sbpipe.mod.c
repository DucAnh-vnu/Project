#include <linux/module.h>
#include <linux/export-internal.h>
#include <linux/compiler.h>

MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};



static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0xe5dd9f2e, "cdev_add" },
	{ 0x6ef83a6e, "class_create" },
	{ 0xaa9ab77a, "device_create" },
	{ 0x16768e18, "class_destroy" },
	{ 0x96a044bb, "cdev_del" },
	{ 0x0bc5fb0d, "unregister_chrdev_region" },
	{ 0xd272d446, "__x86_return_thunk" },
	{ 0x9aa6980d, "mutex_lock" },
	{ 0x5cb46e6d, "validate_usercopy_range" },
	{ 0xa61fd7aa, "__check_object_size" },
	{ 0x092a35a2, "_copy_from_user" },
	{ 0x9aa6980d, "mutex_unlock" },
	{ 0xf64ac983, "__copy_overflow" },
	{ 0x092a35a2, "_copy_to_user" },
	{ 0x0287a92a, "device_destroy" },
	{ 0x74c065de, "default_llseek" },
	{ 0xd272d446, "__fentry__" },
	{ 0xe8213e80, "_printk" },
	{ 0x9f222e1e, "alloc_chrdev_region" },
	{ 0x4ab7599f, "cdev_init" },
	{ 0xe9e2513c, "module_layout" },
};

static const u32 ____version_ext_crcs[]
__used __section("__version_ext_crcs") = {
	0xe5dd9f2e,
	0x6ef83a6e,
	0xaa9ab77a,
	0x16768e18,
	0x96a044bb,
	0x0bc5fb0d,
	0xd272d446,
	0x9aa6980d,
	0x5cb46e6d,
	0xa61fd7aa,
	0x092a35a2,
	0x9aa6980d,
	0xf64ac983,
	0x092a35a2,
	0x0287a92a,
	0x74c065de,
	0xd272d446,
	0xe8213e80,
	0x9f222e1e,
	0x4ab7599f,
	0xe9e2513c,
};
static const char ____version_ext_names[]
__used __section("__version_ext_names") =
	"cdev_add\0"
	"class_create\0"
	"device_create\0"
	"class_destroy\0"
	"cdev_del\0"
	"unregister_chrdev_region\0"
	"__x86_return_thunk\0"
	"mutex_lock\0"
	"validate_usercopy_range\0"
	"__check_object_size\0"
	"_copy_from_user\0"
	"mutex_unlock\0"
	"__copy_overflow\0"
	"_copy_to_user\0"
	"device_destroy\0"
	"default_llseek\0"
	"__fentry__\0"
	"_printk\0"
	"alloc_chrdev_region\0"
	"cdev_init\0"
	"module_layout\0"
;

MODULE_INFO(depends, "");


MODULE_INFO(srcversion, "FD4388A8027628CC0D2BD24");
