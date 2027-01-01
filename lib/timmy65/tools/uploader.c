#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#define SECTOR_SIZE       512
#define DISK_SECTORS      96
#define PAYLOAD_SECTORS   (DISK_SECTORS - 1) /* 95 sectors */
#define MAX_PAYLOAD_BYTES (PAYLOAD_SECTORS * SECTOR_SIZE)
#define MAX_APP_DISKS     256
#define DATA_START_SLOT   MAX_APP_DISKS
#define DATA_BASE_SECTOR  (DATA_START_SLOT * DISK_SECTORS) /* 24576 */
#define MAX_DATA_SLOTS    65536u /* safety cap for uninitialized cards */
#define NAME_FIELD_LEN    32

#define SYNC0             0xAA
#define SYNC1             0x55
#define CMD_PING          0x00
#define CMD_SET_BANK      0x01
#define CMD_READ_SECTOR   0x02
#define CMD_WRITE_SECTOR  0x03

#define RESP_ACK          0x06
#define RESP_NAK          0x15

#define MAX_RETRIES       3

static unsigned int g_byte_delay_us   = 0;    /* 0 = 16-byte FIFO bursts */
static unsigned int g_read_timeout_ms = 2000; /* per-read poll timeout */

static bool is_data_name(const char *name)
{
    return (name && name[0] == '~');
}

static int open_serial(const char *dev)
{
    int fd = open(dev, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror("open serial");
        return -1;
    }

    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno == EWOULDBLOCK) {
            fprintf(stderr, "Error: %s is locked by another process (is tio still open?)\n", dev);
        } else {
            perror("flock");
        }
        close(fd);
        return -1;
    }
    (void)ioctl(fd, TIOCEXCL);

    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        perror("tcgetattr");
        close(fd);
        return -1;
    }

    cfmakeraw(&tty);
    cfsetispeed(&tty, B115200);
    cfsetospeed(&tty, B115200);

    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~(PARENB | PARODD | CSTOPB | CRTSCTS);
    tty.c_cc[VMIN]  = 0;
    tty.c_cc[VTIME] = 1;

    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        perror("tcsetattr");
        close(fd);
        return -1;
    }

    tcflush(fd, TCIOFLUSH);
    return fd;
}

static int uart_write_byte(int fd, uint8_t b)
{
    ssize_t n;
    do {
        n = write(fd, &b, 1);
    } while (n < 0 && errno == EINTR);

    if (n != 1) {
        perror("uart write");
        return -1;
    }
    if (g_byte_delay_us > 0) {
        usleep(g_byte_delay_us);
    }
    return 0;
}

static int uart_write_buf(int fd, const uint8_t *buf, size_t len)
{
    if (g_byte_delay_us == 0) {
        size_t sent = 0;
        while (sent < len) {
            size_t chunk = (len - sent > 16) ? 16 : (len - sent);
            ssize_t n = write(fd, buf + sent, chunk);
            if (n < 0) {
                if (errno == EINTR) continue;
                perror("uart write");
                return -1;
            }
            sent += (size_t)n;
        }
        return 0;
    }

    for (size_t i = 0; i < len; i++) {
        if (uart_write_byte(fd, buf[i]) != 0) return -1;
    }
    return 0;
}

static int uart_read_exact(int fd, uint8_t *buf, size_t len, unsigned int timeout_ms)
{
    size_t got = 0;
    struct pollfd pfd = { .fd = fd, .events = POLLIN };

    while (got < len) {
        int r = poll(&pfd, 1, (int)timeout_ms);
        if (r < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            return -1;
        }
        if (r == 0) {
            return -2; /* timeout */
        }
        ssize_t n = read(fd, buf + got, len - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("uart read");
            return -1;
        }
        got += (size_t)n;
    }
    return 0;
}

static uint8_t calc_csum(const uint8_t *buf, size_t len)
{
    uint8_t s = 0;
    for (size_t i = 0; i < len; i++) s = (uint8_t)(s + buf[i]);
    return s;
}

static int send_header(int fd, uint8_t cmd)
{
    uint8_t hdr[3] = { SYNC0, SYNC1, cmd };
    return uart_write_buf(fd, hdr, sizeof(hdr));
}

static int send_sector_be(int fd, uint32_t sector)
{
    uint8_t be[4] = {
        (uint8_t)((sector >> 24) & 0xFF),
        (uint8_t)((sector >> 16) & 0xFF),
        (uint8_t)((sector >>  8) & 0xFF),
        (uint8_t)(sector & 0xFF)
    };
    return uart_write_buf(fd, be, sizeof(be));
}

