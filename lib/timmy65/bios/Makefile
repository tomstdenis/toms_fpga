# todo IOU one BIOS
.PHONY: bios/bios.bin
bios.bin:
	dd if=/dev/urandom of=bios.bin ibs=2048 count=1

.PHONY: clean
clean:
	rm -f bios.bin

