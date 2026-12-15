#include "command.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace esphome::mideai_protocol {

size_t encode_property(const PropertySetting &setting, uint8_t *out, size_t capacity) {
  std::array<uint8_t, MAX_PROPERTY_LENGTH> value{};
  size_t length = 1;
  const uint8_t v = setting.value;
  switch (setting.id) {
    case PropertyId::PROPERTY_ID_BREEZELESS:
    case PropertyId::PROPERTY_ID_BUZZER:
    case PropertyId::PROPERTY_ID_DEGERMING:
    case PropertyId::PROPERTY_ID_SELF_CLEAN:
    case PropertyId::PROPERTY_ID_SOUND:
    case PropertyId::PROPERTY_ID_WIND_ON_ME:
    case PropertyId::PROPERTY_ID_WIND_OFF_ME:
      value[0] = v ? 0x01 : 0x00;
      break;
    case PropertyId::PROPERTY_ID_BREEZE_AWAY:
      value[0] = v ? 0x02 : 0x01;
      break;
    case PropertyId::PROPERTY_ID_LIGHT_SENSITIVE:
      // midea-lan: on is 0x03
      value[0] = v ? 0x03 : 0x00;
      break;
    case PropertyId::PROPERTY_ID_OUT_SILENT:
      // On is the unit's own on value from its capabilities, 0x03 if not given
      value[0] = v ? (setting.on_value ? setting.on_value : 0x03) : 0x00;
      break;
    case PropertyId::PROPERTY_ID_BREEZE_CONTROL:
    case PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION:
    case PropertyId::PROPERTY_ID_RATE_SELECT:
    case PropertyId::PROPERTY_ID_SWING_UD_ANGLE:
    case PropertyId::PROPERTY_ID_SWING_LR_ANGLE:
      value[0] = v;
      break;
    case PropertyId::PROPERTY_ID_CASCADE:
      // wind around, wind around up and down
      length = 2;
      value[0] = v ? 0x01 : 0x00;
      value[1] = v;
      break;
    case PropertyId::PROPERTY_ID_FRESH_AIR:
      // power, fan speed, fixed 0xFF
      length = 3;
      value[0] = v ? 0x01 : 0x00;
      value[1] = v;
      value[2] = 0xFF;
      break;
    case PropertyId::PROPERTY_ID_IECO:
      // 13 bytes: frame, number, switch, then zero. No number sends 1 (C-14).
      length = MAX_PROPERTY_LENGTH;
      value[1] = setting.ieco_number ? setting.ieco_number : 0x01;
      value[2] = v ? 0x01 : 0x00;
      break;
    default:
      return 0;
  }
  if (length > capacity)
    return 0;
  std::copy(value.begin(), value.begin() + length, out);
  return length;
}

std::optional<uint8_t> decode_property(PropertyId id, const uint8_t *data, size_t length) {
  // How many bytes each property needs
  size_t needed = 1;
  switch (id) {
    case PropertyId::PROPERTY_ID_IECO:
    case PropertyId::PROPERTY_ID_CASCADE:
      needed = 2;
      break;
    case PropertyId::PROPERTY_ID_FRESH_AIR:
      needed = 3;
      break;
    default:
      break;
  }
  if (length < needed)
    return {};

  switch (id) {
    case PropertyId::PROPERTY_ID_BREEZELESS:
    case PropertyId::PROPERTY_ID_FLASH:
    case PropertyId::PROPERTY_ID_SELF_CLEAN:
    case PropertyId::PROPERTY_ID_SOUND:
    case PropertyId::PROPERTY_ID_WIND_OFF_ME:
      return data[0] != 0;
    case PropertyId::PROPERTY_ID_WIND_ON_ME:
      // 2 is wind off me on units without 0x0033 (C-29)
      return data[0] == 1;
    case PropertyId::PROPERTY_ID_BREEZE_AWAY:
      return data[0] == 2;
    case PropertyId::PROPERTY_ID_CASCADE:    // wind around, wind around up and down
    case PropertyId::PROPERTY_ID_FRESH_AIR:  // power, fan speed, fixed 0xFF
      return data[0] ? data[1] : 0;
    case PropertyId::PROPERTY_ID_IECO:
      // number, switch
      return data[1] != 0;
    case PropertyId::PROPERTY_ID_OUT_SILENT:
      // 1 indoor, 2 outdoor, 3 both; on whenever it is not 0 (C-06)
      return data[0] != 0;
    case PropertyId::PROPERTY_ID_BREEZE_CONTROL:
    case PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION:
    case PropertyId::PROPERTY_ID_RATE_SELECT:
    case PropertyId::PROPERTY_ID_SWING_UD_ANGLE:
    case PropertyId::PROPERTY_ID_SWING_LR_ANGLE:
      return data[0];
    default:
      // Includes the indoor humidity and the buzzer, which are not decoded here
      return {};
  }
}

