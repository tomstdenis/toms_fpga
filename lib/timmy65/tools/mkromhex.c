#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    unsigned char buf, fname[64];
    FILE *out_fd;
    int in_fd;
    int x;

    in_fd = open("bios.bin", O_RDONLY);
    out_fd = fopen("bios_rom.vh", "w");

    for (x = 0; x < 2048; x++) {
        read(in_fd, &buf, 1);
        fprintf(out_fd, "\trom_mem[%d] = 8'h%02x;\n", x, buf);
    }
    fclose(out_fd);
    close(in_fd);
    return 0;
}

