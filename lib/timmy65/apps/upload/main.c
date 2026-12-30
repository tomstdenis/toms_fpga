#include "timmy65.h"

#define SYNC0       0xAAu
#define SYNC1       0x55u

#define CMD_PING    0x00u
#define CMD_BANK    0x01u
#define CMD_READ    0x02u
#define CMD_WRITE   0x03u

#define RESP_ACK    0x06u
#define RESP_NAK    0x15u

#define MAX_DISKS   256u
#define NAME_LEN    32u
#define PAGE_SIZE   16u

#define LIST_ROW    4u
#define HELP_ROW    21u
#define STATUS_ROW  23u

static uint8_t  bank = 2;
static uint8_t  secbuf[512];
static uint32_t sector;

static uint8_t  disk_slots[MAX_DISKS];
static char     disk_names[MAX_DISKS][NAME_LEN + 1];
static uint16_t num_disks = 0;
static uint8_t  cur_page  = 0;

static uint8_t  launch_slot;

/* ---- Helpers ---- */

static void put_dec(uint16_t v)
{
    char buf[6];
    uint8_t i = 0;

    if (v == 0) {
        c_putc('0');
        return;
    }
    while (v > 0) {
        buf[i++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (i > 0) {
        c_putc(buf[--i]);
    }
}

static void clear_row(uint8_t row)
{
    uint8_t i;
    c_gotoxy(0, row);
    for (i = 0; i < 79u; i++) {
        c_putc(' ');
    }
    c_gotoxy(0, row);
}

static void set_status(const char *msg)
{
    clear_row(STATUS_ROW);
    c_puts("Status: ");
    c_puts(msg);
}

static void show_sector_hex(uint32_t s)
{
    c_put_hex8((uint8_t)((s >> 24) & 0xFFu));
    c_put_hex8((uint8_t)((s >> 16) & 0xFFu));
    c_put_hex8((uint8_t)((s >>  8) & 0xFFu));
    c_put_hex8((uint8_t)(s & 0xFFu));
}

static int8_t hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return (int8_t)(c - '0');
    if (c >= 'a' && c <= 'f') return (int8_t)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (int8_t)(c - 'A' + 10);
    return -1;
}

static uint8_t parse_hex8(const char *s, uint8_t *out)
{
    uint8_t val = 0;
    uint8_t digits = 0;
    int8_t nib;

    while (*s == ' ') s++;
    if (*s == '$') {
        s++;
    } else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }

    while (*s != '\0' && *s != ' ') {
        nib = hex_nibble(*s++);
        if (nib < 0 || digits >= 2u) return 0;
        val = (uint8_t)((val << 4) | (uint8_t)nib);
        digits++;
    }

    if (digits == 0) return 0;
    *out = val;
    return 1;
}

/* Put disk number in A and jump directly to BIOS loader at $F800 */
static void launch_disk(uint8_t slot)
{
    clear_row(STATUS_ROW);
    c_puts("Status: Launching disk $");
    c_put_hex8(slot);
    c_puts("...");

    launch_slot = slot;
    __asm__("lda %v", launch_slot);
    __asm__("jmp $F800");
}

/* ---- UART Protocol (compatible with timmy_sd) ---- */

static uint8_t uart_getc_timeout(uint8_t *out)
{
    uint16_t hi;
    uint8_t  lo;

    for (hi = 0; hi < 400u; hi++) {
        for (lo = 0; lo < 255u; lo++) {
            if (UART_STATUS & UART_STATUS_RX_READY) {
                *out = UART_DATA;
                return 1;
            }
        }
    }
    return 0;
}

static void uart_drain(void)
{
    uint8_t dummy;
    uint16_t idle = 0;

    while (idle < 4000u) {
        if (UART_STATUS & UART_STATUS_RX_READY) {
            dummy = UART_DATA;
            (void)dummy;
            idle = 0;
        } else {
            idle++;
        }
    }
}

