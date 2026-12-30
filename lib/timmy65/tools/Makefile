all: mkromhex uploader

mkromhex: mkromhex.c
	gcc mkromhex.c -o mkromhex

uploader: uploader.c
	gcc -O2 uploader.c -o uploader

.PHONY: clean
clean:
	rm -f mkromhex uploader
