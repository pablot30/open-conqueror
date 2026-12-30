# Units are firmware/camera/<layer>/<unit>, like the UNO's. They're compiled
# into the main component, so adding one needs no change here.
file(GLOB UNIT_SOURCES ${CMAKE_CURRENT_LIST_DIR}/../*/*/src/*.cpp)
file(GLOB UNIT_INCLUDE_DIRS LIST_DIRECTORIES true ${CMAKE_CURRENT_LIST_DIR}/../*/*/src)

idf_component_register(
  SRCS main.cpp ${UNIT_SOURCES}
  INCLUDE_DIRS . ${UNIT_INCLUDE_DIRS} ../src/generated
  PRIV_REQUIRES app_update esp32-camera esp_driver_gpio esp_driver_uart esp_driver_usb_serial_jtag esp_eth esp_event
    esp_netif esp_psram esp_timer esp_wifi lwip mbedtls nvs_flash spi_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror -Wno-missing-field-initializers)
