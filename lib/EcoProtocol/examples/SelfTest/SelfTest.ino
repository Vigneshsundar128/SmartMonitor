// EcoProtocol self test: flash to any ESP32 / ESP32-C3 / ESP8266 and open Serial at 115200.
// Prints one line per check and "ALL PASS" or the number of failures at the end.
#include <Arduino.h>
#include <EcoProtocol.h>
#include <math.h>

using namespace eco;

static int g_fail = 0;

static void check(bool ok, const char* what) {
  Serial.print(ok ? "PASS  " : "FAIL  ");
  Serial.println(what);
  if (!ok) ++g_fail;
}

// Inside a struct: the Arduino builder mangles prototypes of free template functions.
struct Rt {
template <typename Msg>
static bool roundTrip(const Msg& in, Msg& out, uint16_t seq) {
  uint8_t frame[kMaxFrame];
  size_t n = encode(frame, sizeof(frame), in, DeviceType::WeatherStation, seq, kFlagAckRequired);
  if (n == 0 || n > kMaxFrame) return false;
  Header h;
  const uint8_t* p = nullptr;
  if (parse(frame, n, h, p) != ParseError::None) return false;
  if (h.seq != seq || h.device != DeviceType::WeatherStation || h.flags != kFlagAckRequired) return false;
  return decode(h, p, out);
}
};
#define roundTrip Rt::roundTrip

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nEcoProtocol self test");

  const uint8_t vec[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  check(crc16(vec, sizeof(vec)) == 0x29B1, "crc16 check value 0x29B1");

  {
    Telemetry t, r;
    t.epoch = 1798000000UL;
    t.add(Metric::Temperature, 27.25f);
    t.add(Metric::Humidity, 61.0f);
    t.add(Metric::Pressure, 1009.4f);
    t.add(Metric::BatteryVoltage, 3.91f);
    bool ok = roundTrip(t, r, 42) && r.epoch == t.epoch && r.count == 4 &&
              r.readings[0].metric == Metric::Temperature && r.readings[0].value == 27.25f &&
              r.readings[3].value == 3.91f;
    check(ok, "telemetry round trip");
  }
  {
    Telemetry t, r;
    bool filled = true;
    for (uint8_t i = 0; i < Telemetry::kMaxReadings; ++i) filled &= t.add(Metric::Power, i * 1.5f);
    check(filled && !t.add(Metric::Power, 0), "telemetry holds exactly kMaxReadings");
    check(roundTrip(t, r, 1) && r.count == Telemetry::kMaxReadings && r.readings[46].value == 69.0f,
          "full telemetry fits one ESP-NOW frame");
  }
  {
    PairRequest a = {}, b = {};
    a.fw = {1, 2, 3};
    a.capabilities = 0xA5A5F00Du;
    a.hardwareRev = 7;
    memcpy(a.name, "Garden station!!", 16);  // fills the field with no NUL: must be cut to 15 + NUL
    bool ok = roundTrip(a, b, 2) && b.fw.minor == 2 && b.capabilities == 0xA5A5F00Du &&
              b.hardwareRev == 7 && strcmp(b.name, "Garden station!") == 0;
    check(ok, "pair request round trip, name truncated safely");
  }
  {
    PairAccept a = {6, 30, 60, 1798000000UL}, b = {};
    check(roundTrip(a, b, 3) && b.channel == 6 && b.reportSec == 60 && b.epoch == a.epoch, "pair accept");
  }
  {
    Heartbeat a = {86400, -67, 3900, 0, 4}, b = {};
    check(roundTrip(a, b, 4) && b.rssi == -67 && b.batteryMv == 3900 && b.resetReason == 4, "heartbeat");
  }
  {
    Command a = {}, b = {};
    a.id = CommandId::SetRelay;
    a.argLen = 2;
    a.args[0] = 1;
    a.args[1] = 1;
    check(roundTrip(a, b, 5) && b.id == CommandId::SetRelay && b.argLen == 2 && b.args[1] == 1, "command");
  }
  {
    Ack a = {5, AckStatus::Busy}, b = {};
    check(roundTrip(a, b, 6) && b.ackedSeq == 5 && b.status == AckStatus::Busy, "ack");
  }
  {
    TimeSync a = {1798000000UL, 250, 330}, b = {};
    check(roundTrip(a, b, 7) && b.epoch == a.epoch && b.millis == 250 && b.utcOffsetMin == 330, "time sync");
  }
  {
    OtaNotify a = {}, b = {};
    a.fw = {2, 0, 1};
    a.imageSize = 1048576;
    for (int i = 0; i < 32; ++i) a.sha256[i] = (uint8_t)i;
    strcpy(a.path, "/ota/weather-2.0.1.bin");
    check(roundTrip(a, b, 8) && b.imageSize == a.imageSize && b.sha256[31] == 31 &&
              strcmp(b.path, a.path) == 0, "ota notify");
  }

  // Corruption and misuse
  uint8_t frame[kMaxFrame];
  Ack ack = {9, AckStatus::Ok};
  size_t n = encode(frame, sizeof(frame), ack, DeviceType::Master, 10);
  Header h;
  const uint8_t* p;
  check(parse(frame, n, h, p) == ParseError::None, "valid frame parses");
  frame[n - 3] ^= 0x01;
  check(parse(frame, n, h, p) == ParseError::BadCrc, "flipped bit -> BadCrc");
  frame[n - 3] ^= 0x01;
  check(parse(frame, n - 1, h, p) == ParseError::BadLength, "truncated frame -> BadLength");
  check(parse(frame, 3, h, p) == ParseError::TooShort, "tiny frame -> TooShort");
  frame[0] = 0x00;
  check(parse(frame, n, h, p) == ParseError::BadMagic, "wrong magic -> BadMagic");
  frame[0] = kMagic;
  frame[1] = kVersion + 1;
  check(parse(frame, n, h, p) == ParseError::BadVersion, "other version -> BadVersion");
  frame[1] = kVersion;
  {
    parse(frame, n, h, p);
    Telemetry t;
    check(!decode(h, p, t), "decode refuses wrong message type");
  }
  {
    uint8_t small[12];
    Telemetry t;
    t.add(Metric::Power, 1);
    check(encode(small, sizeof(small), t, DeviceType::Master, 1) == 0, "encode refuses a too-small buffer");
  }
  {
    // Forward compatibility: a newer sender appends a field the old decoder ignores.
    uint8_t buf[kMaxFrame];
    Writer w(buf + kHeaderSize, kMaxPayload);
    Ack(ack).write(w);
    w.u32(0xDEADBEEF);  // future field
    Header hh = {MsgType::Ack, DeviceType::Master, 0, (uint8_t)w.size(), 1};
    Ack out = {};
    check(decode(hh, buf + kHeaderSize, out) && out.ackedSeq == 9, "longer payload from newer device accepted");
  }
  {
    DedupFilter<4> d;
    bool ok = !d.isDuplicate(0, 100) && d.isDuplicate(0, 100) && !d.isDuplicate(1, 100) && !d.isDuplicate(0, 101);
    check(ok, "dedup filter");
  }

  Serial.println(g_fail == 0 ? "ALL PASS" : "FAILURES:");
  if (g_fail) Serial.println(g_fail);
}

void loop() {}
