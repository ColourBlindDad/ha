// Ported from TapTap by Will Glynn (MIT), https://github.com/willglynn/taptap
#include "tigo_protocol.h"

#include <algorithm>

namespace esphome::tigo_monitor::proto {
namespace {

constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
constexpr char CHECK[] = "GHJKLMNPRSTVWXYZ";

uint16_t be16(const uint8_t *p) { return (p[0] << 8) | p[1]; }

char check_letter(const Address &address) {
  unsigned crc = 2;
  for (uint8_t byte : address) {
    crc = byte ^ (crc << 4);
    for (int bit = 0; bit < 8; ++bit)
      crc = ((crc << 1) ^ ((crc & 0x80) ? 0x30 : 0)) & 0xFF;
    crc >>= 4;
  }
  return CHECK[crc];
}

char upper(char c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }

int hex_digit(char c) {
  const auto digit = std::string_view(HEX_DIGITS).find(upper(c));
  return digit == std::string_view::npos ? -1 : static_cast<int>(digit);
}

}  // namespace

uint16_t crc16(const uint8_t *data, size_t len) {
  uint16_t crc = 0x8408;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? 0x8408 : 0);
  }
  return crc;
}

bool decode_escape(uint8_t code, uint8_t &byte) {
  constexpr uint8_t escapes[]{0x7E, 0x24, 0x23, 0x25, 0xA4, 0xA3, 0xA5};
  if (code >= sizeof(escapes))
    return false;
  byte = escapes[code];
  return true;
}

bool parse_power_report(const uint8_t *data, size_t len, PowerReport &report) {
  if (len != 13 && len != 15)
    return false;
  const int temp = be16(data + 5) & 0xFFF;
  report = {(be16(data) >> 4) * 0.05f, (be16(data + 1) & 0xFFF) * 0.1f,
            data[3] * (100.0f / 255), (be16(data + 4) >> 4) * 0.005f,
            (temp >= 0x800 ? temp - 0x1000 : temp) * 0.1f, be16(data + 10), data[12]};
  return true;
}

std::string format_barcode(const Address &address) {
  std::string out;
  if (address[0] != 4 || address[1] != 0xC0 || address[2] != 0x5B) {
    for (uint8_t byte : address) {
      if (!out.empty())
        out += ':';
      out += HEX_DIGITS[byte >> 4];
      out += HEX_DIGITS[byte & 15];
    }
    return out;
  }

  out += HEX_DIGITS[address[3] >> 4];
  out += '-';
  for (size_t i = 7; i < 16; ++i) {
    const auto digit = (address[i / 2] >> (i % 2 == 0 ? 4 : 0)) & 15;
    if (digit != 0 || out.size() > 2 || i >= 14)
      out += HEX_DIGITS[digit];
  }
  out += check_letter(address);
  return out;
}

bool parse_barcode(std::string_view barcode, Address &address, char *expected) {
  if (expected != nullptr)
    *expected = '\0';
  if (barcode.size() < 5 || barcode.size() > 12 || barcode[1] != '-')
    return false;
  const int leading = hex_digit(barcode[0]);
  if (leading < 0)
    return false;
  Address parsed{4, 0xC0, 0x5B, static_cast<uint8_t>(leading << 4)};
  size_t nibble = 19 - barcode.size();
  for (size_t i = 2; i + 1 < barcode.size(); ++i, ++nibble) {
    const int digit = hex_digit(barcode[i]);
    if (digit < 0)
      return false;
    parsed[nibble / 2] |= digit << (nibble % 2 == 0 ? 4 : 0);
  }
  const char check = check_letter(parsed);
  if (expected != nullptr)
    *expected = check;
  if (upper(barcode.back()) != check)
    return false;
  address = parsed;
  return true;
}

bool recent(uint64_t now, Time last, uint32_t timeout) {
  return last.has_value() && now - *last < timeout;
}