static int cmd_ping(int fd)
{
    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
        tcflush(fd, TCIFLUSH);
        if (send_header(fd, CMD_PING) != 0) return -1;

        uint8_t resp = 0;
        if (uart_read_exact(fd, &resp, 1, 500) == 0 && resp == RESP_ACK) {
            return 0;
        }
        usleep(300000);
    }
    fprintf(stderr, "Error: Timmy65 did not respond to PING\n");
    return -1;
}

static int cmd_set_bank(int fd, uint8_t bank)
{
    tcflush(fd, TCIFLUSH);
    if (send_header(fd, CMD_SET_BANK) != 0) return -1;
    if (uart_write_byte(fd, bank) != 0) return -1;

    uint8_t resp = 0;
    if (uart_read_exact(fd, &resp, 1, 3000) != 0 || resp != RESP_ACK) {
        fprintf(stderr, "Error: SD card init failed on bank %u (resp=0x%02x)\n", bank, resp);
        return -1;
    }
    return 0;
}

static int cmd_read_sector(int fd, uint32_t sector, uint8_t out[SECTOR_SIZE])
{
    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
        tcflush(fd, TCIFLUSH);
        if (send_header(fd, CMD_READ_SECTOR) != 0) return -1;
        if (send_sector_be(fd, sector) != 0) return -1;

        uint8_t resp = 0;
        if (uart_read_exact(fd, &resp, 1, g_read_timeout_ms) == 0 && resp == RESP_ACK) {
            uint8_t rx_csum = 0;
            if (uart_read_exact(fd, out, SECTOR_SIZE, g_read_timeout_ms) == 0 &&
                uart_read_exact(fd, &rx_csum, 1, g_read_timeout_ms) == 0) {
                if (rx_csum == calc_csum(out, SECTOR_SIZE)) {
                    return 0;
                }
                fprintf(stderr, "\nChecksum mismatch reading sector %u (attempt %d/%d)\n",
                        sector, attempt, MAX_RETRIES);
            } else {
                fprintf(stderr, "\nTimeout reading sector %u (attempt %d/%d)\n",
                        sector, attempt, MAX_RETRIES);
            }
        } else {
            fprintf(stderr, "\nNo ACK reading sector %u (attempt %d/%d)\n",
                    sector, attempt, MAX_RETRIES);
        }
        usleep(300000);
        cmd_ping(fd);
    }
    return -1;
}

static int cmd_write_sector(int fd, uint32_t sector, const uint8_t in[SECTOR_SIZE], bool verify)
{
    uint8_t csum = calc_csum(in, SECTOR_SIZE);

    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
        tcflush(fd, TCIFLUSH);
        if (send_header(fd, CMD_WRITE_SECTOR) != 0) return -1;
        if (send_sector_be(fd, sector) != 0) return -1;

        uint8_t resp = 0;
        if (uart_read_exact(fd, &resp, 1, g_read_timeout_ms) != 0 || resp != RESP_ACK) {
            fprintf(stderr, "\nNo ready ACK for write sector %u (attempt %d/%d)\n",
                    sector, attempt, MAX_RETRIES);
            usleep(300000);
            cmd_ping(fd);
            continue;
        }

        if (uart_write_buf(fd, in, SECTOR_SIZE) != 0) return -1;
        if (uart_write_byte(fd, csum) != 0) return -1;

        if (uart_read_exact(fd, &resp, 1, g_read_timeout_ms) != 0 || resp != RESP_ACK) {
            fprintf(stderr, "\nWrite failed/NAK on sector %u (attempt %d/%d)\n",
                    sector, attempt, MAX_RETRIES);
            usleep(300000);
            cmd_ping(fd);
            continue;
        }

        if (verify) {
            uint8_t check[SECTOR_SIZE];
            if (cmd_read_sector(fd, sector, check) != 0) {
                fprintf(stderr, "\nVerify read failed on sector %u\n", sector);
                return -1;
            }
            if (memcmp(in, check, SECTOR_SIZE) != 0) {
                fprintf(stderr, "\nVerify mismatch on sector %u (attempt %d/%d)\n",
                        sector, attempt, MAX_RETRIES);
                continue;
            }
        }
        return 0;
    }
    return -1;
}

