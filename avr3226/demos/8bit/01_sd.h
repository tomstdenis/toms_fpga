#if !defined(SD_H) && defined(ENABLE)
#define SD_H

int sd_card_active = 0;

#ifdef HOSTPC

FILE *sd_host_file = NULL;
void sd_init_card(void)
{
    sd_host_file = fopen("disk.img", "rb");
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
    if (sd_host_file) {
        fseek(sd_host_file, sector * 512, SEEK_SET);
        fread(buf, 1, 512, sd_host_file);
    }
}
#else

// pin 1 on my AVR 3226
#define SD_PIN 1

void sd_init_card(void)
{
    
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
    
}

#endif

#endif
