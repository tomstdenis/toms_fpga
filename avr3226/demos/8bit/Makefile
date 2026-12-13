BOARD = --board-options clock=20extclock --board-options chip=3226
FQBN = --fqbn megaTinyCore:megaavr:atxy6
BUILDFLAGS = -I./ ${CFLAGS}
PORT = /dev/ttyUSB2
DEVICEPORT = /dev/ttyUSB3

pcdemo: ../cc65/bin/cl65 pcdemo.pc
	make -C roms
	cp pcdemo.pc /tmp/pcdemo.c
	gcc ${CFLAGS} -I. -DHOSTPC -Os /tmp/pcdemo.c -o pcdemo -lncurses

#prep an Apple2 with a disk controller in slot 6
prep_apple2:
	make -C tools
	tools/loader ${DEVICEPORT} upload 0xD000 roms/apple2plus_basic_monitor_d000_ffff.bin
	tools/loader ${DEVICEPORT} upload 0xC600 roms/apple_disk_ii_16_sector.bin
	tools/loader ${DEVICEPORT} reset

avrapp: ../cc65/bin/cl65 8bit.ino
	arduino-cli compile -v ${FQBN} ${BOARD} --build-property build.extra_flags="${BUILDFLAGS}" -e

avrupload:
	arduino-cli upload ${FQBN} ${BOARD} -p ${PORT} -P serialupdi

disk.img:
	python3 tools/dsk2img.py --skew dos disks/apple_dos_3.3.dsk disk2.img
	python3 tools/dsk2img.py --skew dos disks/prodos_2.4.2.dsk disk1.img
	cat disk1.img disk2.img > disk.img
	rm -f disk?.img

# TODO
# TODO: make for flasher app
# TODO: make for programming flash for a given config like apple2plus, etc...

../cc65/bin/cl65:
	(cd .. ; git clone https://github.com/cc65/cc65.git )
	make -C ../cc65 -j8

.PHONY: clean
clean:
	rm -rf build pcdemo emuflash.bin riscv/test riscv/test_c *lst *map disk.img emu.log
	make -C roms clean
	make -C tools clean