std::string status_text(uint64_t now, Time last_byte, Time last_good_frame, Time last_report,
                        size_t fresh, size_t configured, size_t unmatched) {
  if (!recent(now, last_byte, 10000))
    return now < 30000 ? "Starting - listening to the CCA" : "No data from the CCA - check the wiring";
  // Give a just-started bus ten seconds to deliver its first valid frame.
  if (!last_good_frame && now < 10000)
    return "Starting - listening to the CCA";
  if (!recent(now, last_good_frame, 10000))
    return "Data garbled - swap the A and B wires";
  if (!recent(now, last_report, 120000))
    return now < 180000 ? "Starting - waiting for the optimisers" : "Asleep (no sun)";
  auto text = "Reporting " + std::to_string(fresh) + " of " + std::to_string(configured) + " panels";
  if (unmatched)
    text += " (+" + std::to_string(unmatched) + " not in the code)";
  return text;
}

void Decoder::feed(const uint8_t *data, size_t len) {
  if (len != 0)
    last_byte_ = now_;
  counters_.bytes += static_cast<uint32_t>(len);
  for (size_t i = 0; i < len; ++i)
    push(data[i]);
}

void Decoder::push(uint8_t byte) {
  switch (state_) {
    case State::Idle:
    case State::Noise:
      if (byte == 0x7E)
        state_ = State::Start;
      else if (byte == 0 || byte == 0xFF)
        state_ = State::Idle;
      else if (state_ != State::Noise) {
        ++counters_.noise;
        state_ = State::Noise;
      }
      break;
    case State::Start:
      if (byte == 7) {
        length_ = 0;
        state_ = State::Body;
      } else {
        if (byte == 8)
          ++counters_.frames;
        ++counters_.noise;
        length_ = 0;
        dump_bad_frame();
        state_ = byte == 0x7E ? State::Start : State::Noise;
      }
      break;
    case State::Body:
      if (byte == 0x7E)
        state_ = State::Escape;
      else
        append(byte);
      break;
    case State::Escape: {
      uint8_t decoded;
      if (decode_escape(byte, decoded)) {
        state_ = State::Body;
        append(decoded);
      } else if (byte == 8) {
        ++counters_.frames;
        finish();
        state_ = State::Idle;
      } else {
        ++counters_.noise;
        dump_bad_frame();
        length_ = 0;
        state_ = byte == 7 ? State::Body : (byte == 0x7E ? State::Start : State::Noise);
      }
      break;
    }
    case State::Giant:
      if (byte == 0x7E)
        state_ = State::GiantEscape;
      break;
    case State::GiantEscape:
      if (byte == 8) {
        ++counters_.frames;
        state_ = State::Idle;
      } else if (byte == 7) {
        length_ = 0;
        state_ = State::Body;
      } else if (byte != 0x7E) {
        state_ = State::Giant;
      }
      break;
  }
}

void Decoder::append(uint8_t byte) {
  if (length_ == body_.size()) {
    ++counters_.giants;
    dump_bad_frame();
    state_ = State::Giant;
    return;
  }
  body_[length_++] = byte;
}

void Decoder::dump_bad_frame() {
  if (dumps_left_ == 0 || sink_ == nullptr)
    return;
  --dumps_left_;
  char hex[256 * 3 + 1];
  size_t pos = 0;
  for (size_t i = 0; i < length_; ++i) {
    if (i != 0)
      hex[pos++] = ' ';
    hex[pos++] = HEX_DIGITS[body_[i] >> 4];
    hex[pos++] = HEX_DIGITS[body_[i] & 15];
  }
  hex[pos] = '\0';
  sink_->on_bad_frame(hex);
}

