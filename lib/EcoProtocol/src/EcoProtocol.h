#pragma once
// EcoProtocol: the ESP-NOW message format shared by every SmartMonitor ecosystem device.
//
// Frame layout (little endian, at most 250 bytes = the ESP-NOW payload limit):
//   [0] magic 0xEC  [1] protocol version  [2] message type  [3] device type
//   [4] flags       [5] payload length    [6..7] sequence number
//   [8 .. 8+len-1] payload               [last 2] CRC-16/CCITT over everything before it
//
// Fields are packed byte by byte (no struct casts), so frames are identical on ESP32,
// ESP32-C3 and ESP8266 and there are no unaligned float reads (which crash the ESP8266).
//
// Compatibility rules:
// - Decoders accept payloads longer than they expect and ignore the extra bytes, so a
//   newer device may append fields to a message without breaking older ones.
// - kVersion changes only for a breaking change; receivers drop frames of another version.
// - New message types, device types and metric ids may be added freely; receivers skip
//   types they do not know.
//
// Header-only and free of Arduino includes, so it also builds in host unit tests.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace eco {

static const uint8_t kMagic = 0xEC;
static const uint8_t kVersion = 1;
static const size_t kMaxFrame = 250;
static const size_t kHeaderSize = 8;
static const size_t kCrcSize = 2;
static const size_t kMaxPayload = kMaxFrame - kHeaderSize - kCrcSize;  // 240

enum class MsgType : uint8_t {
  PairRequest = 0x01,  // node -> master (broadcast while scanning channels)
  PairAccept = 0x02,   // master -> node
  PairReject = 0x03,   // master -> node (pairing window closed, table full)
  Heartbeat = 0x10,    // node -> master, every heartbeat interval
  Telemetry = 0x11,    // node -> master, metric readings
  Command = 0x20,      // master -> node
  Ack = 0x21,          // either direction, answers a frame with kFlagAckRequired
  TimeSync = 0x30,     // master -> node(s)
  TimeRequest = 0x31,  // node -> master, empty payload
  OtaNotify = 0x40,    // master -> node: new firmware available
  OtaStatus = 0x41,    // node -> master: OTA progress / result
};

enum class DeviceType : uint8_t {
  Unknown = 0,
  Master = 1,
  PowerMonitor = 2,
  WeatherStation = 3,
  Relay = 4,
  EnvSensor = 5,
};

// Metric ids for Telemetry. Units are fixed so every device and the dashboard agree.
enum class Metric : uint8_t {
  Voltage = 1,        // V
  Current = 2,        // A
  Power = 3,          // W
  Energy = 4,         // kWh, cumulative counter
  Frequency = 5,      // Hz
  PowerFactor = 6,    // 0..1
  Temperature = 20,   // degrees C
  Humidity = 21,      // %RH
  Pressure = 22,      // hPa
  WindSpeed = 23,     // m/s
  WindDirection = 24, // degrees
  Rain = 25,          // mm since last report
  Light = 26,         // lux
  RelayState = 40,    // 0 / 1
  BatteryVoltage = 60,// V
  Rssi = 61,          // dBm
};

enum Flags : uint8_t {
  kFlagAckRequired = 0x01,  // receiver must answer with Ack
  kFlagRetransmit = 0x02,   // this is a retry; receiver dedupes by (sender, seq)
  kFlagEncrypted = 0x04,    // informational: sent to an encrypted peer
};

enum class AckStatus : uint8_t { Ok = 0, Unsupported = 1, BadArgs = 2, Busy = 3, Failed = 4 };

enum class CommandId : uint8_t {
  Reboot = 1,
  SetReportInterval = 2,  // args: u16 seconds
  SetRelay = 3,           // args: u8 channel, u8 state
  Identify = 4,           // blink / beep so a person can find the device
  FactoryReset = 5,
  Unpair = 6,
};

enum class OtaState : uint8_t { Idle = 0, Downloading = 1, Verifying = 2, Rebooting = 3, Done = 4, Failed = 5 };

// ---------------------------------------------------------------------------
// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF). Check value for "123456789" is 0x29B1.

