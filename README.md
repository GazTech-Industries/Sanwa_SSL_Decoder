# Gaz Tech Industries SSL

Arduino decoder for the Sanwa SSL receiver protocol, aimed at ESP32. It reads the 4 channels from a Sanwa receiver in SSL mode and reports each one as a servo pulse width in microseconds.

The protocol was reverse engineered on [rockcrawler.de](https://www.rockcrawler.de/thread/53096-sanwa-ssl-protokoll-reverse-engineered/). The notes are in [protocol_info/ssl_protocol.txt](protocol_info/ssl_protocol.txt).

## Protocol

The signal is a standard UART: 115200 baud, 8N1, idle high, not inverted. Each frame is 10 bytes:

| Byte | Content |
|------|---------|
| 0 | Header, usually `0x01`; about 1 frame in 20 uses `0x02` (meaning unknown, channel data is normal) |
| 1-2 | CH1, high byte then low byte |
| 3-4 | CH2 |
| 5-6 | CH3 |
| 7-8 | CH4 |
| 9 | Sum of bytes 0-8, low 8 bits |

Each channel value is a pulse width in µs, so `0x03 0xE8` is 1000 µs.

## Wiring (ESP32)

```
Receiver SSL signal ── 1k ── any free GPIO (RX)
Receiver GND ──────────────── ESP32 GND
```

ESP32 pins are 3.3 V only. Measure the SSL line's idle level before you connect it. If it is above 3.3 V, use a divider or a level shifter. The 1k series resistor is recommended either way.

## Installing

PlatformIO (`platformio.ini`), pinned to a release tag:

```ini
lib_deps =
    https://github.com/GazTech-Industries/Sanwa_SSL_Decoder.git#v1.0.1
```

Arduino IDE: download the repository as a zip and use *Sketch > Include Library > Add .ZIP Library*.

## Usage

```cpp
#include "sanwa_ssl.h"

gti::SslRx ssl_rx(&Serial1, 16);  // UART, RX pin (TX is left unused)

void setup() {
  ssl_rx.Begin();
}

void loop() {
  if (ssl_rx.Read()) {
    gti::SslData data = ssl_rx.data();
    // data.ch[0..3] are pulse widths in us
  }
}
```

The full example is [examples/arduino/ssl_example](examples/arduino/ssl_example/ssl_example.ino).

| Call | Purpose |
|------|---------|
| `SslRx(&SerialN, rx_pin)` | ESP32 constructor. You can pass a TX pin as an optional third argument. |
| `SslRx(&SerialN)` | Uses the UART's default pins. This is also the constructor for non-ESP32 boards. |
| `Begin()` | Starts the UART at 115200 8N1. |
| `Read()` | Returns true if a new valid frame arrived. Call it as often as possible. |
| `data()` | Returns the latest frame: `ch[0..3]` in µs. |
| `bad_frames()` | Count of rejected frames. If it climbs steadily, look for wiring, level or noise problems. |

The SSL protocol has no failsafe flag. To detect signal loss, track the time since `Read()` last returned true, as the example does.

## Frame sync

`0x01` can also appear inside channel and checksum bytes, so the decoder can't find frames from the header byte alone. It uses two checks:

1. **The gap between frames.** If `Read()` finds the RX buffer empty and nothing has been read for 500 µs, the next byte must start a frame. On ESP32 this works well: the UART driver releases each frame in one piece once the line goes idle, so any loop faster than the frame rate will see the gap.
2. **Frame content.** A frame must start with `0x01` or `0x02`, have a matching checksum, and have every channel between 100 and 2500. After a bad frame, the decoder slides forward to the next header byte.

If the loop is too slow to see the gaps, only the content check is left. Then there is one rare failure: with every channel held perfectly still, about 1 in 30,000 start-ups can lock onto a shifted frame. It clears as soon as any channel changes or a gap is seen. Keeping `loop()` fast avoids it.

## Not yet confirmed on hardware

These values come from the write-up or are estimates. Check them against a logic analyzer capture:

- **Gap threshold.** The 500 µs value assumes the gap between frames is longer than that. A capture from one Sanwa radio showed a gap of about 1.8 ms (a frame every 2.6 ms). If another radio's gap is shorter than 500 µs, gap sync never triggers and the decoder relies on content checks only.
- **Channel range.** 100-2500 is assumed to cover every real channel value. A capture from a Sanwa radio showed the throttle channel reaching 258 at full brake, so the range is kept loose.
- **Code10 data.** The write-up mentions Code10 but doesn't decode it, so this library doesn't either.

## Tests

The tests run on a PC using a fake UART. They cover the decoder logic, including timing simulations of both byte-by-byte and ESP32-style delivery.

```
cd test
g++ -std=c++11 -Wall -Wextra -I. -I../src ../src/sanwa_ssl.cpp test_sanwa_ssl.cc -o test_sanwa_ssl
./test_sanwa_ssl
```

GitHub Actions runs these tests and builds the example for an ESP32-S3 and an ESP32-C3 on every push. To release a new version, bump `version` in both `library.json` and `library.properties` and merge to main; the `vX.Y.Z` tag is made automatically.