PropertyReader::PropertyReader(const uint8_t *payload, size_t length) : payload_(payload), length_(length) {
  if (length_ >= 2)
    remaining_ = payload_[1];
}

bool PropertyReader::next(PropertyEntry &entry) {
  if (length_ < 2)
    return false;
  // Capabilities and their notifications (0xB5) have no result byte, everything else has one
  const size_t header = payload_[0] == static_cast<uint8_t>(ResponseId::RESPONSE_ID_CAPABILITIES) ? 3 : 4;
  while (remaining_ > 0) {
    if (length_ - offset_ < header)
      return false;
    const uint8_t size = payload_[offset_ + header - 1];
    if (size > length_ - offset_ - header)
      return false;
    const uint8_t *entry_start = payload_ + offset_;
    offset_ += header + size;
    remaining_--;
    if (size == 0)
      continue;
    entry.id = entry_start[0] | (entry_start[1] << 8);
    entry.result = header == 4 ? entry_start[2] : 0;
    entry.data = entry_start + header;
    entry.length = size;
    return true;
  }
  return false;
}

size_t write_property_entry(uint16_t id, const uint8_t *value, size_t length, bool with_result, uint8_t *out,
                            size_t capacity) {
  const size_t header = with_result ? 4 : 3;
  if (length > 0xFF || header + length > capacity)
    return 0;
  size_t i = 0;
  out[i++] = id & 0xFF;
  out[i++] = id >> 8;
  if (with_result)
    out[i++] = 0x00;
  out[i++] = static_cast<uint8_t>(length);
  std::copy(value, value + length, out + i);
  return i + length;
}

Frame build_command_frame(FrameType frame_type, const uint8_t *body, size_t length, uint8_t message_id) {
  std::array<uint8_t, MAX_FRAME_LENGTH> payload{};
  if (length + 2 > MAX_FRAME_LENGTH - FRAME_HEADER_LENGTH - 1)
    return {};
  std::copy(body, body + length, payload.begin());
  payload[length] = message_id;
  payload[length + 1] = crc8(payload.data(), length + 1);
  return build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, frame_type, payload.data(), length + 2);
}

Frame GetCapabilitiesCommand::to_frame() const {
  std::array<uint8_t, 5> payload{0xB5, 0x01, 0x00};
  size_t length = 3;
  if (this->additional) {
    payload[2] = 0x01;
    payload[3] = this->page;
    length = 4;
  }
  payload[length] = crc8(payload.data(), length);
  return build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, FrameType::FRAME_TYPE_QUERY, payload.data(), length + 1);
}

// C-10: 41 81 00 ff and 16 zeros, as Midea's own Wi-Fi module sends it.
Frame GetStateCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 20> body{0x41, 0x81, 0x00, 0xFF};
  return build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), body.size(), message_id);
}

// C-22: the state query with byte 4 = 1 and the temperature in byte 5, as Midea's wall controller sends it.
Frame SetFollowMeTemperatureCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 21> body{0x41, 0x81, 0x00, 0xFF, 0x01, encode_temperature(this->temperature), 0x00, 0x02};
  body[20] = 0x03;
  return build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), body.size(), message_id);
}

uint8_t SetFollowMeTemperatureCommand::encode_temperature(float temperature) {
  if (!std::isfinite(temperature))
    return NO_TEMPERATURE;
  // Half degrees above -25 C. Clamped before rounding, so lround never sees a value it cannot hold.
  const float clamped = std::clamp(temperature, MIN_TEMPERATURE, MAX_TEMPERATURE);
  return static_cast<uint8_t>(std::lround(clamped * 2.0f) + 50);
}

Frame GetGroupDataCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 20> body{0x41, 0x21, 0x01, static_cast<uint8_t>(0x40 | this->group)};
  return build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), body.size(), message_id);
}

