obj-m += k11c_servo.o

KDIR ?= /home/ecs-user/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402/kernel-5.10
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
