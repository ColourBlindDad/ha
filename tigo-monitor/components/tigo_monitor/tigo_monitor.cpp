#include "tigo_monitor.h"

#include <algorithm>
#include <cmath>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::tigo_monitor {
namespace {

constexpr const char *TAG = "tigo_monitor";
constexpr uint32_t UNMATCHED_TIMEOUT = 120000;
constexpr uint8_t PREFERENCE_VERSION = 1;

struct SavedAddress {
  uint16_t gateway;
  uint16_t node;
  proto::Address address;
};

struct SavedTable {
  uint8_t version;
  uint8_t count;
  std::array<SavedAddress, 64> entries;
};

void append_item(std::string &text, const std::string &item) {
  constexpr size_t limit = 254;
  if (text.size() >= 3 && text.compare(text.size() - 3, 3, "...") == 0)
    return;
  if (!text.empty())
    text += ", ";
  text += item;
  // Leave space for an ellipsis on the final append, including a UTF-8 label.
  if (text.size() > limit - 3) {
    size_t end = limit - 3;
    while ((static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
      --end;
    text.resize(end);
    text += "...";
  }
}

}  // namespace

void TigoMonitor::setup() {
  tick();
  if (global_preferences != nullptr) {
    // A stable key scoped to this configured hub, independent of entity names.
    preference_ = global_preferences->make_preference<SavedTable>(0x5449474F ^ preference_key_);
    SavedTable table{};
    if (preference_.load(&table) && table.version == PREFERENCE_VERSION && table.count <= table.entries.size()) {
      for (size_t i = 0; i < table.count; ++i) {
        const auto &entry = table.entries[i];
        decoder_.restore_address(entry.gateway, entry.node, entry.address);
      }
    }
    set_interval("addresses", 600000, [this]() { save_addresses(); });
  }
  set_interval("minute", 60000, [this]() { publish_minute(); });
}

void TigoMonitor::tick() {
  const uint32_t current = millis();
  now_ += current - last_tick_;
  last_tick_ = current;
  decoder_.set_time(now_);
}

void TigoMonitor::loop() {
  tick();
  const auto noise_before = decoder_.counters().noise;
  const auto giants_before = decoder_.counters().giants;
  const auto short_before = decoder_.counters().packet_too_short;
  uint8_t buffer[64];
  for (size_t remaining = 4096; remaining != 0;) {
    const int ready = available();
    if (ready <= 0)
      break;
    const size_t count = std::min({remaining, sizeof(buffer), static_cast<size_t>(ready)});
    if (!read_array(buffer, count))
      break;
    decoder_.feed(buffer, count);
    remaining -= count;
  }
  const auto &counters = decoder_.counters();
  if (counters.noise != noise_before || counters.giants != giants_before || counters.packet_too_short != short_before)
    ESP_LOGV(TAG, "Bus noise +%u, oversized frames +%u, packets too short +%u",
             static_cast<unsigned>(counters.noise - noise_before),
             static_cast<unsigned>(counters.giants - giants_before),
             static_cast<unsigned>(counters.packet_too_short - short_before));
}

void TigoMonitor::add_panel(const proto::Address &address, const std::string &label) {
  panels_.push_back(Panel{address, label, {}});
}

void TigoMonitor::set_panel_sensor(PanelSensor kind, sensor::Sensor *sensor) {
  panels_.back().sensors[static_cast<size_t>(kind)] = sensor;
}

bool TigoMonitor::configured(const proto::Address &address) const {
  return std::any_of(panels_.begin(), panels_.end(), [&](const Panel &panel) { return panel.address == address; });
}

bool TigoMonitor::unmatched(const proto::Node &node) const {
  return proto::recent(now_, node.last_report, UNMATCHED_TIMEOUT) &&
         (!node.address || !configured(*node.address));
}

const proto::Node *TigoMonitor::latest(const Panel &panel) const {
  const proto::Node *best = nullptr;
  for (const auto &node : decoder_.nodes()) {
    if (node.address && *node.address == panel.address &&
        (best == nullptr || node.last_report > best->last_report))
      best = &node;
  }
  return best;
}

void TigoMonitor::update() {
  tick();
  float total = 0;
  size_t fresh = 0;
  size_t unconfigured = 0;
  size_t known = 0;
  std::string missing, unmatched_text, heard;

  for (const auto &panel : panels_) {
    const auto *node = latest(panel);
    const bool live = node != nullptr && proto::recent(now_, node->last_report, stale_timeout_);
    if (node == nullptr)
      append_item(missing, panel.label);
    const auto report = live ? node->report : proto::PowerReport{};
    const float power = report.vin * report.iin;
    const float rssi = report.rssi > 10 ? -98.0f + report.rssi * (89.0f / 255) : -102.0f + report.rssi * 0.8f;
    const float readings[]{power, report.vin, report.vout, report.iin,
                           live ? report.temperature : NAN, live ? rssi : NAN, live ? report.duty : NAN};
    for (size_t i = 0; i < panel.sensors.size(); ++i) {
      if (panel.sensors[i] != nullptr)
        panel.sensors[i]->publish_state(readings[i]);
    }
    fresh += live;
    total += power;
  }

  for (const auto &node : decoder_.nodes()) {
    if (node.address) {
      ++known;
      if (texts_[static_cast<size_t>(HubText::BARCODES_HEARD)] != nullptr)
        append_item(heard, proto::format_barcode(*node.address) + "=" + std::to_string(node.id));
    }
    if (unmatched(node)) {
      ++unconfigured;
      if (texts_[static_cast<size_t>(HubText::UNMATCHED_OPTIMISERS)] != nullptr)
        append_item(unmatched_text, node.address ? proto::format_barcode(*node.address) :
                    "node " + std::to_string(node.id) + " (barcode not heard yet)");
    }
  }
  publish_hub(HubSensor::TOTAL_POWER, total);
  publish_hub(HubSensor::OPTIMISERS_REPORTING, fresh + unconfigured);
  publish_hub(HubSensor::UNMATCHED_COUNT, unconfigured);
  publish_hub(HubSensor::BARCODES_KNOWN, known);
  publish_text(HubText::STATUS, proto::status_text(now_, decoder_.last_byte(), decoder_.last_good_frame(),
                                                 decoder_.last_report(), fresh, panels_.size(), unconfigured));
  publish_text(HubText::PANELS_NOT_HEARD, missing.empty() ? "none" : missing);
  publish_text(HubText::UNMATCHED_OPTIMISERS, unmatched_text.empty() ? "none" : unmatched_text);
  publish_text(HubText::BARCODES_HEARD, heard.empty() ? "none" : heard);
}

std::string TigoMonitor::status_text() {
  tick();
  size_t fresh = 0;
  size_t unconfigured = 0;
  for (const auto &panel : panels_) {
    const auto *node = latest(panel);
    fresh += node != nullptr && proto::recent(now_, node->last_report, stale_timeout_);
  }
  for (const auto &node : decoder_.nodes())
    unconfigured += unmatched(node);
  return proto::status_text(now_, decoder_.last_byte(), decoder_.last_good_frame(), decoder_.last_report(),
                            fresh, panels_.size(), unconfigured);
}

void TigoMonitor::publish_minute() {
  const auto &current = decoder_.counters();
  const uint32_t frames = current.frames - minute_start_.frames;
  const uint32_t errors = current.crc_errors - minute_start_.crc_errors;
  publish_hub(HubSensor::BYTES_PER_MINUTE, current.bytes - minute_start_.bytes);
  publish_hub(HubSensor::FRAMES_PER_MINUTE, frames);
  publish_hub(HubSensor::POWER_REPORTS_PER_MINUTE, current.power_reports - minute_start_.power_reports);
  publish_hub(HubSensor::CRC_ERRORS_PER_MINUTE, errors);
  publish_hub(HubSensor::CRC_ERROR_RATE, frames == 0 ? 0.0f : errors * 100.0f / frames);
  minute_start_ = current;
}

void TigoMonitor::publish_hub(HubSensor kind, float value) {
  auto *sensor = hub_[static_cast<size_t>(kind)];
  if (sensor != nullptr)
    sensor->publish_state(value);
}

void TigoMonitor::publish_text(HubText kind, const std::string &value) {
  auto *sensor = texts_[static_cast<size_t>(kind)];
  if (sensor != nullptr)
    sensor->publish_state(value);
}

void TigoMonitor::save_addresses() {
  if (!addresses_changed_)
    return;
  SavedTable table{};
  table.version = PREFERENCE_VERSION;
  // Prefer configured panels when the live table exceeds the flash limit.
  for (bool prefer_configured : {true, false}) {
    for (const auto &node : decoder_.nodes()) {
      if (table.count == table.entries.size())
        break;
      if (node.address && configured(*node.address) == prefer_configured)
        table.entries[table.count++] = SavedAddress{node.gateway, node.id, *node.address};
    }
  }
  if (preference_.save(&table))
    addresses_changed_ = false;
}

void TigoMonitor::on_power_report(const proto::Node &node) {
  ESP_LOGD(TAG, "TAP 0x%04X node %u: %.1f V in, %.1f V out, %.3f A, %.1f C, RSSI raw %u",
           static_cast<unsigned>(node.gateway), static_cast<unsigned>(node.id), node.report.vin,
           node.report.vout, node.report.iin, node.report.temperature, static_cast<unsigned>(node.report.rssi));
  (void) node;
}

void TigoMonitor::on_address_changed(const proto::Node &node) {
  addresses_changed_ = true;
  ESP_LOGI(TAG, "Optimiser %s is node %u on TAP 0x%04X", proto::format_barcode(*node.address).c_str(),
           static_cast<unsigned>(node.id), static_cast<unsigned>(node.gateway));
  (void) node;
}

void TigoMonitor::on_bad_frame(const char *hex) {
  ESP_LOGI(TAG, "Bad frame (decoded hex): %s", *hex ? hex : "(empty)");
  (void) hex;
}

}  // namespace esphome::tigo_monitor
