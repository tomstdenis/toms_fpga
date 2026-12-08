BOARD = --board-options clock=20extclock --board-options chip=3226
FQBN = --fqbn megaTinyCore:megaavr:atxy6
BUILDFLAGS = -I./ ${CFLAGS}
PORT = /dev/ttyUSB2

pcdemo: ../cc65/bin/cl65 pcdemo.pc
	make -C roms
	cp pcdemo.pc /tmp/pcdemo.c
	gcc ${CFLAGS} -I. -DHOSTPC -Os /tmp/pcdemo.c -o pcdemo -lncurses

avrapp: ../cc65/bin/cl65 8bit.ino
	arduino-cli compile -v ${FQBN} ${BOARD} --build-property build.extra_flags="${BUILDFLAGS}" -e

avrupload:
	arduino-cli upload ${FQBN} ${BOARD} -p ${PORT} -P serialupdi

# TODO
# TODO: make for flasher app
# TODO: make for programming flash for a given config like apple2plus, etc...

../cc65/bin/cl65:
	(cd .. ; git clone https://github.com/cc65/cc65.git )
	make -C ../cc65 -j8

.PHONY: clean
clean:
	rm -rf build pcdemo emuflash.bin riscv/test riscv/test_c *lst *map
	make -C roms clean
	make -C tools clean