inline uint16_t crc16(const uint8_t* data, size_t len, uint16_t crc = 0xFFFF) {
  for (size_t i = 0; i < len; ++i) {
    crc ^= (uint16_t)data[i] << 8;
    for (uint8_t b = 0; b < 8; ++b) {
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
  }
  return crc;
}

// ---------------------------------------------------------------------------
// Byte writer / reader. Any overflow or underflow sets ok() to false and stops.

class Writer {
 public:
  Writer(uint8_t* buf, size_t cap) : buf_(buf), cap_(cap), pos_(0), ok_(true) {}
  void u8(uint8_t v) { put(&v, 1); }
  void u16(uint16_t v) { uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)}; put(b, 2); }
  void u32(uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    put(b, 4);
  }
  void i8(int8_t v) { u8((uint8_t)v); }
  void f32(float v) { uint32_t u; memcpy(&u, &v, 4); u32(u); }
  void bytes(const uint8_t* p, size_t n) { put(p, n); }
  // Fixed-size text field, zero padded, always terminated within n bytes.
  void str(const char* s, size_t n) {
    if (!reserve(n)) return;
    size_t len = 0;  // bounded: s may fill its buffer with no terminator
    while (s && len < n - 1 && s[len] != '\0') ++len;
    memset(buf_ + pos_, 0, n);
    if (len) memcpy(buf_ + pos_, s, len);
    pos_ += n;
  }
  size_t size() const { return pos_; }
  bool ok() const { return ok_; }

 private:
  bool reserve(size_t n) {
    if (!ok_ || n > cap_ - pos_) { ok_ = false; return false; }
    return true;
  }
  void put(const uint8_t* p, size_t n) {
    if (!reserve(n)) return;
    memcpy(buf_ + pos_, p, n);
    pos_ += n;
  }
  uint8_t* buf_;
  size_t cap_, pos_;
  bool ok_;
};

class Reader {
 public:
  Reader(const uint8_t* buf, size_t len) : buf_(buf), len_(len), pos_(0), ok_(true) {}
  uint8_t u8() { uint8_t v = 0; get(&v, 1); return v; }
  uint16_t u16() { uint8_t b[2] = {0, 0}; get(b, 2); return (uint16_t)(b[0] | (b[1] << 8)); }
  uint32_t u32() {
    uint8_t b[4] = {0, 0, 0, 0};
    get(b, 4);
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
  }
  int8_t i8() { return (int8_t)u8(); }
  float f32() { uint32_t u = u32(); float v; memcpy(&v, &u, 4); return v; }
  void bytes(uint8_t* out, size_t n) { get(out, n); }
  void str(char* out, size_t n) {
    get((uint8_t*)out, n);
    out[n - 1] = '\0';
    if (!ok_) out[0] = '\0';
  }
  size_t remaining() const { return len_ - pos_; }
  bool ok() const { return ok_; }

 private:
  void get(uint8_t* out, size_t n) {
    if (!ok_ || n > len_ - pos_) { ok_ = false; memset(out, 0, n); return; }
    memcpy(out, buf_ + pos_, n);
    pos_ += n;
  }
  const uint8_t* buf_;
  size_t len_, pos_;
  bool ok_;
};

// ---------------------------------------------------------------------------
// Messages. Each has kType, write() and read(). read() returns false on a short payload.

struct FirmwareVersion {
  uint8_t major, minor, patch;
};

struct PairRequest {
  static const MsgType kType = MsgType::PairRequest;
  FirmwareVersion fw;
  uint32_t capabilities;  // bit per Metric family / feature, device defined
  uint16_t hardwareRev;
  char name[16];          // human label, e.g. "Garden station"
  void write(Writer& w) const {
    w.u8(fw.major); w.u8(fw.minor); w.u8(fw.patch);
    w.u32(capabilities); w.u16(hardwareRev); w.str(name, sizeof(name));
  }
  bool read(Reader& r) {
    fw.major = r.u8(); fw.minor = r.u8(); fw.patch = r.u8();
    capabilities = r.u32(); hardwareRev = r.u16(); r.str(name, sizeof(name));
    return r.ok();
  }
};

struct PairAccept {
  static const MsgType kType = MsgType::PairAccept;
  uint8_t channel;          // Wi-Fi channel the master is on
  uint16_t heartbeatSec;    // how often the node must send Heartbeat
  uint16_t reportSec;       // default telemetry interval
  uint32_t epoch;           // UTC seconds, 0 if the master has no valid time
  void write(Writer& w) const { w.u8(channel); w.u16(heartbeatSec); w.u16(reportSec); w.u32(epoch); }
  bool read(Reader& r) {
    channel = r.u8(); heartbeatSec = r.u16(); reportSec = r.u16(); epoch = r.u32();
    return r.ok();
  }
};