static int do_read_sec(int fd, uint32_t sector, const char *outfile)
{
    uint8_t buf[SECTOR_SIZE];
    if (cmd_read_sector(fd, sector, buf) != 0) return -1;

    FILE *fp = fopen(outfile, "wb");
    if (!fp) { perror("fopen output"); return -1; }
    if (fwrite(buf, 1, SECTOR_SIZE, fp) != SECTOR_SIZE) {
        perror("fwrite");
        fclose(fp);
        return -1;
    }
    fclose(fp);
    printf("Read sector %u (0x%08x) -> %s\n", sector, sector, outfile);
    return 0;
}

static int do_write_sec(int fd, uint32_t sector, const char *infile, bool verify)
{
    uint8_t buf[SECTOR_SIZE];
    memset(buf, 0, sizeof(buf));

    FILE *fp = fopen(infile, "rb");
    if (!fp) { perror("fopen input"); return -1; }
    (void)fread(buf, 1, SECTOR_SIZE, fp);
    fclose(fp);

    if (cmd_write_sector(fd, sector, buf, verify) != 0) return -1;
    printf("Wrote sector %u (0x%08x) from %s%s\n",
           sector, sector, infile, verify ? " [verified]" : "");
    return 0;
}

static int do_format(int fd, bool verify)
{
    uint8_t zero[SECTOR_SIZE];
    memset(zero, 0, sizeof(zero));

    for (uint32_t slot = 0; slot < MAX_APP_DISKS; slot++) {
        uint32_t sec = slot * DISK_SECTORS;
        printf("\rFormatting app slot %3u / %u (sector %5u)...", slot + 1, MAX_APP_DISKS, sec);
        fflush(stdout);
        if (cmd_write_sector(fd, sec, zero, verify) != 0) {
            fprintf(stderr, "\nFormat aborted at slot %u (sector %u)\n", slot, sec);
            return -1;
        }
    }
    printf("\r\033[KFormat complete (%u app slots zeroed).\n", MAX_APP_DISKS);
    return 0;
}

static int do_init_data(int fd, bool verify)
{
    uint8_t zero[SECTOR_SIZE];
    memset(zero, 0, sizeof(zero));

    if (cmd_write_sector(fd, DATA_BASE_SECTOR, zero, verify) != 0) {
        fprintf(stderr, "Error: failed to initialize data region at sector %u\n", DATA_BASE_SECTOR);
        return -1;
    }
    printf("Data region initialized (zeroed slot %u, sector %u)%s.\n",
           DATA_START_SLOT, DATA_BASE_SECTOR, verify ? " [verified]" : "");
    return 0;
}

static int list_region(int fd, bool is_data, bool print_header)
{
    uint8_t meta[SECTOR_SIZE];
    uint32_t start_slot = is_data ? DATA_START_SLOT : 0;
    uint32_t end_slot   = is_data ? (DATA_START_SLOT + MAX_DATA_SLOTS) : MAX_APP_DISKS;
    int found = 0;

    if (print_header) {
        printf("=== %s ===\n", is_data ? "Data Disks" : "App Disks");
    }

    for (uint32_t slot = start_slot; slot < end_slot; slot++) {
        uint32_t sec = slot * DISK_SECTORS;
        printf("\rScanning %s slot %u (sector %u)...",
               is_data ? "data" : "app", slot, sec);
        fflush(stdout);

        if (cmd_read_sector(fd, sec, meta) != 0) {
            printf("\n");
            return -1;
        }
        if (meta[0] == 0x00) break;
        if (meta[0] != 0xE5) {
            char name[NAME_FIELD_LEN + 1];
            memcpy(name, meta, NAME_FIELD_LEN);
            name[NAME_FIELD_LEN] = '\0';
            printf("\r\033[KSlot %4u (sector %7u): %s\n", slot, sec, name);
            found++;
        }
    }

    printf("\r\033[K");
    if (found == 0) {
        printf("(no %s disks found)\n", is_data ? "data" : "app");
    } else {
        printf("Total: %d %s disk(s)\n", found, is_data ? "data" : "app");
    }
    return 0;
}

static int do_list(int fd, bool show_apps, bool show_data)
{
    bool show_hdr = (show_apps && show_data);
    if (show_apps) {
        if (list_region(fd, false, show_hdr) != 0) return -1;
    }
    if (show_data) {
        if (show_apps) printf("\n");
        if (list_region(fd, true, show_hdr) != 0) return -1;
    }
    return 0;
}

