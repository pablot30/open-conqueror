#include "unoline.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"

namespace oc {
namespace unoline {

namespace {
const uart_port_t kPort = UART_NUM_1;
const int kBaud = 9600;
const gpio_num_t kToUno = GPIO_NUM_40;
const gpio_num_t kFromUno = GPIO_NUM_3;
const int kBuffer = 512;
const int64_t kByteUs = 1000000 * 10 / kBaud;  // with its start and stop bits
const int64_t kMaxWaitUs = 48 * kByteUs;
bool started = false;
int64_t busyUntilUs = 0;  // when everything written so far will have gone out

int64_t waitUs() {
  const int64_t left = busyUntilUs - esp_timer_get_time();
  return left > 0 ? left : 0;
}

bool send(const char* text, size_t length) {
  busyUntilUs = esp_timer_get_time() + waitUs() + static_cast<int64_t>(length) * kByteUs;
  return uart_write_bytes(kPort, text, length) == static_cast<int>(length);
}
}  // namespace

bool begin() {
  uart_config_t config = {};
  config.baud_rate = kBaud;
  config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE;
  config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  config.source_clk = UART_SCLK_DEFAULT;
  started = uart_driver_install(kPort, kBuffer, kBuffer, 0, nullptr, 0) == ESP_OK &&
            uart_param_config(kPort, &config) == ESP_OK &&
            uart_set_pin(kPort, kToUno, kFromUno, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK;
  return started;
}

bool write(const char* text, size_t length) {
  // An idle line takes even a message longer than the limit.
  return started && (waitUs() == 0 || waitUs() + static_cast<int64_t>(length) * kByteUs <= kMaxWaitUs) &&
         send(text, length);
}

void stopRobot() {
  // Past twice the limit, what waits last is a stop already.
  if (started && waitUs() <= 3 * kMaxWaitUs) {
    send("{S}", 3U);
  }
}

size_t read(uint8_t* out, size_t size) {
  const int n = started ? uart_read_bytes(kPort, out, size, 0) : 0;
  return n > 0 ? static_cast<size_t>(n) : 0U;
}

}  // namespace unoline
}  // namespace oc
