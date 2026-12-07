#include "tigo_protocol.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <tuple>
#include <vector>

using namespace esphome::tigo_monitor::proto;
using Bytes = std::vector<uint8_t>;

namespace {

auto fields(const Counters &c) {
  return std::tie(c.bytes, c.frames, c.good_frames, c.crc_errors, c.noise, c.giants,
                  c.receive_responses, c.invalid_receive_responses, c.packets, c.packet_too_short,
                  c.power_reports, c.invalid_power_reports, c.topology_reports, c.node_table_responses,
                  c.ignored_frames);
}

Bytes frame(Bytes body) {
  const auto crc = crc16(body.data(), body.size());
  body.push_back(crc & 0xFF);
  body.push_back(crc >> 8);
  const Bytes escapes{0x7E, 0x24, 0x23, 0x25, 0xA4, 0xA3, 0xA5};
  Bytes wire{0x7E, 7};
  for (const auto byte : body) {
    const auto escaped = std::find(escapes.begin(), escapes.end(), byte);
    if (escaped == escapes.end()) {
      wire.push_back(byte);
    } else {
      wire.push_back(0x7E);
      wire.push_back(static_cast<uint8_t>(escaped - escapes.begin()));
    }
  }
  wire.push_back(0x7E);
  wire.push_back(8);
  return wire;
}

Bytes receive(uint8_t type, const Bytes &payload, uint8_t gateway = 1) {
  Bytes body{0x92, gateway, 1, 0x49, 0, 0xFF, 0x7C, 0xDB, 0xC2,
             type, 0, 7, 0, 2, 1, static_cast<uint8_t>(payload.size())};
  body.insert(body.end(), payload.begin(), payload.end());
  return frame(body);
}

void feed(Decoder &decoder, const Bytes &wire, size_t chunk) {
  for (size_t pos = 0; pos < wire.size(); pos += chunk)
    decoder.feed(wire.data() + pos, std::min(chunk, wire.size() - pos));
}

bool near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

void test_link() {
  const Bytes body{0x92, 1, 1, 0x49, 0, 0xFF, 0x7C, 0xDB, 0xC2};
  assert(crc16(body.data(), body.size()) == 0x85A3);
  const Bytes escapes{0x7E, 0x24, 0x23, 0x25, 0xA4, 0xA3, 0xA5};
  for (size_t i = 0; i < escapes.size(); ++i) {
    uint8_t actual = 0;
    assert(decode_escape(static_cast<uint8_t>(i), actual));
    assert(actual == escapes[i]);
  }
  uint8_t actual{};
  assert(!decode_escape(7, actual));
  assert(!decode_escape(8, actual));

  const auto wire = frame({0x12, 1, 0, 0, 0x7E, 0x24, 0x23, 0x25, 0xA4, 0xA3, 0xA5});
  Decoder baseline;
  feed(baseline, wire, wire.size());
  assert(baseline.counters().good_frames == 1);
  assert(baseline.counters().noise == 0);
  for (size_t chunk : {1U, 7U}) {
    Decoder decoder;
    feed(decoder, wire, chunk);
    assert(fields(decoder.counters()) == fields(baseline.counters()));
  }

  struct DumpSink : Decoder::Sink {
    std::vector<std::string> dumps;
    void on_bad_frame(const char *hex) override { dumps.emplace_back(hex); }
  } sink;
  Decoder decoder(&sink);
  decoder.arm_bad_frame_dump(2);
  feed(decoder, {0x7E, 7, 0x01, 0x7E, 7, 0x7E, 8}, 1);
  assert(decoder.counters().noise == 2);
  assert(sink.dumps.size() == 2);
  assert(sink.dumps.front() == "01");
  auto corrupt = wire;
  corrupt[2] ^= 1;
  feed(decoder, corrupt, 7);
  assert(decoder.counters().crc_errors == 1);
  assert(sink.dumps.size() == 2);

  Bytes giant{0x7E, 7};
  giant.resize(258, 0);
  giant.insert(giant.end(), {0x7E, 3, 0x7E, 8});
  feed(decoder, giant, 1);
  feed(decoder, wire, 7);
  assert(decoder.counters().giants == 1);
  assert(decoder.counters().frames == 4);
  assert(decoder.counters().good_frames == 1);
}

void test_application() {
  Bytes power{0x2B, 0x61, 0x58, 0xFF, 0x03, 0x21, 0x58, 0x81, 0, 0x6E, 0x8F, 0xA0, 0x7E};
  PowerReport report;
  assert(parse_power_report(power.data(), power.size(), report));
  assert(near(report.vin, 34.7f));
  assert(near(report.vout, 34.4f));
  assert(near(report.duty, 100.0f));
  // The documented bytes and scale give 50 * 0.005 = 0.250 A.
  assert(near(report.iin, 0.250f));
  assert(near(report.temperature, 34.4f));
  assert(report.slot == 0x8FA0);
  assert(report.rssi == 126);

  // Encode 0.025 A (raw 5) and retain the other documented readings.
  power[4] = 0;
  power[5] = 0x51;
  Decoder decoder;
  decoder.set_time(100);
  feed(decoder, receive(0x31, power), 7);
  assert(decoder.counters().power_reports == 1);
  assert(decoder.nodes().at(0).last_report == Time(100));
  assert(decoder.nodes().at(0).id == 7);
  assert(near(decoder.nodes().at(0).report.iin, 0.025f));

  power.insert(power.end(), {0xAA, 0xBB});
  assert(parse_power_report(power.data(), power.size(), report));
  assert(near(report.iin, 0.025f));
  assert(near(report.temperature, 34.4f));
  assert(report.rssi == 126);
  power[5] = 0x5F;
  power[6] = 0xF6;
  feed(decoder, receive(0x31, power, 2), 1);
  assert(decoder.counters().power_reports == 2);
  assert(near(decoder.nodes().at(1).report.temperature, -1.0f));
  assert(decoder.nodes().at(1).gateway == 0x1202);

  power.pop_back();
  feed(decoder, receive(0x31, power), 7);
  assert(decoder.counters().invalid_power_reports == 1);
  feed(decoder, frame({0x92, 1, 1, 0x49, 0, 0}), 7);
  assert(decoder.counters().invalid_receive_responses == 1);
  feed(decoder, frame({0x92, 1, 1, 0x49, 0, 0xFF, 0, 0, 0, 0x31}), 7);
  assert(decoder.counters().packet_too_short == 1);
  feed(decoder, frame({0x92, 1, 1, 0x49, 0, 0xE0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}), 1);
  assert(decoder.counters().receive_responses == 5);

  // The docs show the first two entries of a twelve-entry page. Complete
  // the fixture as a two-entry page using the two documented addresses.
  feed(decoder, frame({0x92, 1, 0x0B, 0x10, 0, 0x0D, 0, 0x27, 1, 0, 2, 0, 2,
                       4, 0xC0, 0x5B, 0x40, 0, 0xA2, 0x34, 0x6F, 0, 2,
                       4, 0xC0, 0x5B, 0x40, 0, 0xA2, 0x34, 0x71, 0, 3}), 7);
  assert(decoder.counters().node_table_responses == 1);
  const Address first{4, 0xC0, 0x5B, 0x40, 0, 0xA2, 0x34, 0x6F};
  const Address second{4, 0xC0, 0x5B, 0x40, 0, 0xA2, 0x34, 0x71};
  assert(decoder.nodes().at(2).id == 2 && decoder.nodes().at(2).address == first);
  assert(decoder.nodes().at(3).id == 3 && decoder.nodes().at(3).address == second);
  feed(decoder, receive(0x09, {0, 2, 0, 0x58, 0, 1, 0, 2, 4, 0xC0, 0x5B, 0x40,
                              0, 0x9A, 0x57, 0xBB, 0x9F, 1, 0xE9, 0xE1, 8, 0x95, 0x27}), 1);
  assert(decoder.counters().topology_reports == 1);
  const auto &topology = decoder.nodes().at(4);
  const Address topology_address{4, 0xC0, 0x5B, 0x40, 0, 0x9A, 0x57, 0xBB};
  assert(topology.id == 0x58 && topology.address == topology_address);

  // TapTap's count-only response can carry the same node ID on a different TAP.
  feed(decoder, frame({0x92, 2, 0x0B, 0x10, 0, 0x0D, 0, 0x27, 1, 0, 1,
                       4, 0xC0, 0x5B, 0x40, 0, 0xA2, 0x34, 0x71, 0, 2}), 7);
  assert(decoder.counters().node_table_responses == 2);
  assert(decoder.nodes().at(2).address == first);
  assert(decoder.nodes().at(5).gateway == 0x1202 && decoder.nodes().at(5).address == second);
}

void test_barcode_and_status() {
  const Address first{4, 0xC0, 0x5B, 0x40, 0, 0x9A, 0x57, 0xA2};
  const Address second{4, 0xC0, 0x5B, 0x40, 0, 0xD0, 0xA0, 0x01};
  Address address{};
  assert(format_barcode(first) == "4-9A57A2L");
  assert(parse_barcode("4-9a57a2l", address) && address == first);
  assert(format_barcode(second) == "4-D0A001L");
  assert(parse_barcode("4-D0A001L", address) && address == second);
  char expected{};
  assert(!parse_barcode("4-D0A001Q", address, &expected) && expected == 'L');
  assert(!parse_barcode("4-8765432100G", address));
  assert(status_text(0, {}, {}, {}, 0, 2, 0) == "Starting - listening to the CCA");
  assert(status_text(9999, 9999, {}, {}, 0, 2, 0) == "Starting - listening to the CCA");
  assert(status_text(30000, 20000, 20000, {}, 0, 2, 0) == "No data from the CCA - check the wiring");
  assert(status_text(30000, 30000, 20000, {}, 0, 2, 0) == "Data garbled - swap the A and B wires");
  assert(status_text(179999, 179999, 179999, {}, 0, 2, 0) == "Starting - waiting for the optimisers");
  assert(status_text(180000, 180000, 180000, 60000, 0, 2, 0) == "Asleep (no sun)");
  assert(status_text(180000, 180000, 180000, 60001, 1, 2, 0) == "Reporting 1 of 2 panels");
  assert(status_text(180000, 180000, 180000, 180000, 1, 2, 3) ==
         "Reporting 1 of 2 panels (+3 not in the code)");
  assert(recent(1, 0, 10000));
  assert(!recent(uint64_t{1} << 32, 0, 10000));
}

void test_capture(const char *path) {
  std::ifstream input(path, std::ios::binary);
  assert(input.is_open());
  const Bytes wire((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  Counters baseline{};
  for (size_t chunk : {1U, 13U, 4096U}) {
    Decoder decoder;
    feed(decoder, wire, chunk);
    const auto &c = decoder.counters();
    if (chunk == 1) {
      baseline = c;
      std::cout << "Capture: bytes=" << c.bytes << " frames=" << c.frames << " good_frames=" << c.good_frames
                << " crc_errors=" << c.crc_errors << " noise=" << c.noise << " giants=" << c.giants
                << " receive_responses=" << c.receive_responses
                << " invalid_receive_responses=" << c.invalid_receive_responses
                << " packets=" << c.packets << " packet_too_short=" << c.packet_too_short
                << " power_reports=" << c.power_reports << " invalid_power_reports=" << c.invalid_power_reports
                << " topology_reports=" << c.topology_reports << " node_table_responses=" << c.node_table_responses
                << " ignored_frames=" << c.ignored_frames << std::endl;
    }
    assert(c.frames == 11638 && c.good_frames == 11638);
    assert(c.crc_errors == 0 && c.giants == 0);
    assert(c.receive_responses > 0 && c.power_reports > 0);
    assert(c.invalid_power_reports == 0 && c.invalid_receive_responses == 0);
    assert(fields(c) == fields(baseline));
  }
}

}  // namespace

int main(int argc, char **argv) {
  assert(argc == 2);
  test_link();
  test_application();
  test_barcode_and_status();
  test_capture(argv[1]);
  std::cout << "Protocol tests passed\n";
}