SetStateCommand SetStateCommand::from_state(const State &state) {
  SetStateCommand command;
  command.power_on = state.power_on;
  command.operational_mode = state.operational_mode;
  command.target_temperature =
      std::isnan(state.target_temperature) ? DEFAULT_TARGET_TEMPERATURE : state.target_temperature;
  command.fan_speed = state.fan_speed;
  command.swing_mode = state.swing_mode;
  if (state.target_humidity != 0)
    command.target_humidity = state.target_humidity;
  command.eco = state.eco;
  command.turbo = state.turbo;
  command.sleep = state.sleep;
  command.freeze_protection = state.freeze_protection;
  command.fahrenheit = state.fahrenheit;
  command.follow_me = state.follow_me;
  command.ioniser = state.ioniser;
  command.aux_heat = state.aux_heat;
  command.independent_aux_heat = state.independent_aux_heat;
  command.power_saving = state.power_saving;
  command.smart_eye = state.smart_eye;
  command.dry = state.dry;
  command.natural_wind = state.natural_wind;
  command.comfort_mode = state.comfort_mode;
  command.beep_on = false;
  return command;
}

Frame SetStateCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 24> body{};
  body[0] = 0x40;
  body[1] = 0x02 | (this->beep_on ? 0x40 : 0) | (this->power_on ? 0x01 : 0);

  // 17 to 30 C in byte 2, anything else in byte 18. Bit 0x10 of byte 2 adds half a degree. As Midea's 2024 Lua
  // plugin, byte 18 is the target minus 12 from 13 C up, and the target plus 19 below (7 to 12 C as 26 to 31),
  // which the state response's byte 13 reads back the same way (C-02).
  const float target = std::isnan(this->target_temperature)
                           ? DEFAULT_TARGET_TEMPERATURE
                           : std::clamp(this->target_temperature, MIN_TARGET_TEMPERATURE, MAX_TARGET_TEMPERATURE);
  const int integral = static_cast<int>(target);
  uint8_t temperature = 0;
  if (integral >= 17 && integral <= 30) {
    temperature = (integral - 16) & 0x0F;
  } else {
    body[18] = (integral >= 13 ? integral - 12 : integral + 19) & 0x1F;
  }
  if (target - integral > 0)
    temperature |= 0x10;
  body[2] = ((this->operational_mode & 0x07) << 5) | temperature;

  // Timer flag clear: the unit ignores bytes 4 to 6 (C-13). 7f 7f 00 is what it reports with no timer.
  body[3] = this->fan_speed & 0x7F;
  body[4] = 0x7F;
  body[5] = 0x7F;
  body[6] = 0x00;
  body[7] = 0x30 | (this->swing_mode & 0x3F);
  body[8] = (this->follow_me ? 0x80 : 0) | (this->turbo ? 0x20 : 0) | (this->power_saving ? 0x08 : 0);
  body[9] = (this->eco ? 0x80 : 0) | (this->ioniser ? 0x20 : 0) | (this->force_aux_heat ? 0x10 : 0) |
            (this->aux_heat ? 0x08 : 0) | (this->dry ? 0x04 : 0) | (this->smart_eye ? 0x01 : 0);
  body[10] = (this->filter_reset ? 0x80 : 0) | (this->fahrenheit ? 0x04 : 0) | (this->turbo ? 0x02 : 0) |
             (this->sleep ? 0x01 : 0);
  body[17] = this->natural_wind ? 0x40 : 0;
  // Byte 19 (C-24), as Midea's 2024 Lua plugin builds it. UNTESTED: none of our units can show the difference,
  // and we are not sure this is right.
  //
  // - Bits 0 to 6 are the smart dry target humidity. The Lua sets them only in dry (3) and smart dry (6) mode,
  //   from 30 to 101 %, and leaves them 0 otherwise. msmart-ng sends the target in every mode (default 40);
  //   MideaUART, midea-lan and midea-local always send 0; node-mideahvac and midea-uart echo what the unit
  //   reported.
  // - Bit 7 is `swingLRUnderSwitch`: "this command sets the lower horizontal swing", with byte 20 bit 7 as on
  //   or off. The Lua sets it only when the lower swing is changed; node-mideahvac also calls it a swing bit.
  //   We do not support a lower swing, so it stays 0.
  // - Midea's original Wi-Fi module sends 9e (bit 7 and 30 %) in every one of its 71 set state frames, in all
  //   modes, with byte 20 mostly 00: it does not follow the Lua, and on a unit with lower louvres that may
  //   switch them off with every command.
  // - authors_first_dimstal_unit does not support a target humidity (capability 0x021F is 0), authors_comfee_unit does
  // not report it,
  //   and neither has a lower swing: both report 00 in bytes 19 and 20. A unit with lower louvres or humidity
  //   sensing would settle this (docs/devices.md).
  if (this->operational_mode == 3 || this->operational_mode == 6)
    body[19] = this->target_humidity & 0x7F;
  body[21] = this->freeze_protection ? 0x80 : 0;
  // Bit 3 is also the fresh air filter reset in Midea's Lua and midea-local, not sent (C-28)
  body[22] = (this->independent_aux_heat ? 0x08 : 0) | (this->comfort_mode ? 0x01 : 0);
  return build_command_frame(FrameType::FRAME_TYPE_CONTROL, body.data(), body.size(), message_id);
}