static int do_upload(int fd, const char *name, const char *infile, bool verify)
{
    size_t namelen = strlen(name);
    if (namelen == 0 || namelen >= NAME_FIELD_LEN) {
        fprintf(stderr, "Error: disk name must be 1..%d characters\n", NAME_FIELD_LEN - 1);
        return -1;
    }

    FILE *fp = fopen(infile, "rb");
    if (!fp) { perror("fopen input"); return -1; }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    rewind(fp);

    if (fsize < 0 || fsize > MAX_PAYLOAD_BYTES) {
        fprintf(stderr, "Error: image size (%ld bytes) exceeds %d bytes\n",
                fsize, MAX_PAYLOAD_BYTES);
        fclose(fp);
        return -1;
    }

    uint8_t *payload = calloc(1, MAX_PAYLOAD_BYTES);
    if (!payload) { perror("calloc"); fclose(fp); return -1; }
    if (fsize > 0 && fread(payload, 1, (size_t)fsize, fp) != (size_t)fsize) {
        perror("fread");
        free(payload);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    bool is_data        = is_data_name(name);
    uint32_t start_slot = is_data ? DATA_START_SLOT : 0;
    uint32_t end_slot   = is_data ? (DATA_START_SLOT + MAX_DATA_SLOTS) : MAX_APP_DISKS;

    uint8_t meta[SECTOR_SIZE];
    bool have_target    = false;
    bool have_tombstone = false;
    bool claimed_end    = false;
    uint32_t target_slot    = 0;
    uint32_t tombstone_slot = 0;

    for (uint32_t slot = start_slot; slot < end_slot; slot++) {
        uint32_t sec = slot * DISK_SECTORS;
        printf("\rScanning %s slot %u (sector %u)...",
               is_data ? "data" : "app", slot, sec);
        fflush(stdout);

        if (cmd_read_sector(fd, sec, meta) != 0) {
            printf("\n");
            free(payload);
            return -1;
        }

        if (meta[0] == 0x00) {
            if (have_tombstone) {
                target_slot = tombstone_slot;
                claimed_end = false;
            } else {
                target_slot = slot;
                claimed_end = true;
            }
            have_target = true;
            break;
        }

        if (meta[0] == 0xE5) {
            if (!have_tombstone) {
                have_tombstone = true;
                tombstone_slot = slot;
            }
            continue;
        }

        if (strncmp((const char *)meta, name, NAME_FIELD_LEN) == 0) {
            printf("\r\033[K");
            fprintf(stderr, "Error: '%s' already exists in slot %u (sector %u)\n",
                    name, slot, sec);
            free(payload);
            return -1;
        }
    }

    if (!have_target && have_tombstone) {
        target_slot = tombstone_slot;
        have_target = true;
    }

    printf("\r\033[K");
    if (!have_target) {
        fprintf(stderr, "Error: no empty %s disk slots available\n",
                is_data ? "data" : "app");
        free(payload);
        return -1;
    }

    uint32_t base_sec = target_slot * DISK_SECTORS;
    printf("Uploading '%s' (%ld bytes) to %s slot %u (sectors %u..%u)%s...\n",
           name, fsize, is_data ? "data" : "app", target_slot,
           base_sec, base_sec + DISK_SECTORS - 1,
           verify ? " [verify]" : "");

    for (uint32_t i = 0; i < PAYLOAD_SECTORS; i++) {
        printf("\rWriting payload sector %2u / %u...", i + 1, PAYLOAD_SECTORS);
        fflush(stdout);
        if (cmd_write_sector(fd, base_sec + 1 + i, payload + (i * SECTOR_SIZE), verify) != 0) {
            fprintf(stderr, "\nUpload failed at sector %u\n", base_sec + 1 + i);
            free(payload);
            return -1;
        }
    }

    /* If we claimed the end-of-directory 0x00 slot, push the sentinel forward first */
    if (claimed_end && (target_slot + 1) < end_slot) {
        uint8_t zero[SECTOR_SIZE];
        memset(zero, 0, sizeof(zero));
        if (cmd_write_sector(fd, base_sec + DISK_SECTORS, zero, verify) != 0) {
            fprintf(stderr, "\nFailed to advance end sentinel at sector %u\n",
                    base_sec + DISK_SECTORS);
            free(payload);
            return -1;
        }
    }

    memset(meta, 0, sizeof(meta));
    memcpy(meta, name, namelen);
    if (cmd_write_sector(fd, base_sec, meta, verify) != 0) {
        fprintf(stderr, "\nFailed to write metadata sector %u\n", base_sec);
        free(payload);
        return -1;
    }

    printf("\r\033[KUpload complete.\n");
    free(payload);
    return 0;
}

static int do_download(int fd, const char *name, const char *outfile)
{
    bool is_data        = is_data_name(name);
    uint32_t start_slot = is_data ? DATA_START_SLOT : 0;
    uint32_t end_slot   = is_data ? (DATA_START_SLOT + MAX_DATA_SLOTS) : MAX_APP_DISKS;

    uint8_t meta[SECTOR_SIZE];
    bool found = false;
    uint32_t target_slot = 0;

    for (uint32_t slot = start_slot; slot < end_slot; slot++) {
        uint32_t sec = slot * DISK_SECTORS;
        printf("\rScanning %s slot %u (sector %u)...",
               is_data ? "data" : "app", slot, sec);
        fflush(stdout);

        if (cmd_read_sector(fd, sec, meta) != 0) {
            printf("\n");
            return -1;
        }

        if (meta[0] == 0x00) break;

        if (meta[0] != 0xE5 && strncmp((const char *)meta, name, NAME_FIELD_LEN) == 0) {
            target_slot = slot;
            found = true;
            break;
        }
    }

    printf("\r\033[K");
    if (!found) {
        fprintf(stderr, "Error: disk '%s' not found\n", name);
        return -1;
    }

    FILE *fp = fopen(outfile, "wb");
    if (!fp) {
        perror("fopen output");
        return -1;
    }

    uint32_t base_sec = target_slot * DISK_SECTORS;
    uint8_t secbuf[SECTOR_SIZE];

    for (uint32_t i = 0; i < PAYLOAD_SECTORS; i++) {
        printf("\rDownloading '%s' (slot %u): sector %2u / %u...",
               name, target_slot, i + 1, PAYLOAD_SECTORS);
        fflush(stdout);

        if (cmd_read_sector(fd, base_sec + 1 + i, secbuf) != 0) {
            printf("\n");
            fclose(fp);
            return -1;
        }
        if (fwrite(secbuf, 1, SECTOR_SIZE, fp) != SECTOR_SIZE) {
            printf("\n");
            perror("fwrite");
            fclose(fp);
            return -1;
        }
    }

    fclose(fp);
    printf("\r\033[KDownloaded '%s' from slot %u (%u bytes) -> %s\n",
           name, target_slot, (unsigned)(PAYLOAD_SECTORS * SECTOR_SIZE), outfile);
    return 0;
}

static int do_delete(int fd, const char *name, bool verify)
{
    bool is_data        = is_data_name(name);
    uint32_t start_slot = is_data ? DATA_START_SLOT : 0;
    uint32_t end_slot   = is_data ? (DATA_START_SLOT + MAX_DATA_SLOTS) : MAX_APP_DISKS;

    uint8_t meta[SECTOR_SIZE];
    uint8_t tomb[SECTOR_SIZE];
    memset(tomb, 0, sizeof(tomb));
    tomb[0] = 0xE5; /* deleted tombstone */

retry:
    for (uint32_t slot = start_slot; slot < end_slot; slot++) {
        uint32_t sec = slot * DISK_SECTORS;
        printf("\rScanning %s slot %u (sector %u)...",
               is_data ? "data" : "app", slot, sec);
        fflush(stdout);

        if (cmd_read_sector(fd, sec, meta) != 0) {
            printf("\n");
            return -1;
        }

        if (meta[0] == 0x00) break;
        if (meta[0] == 0xE5) continue;

        if (strncmp((const char *)meta, name, NAME_FIELD_LEN) == 0) {
            if (cmd_write_sector(fd, sec, tomb, verify) != 0) {
                printf("\n");
                return -1;
            }
            printf("\r\033[KDeleted '%s' from slot %u (tombstoned sector %u)\n",
                   name, slot, sec);
            return 0;
        }
    }
    if (start_slot != 0) {
        start_slot = 0;
        goto retry;
    }
    printf("\r\033[K");
    fprintf(stderr, "Error: disk '%s' not found\n", name);
    return -1;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Usage: %s [options] <tty_dev> <command> [args...]\n\n"
            "Options:\n"
            "  -b <0..3>   Select SD bank before running command\n"
            "  -v          Verify writes by reading back each sector\n"
            "  -d          Include data region (~-prefixed disks) in 'list'\n"
            "  -u <usec>   Delay after each transmitted byte (default: %u us)\n\n"
            "Commands:\n"
            "  read-sec <sector> <outfile>   Read 512-byte sector to file\n"
            "  write-sec <sector> <infile>   Write 512-byte sector from file\n"
            "  format                        Zero metadata sector of app slots 0..255\n"
            "  init-data                     Zero first metadata sector of data region (sector %u)\n"
            "  list [apps|data|all]          List populated app disks (and optionally data disks)\n"
            "  upload <name> <infile>        Find empty slot and upload image (~name -> data region)\n"
            "  download <name> <outfile>     Find disk by name and download payload (~name -> data region)\n"
            "  delete <name>                 Find disk by name and tombstone its metadata sector\n",
            prog, g_byte_delay_us, DATA_BASE_SECTOR);
}

