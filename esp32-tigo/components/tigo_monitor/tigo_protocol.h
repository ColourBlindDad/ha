// Ported from TapTap by Will Glynn (MIT), https://github.com/willglynn/taptap
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace esphome::tigo_monitor::proto {

using Address = std::array<uint8_t, 8>;
using Time = std::optional<uint64_t>;

struct Counters {
  uint32_t bytes{}, frames{}, good_frames{}, crc_errors{}, noise{}, giants{};
  uint32_t receive_responses{}, invalid_receive_responses{}, packets{}, packet_too_short{};
  uint32_t power_reports{}, invalid_power_reports{}, topology_reports{}, node_table_responses{}, ignored_frames{};
};

struct PowerReport {
  float vin{}, vout{}, duty{}, iin{}, temperature{};
  uint16_t slot{};
  uint8_t rssi{};
};

struct Node {
  uint16_t gateway{}, id{};
  std::optional<Address> address;
  PowerReport report;
  Time last_report;
};

uint16_t crc16(const uint8_t *data, size_t len);
bool decode_escape(uint8_t code, uint8_t &byte);
bool parse_power_report(const uint8_t *data, size_t len, PowerReport &report);
std::string format_barcode(const Address &address);
bool parse_barcode(std::string_view barcode, Address &address, char *expected = nullptr);
bool recent(uint64_t now, Time last, uint32_t timeout);
std::string status_text(uint64_t now, Time last_byte, Time last_good_frame, Time last_report,
                        size_t fresh, size_t configured, size_t unmatched);

class Decoder {
 public:
  struct Sink {
    virtual ~Sink() = default;
    virtual void on_power_report(const Node &) {}
    virtual void on_address_changed(const Node &) {}
    virtual void on_bad_frame(const char *) {}
  };

  explicit Decoder(Sink *sink = nullptr) : sink_(sink) {}
  void feed(const uint8_t *data, size_t len);
  void set_time(uint64_t now) { now_ = now; }
  void arm_bad_frame_dump(uint8_t n) { dumps_left_ = n; }
  void restore_address(uint16_t gateway, uint16_t id, const Address &address);
  const Counters &counters() const { return counters_; }
  const std::vector<Node> &nodes() const { return nodes_; }
  Time last_byte() const { return last_byte_; }
  Time last_good_frame() const { return last_good_frame_; }
  Time last_report() const { return last_report_; }

 private:
  enum class State { Idle, Noise, Start, Body, Escape, Giant, GiantEscape };
  void push(uint8_t byte);
  void append(uint8_t byte);
  void finish();
  void dump_bad_frame();
  void receive(uint16_t gateway, const uint8_t *data, size_t len);
  void packet(uint16_t gateway, uint8_t type, uint16_t id, const uint8_t *data, size_t len);
  void node_table(uint16_t gateway, const uint8_t *data, size_t len);
  Node &node(uint16_t gateway, uint16_t id);
  void learn(uint16_t gateway, uint16_t id, const uint8_t *data);

  Sink *sink_;
  State state_{State::Idle};
  Counters counters_;
  std::array<uint8_t, 256> body_{};
  size_t length_{};
  uint8_t dumps_left_{};
  uint64_t now_{};
  Time last_byte_, last_good_frame_, last_report_;
  std::vector<Node> nodes_;
};

}  // namespace esphome::tigo_monitor::proto
