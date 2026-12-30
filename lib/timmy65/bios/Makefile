default: bios.bin wozbios.bin

bios.bin: bios.s
	ca65 -t none --cpu 65c02 bios.s -o bios.o
	ld65 -C bios.cfg bios.o -o bios.bin

wozbios.bin: wozbios.s
	ca65 -t none --cpu 65c02 wozbios.s -o wozbios.o
	ld65 -C bios.cfg wozbios.o -o wozbios.bin

.PHONY: clean
clean:
	rm -f *.bin *.o