void Decoder::finish() {
  if (length_ < 6) {
    ++counters_.noise;
    dump_bad_frame();
    return;
  }
  const size_t crc_offset = length_ - 2;
  if (crc16(body_.data(), crc_offset) != (body_[crc_offset] | (body_[crc_offset + 1] << 8))) {
    ++counters_.crc_errors;
    dump_bad_frame();
    return;
  }
  ++counters_.good_frames;
  last_good_frame_ = now_;
  const uint16_t address = be16(body_.data());
  const uint16_t gateway = address & 0x7FFF;
  const uint16_t type = be16(body_.data() + 2);
  const auto *payload = body_.data() + 4;
  const size_t len = crc_offset - 4;
  if ((address & 0x8000) && type == 0x0149) {
    receive(gateway, payload, len);
  } else if ((address & 0x8000) && type == 0x0B10 && len >= 5 && payload[3] == 0x27) {
    node_table(gateway, payload + 5, len - 5);
  } else {
    ++counters_.ignored_frames;
  }
}

void Decoder::receive(uint16_t gateway, const uint8_t *data, size_t len) {
  if (len < 2 || (be16(data) & 0xE0) != 0xE0) {
    ++counters_.invalid_receive_responses;
    return;
  }
  const auto status = be16(data);
  // Status word, packet number low byte and slot counter, plus optional fields.
  size_t offset = 5 + !(status & 1) + !(status & 2) + 2 * !(status & 4) +
                  2 * !(status & 8) + !(status & 16);
  if (offset > len) {
    ++counters_.invalid_receive_responses;
    return;
  }
  ++counters_.receive_responses;
  while (offset < len) {
    const auto *header = data + offset;
    if (len - offset < 7 || header[6] > len - offset - 7) {
      ++counters_.packet_too_short;
      break;
    }
    ++counters_.packets;
    packet(gateway, header[0], be16(header + 1), header + 7, header[6]);
    offset += 7 + header[6];
  }
}

void Decoder::packet(uint16_t gateway, uint8_t type, uint16_t id, const uint8_t *data, size_t len) {
  if (type == 0x31) {
    PowerReport report;
    if (!parse_power_report(data, len, report)) {
      ++counters_.invalid_power_reports;
      return;
    }
    ++counters_.power_reports;
    last_report_ = now_;
    auto &entry = node(gateway, id);
    entry.report = report;
    entry.last_report = now_;
    if (sink_ != nullptr)
      sink_->on_power_report(entry);
  } else if (type == 0x09 && (len == 22 || len == 23)) {
    ++counters_.topology_reports;
    learn(gateway, be16(data + 2), data + 8);
  } else if (type == 0x27) {
    node_table(gateway, data, len);
  }
}

void Decoder::node_table(uint16_t gateway, const uint8_t *data, size_t len) {
  size_t offset;
  size_t count;
  if (len >= 4 && (len - 4) % 10 == 0) {
    offset = 4;
    count = be16(data + 2);
    if (count != (len - offset) / 10)
      return;
  } else if (len >= 2 && (len - 2) % 10 == 0) {
    // TapTap also sees responses with just a table-wide count before the entries.
    offset = 2;
    count = (len - offset) / 10;
    if (count != be16(data))
      return;
  } else {
    return;
  }
  ++counters_.node_table_responses;
  for (size_t i = 0; i < count; ++i, offset += 10)
    learn(gateway, be16(data + offset + 8), data + offset);
}

Node &Decoder::node(uint16_t gateway, uint16_t id) {
  for (auto &entry : nodes_) {
    if (entry.gateway == gateway && entry.id == id)
      return entry;
  }
  nodes_.push_back(Node{gateway, id, {}, {}, {}});
  return nodes_.back();
}

void Decoder::restore_address(uint16_t gateway, uint16_t id, const Address &address) {
  node(gateway, id).address = address;
}

void Decoder::learn(uint16_t gateway, uint16_t id, const uint8_t *data) {
  Address address;
  std::copy_n(data, address.size(), address.begin());
  auto &entry = node(gateway, id);
  if (entry.address && *entry.address == address)
    return;
  if (entry.address)
    entry.last_report.reset();
  entry.address = address;
  if (sink_ != nullptr)
    sink_->on_address_changed(entry);
}

}  // namespace esphome::tigo_monitor::proto