struct PairReject {
  static const MsgType kType = MsgType::PairReject;
  uint8_t reason;  // 1 = window closed, 2 = table full, 3 = incompatible
  void write(Writer& w) const { w.u8(reason); }
  bool read(Reader& r) { reason = r.u8(); return r.ok(); }
};

struct Heartbeat {
  static const MsgType kType = MsgType::Heartbeat;
  uint32_t uptimeSec;
  int8_t rssi;           // dBm of the last frame received from the master, 0 if unknown
  uint16_t batteryMv;    // 0 = mains powered
  uint8_t status;        // device-defined fault bits, 0 = healthy
  uint8_t resetReason;   // platform reset reason code
  void write(Writer& w) const { w.u32(uptimeSec); w.i8(rssi); w.u16(batteryMv); w.u8(status); w.u8(resetReason); }
  bool read(Reader& r) {
    uptimeSec = r.u32(); rssi = r.i8(); batteryMv = r.u16(); status = r.u8(); resetReason = r.u8();
    return r.ok();
  }
};

struct Reading {
  Metric metric;
  float value;
};

struct Telemetry {
  static const MsgType kType = MsgType::Telemetry;
  static const uint8_t kMaxReadings = (kMaxPayload - 5) / 5;  // 47
  uint32_t epoch;  // UTC seconds of the measurement, 0 if the node has no time yet
  uint8_t count;
  Reading readings[kMaxReadings];
  Telemetry() : epoch(0), count(0) {}
  bool add(Metric m, float v) {
    if (count >= kMaxReadings) return false;
    readings[count].metric = m;
    readings[count].value = v;
    ++count;
    return true;
  }
  void write(Writer& w) const {
    w.u32(epoch); w.u8(count);
    for (uint8_t i = 0; i < count; ++i) { w.u8((uint8_t)readings[i].metric); w.f32(readings[i].value); }
  }
  bool read(Reader& r) {
    epoch = r.u32();
    uint8_t n = r.u8();
    if (n > kMaxReadings) return false;
    count = n;
    for (uint8_t i = 0; i < n; ++i) { readings[i].metric = (Metric)r.u8(); readings[i].value = r.f32(); }
    return r.ok();
  }
};

struct Command {
  static const MsgType kType = MsgType::Command;
  static const uint8_t kMaxArgs = 32;
  CommandId id;
  uint8_t argLen;
  uint8_t args[kMaxArgs];
  void write(Writer& w) const { w.u8((uint8_t)id); w.u8(argLen); w.bytes(args, argLen); }
  bool read(Reader& r) {
    id = (CommandId)r.u8();
    argLen = r.u8();
    if (argLen > kMaxArgs) return false;
    r.bytes(args, argLen);
    return r.ok();
  }
};

struct Ack {
  static const MsgType kType = MsgType::Ack;
  uint16_t ackedSeq;
  AckStatus status;
  void write(Writer& w) const { w.u16(ackedSeq); w.u8((uint8_t)status); }
  bool read(Reader& r) { ackedSeq = r.u16(); status = (AckStatus)r.u8(); return r.ok(); }
};

struct TimeSync {
  static const MsgType kType = MsgType::TimeSync;
  uint32_t epoch;      // UTC seconds
  uint16_t millis;     // sub-second part
  int16_t utcOffsetMin;// for devices with a local display
  void write(Writer& w) const { w.u32(epoch); w.u16(millis); w.u16((uint16_t)utcOffsetMin); }
  bool read(Reader& r) { epoch = r.u32(); millis = r.u16(); utcOffsetMin = (int16_t)r.u16(); return r.ok(); }
};

struct TimeRequest {
  static const MsgType kType = MsgType::TimeRequest;
  void write(Writer&) const {}
  bool read(Reader&) { return true; }
};

struct OtaNotify {
  static const MsgType kType = MsgType::OtaNotify;
  FirmwareVersion fw;
  uint32_t imageSize;
  uint8_t sha256[32];
  char path[64];  // HTTP path on the master, e.g. "/ota/weather-1.2.0.bin"
  void write(Writer& w) const {
    w.u8(fw.major); w.u8(fw.minor); w.u8(fw.patch);
    w.u32(imageSize); w.bytes(sha256, sizeof(sha256)); w.str(path, sizeof(path));
  }
  bool read(Reader& r) {
    fw.major = r.u8(); fw.minor = r.u8(); fw.patch = r.u8();
    imageSize = r.u32(); r.bytes(sha256, sizeof(sha256)); r.str(path, sizeof(path));
    return r.ok();
  }
};

