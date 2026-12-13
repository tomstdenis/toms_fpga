#if !defined(SD_H) && defined(ENABLE)
#define SD_H

int sd_card_active = 0;

#ifdef HOSTPC

FILE *sd_host_file = NULL;
int sd_card_no_disks = 0, sd_card_cur_disk = 0;
void sd_init_card(void)
{
    sd_host_file = fopen("disk.img", "rb");
    if (sd_host_file) {
        uint32_t size;
        fseek(sd_host_file, 0, SEEK_END);
        sd_card_no_disks = ftell(sd_host_file) / (35 * 16 * 512);
        fseek(sd_host_file, 0, SEEK_SET);
    }
    sd_card_active = sd_host_file ? 1 : 0;
}

void sd_read_sector(uint32_t sector, uint8_t *buf)
{
    memset(buf, 0, 512);
    if (sd_host_file) {
#ifdef TRACE
        fprintf(logfile, "\nSeeking to sector %u\n", sector);
#endif        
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