static uint8_t read_sector_no(void)
{
    uint8_t b0, b1, b2, b3;

    if (!uart_getc_timeout(&b0)) return 0;
    if (!uart_getc_timeout(&b1)) return 0;
    if (!uart_getc_timeout(&b2)) return 0;
    if (!uart_getc_timeout(&b3)) return 0;

    sector = ((uint32_t)b0 << 24) |
             ((uint32_t)b1 << 16) |
             ((uint32_t)b2 <<  8) |
              (uint32_t)b3;
    return 1;
}

static void upl_read_sector(void)
{
    uint16_t x;
    uint8_t csum = 0;

    if (!read_sector_no()) {
        uart_putc_blocking(RESP_NAK);
        set_status("Read timeout");
        return;
    }

    clear_row(STATUS_ROW);
    c_puts("Status: Reading sector 0x");
    show_sector_hex(sector);

    sd_read_sector(bank, sector, secbuf);

    uart_putc_blocking(RESP_ACK);
    for (x = 0; x < 512u; x++) {
        uint8_t b = secbuf[x];
        csum += b;
        uart_putc_blocking(b);
    }
    uart_putc_blocking(csum);
}

static void upl_write_sector(void)
{
    uint16_t x;
    uint8_t b, rx_csum, csum = 0;

    if (!read_sector_no()) {
        uart_putc_blocking(RESP_NAK);
        set_status("Write addr timeout");
        return;
    }

    uart_putc_blocking(RESP_ACK);

    /* Tight RX loop: no VGA output until all bytes are received */
    for (x = 0; x < 512u; x++) {
        if (!uart_getc_timeout(&b)) {
            uart_drain();
            uart_putc_blocking(RESP_NAK);
            set_status("Write data timeout");
            return;
        }
        secbuf[x] = b;
        csum += b;
    }

    if (!uart_getc_timeout(&rx_csum) || rx_csum != csum) {
        uart_drain();
        uart_putc_blocking(RESP_NAK);
        set_status("Write checksum error");
        return;
    }

    clear_row(STATUS_ROW);
    c_puts("Status: Writing sector 0x");
    show_sector_hex(sector);

    sd_write_sector(bank, sector, secbuf);
    uart_putc_blocking(RESP_ACK);
}

/* ---- SD Catalog & Launcher UI ---- */

static uint8_t total_pages(void)
{
    if (num_disks == 0) return 1;
    return (uint8_t)((num_disks + PAGE_SIZE - 1u) / PAGE_SIZE);
}

static void draw_ui(void)
{
    uint8_t i, pages, key_ch;
    uint16_t start, idx;

    c_clear(' ');
    c_gotoxy(0, 0);
    c_puts("Timmy65 SD Launcher & Uploader  |  Bank: #");
    c_put_hex8(bank);
    c_puts("  |  SD: ");
    c_puts(sd_is_init ? "READY" : "NOT INIT");

    c_gotoxy(0, 1);
    for (i = 0; i < 79u; i++) c_putc('-');

    pages = total_pages();
    if (cur_page >= pages) cur_page = (uint8_t)(pages - 1u);

    c_gotoxy(0, 2);
    c_puts("Disks: ");
    put_dec(num_disks);
    c_puts("   Page ");
    put_dec((uint16_t)cur_page + 1u);
    c_putc('/');
    put_dec(pages);

    c_gotoxy(0, 3);
    c_puts("Key  Slot  Name");

    start = (uint16_t)cur_page * PAGE_SIZE;
    for (i = 0; i < PAGE_SIZE; i++) {
        idx = start + i;
        c_gotoxy(0, (uint8_t)(LIST_ROW + i));
        if (idx < num_disks) {
            key_ch = (i < 10u) ? (uint8_t)('0' + i) : (uint8_t)('A' + (i - 10u));
            c_putc('[');
            c_putc((char)key_ch);
            c_puts("]  $");
            c_put_hex8(disk_slots[idx]);
            c_puts("   ");
            c_puts(disk_names[idx]);
        }
    }

    c_gotoxy(0, HELP_ROW);
    c_puts("Keys: [0-9,A-F] Run  [G] Run Slot#  [N/P] Page  [R] Rescan  [Q] Quit");
    set_status("Ready (waiting for key or timmy_sd)");
}

