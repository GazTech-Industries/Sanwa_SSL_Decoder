/*
* Gaz Tech Industries
* Sanwa SSL receiver decoder - example
*
* Wiring (ESP32):
*   Receiver SSL signal -> 1k resistor -> SSL_RX_PIN
*   Receiver ground     -> ESP32 GND
* ESP32 pins are 3.3 V only. Measure the SSL line's idle level before
* connecting; if it is above 3.3 V, use a divider or level shifter.
*
* Other boards with a spare hardware UART: use gti::SslRx ssl_rx(&Serial1);
*/

#include "sanwa_ssl.h"

#if defined(ESP32)
/* Any free GPIO works; the ESP32 can route a UART's RX to most pins */
constexpr int8_t SSL_RX_PIN = 16;
gti::SslRx ssl_rx(&Serial1, SSL_RX_PIN);
#else
gti::SslRx ssl_rx(&Serial1);
#endif
gti::SslData data;
uint32_t last_frame_ms = 0;
uint32_t last_print_ms = 0;

void setup() {
  /* Serial to display data */
  Serial.begin(115200);
  while (!Serial) {}
  ssl_rx.Begin();
}

void loop() {
  /* Call Read() as often as possible: polling during the gap between
  * frames is what lets the decoder find frame boundaries by timing. */
  if (ssl_rx.Read()) {
    data = ssl_rx.data();
    last_frame_ms = millis();
  }
  /* Printing every frame would block the loop; 10 Hz is plenty to watch */
  if (millis() - last_print_ms >= 100) {
    last_print_ms = millis();
    if (millis() - last_frame_ms > 100) {
      Serial.println("No SSL signal");
      return;
    }
    for (int8_t i = 0; i < data.NUM_CH; i++) {
      Serial.print(data.ch[i]);
      Serial.print("\t");
    }
    Serial.print("bad frames: ");
    Serial.println(ssl_rx.bad_frames());
  }
}
