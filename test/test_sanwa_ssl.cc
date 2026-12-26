/*
* Host tests for the Sanwa SSL decoder, using the fake UART and clock in
* core/core.h (no ESP32 needed):
*   cd test
*   g++ -std=c++11 -Wall -Wextra -I. -I../src ../src/sanwa_ssl.cpp test_sanwa_ssl.cc -o test_sanwa_ssl
*   ./test_sanwa_ssl
*/

#include <cstdio>
#include <cstdlib>
#include <vector>
#include "sanwa_ssl.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

/* Builds a 10-byte frame: header, CH1..CH4 big-endian, sum of bytes 0-8 */
static std::vector<uint8_t> Frame(uint16_t a, uint16_t b, uint16_t c, uint16_t d,
                                  uint8_t header = 0x01) {
  const uint16_t ch[4] = {a, b, c, d};
  std::vector<uint8_t> f(10);
  f[0] = header;
  for (int i = 0; i < 4; i++) {
    f[1 + 2 * i] = uint8_t(ch[i] >> 8);
    f[2 + 2 * i] = uint8_t(ch[i] & 0xFF);
  }
  uint8_t sum = 0;
  for (int i = 0; i < 9; i++) sum += f[i];
  f[9] = sum;
  return f;
}

static void Send(HardwareSerial &uart, const std::vector<uint8_t> &bytes) {
  uart.Inject(bytes.data(), bytes.size());
}

/* Moves the fake clock on by us microseconds */
static void Wait(uint32_t us) { FakeMicros() += us; }

static bool Is(const gti::SslData &d, uint16_t a, uint16_t b, uint16_t c, uint16_t e) {
  return d.ch[0] == a && d.ch[1] == b && d.ch[2] == c && d.ch[3] == e;
}

int main() {
  /* A whole frame decodes */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    CHECK(uart.baud_ == 115200);
    Wait(1000);
    Send(uart, Frame(1500, 1000, 2000, 1234));
    CHECK(rx.Read());
    CHECK(Is(rx.data(), 1500, 1000, 2000, 1234));
    CHECK(rx.bad_frames() == 0);
    CHECK(!rx.Read());  /* nothing new */
  }

  /* A bad checksum is rejected and counted */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    std::vector<uint8_t> f = Frame(1500, 1500, 1500, 1500);
    f[9] ^= 0x55;
    Send(uart, f);
    CHECK(!rx.Read());
    CHECK(rx.bad_frames() == 1);
  }

  /* What a real Sanwa radio sends (5 Dec 2026 capture): 0x02 as the header on
  * about 1 frame in 20, and a throttle from 1325 down to 258 at full brake.
  * Every one of these frames must be read, or the throttle freezes. */
  for (int header = 1; header <= 2; header++) {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    for (int throttle = 1325; throttle >= 258; throttle--) {
      Wait(1700);
      CHECK(!rx.Read());
      Send(uart, Frame(1500, uint16_t(throttle), 1500, 1500, uint8_t(header)));
      CHECK(rx.Read());
      CHECK(Is(rx.data(), 1500, uint16_t(throttle), 1500, 1500));
      if (failures > 10) break;
    }
    CHECK(rx.bad_frames() == 0);
  }

  /* Any other header is rejected */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    Send(uart, Frame(1500, 1500, 1500, 1500, 0x03));
    CHECK(!rx.Read());
  }

  /* A channel outside 100..2500 is rejected */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    Send(uart, Frame(1500, 2600, 1500, 1500));
    CHECK(!rx.Read());
    CHECK(rx.bad_frames() == 1);
  }

  /* A frame that arrives in two pieces with no gap between them */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    const std::vector<uint8_t> f = Frame(1100, 1200, 1300, 1400);
    Send(uart, std::vector<uint8_t>(f.begin(), f.begin() + 4));
    CHECK(!rx.Read());
    Wait(100);  /* less than the 500 us gap */
    Send(uart, std::vector<uint8_t>(f.begin() + 4, f.end()));
    CHECK(rx.Read());
    CHECK(Is(rx.data(), 1100, 1200, 1300, 1400));
  }

  /* A frame cut short by a gap is dropped, and the next frame still decodes */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    const std::vector<uint8_t> f = Frame(1500, 1500, 1500, 1500);
    Send(uart, std::vector<uint8_t>(f.begin(), f.begin() + 6));
    CHECK(!rx.Read());
    Wait(5000);
    CHECK(!rx.Read());  /* sees the gap */
    Send(uart, Frame(1600, 1400, 1500, 1500));
    CHECK(rx.Read());
    CHECK(Is(rx.data(), 1600, 1400, 1500, 1500));
    CHECK(rx.bad_frames() == 1);
  }

  /* Several frames in one read: data() holds the newest */
  {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    Send(uart, Frame(1000, 1000, 1000, 1000));
    Send(uart, Frame(2000, 2000, 2000, 2000));
    CHECK(rx.Read());
    CHECK(Is(rx.data(), 2000, 2000, 2000, 2000));
  }

  /* Random junk (including stray 0x01s), then a gap: the next frame is always
  * read correctly, and junk alone never yields a frame with these values */
  std::srand(42);
  for (int run = 0; run < 20000 && failures < 10; run++) {
    HardwareSerial uart;
    gti::SslRx rx(&uart);
    rx.Begin();
    Wait(1000);
    std::vector<uint8_t> junk(std::rand() % 30);
    for (size_t i = 0; i < junk.size(); i++) {
      junk[i] = (std::rand() % 4 == 0) ? 0x01 : uint8_t(std::rand());
    }
    Send(uart, junk);
    rx.Read();
    Wait(1000);
    rx.Read();
    const uint16_t a = uint16_t(800 + std::rand() % 1400);
    const uint16_t b = uint16_t(800 + std::rand() % 1400);
    Send(uart, Frame(a, b, 1517, 1483));
    CHECK(rx.Read());
    CHECK(Is(rx.data(), a, b, 1517, 1483));
  }

  if (failures == 0) std::printf("All Sanwa SSL tests passed\n");
  return failures == 0 ? 0 : 1;
}
