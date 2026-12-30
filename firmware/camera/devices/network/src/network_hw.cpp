#include "network.h"

#include <atomic>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"
#if CONFIG_OC_EMULATOR
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#endif

namespace oc {
namespace network {

namespace {
const uint64_t kRetryUs = 2000000U;

std::atomic<int> state{static_cast<int>(State::kOff)};
std::atomic<uint32_t> address{0U};
std::atomic<int> reason{0};

void setAddress(void*, esp_event_base_t, int32_t, void* data) {
  address = static_cast<ip_event_got_ip_t*>(data)->ip_info.ip.addr;
  state = static_cast<int>(State::kJoined);
}

#if !CONFIG_OC_EMULATOR
esp_timer_handle_t retry = nullptr;

void onWifi(void*, esp_event_base_t, int32_t event, void* data) {
  if (event == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (event == WIFI_EVENT_STA_DISCONNECTED) {
    reason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
    address = 0U;
    if (state != static_cast<int>(State::kOff)) {
      state = static_cast<int>(State::kJoining);
      esp_timer_stop(retry);
      esp_timer_start_once(retry, kRetryUs);
    }
  }
}

void tryAgain(void*) {
  if (state != static_cast<int>(State::kOff)) {
    esp_wifi_connect();
  }
}
#endif
}  // namespace

#if CONFIG_OC_EMULATOR
// Espressif's emulator has no Wi-Fi, only a simulated Ethernet port. Everything
// above this file is the same.
bool begin() {
  const esp_netif_config_t config = ESP_NETIF_DEFAULT_ETH();
  eth_mac_config_t mac = ETH_MAC_DEFAULT_CONFIG();
  eth_phy_config_t phy = ETH_PHY_DEFAULT_CONFIG();
  phy.autonego_timeout_ms = 100;
  if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK ||
      esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, setAddress, nullptr) != ESP_OK) {
    return false;
  }
  esp_netif_t* netif = esp_netif_new(&config);
  const esp_eth_config_t eth =
      ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac), esp_eth_phy_new_dp83848(&phy));
  esp_eth_handle_t handle = nullptr;
  state = static_cast<int>(State::kJoining);
  return esp_eth_driver_install(&eth, &handle) == ESP_OK &&
         esp_netif_attach(netif, esp_eth_new_netif_glue(handle)) == ESP_OK && esp_eth_start(handle) == ESP_OK;
}

bool join(const WifiSettings&) { return true; }
#else
bool begin() {
  const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  const esp_timer_create_args_t timer = {tryAgain, nullptr, ESP_TIMER_TASK, "wifi", true};
  if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK) {
    return false;
  }
  esp_netif_t* netif = esp_netif_create_default_wifi_sta();
  return netif != nullptr && esp_netif_set_hostname(netif, "conqueror") == ESP_OK &&
         esp_timer_create(&timer, &retry) == ESP_OK && esp_wifi_init(&init) == ESP_OK &&
         // Our own copy of the password is the only one (hal/settings).
         esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK &&
         esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifi, nullptr) == ESP_OK &&
         esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, setAddress, nullptr) == ESP_OK &&
         esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK;
}

bool join(const WifiSettings& wifi) {
  state = static_cast<int>(State::kOff);
  address = 0U;
  esp_timer_stop(retry);
  esp_wifi_stop();
  if (wifi.ssid[0] == '\0') {
    return true;
  }
  wifi_config_t config = {};
  // These fields hold 32 and 64 bytes, without a zero when they're full.
  memcpy(config.sta.ssid, wifi.ssid, strnlen(wifi.ssid, sizeof config.sta.ssid));
  memcpy(config.sta.password, wifi.password, strnlen(wifi.password, sizeof config.sta.password));
  // Nothing weaker than WPA2, so a copy of the network without a password is refused (S11).
  config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
  config.sta.pmf_cfg.capable = true;
  config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
  // With several access points of the same name, the strongest.
  config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  const bool ok = esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK;
  memset(&config, 0, sizeof config);
  state = static_cast<int>(State::kJoining);
  // Without power saving, which delays what arrives by up to a few hundred ms.
  return ok && esp_wifi_start() == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK;
}
#endif

bool format(char* out, size_t size) {
  int signal = 0;
#if !CONFIG_OC_EMULATOR
  if (state == static_cast<int>(State::kJoined)) {
    esp_wifi_sta_get_rssi(&signal);
  }
#endif
  esp_ip4_addr_t ip = {};
  ip.addr = address;
  const int n = snprintf(out, size, "{N,%d,%d.%d.%d.%d,%d,%d}\n", state.load(), esp_ip4_addr1_16(&ip),
                         esp_ip4_addr2_16(&ip), esp_ip4_addr3_16(&ip), esp_ip4_addr4_16(&ip), signal,
                         reason.load());
  return n > 0 && static_cast<size_t>(n) < size;
}

}  // namespace network
}  // namespace oc
