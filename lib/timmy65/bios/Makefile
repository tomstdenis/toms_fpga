# todo IOU one BIOS
bios.bin: bios.s
	ca65 -t none --cpu 65c02 bios.s -o bios.o
	ld65 -C bios.cfg bios.o -o bios.bin

.PHONY: clean
clean:
	rm -f *.bin *.o