// One zero byte, no message id or CRC-8. The header (byte 3, byte 6, version) as the original module, C-20.
Frame GetElectronicIdCommand::to_frame() const {
  const uint8_t payload[] = {0x00};
  return build_frame(DeviceType::DEVICE_TYPE_ANY, FrameType::FRAME_TYPE_ELECTRONIC_ID, payload, sizeof(payload));
}

// 20 zero bytes, no message id or CRC-8. The header (byte 3, byte 6, version) as the module's electronic id query.
Frame GetRacSerialCommand::to_frame() const {
  const std::array<uint8_t, 20> payload{};
  return build_frame(DeviceType::DEVICE_TYPE_ANY, FrameType::FRAME_TYPE_RAC_SERIAL, payload.data(), payload.size());
}

// The 20 data bytes documented in command.h, with no message id or CRC-8 (C-21).
Frame NetworkStatusCommand::to_frame() const {
  std::array<uint8_t, 20> payload{};
  payload[0] = 0x01;  // Wi-Fi module
  payload[1] = 0x01;  // client mode
  payload[2] = this->signal_strength;
  // IP address, last octet first
  payload[3] = this->ip[3];
  payload[4] = this->ip[2];
  payload[5] = this->ip[1];
  payload[6] = this->ip[0];
  payload[7] = 0xFF;   // no RF
  payload[8] = 0x00;   // router connected
  payload[9] = 0x01;   // cloud not connected
  payload[10] = 0x01;  // a local client is connected
  payload[11] = 0x01;  // one local TCP connection
  const FrameType type =
      this->answer ? FrameType::FRAME_TYPE_NETWORK_STATUS_QUERY : FrameType::FRAME_TYPE_NETWORK_STATUS;
  return build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, type, payload.data(), payload.size());
}

Frame GetApplianceInfoCommand::to_frame() const {
  const std::array<uint8_t, 20> payload{};
  return build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, FrameType::FRAME_TYPE_QUERY_APPLIANCE, payload.data(),
                     this->long_form ? payload.size() : 0);
}

// midea-lan's BB sub-protocol: 0xAA, the length (8 + body), 0x00, 0xFF, 0xFF, the type, the body, a CRC-8
// of all of it and a checksum of all of it with the CRC-8. No message id.
// The body's size is known when compiling, so a body that does not fit is a build error.
template<size_t N>
static Frame build_sub_protocol_frame(FrameType frame_type, uint8_t type, const std::array<uint8_t, N> &body) {
  static_assert(N + 8 <= MAX_FRAME_LENGTH - FRAME_HEADER_LENGTH - 1, "sub-protocol body too long for a frame");
  constexpr size_t length = N;
  std::array<uint8_t, MAX_FRAME_LENGTH> payload{};
  payload[0] = 0xAA;
  payload[1] = static_cast<uint8_t>(length + 8);
  payload[2] = 0x00;
  payload[3] = 0xFF;
  payload[4] = 0xFF;
  payload[5] = type;
  std::copy(body.begin(), body.end(), payload.begin() + 6);
  size_t size = 6 + length;
  payload[size] = crc8(payload.data(), size);
  size++;
  uint8_t sum = 0;
  for (size_t i = 0; i < size; i++)
    sum += payload[i];
  payload[size++] = static_cast<uint8_t>(-sum);
  return build_frame(DeviceType::DEVICE_TYPE_AIR_CONDITIONER, frame_type, payload.data(), size);
}

Frame SubProtocolQueryCommand::to_frame() const {
  return build_sub_protocol_frame(FrameType::FRAME_TYPE_QUERY, this->query_type, std::array<uint8_t, 0>{});
}

