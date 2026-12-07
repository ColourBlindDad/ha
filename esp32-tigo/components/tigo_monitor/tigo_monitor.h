#pragma once

#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "tigo_protocol.h"

namespace esphome::tigo_monitor {

enum class PanelSensor { POWER, VOLTAGE_IN, VOLTAGE_OUT, CURRENT_IN, TEMPERATURE, RSSI, DUTY_CYCLE, COUNT };
enum class HubSensor {
  TOTAL_POWER, OPTIMISERS_REPORTING, UNMATCHED_COUNT, BARCODES_KNOWN,
  BYTES_PER_MINUTE, FRAMES_PER_MINUTE, POWER_REPORTS_PER_MINUTE, CRC_ERRORS_PER_MINUTE, CRC_ERROR_RATE, COUNT
};
enum class HubText { STATUS, PANELS_NOT_HEARD, UNMATCHED_OPTIMISERS, BARCODES_HEARD, COUNT };

class TigoMonitor : public PollingComponent, public uart::UARTDevice, private proto::Decoder::Sink {
 public:
  void setup() override;
  void loop() override;
  void update() override;

  void set_stale_timeout(uint32_t timeout) { stale_timeout_ = timeout; }
  void set_preference_key(uint32_t key) { preference_key_ = key; }
  void add_panel(const proto::Address &address, const std::string &label);
  void set_panel_sensor(PanelSensor kind, sensor::Sensor *sensor);
  void set_hub_sensor(HubSensor kind, sensor::Sensor *sensor) { hub_[static_cast<size_t>(kind)] = sensor; }
  void set_hub_text(HubText kind, text_sensor::TextSensor *sensor) { texts_[static_cast<size_t>(kind)] = sensor; }

  std::string status_text();
  uint32_t get_total_bytes() { return decoder_.counters().bytes; }
  void log_bad_frames(uint8_t n) { decoder_.arm_bad_frame_dump(n); }
  uint16_t panels_configured() { return static_cast<uint16_t>(panels_.size()); }

 private:
  struct Panel {
    proto::Address address;
    std::string label;
    std::array<sensor::Sensor *, static_cast<size_t>(PanelSensor::COUNT)> sensors{};
  };

  void tick();
  void publish_minute();
  void save_addresses();
  void publish_hub(HubSensor kind, float value);
  void publish_text(HubText kind, const std::string &value);
  const proto::Node *latest(const Panel &panel) const;
  bool configured(const proto::Address &address) const;
  bool unmatched(const proto::Node &node) const;
  void on_power_report(const proto::Node &node) override;
  void on_address_changed(const proto::Node &node) override;
  void on_bad_frame(const char *hex) override;

  proto::Decoder decoder_{this};
  std::vector<Panel> panels_;
  std::array<sensor::Sensor *, static_cast<size_t>(HubSensor::COUNT)> hub_{};
  std::array<text_sensor::TextSensor *, static_cast<size_t>(HubText::COUNT)> texts_{};
  proto::Counters minute_start_;
  ESPPreferenceObject preference_;
  uint32_t stale_timeout_{120000};
  uint32_t preference_key_{};
  uint32_t last_tick_{};
  uint64_t now_{};
  bool addresses_changed_{};
};

}  // namespace esphome::tigo_monitor
