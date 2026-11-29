# Small Frame Serial / HC-12 Network Protocol (`network.src`)

A lightweight, dependency-free C networking library designed for reliable point-to-point and addressed multi-node communication over serial and half-duplex RF links such as **HC-12** wireless transceivers.

It uses compact framed packets, dual CRC-8 checksums (header and payload), configurable payload limits, stop-and-wait automatic ACKs, and "turbo" commands (`>= 0x80`) for application-controlled responses.

---

## Features

* **Compact Wire Framing:** Designed around small packet bursts to respect tight transceiver FIFOs (such as the HC-12's 16-byte buffer), while allowing configurable payload sizes (`NET_PAYLOAD_SZ`) up to 255 bytes.
* **Dual CRC-8 Integrity:** Separate CRC-8 checks (`poly = 0x07`) protect the 5-byte header and the variable-length payload independently.
* **8-Bit Addressing + Broadcast:** Supports up to 254 unique node addresses (`0x00`–`0xFE`) plus broadcast (`0xFF`).
* **Automatic Payload-Echo ACKs:** Standard commands (`0x02`–`0x7F`) addressed to a specific node automatically trigger an `ACK` frame echoing the exact payload back to the sender for verification.
* **Turbo Commands (`>= 0x80`):** Commands with bit 7 set bypass automatic low-level ACKs so the receiving application can perform long operations (such as EEPROM/flash writes and readback verification) before sending a custom reply.
* **Heterogeneous Node Support:** If a node with a smaller `NET_PAYLOAD_SZ` receives a valid header whose `paylen` exceeds its local buffer, it cleanly drains the incoming payload and CRC bytes to stay synchronized on the serial stream.
* **Zero Dynamic Allocation:** Uses a single flat `struct net_frame` with no heap usage, making it ideal for constrained microcontrollers (e.g., ATtiny3226) as well as Linux/PC hosts.

---

## Wire Frame Format

Every packet on the wire has the following layout (`6 + paylen` bytes total):

| Offset | Field | Size | Description |
| :--- | :--- | :--- | :--- |
| `0` | `sync` | 1 byte | Start-of-frame marker (`0x55` / `NET_SYNC_VALUE`) |
| `1` | `src_addr` | 1 byte | Sender's node address (`net_addr`) |
| `2` | `dst_addr` | 1 byte | Target node address (`0xFF` = `NET_ADDR_BROADCAST`) |
| `3` | `cmd` | 1 byte | Command identifier (`0x00`–`0xFF`) |
| `4` | `paylen` | 1 byte | Payload byte count (`1` to `NET_PAYLOAD_SZ`) |
| `5` | `hdrcrc8` | 1 byte | CRC-8 (`0x07`) computed over bytes `0..4` |
| `6` | `payload` | `paylen` bytes | Application payload data |
| `6 + paylen` | `paycrc8` | 1 byte | CRC-8 (`0x07`) computed over `payload[0..paylen-1]` |

> **HC-12 Sizing Note:** The HC-12 module has a 16-byte internal FIFO. Keeping `NET_PAYLOAD_SZ <= 8` keeps total frame size at `<= 14` bytes (`6 + 8`), avoiding FIFO overruns during bursts. Larger payloads (e.g., `NET_PAYLOAD_SZ = 64`) also work well when paired with application-level retries and brief inter-frame pacing.

---

## Command Types & ACK Behavior

| Command Range | Constant / Meaning | Auto-ACK? | Notes |
| :--- | :--- | :--- | :--- |
| `0x00` | `NET_CMD_ACK` | No | Automatically sent in response to valid unicast commands (`0x02`–`0x7F`); echoes the original payload. |
| `0x01` | `NET_CMD_NAK` | No | Reserved negative acknowledgement command. |
| `0x02` | `NET_CMD_PING` | Yes (unicast) | Standard connectivity/round-trip test command. |
| `0x03` | `NET_CMD_STATUS` | Yes (unicast) | General device status command. |
| `0x04`–`0x7F` | Application-defined | Yes (unicast) | Custom commands that expect an automatic low-level ACK (unless sent to `NET_ADDR_BROADCAST`). |
| `0x80`–`0xFF` | **Turbo Commands** | **No** | Application handles all replies explicitly. **Note:** Replies to turbo commands should also use `cmd >= 0x80` so the host does not auto-ACK the reply. |

---

## Integration & Porting

`network.src` is designed to be included directly into your C/C++ project after defining optional configuration macros and implementing three platform hardware hooks.

### 1. Configuration Macros (Optional)

Define these *before* `#include "network.src"`:

```c
#define NET_PAYLOAD_SZ 64   // Max payload bytes (default: 8)
//#define NET_DEBUG         // Enable printf() debug diagnostics
#include "network.src"
```

### 2. Required Platform Hooks

You must provide implementations for three functions and set your node's address in `net_addr`:

```c
uint8_t net_addr;                        // Set to this node's address (e.g., 0x00 for host, 0x01 for device)

int net_read_byte(void);                 // Read 1 byte (0..255), or return -1 on timeout/error
int net_write_byte(const int x);         // Write 1 byte, return 0 on success or -1 on error
unsigned long net_millis(void);          // Monotonic millisecond counter
```

> **Important on `net_read_byte()`:** Once a `0x55` sync byte is detected, `net_recv_frame_immediate()` reads the remaining header, payload, and CRC bytes sequentially. Your `net_read_byte()` implementation **must block briefly with a per-byte timeout** (e.g., via `VTIME` on POSIX `termios` or a UART timeout loop on AVR) rather than returning `-1` immediately when the RX register is temporarily empty mid-packet.

---

## API Reference

### `int net_send_frame(struct net_frame *f, uint8_t dst_addr, unsigned long timeout)`
Populates `sync`, `src_addr`, `dst_addr`, `hdrcrc8`, and `paycrc8`, then transmits the frame.
* **Caller must set:** `f->cmd`, `f->paylen` (`1..NET_PAYLOAD_SZ`), and `f->payload[0..paylen-1]`.
* **ACK handling:** If `f->cmd` is in `0x02..0x7F` and `dst_addr != NET_ADDR_BROADCAST`, `net_send_frame()` waits up to `timeout` ms for a matching `NET_CMD_ACK` whose payload matches the transmitted payload.
* **Returns:** `0` on success, `-1` on invalid length, write error, ACK mismatch, or ACK timeout.

### `int net_recv_frame(struct net_frame *f, unsigned long timeout)`
Polls for a valid incoming frame addressed to `net_addr` or `NET_ADDR_BROADCAST` for up to `timeout` milliseconds (`0` = wait indefinitely).
* Automatically transmits a `NET_CMD_ACK` when receiving a valid unicast frame with `cmd` in `0x02..0x7F`.
* **Returns:** `0` when a valid frame for this node is received (populated in `*f`), or `-1` on timeout.

### `int net_recv_frame_immediate(struct net_frame *f)`
Attempts to read and validate a single incoming frame without an outer retry loop. Used internally by `net_recv_frame()`, or directly when polling inside a tight microcontroller main loop.

### `int net_send_ack(struct net_frame *f)` / `int net_send_nak(struct net_frame *f)`
Sends an `ACK` or `NAK` frame back to `f->src_addr` echoing `f->payload`.

---

## Usage Examples

### Sending a Standard Command (Auto-ACK)

```c
struct net_frame f;
memset(&f, 0, sizeof(f));

net_addr     = 0x00;          // Host address
f.cmd        = NET_CMD_PING;
f.paylen     = 4;
f.payload[0] = 0xDE;
f.payload[1] = 0xAD;
f.payload[2] = 0xBE;
f.payload[3] = 0xEF;

// Sends frame to node 0x01 and waits up to 500 ms for matching ACK
if (net_send_frame(&f, 0x01, 500) == 0) {
    // Delivered and verified
}
```

### Sending a Turbo Command (`>= 0x80`) with Explicit App Reply

**Host Side:**
```c
struct net_frame f;
f.cmd        = 0x87;          // Turbo command (>= 0x80, no auto-ACK)
f.paylen     = 8;
// ... fill f.payload ...

if (net_send_frame(&f, 0x01, 500) == 0) {
    // Wait for device's explicit turbo response (also >= 0x80)
    if (net_recv_frame(&f, 500) == 0 && f.cmd == 0x88) {
        // Handle verified device reply
    }
}
```

**Device Side:**
```c
struct net_frame f;
net_addr = 0x01;

if (net_recv_frame(&f, 500) == 0) {
    if (f.cmd == 0x87) {
        // Perform work (e.g., write & verify EEPROM), update payload with status
        f.cmd = 0x88;         // Use >= 0x80 so host does not auto-ACK this reply
        net_send_frame(&f, f.src_addr, 500);
    }
}
```

---

## Operational Best Practices (HC-12 / Half-Duplex RF)

1. **Avoid Back-to-Back Unacknowledged Bursts:** Never transmit two frames immediately back-to-back over an HC-12. Wait for the `ACK` (for standard commands) or insert a short guard delay (e.g., `20–30 ms`) after broadcasts or non-acknowledged turbo commands.
2. **Design for Idempotent Retries:** If a remote node receives a command and sends an `ACK`, but that `ACK` is lost over RF, the sender will time out and retry. Designing commands around absolute state (e.g., *"write 32 bytes at address `0x0040`"*) rather than relative increments makes retries safe.
3. **Disable `NET_DEBUG` on Microcontrollers:** Leave `NET_DEBUG` undefined on resource-constrained targets like the ATtiny3226 to avoid pulling `printf()` into flash and slowing down serial receive timing.

---

## Running the Linux PC Demo

The included PC demo forks into a **Host** process (`/dev/ttyUSB0`) and a **Device** process (`/dev/ttyUSB1`) over a pair of USB-UART adapters (and optional HC-12 transceivers) at `9600` baud to test unicast pings, timeout recovery, broadcasts, turbo commands, and a 10,000-packet randomized stress test.

```bash
gcc -O2 -Wall pcdemo.c -o pcdemo
./pcdemo
```