struct OtaStatus {
  static const MsgType kType = MsgType::OtaStatus;
  OtaState state;
  uint8_t progress;  // 0..100
  uint8_t error;     // 0 = none
  void write(Writer& w) const { w.u8((uint8_t)state); w.u8(progress); w.u8(error); }
  bool read(Reader& r) { state = (OtaState)r.u8(); progress = r.u8(); error = r.u8(); return r.ok(); }
};

// ---------------------------------------------------------------------------
// Framing

struct Header {
  MsgType type;
  DeviceType device;  // type of the sender
  uint8_t flags;
  uint8_t payloadLen;
  uint16_t seq;
};

enum class ParseError : uint8_t { None, TooShort, BadMagic, BadVersion, BadLength, BadCrc };

// Builds a complete frame for msg into out. Returns the frame length, or 0 if it does not fit.
template <typename Msg>
inline size_t encode(uint8_t* out, size_t cap, const Msg& msg, DeviceType sender, uint16_t seq,
                     uint8_t flags = 0) {
  if (cap < kHeaderSize + kCrcSize) return 0;
  size_t room = cap - kHeaderSize - kCrcSize;
  if (room > kMaxPayload) room = kMaxPayload;
  Writer pw(out + kHeaderSize, room);
  msg.write(pw);
  if (!pw.ok()) return 0;
  const size_t len = pw.size();
  Writer hw(out, kHeaderSize);
  hw.u8(kMagic); hw.u8(kVersion); hw.u8((uint8_t)Msg::kType); hw.u8((uint8_t)sender);
  hw.u8(flags); hw.u8((uint8_t)len); hw.u16(seq);
  const uint16_t crc = crc16(out, kHeaderSize + len);
  out[kHeaderSize + len] = (uint8_t)crc;
  out[kHeaderSize + len + 1] = (uint8_t)(crc >> 8);
  return kHeaderSize + len + kCrcSize;
}

// Checks a received frame. On success fills hdr and points payload into in.
inline ParseError parse(const uint8_t* in, size_t len, Header& hdr, const uint8_t*& payload) {
  if (!in || len < kHeaderSize + kCrcSize) return ParseError::TooShort;
  if (in[0] != kMagic) return ParseError::BadMagic;
  if (in[1] != kVersion) return ParseError::BadVersion;
  const uint8_t plen = in[5];
  if ((size_t)plen + kHeaderSize + kCrcSize != len) return ParseError::BadLength;
  const uint16_t got = (uint16_t)(in[kHeaderSize + plen] | (in[kHeaderSize + plen + 1] << 8));
  if (crc16(in, kHeaderSize + plen) != got) return ParseError::BadCrc;
  hdr.type = (MsgType)in[2];
  hdr.device = (DeviceType)in[3];
  hdr.flags = in[4];
  hdr.payloadLen = plen;
  hdr.seq = (uint16_t)(in[6] | (in[7] << 8));
  payload = in + kHeaderSize;
  return ParseError::None;
}

// Decodes the payload of a parsed frame into msg. False if the type differs or it is too short.
template <typename Msg>
inline bool decode(const Header& hdr, const uint8_t* payload, Msg& msg) {
  if (hdr.type != Msg::kType) return false;
  Reader r(payload, hdr.payloadLen);
  return msg.read(r);
}

// ---------------------------------------------------------------------------
// Duplicate filter for retransmitted frames: remembers the last seq per sender slot.
// Slot = index of the peer in the caller's node table.

template <size_t Slots>
class DedupFilter {
 public:
  DedupFilter() { memset(valid_, 0, sizeof(valid_)); }
  // True if this (slot, seq) was already seen and should be dropped.
  bool isDuplicate(size_t slot, uint16_t seq) {
    if (slot >= Slots) return false;
    if (valid_[slot] && last_[slot] == seq) return true;
    last_[slot] = seq;
    valid_[slot] = true;
    return false;
  }
  void reset(size_t slot) { if (slot < Slots) valid_[slot] = false; }

 private:
  uint16_t last_[Slots];
  bool valid_[Slots];
};

}  // namespace eco