int main(int argc, char **argv)
{
    int bank = -1;
    bool verify = false;
    bool list_data = false;
    int opt;

    while ((opt = getopt(argc, argv, "b:vdu:h")) != -1) {
        switch (opt) {
            case 'b':
                bank = atoi(optarg);
                if (bank < 0 || bank > 3) {
                    fprintf(stderr, "Error: bank must be 0..3\n");
                    return 1;
                }
                break;
            case 'v':
                verify = true;
                break;
            case 'd':
                list_data = true;
                break;
            case 'u':
                g_byte_delay_us = (unsigned int)strtoul(optarg, NULL, 0);
                break;
            default:
                usage(argv[0]);
                return (opt == 'h') ? 0 : 1;
        }
    }

    if (argc - optind < 2) {
        usage(argv[0]);
        return 1;
    }

    const char *tty_dev = argv[optind++];
    const char *cmd     = argv[optind++];

    int fd = open_serial(tty_dev);
    if (fd < 0) return 1;

    if (cmd_ping(fd) != 0) {
        close(fd);
        return 1;
    }

    int rc = 0;
    if (bank >= 0 && cmd_set_bank(fd, (uint8_t)bank) != 0) {
        close(fd);
        return 1;
    }

    if (strcmp(cmd, "read-sec") == 0) {
        if (argc - optind != 2) { usage(argv[0]); rc = 1; }
        else rc = do_read_sec(fd, (uint32_t)strtoul(argv[optind], NULL, 0), argv[optind + 1]);
    } else if (strcmp(cmd, "write-sec") == 0) {
        if (argc - optind != 2) { usage(argv[0]); rc = 1; }
        else rc = do_write_sec(fd, (uint32_t)strtoul(argv[optind], NULL, 0), argv[optind + 1], verify);
    } else if (strcmp(cmd, "format") == 0) {
        rc = do_format(fd, verify);
    } else if (strcmp(cmd, "init-data") == 0) {
        rc = do_init_data(fd, verify);
    } else if (strcmp(cmd, "list") == 0) {
        if (argc - optind == 0) {
            rc = do_list(fd, true, list_data);
        } else if (argc - optind == 1) {
            if (strcmp(argv[optind], "apps") == 0) {
                rc = do_list(fd, true, false);
            } else if (strcmp(argv[optind], "data") == 0) {
                rc = do_list(fd, false, true);
            } else if (strcmp(argv[optind], "all") == 0) {
                rc = do_list(fd, true, true);
            } else {
                usage(argv[0]);
                rc = 1;
            }
        } else {
            usage(argv[0]);
            rc = 1;
        }
    } else if (strcmp(cmd, "upload") == 0) {
        if (argc - optind != 2) { usage(argv[0]); rc = 1; }
        else rc = do_upload(fd, argv[optind], argv[optind + 1], verify);
    } else if (strcmp(cmd, "download") == 0) {
        if (argc - optind != 2) { usage(argv[0]); rc = 1; }
        else rc = do_download(fd, argv[optind], argv[optind + 1]);
    } else if (strcmp(cmd, "delete") == 0) {
        if (argc - optind != 1) { usage(argv[0]); rc = 1; }
        else rc = do_delete(fd, argv[optind], verify);
    } else {
        fprintf(stderr, "Unknown command: %s\n", cmd);
        usage(argv[0]);
        rc = 1;
    }

    close(fd);
    return (rc == 0) ? 0 : 1;
}