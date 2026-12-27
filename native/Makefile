ifneq ($(KERNELRELEASE),)
obj-m := kr_iphone_generic.o
else
KDIR ?= $(abspath ../linux-3.10.65)
export KCONFIG_NOTIMESTAMP := 1
KBUILD = $(MAKE) -C "$(KDIR)" ARCH=arm CC="$(CURDIR)/arm-cc" \
         HOSTCC='gcc -std=gnu11 -fcommon' LD=ld.lld AR=llvm-ar NM=llvm-nm \
         OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump \
         KCFLAGS='-UCC_HAVE_ASM_GOTO -fno-builtin -fno-pic -fno-pie'
.PHONY: all prepare clean
all:
	$(KBUILD) M="$(CURDIR)" modules
	llvm-strip --strip-debug kr_iphone_generic.ko
	modinfo kr_iphone_generic.ko
	sha256sum kr_iphone_generic.ko

# Run once on a fresh, disposable public Linux source tree, not a system kernel.
prepare:
	test ! -e "$(KDIR)/.config"
	cp armv7.config "$(KDIR)/.config"
	$(KBUILD) olddefconfig
	$(KBUILD) modules_prepare

clean:
	$(KBUILD) M="$(CURDIR)" clean
endif