static void scan_disks(void)
{
    uint16_t slot;
    uint8_t i;
    uint32_t sec;

    num_disks = 0;
    cur_page  = 0;

    if (!sd_is_init) {
        draw_ui();
        set_status("SD card not initialized");
        return;
    }

    draw_ui();
    for (slot = 0; slot < MAX_DISKS; slot++) {
        if ((slot & 7u) == 0) {
            clear_row(STATUS_ROW);
            c_puts("Status: Scanning slot $");
            c_put_hex8((uint8_t)slot);
            c_puts("/FF...");
        }

        /* slot * 96 == (slot << 6) + (slot << 5) */
        sec = ((uint32_t)slot << 6) + ((uint32_t)slot << 5);
        sd_read_sector(bank, sec, secbuf);

        if (secbuf[0] != 0x00u) {
            disk_slots[num_disks] = (uint8_t)slot;
            for (i = 0; i < NAME_LEN; i++) {
                disk_names[num_disks][i] = (char)secbuf[i];
            }
            disk_names[num_disks][NAME_LEN] = '\0';
            num_disks++;
        }
    }

    draw_ui();
}

static void prompt_run_slot(void)
{
    char buf[8];
    uint8_t slot;

    clear_row(STATUS_ROW);
    c_puts("Run disk slot (hex 00-FF): ");
    c_gets(buf, sizeof(buf), 1);

    if (parse_hex8(buf, &slot)) {
        launch_disk(slot);
    } else {
        set_status("Cancelled / invalid slot");
    }
}

static void init_sd(void)
{
    sd_init_card(bank);
}

int main(void)
{
    uint8_t ch, cmd, new_bank;
    int8_t nib;
    uint16_t idx;

    init_sd();
    scan_disks();

    for (;;) {
        ch = uart_getc_blocking();

        /* Binary framing from timmy_sd */
        if (ch == SYNC0) {
            if (!uart_getc_timeout(&ch) || ch != SYNC1) continue;
            if (!uart_getc_timeout(&cmd)) continue;

            switch (cmd) {
                case CMD_PING:
                    uart_putc_blocking(RESP_ACK);
                    set_status("Synced (PING)");
                    break;

                case CMD_BANK:
                    if (!uart_getc_timeout(&new_bank)) {
                        uart_putc_blocking(RESP_NAK);
                        break;
                    }
                    bank = new_bank;
                    init_sd();
                    draw_ui();
                    uart_putc_blocking(sd_is_init ? RESP_ACK : RESP_NAK);
                    break;

                case CMD_READ:
                    upl_read_sector();
                    break;

                case CMD_WRITE:
                    upl_write_sector();
                    break;

                default:
                    uart_drain();
                    uart_putc_blocking(RESP_NAK);
                    clear_row(STATUS_ROW);
                    c_puts("Status: Unknown cmd 0x");
                    c_put_hex8(cmd);
                    break;
            }
            continue;
        }

        /* Interactive launcher keys */
        if (ch == 'q' || ch == 'Q') {
            set_status("Exiting...");
            return 0;
        } else if (ch == 'n' || ch == 'N' || ch == '>' || ch == '.') {
            if ((uint8_t)(cur_page + 1u) < total_pages()) {
                cur_page++;
                draw_ui();
            }
        } else if (ch == 'p' || ch == 'P' || ch == '<' || ch == ',') {
            if (cur_page > 0) {
                cur_page--;
                draw_ui();
            }
        } else if (ch == 'r' || ch == 'R') {
            init_sd();
            scan_disks();
        } else if (ch == 'g' || ch == 'G') {
            prompt_run_slot();
        } else {
            nib = hex_nibble((char)ch);
            if (nib >= 0) {
                idx = (uint16_t)cur_page * PAGE_SIZE + (uint16_t)nib;
                if (idx < num_disks) {
                    launch_disk(disk_slots[idx]);
                }
            }
        }
    }
}