Frame SubProtocolSetCommand::to_frame() const {
  // midea-lan's mode numbers on the BB sub-protocol; anything else is auto (2)
  static constexpr uint8_t MODES[] = {0, 3, 1, 2, 4, 5};
  uint8_t mode = 0;
  if (this->operational_mode != 0)
    mode = this->operational_mode < sizeof(MODES) ? MODES[this->operational_mode] - 1 : 2;
  const auto target = static_cast<uint8_t>(static_cast<int>(this->target_temperature * 2 + 30));
  const auto water_target = static_cast<uint8_t>(static_cast<int>((this->target_temperature - 1) * 2 + 50));

  std::array<uint8_t, 37> body{};
  body[0] = 0x02 | (this->turbo ? 0x20 : 0) | (this->power_on ? 0x01 : 0) | (this->power_on && this->dry ? 0x10 : 0);
  body[1] = this->aux_heat ? 0x40 : 0x80;
  body[2] = this->sleep ? 0x80 : 0;
  body[5] = mode;
  body[6] = target;
  body[7] = this->fan_speed;
  body[8] = 0x32 | (this->follow_me ? 0x80 : 0);
  body[15] = 0x01;
  body[16] = 0x01;
  body[18] = 0x01;
  body[19] = water_target;
  body[20] = this->beep_on ? 0x01 : 0;
  body[21] = target;
  body[22] = 0x32;
  body[23] = 0x66;
  body[25] = (this->eco ? 0x40 : 0) | (this->sn8_flag && this->timer ? 0x04 : 0);
  body[36] = 0x08;
  return build_sub_protocol_frame(FrameType::FRAME_TYPE_CONTROL, 0x20, body);
}

Frame SubProtocolFreshAirSetCommand::to_frame() const {
  // midea-lan: a sparse C0/02 block. The switch bytes follow a cursor at 15; the speeds are offsets from it.
  static constexpr size_t CURSOR = 15;
  std::array<uint8_t, 96> body{};
  body[1] = 0x01;
  body[2] = 0x01;
  body[11] = 0x01;
  body[12] = 0xC0;
  body[13] = 0x02;
  body[14] = 0x54;
  const uint8_t mask = this->exhaust ? 0x08 : 0x04;
  body[CURSOR + 6] = mask;
  body[CURSOR + 7] = this->power_on ? mask : 0;
  const uint8_t speed = std::clamp<uint8_t>(this->speed, 1, 100);
  body[CURSOR + (this->exhaust ? 56 : 55)] = 0x80 | speed;
  uint8_t sum = 0;
  for (size_t i = 12; i < body.size() - 1; i++)
    sum += body[i];
  body[body.size() - 1] = static_cast<uint8_t>(-sum);
  return build_sub_protocol_frame(FrameType::FRAME_TYPE_CONTROL, 0xC0, body);
}

Frame ToggleDisplayCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 21> body{0x41, 0x61, 0x00, 0xFF, 0x02, 0x00, 0x02};
  return build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), body.size(), message_id);
}

bool GetPropertiesCommand::add(PropertyId id) {
  if (this->count >= MAX_PROPERTIES)
    return false;
  this->properties[this->count++] = id;
  return true;
}

// B1, the count, then each id little endian; a message id and CRC-8 follow (C-15).
Frame GetPropertiesCommand::to_frame(uint8_t message_id) const {
  std::array<uint8_t, 2 + 2 * MAX_PROPERTIES> body{0xB1, this->count};
  size_t length = 2;
  for (uint8_t i = 0; i < this->count; i++) {
    const auto id = static_cast<uint16_t>(this->properties[i]);
    body[length++] = id & 0xFF;
    body[length++] = id >> 8;
  }
  return build_command_frame(FrameType::FRAME_TYPE_QUERY, body.data(), length, message_id);
}

bool SetPropertiesCommand::add(const PropertySetting &setting) {
  if (this->count >= MAX_PROPERTIES)
    return false;
  this->properties[this->count++] = setting;
  return true;
}

// B0, the count, then each entry: id little endian, length, value. Properties that cannot be encoded are
// left out. A message id and CRC-8 follow. Empty if the entries do not fit in a frame.
Frame SetPropertiesCommand::to_frame(uint8_t message_id) const {
  // The payload left for the body after the message id and CRC-8
  std::array<uint8_t, MAX_FRAME_LENGTH - FRAME_HEADER_LENGTH - 1 - 2> body{0xB0, 0x00};
  size_t length = 2;
  uint8_t written = 0;
  for (uint8_t i = 0; i < this->count; i++) {
    std::array<uint8_t, MAX_PROPERTY_LENGTH> value{};
    const size_t value_length = encode_property(this->properties[i], value.data(), value.size());
    if (value_length == 0)
      continue;
    const size_t entry = write_property_entry(static_cast<uint16_t>(this->properties[i].id), value.data(), value_length,
                                              false, body.data() + length, body.size() - length);
    if (entry == 0)
      return {};
    length += entry;
    written++;
  }
  body[1] = written;
  return build_command_frame(FrameType::FRAME_TYPE_CONTROL, body.data(), length, message_id);
}

}  // namespace esphome::mideai_protocol
