bios_rom.vh: bios/bios.bin
	make -C tools
	make -C bios
	cd bios ; ../tools/mkromhex ; cd ..

# todo IOU one BIOS
.PHONY: bios/bios.bin
bios.bin:
	dd if=/dev/urandom of=bios/bios.bin ibs=2048 count=1

.PHONY: clean
clean:
	make -C bios clean
	make -C tools clean
