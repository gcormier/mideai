#include "response.h"

#include <cmath>
#include <initializer_list>

#include "command.h"
#include "timer.h"

namespace esphome::mideai_protocol {

// Shortest payloads, without the CRC-8, that hold each part of a state response. midea-lan's limits
// count the CRC-8, so each is one more there.
static constexpr size_t STATE_MIN_LENGTH = 17;
static constexpr size_t STATE_FREEZE_PROTECTION_MIN_LENGTH = 23;  // C-03: byte 21 and the message id
static constexpr size_t STATE_TARGET_HUMIDITY_MIN_LENGTH = 21;    // C-27: byte 19 and the message id
static constexpr size_t STATE_SMART_DRY_MIN_LENGTH = 21;
static constexpr size_t STATE_COMFORT_MODE_MIN_LENGTH = 24;
static constexpr size_t STATE_FRESH_FILTER_MIN_LENGTH = 29;

// Indexes into the status payload (property 0x7E) and the shortest payload that has them, as lengths
static constexpr size_t STATUS_DEGERMING_INDEX = 19;
static constexpr size_t STATUS_LIGHT_SENSITIVE_INDEX = 23;
static constexpr size_t STATUS_LOUVER_INDEX = 17;
static constexpr size_t STATUS_HUMIDITY_INDEX = 36;
static constexpr size_t STATUS_TEMPERATURE_MIN_LENGTH = 41;  // longer than this

static constexpr size_t GROUP_BYTE_INDEX = 3;
static constexpr size_t GROUP_FIVE_DIAGNOSTIC_LENGTH = 21;

static ResponseType parse_group(FrameType frame_type, const uint8_t *payload, size_t length, State &state,
                                const ParseOptions &options);

static bool is_one_of(uint8_t value, std::initializer_list<uint8_t> values) {
  for (uint8_t v : values) {
    if (v == value)
      return true;
  }
  return false;
}

static bool is_response_without_crc(FrameType frame_type, uint8_t response_id) {
  switch (frame_type) {
    case FrameType::FRAME_TYPE_ELECTRONIC_ID:
    case FrameType::FRAME_TYPE_NETWORK_STATUS:
    case FrameType::FRAME_TYPE_NETWORK_STATUS_QUERY:
    case FrameType::FRAME_TYPE_RAC_SERIAL:
    case FrameType::FRAME_TYPE_QUERY_APPLIANCE:
      return true;
    default:
      // The sub-protocol has its own CRC-8 and checksum inside the payload.
      return response_id == static_cast<uint8_t>(ResponseId::RESPONSE_ID_SUB_PROTOCOL);
  }
}

ParseResult parse_frame(const uint8_t *frame, size_t length, State &state, Capabilities &capabilities,
                        const ParseOptions &options) {
  ParseResult result;
  result.error = validate_frame(frame, length, DeviceType::DEVICE_TYPE_AIR_CONDITIONER);
  if (result.error != FrameError::FRAME_ERROR_NONE)
    return result;

  const FrameType frame_type = static_cast<FrameType>(frame[9]);
  const uint8_t *payload = frame + FRAME_HEADER_LENGTH;
  size_t payload_length = length - FRAME_HEADER_LENGTH - 1;  // without the frame checksum
  const uint8_t response_id = payload_length > 0 ? payload[0] : 0;

  if (!is_response_without_crc(frame_type, response_id) && payload_length > 0) {
    // Some units end the payload with a second checksum instead of the CRC-8. Properties responses are
    // not checked: some units send a wrong CRC-8 there.
    const uint8_t last = payload[payload_length - 1];
    const bool is_properties = response_id == static_cast<uint8_t>(ResponseId::RESPONSE_ID_PROPERTIES) ||
                               response_id == static_cast<uint8_t>(ResponseId::RESPONSE_ID_PROPERTIES_ACK);
    // C-32: some units end a reply with message id 00 and CRC-8 00, now and then, the frame checksum right.
    const bool zero_crc = payload_length >= 2 && last == 0 && payload[payload_length - 2] == 0;
    if (!is_properties && !zero_crc && last != crc8(payload, payload_length - 1) &&
        last != frame_checksum(payload, payload_length - 1)) {
      result.error = FrameError::FRAME_ERROR_PAYLOAD_CRC;
      return result;
    }
    payload_length--;
  }

  result.type = parse_payload(frame_type, payload, payload_length, state, capabilities, options);
  return result;
}

ResponseType parse_payload(FrameType frame_type, const uint8_t *payload, size_t length, State &state,
                           Capabilities &capabilities, const ParseOptions &options) {
  if (length == 0)
    return ResponseType::RESPONSE_TYPE_OTHER;
  switch (static_cast<ResponseId>(payload[0])) {
    case ResponseId::RESPONSE_ID_STATE:
      if (length < STATE_MIN_LENGTH)
        return ResponseType::RESPONSE_TYPE_OTHER;
      parse_state(payload, length, state);
      return ResponseType::RESPONSE_TYPE_STATE;
    case ResponseId::RESPONSE_ID_STATE_REPORT:
      if (frame_type != FrameType::FRAME_TYPE_NOTIFY || length < 17)
        return ResponseType::RESPONSE_TYPE_OTHER;
      parse_state_report(payload, length, state);
      return ResponseType::RESPONSE_TYPE_STATE;
    case ResponseId::RESPONSE_ID_SENSOR_REPORT:
      if (frame_type != FrameType::FRAME_TYPE_REPORT || length < 17)
        return ResponseType::RESPONSE_TYPE_OTHER;
      parse_sensor_report(payload, length, state);
      return ResponseType::RESPONSE_TYPE_SENSOR_REPORT;
    case ResponseId::RESPONSE_ID_OUTDOOR_UNIT_REPORT:
      if (frame_type != FrameType::FRAME_TYPE_REPORT || !parse_outdoor_unit_report(payload, length, state))
        return ResponseType::RESPONSE_TYPE_OTHER;
      return ResponseType::RESPONSE_TYPE_OUTDOOR_UNIT_REPORT;
    case ResponseId::RESPONSE_ID_SUB_PROTOCOL:
      if (length < 21)
        return ResponseType::RESPONSE_TYPE_OTHER;
      parse_sub_protocol(payload, length, state);
      return ResponseType::RESPONSE_TYPE_SUB_PROTOCOL;
    case ResponseId::RESPONSE_ID_GROUP_DATA:
      return parse_group(frame_type, payload, length, state, options);
    case ResponseId::RESPONSE_ID_PROPERTIES:
    case ResponseId::RESPONSE_ID_PROPERTIES_ACK:
      parse_properties(payload, length, state, options);
      return ResponseType::RESPONSE_TYPE_PROPERTIES;
    case ResponseId::RESPONSE_ID_CAPABILITIES:
      if (frame_type == FrameType::FRAME_TYPE_QUERY) {
        parse_capabilities(payload, length, capabilities);
        return ResponseType::RESPONSE_TYPE_CAPABILITIES;
      }
      // Some units send unrequested B5 frames of another type. They carry live properties, in the
      // capabilities layout. msmart-ng does not decode them and reports them as not decoded.
      parse_properties(payload, length, state, options);
      return ResponseType::RESPONSE_TYPE_OTHER;
    default:
      return ResponseType::RESPONSE_TYPE_OTHER;
  }
}

bool parse_appliance_info(const uint8_t *frame, size_t length, ApplianceInfo &info) {
  // The frame checksum is not checked, as some units do not send a valid one. Byte 10 is a head byte,
  // then the device type and the sub type, little endian, of which the high byte is optional.
  if (length < 14 || frame[0] != FRAME_START || frame[9] != static_cast<uint8_t>(FrameType::FRAME_TYPE_QUERY_APPLIANCE))
    return false;
  info.device_type = frame[11];
  info.subtype = frame[12] | (length > 14 ? frame[13] << 8 : 0);
  return true;
}

// A temperature byte is half degrees Celsius above -25, and a nibble of tenths, which repeats the half degree:
// x.5 comes with tenths 5 to 9. 0xFF is unknown. Both stay Celsius when the unit shows Fahrenheit (C-01).
static float parse_state_temperature(uint8_t raw, uint8_t tenths) {
  if (raw == 0xFF)
    return NAN;
  float temperature = (static_cast<int>(raw) - 50) / 2.0f;
  if (tenths == 0)
    return temperature;
  float sign = temperature >= 0 ? 1.0f : -1.0f;
  return std::trunc(temperature) + sign * tenths / 10.0f;
}

void parse_state(const uint8_t *payload, size_t length, State &state) {
  if (length < STATE_MIN_LENGTH)
    return;

  state.power_on = payload[1] & 0x01;

  state.operational_mode = (payload[2] >> 5) & 0x07;
  const bool half_degree = payload[2] & 0x10;
  state.target_temperature = (payload[2] & 0x0F) + 16.0f + (half_degree ? 0.5f : 0.0f);
  // Byte 2 cannot hold targets below 17; byte 13 repeats the target and wins whenever it is set. As Midea's
  // 2024 Lua plugin: 1 to 25 are 13 to 37, 26 to 31 are 7 to 12 (C-02).
  const uint8_t low_target = payload[13] & 0x1F;
  if (low_target != 0) {
    const int whole = low_target <= 25 ? low_target + 12 : low_target - 19;
    state.target_temperature = whole + (half_degree ? 0.5f : 0.0f);
  }

  state.fan_speed = payload[3] & 0x7F;
  state.power_on_timer = parse_countdown_timer(payload[4], payload[6] >> 4);
  state.power_off_timer = parse_countdown_timer(payload[5], payload[6] & 0x0F);
  state.swing_mode = payload[7] & 0x0F;

  state.power_saving = payload[8] & 0x08;
  state.turbo = (payload[8] & 0x20) || (payload[10] & 0x02);
  state.independent_aux_heat = payload[8] & 0x40;
  state.follow_me = payload[8] & 0x80;

  state.natural_wind = payload[9] & 0x02;
  state.dry = payload[9] & 0x04;
  state.aux_heat = payload[9] & 0x08;
  state.eco = payload[9] & 0x10;
  state.ioniser = payload[9] & 0x20;

  state.sleep = payload[10] & 0x01;
  state.fahrenheit = payload[10] & 0x04;

  state.indoor_temperature = parse_state_temperature(payload[11], payload[15] & 0x0F);
  state.outdoor_temperature = parse_state_temperature(payload[12], payload[15] >> 4);

  state.filter_alert = payload[13] & 0x20;
  state.fresh_filter_timeout = payload[13] & 0x40;

  // The display is off when bits 4 to 6 of byte 14 are all set. The low nibble is the pmv.
  state.display_on = ((payload[14] >> 4) & 0x07) != 0x07;
  state.pmv = (payload[14] & 0x0F) * 0.5f - 3.5f;

  state.error_code = payload[16];

  if (length >= STATE_TARGET_HUMIDITY_MIN_LENGTH)
    state.target_humidity = payload[19] & 0x7F;
  if (length >= STATE_SMART_DRY_MIN_LENGTH)
    state.smart_dry = (payload[19] & 0x7F) != 0;
  if (length >= STATE_FREEZE_PROTECTION_MIN_LENGTH)
    state.freeze_protection = payload[21] & 0x80;
  if (length >= STATE_COMFORT_MODE_MIN_LENGTH)
    state.comfort_mode = payload[22] & 0x01;
  if (length >= STATE_FRESH_FILTER_MIN_LENGTH) {
    state.fresh_filter_time_total = payload[24] | (payload[25] << 8);
    state.fresh_filter_time_use = payload[26] | (payload[27] << 8);
  }
}

static constexpr size_t CAPABILITY_ENTRY_HEADER_LENGTH = 3;  // id (little endian) and length
static constexpr uint8_t TEMPERATURES_SHORT_LENGTH = 6;

// Reads one capability by its id. `data` holds `size` bytes, at least 1.
static void read_capability(uint16_t id, const uint8_t *data, uint8_t size, Capabilities &c) {
  const uint8_t v = data[0];
  switch (static_cast<CapabilityId>(id)) {
    case CapabilityId::CAPABILITY_ID_ANION:
      c.anion = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_AUX_ELECTRIC_HEAT:
      c.aux_electric_heat = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_AUX_FAN_SPEED_CONTROL:
      c.aux_fan_speed = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_AUX_HEAT_FAN_SPEED_CONTROL:
      c.aux_heat_fan_speed = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_BREEZE_AWAY:
      c.breeze_away = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_BREEZE_AWAY_DIRECTION:
      c.breeze_away_direction = is_one_of(v, {1, 2, 3});
      break;
    case CapabilityId::CAPABILITY_ID_BREEZE_CONTROL:
      c.breeze_control = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_BREEZELESS:
      c.breezeless = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_CASCADE:
      c.cascade = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_SOUND:
      // As Midea's app plugins (isHaveB5Sound = value == 1); midea-lan takes any value (C-05)
      c.sound = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_DISPLAY_CONTROL:
      c.display_control = is_one_of(v, {1, 2, 100});
      break;
    case CapabilityId::CAPABILITY_ID_ENERGY:
      // Energy monitoring, as Midea's Lua (b5_electricity) and app (2 to 5); midea-lan reads it as rate
      // select levels, which is id 0x0048 (C-04). energy_setting and energy_bcd are msmart-ng's.
      c.energy_stats = is_one_of(v, {2, 3, 4, 5});
      c.energy_setting = is_one_of(v, {3, 5});
      c.energy_bcd = is_one_of(v, {2, 3});
      break;
    case CapabilityId::CAPABILITY_ID_FAHRENHEIT:
      c.fahrenheit = v == 0;
      break;
    case CapabilityId::CAPABILITY_ID_FAN_SPEED_CONTROL:
      // A unit with custom speeds is taken to have every speed
      c.fan_custom = v == 1;
      c.fan_silent = c.fan_custom || is_one_of(v, {6, 9});
      c.fan_low = c.fan_custom || is_one_of(v, {3, 4, 5, 6, 7, 9});
      c.fan_medium = c.fan_custom || is_one_of(v, {5, 6, 7});
      c.fan_high = c.fan_custom || is_one_of(v, {3, 4, 5, 6, 7, 9});
      c.fan_auto = c.fan_custom || is_one_of(v, {4, 5, 6, 9});
      break;
    case CapabilityId::CAPABILITY_ID_FILTER_REMIND:
      c.filter_notice = is_one_of(v, {1, 2, 4});
      c.filter_clean = is_one_of(v, {3, 4});
      break;
    case CapabilityId::CAPABILITY_ID_FLASH:
      c.flash = is_one_of(v, {1, 2, 3, 4});
      break;
    case CapabilityId::CAPABILITY_ID_FRESH_AIR:
      c.fresh_air = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_HUMIDITY:
      c.humidity_auto_set = is_one_of(v, {1, 2});
      c.humidity_manual_set = is_one_of(v, {2, 3});
      break;
    case CapabilityId::CAPABILITY_ID_MODES:
      c.heat_mode = is_one_of(v, {1, 2, 4, 6, 7, 9, 10, 11, 12, 13});
      c.cool_mode = is_one_of(v, {0, 1, 3, 4, 5, 6, 7, 8, 9, 11, 13, 14, 15});
      c.dry_mode = is_one_of(v, {0, 1, 5, 6, 9, 11, 13, 14, 15});
      c.auto_mode = is_one_of(v, {0, 1, 2, 7, 8, 9, 13, 14});
      c.aux_heat_mode = v == 9;
      c.aux_mode = is_one_of(v, {9, 10, 11, 13, 14, 15});
      break;
    case CapabilityId::CAPABILITY_ID_OUT_SILENT:
      // Midea's app: 1 silences the indoor unit, 2 the outdoor unit, 3 both. The value is the byte to send
      // for on (C-06).
      c.out_silent_value = v;
      c.out_silent = is_one_of(v, {1, 2, 3});
      break;
    case CapabilityId::CAPABILITY_ID_PRESET_ECO:
      c.eco = is_one_of(v, {1, 2});
      break;
    case CapabilityId::CAPABILITY_ID_PRESET_FREEZE_PROTECTION:
      c.freeze_protection = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_PRESET_IECO:
      c.ieco = v;
      c.ieco_end = size > 1 ? data[1] : 0;
      break;
    case CapabilityId::CAPABILITY_ID_PRESET_TURBO:
      c.turbo_heat = is_one_of(v, {1, 3});
      c.turbo_cool = is_one_of(v, {0, 1});
      break;
    case CapabilityId::CAPABILITY_ID_RATE_SELECT:
      c.rate_select_2_level = v == 1;
      c.rate_select_5_level = is_one_of(v, {2, 3});
      break;
    case CapabilityId::CAPABILITY_ID_SELF_CLEAN:
      c.self_clean = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_SMART_EYE:
      c.smart_eye = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_SWING_LR_ANGLE:
      c.swing_horizontal_angle = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_SWING_UD_ANGLE:
      c.swing_vertical_angle = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_SWING_MODES:
      c.swing_horizontal = is_one_of(v, {1, 3});
      c.swing_vertical = is_one_of(v, {0, 1});
      break;
    case CapabilityId::CAPABILITY_ID_WIND_OFF_ME:
      c.wind_off_me = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_WIND_ON_ME:
      c.wind_on_me = v == 1;
      break;
    case CapabilityId::CAPABILITY_ID_MAIN_HORIZONTAL_GUIDE_STRIP:
    case CapabilityId::CAPABILITY_ID_SUP_HORIZONTAL_GUIDE_STRIP:
    case CapabilityId::CAPABILITY_ID_GUIDE_STRIP_TYPE:
      // Four bytes for the strips, one for the type, as Midea's Lua reads them. Not supported; noted so the
      // device layer can warn (C-08). Any byte not 0 counts, as what the values mean is not known.
      for (uint8_t i = 0; i < size; i++)
        c.guide_strips = c.guide_strips || data[i] != 0;
      break;
    case CapabilityId::CAPABILITY_ID_TEMPERATURES:
      // Limits in half degrees: cool, auto, heat, each a minimum and a maximum
      if (size < TEMPERATURES_SHORT_LENGTH)
        break;
      c.cool_min_temperature = data[0] * 0.5f;
      c.cool_max_temperature = data[1] * 0.5f;
      c.auto_min_temperature = data[2] * 0.5f;
      c.auto_max_temperature = data[3] * 0.5f;
      c.heat_min_temperature = data[4] * 0.5f;
      c.heat_max_temperature = data[5] * 0.5f;
      // With only 6 bytes the decimals flag is the third
      c.decimals = (size > TEMPERATURES_SHORT_LENGTH ? data[6] : data[2]) != 0;
      break;
    default:
      break;
  }
}

void parse_capabilities(const uint8_t *payload, size_t length, Capabilities &capabilities) {
  capabilities.additional_capabilities = false;
  if (length < 2)
    return;
  size_t offset = 2;
  for (uint8_t i = 0; i < payload[1]; i++) {
    if (length - offset < CAPABILITY_ENTRY_HEADER_LENGTH)
      break;
    const uint16_t id = payload[offset] | (payload[offset + 1] << 8);
    const uint8_t size = payload[offset + 2];
    if (size > length - offset - CAPABILITY_ENTRY_HEADER_LENGTH)
      break;
    if (size > 0) {
      read_capability(id, payload + offset + CAPABILITY_ENTRY_HEADER_LENGTH, size, capabilities);
      capabilities.add_reported(id);
    }
    offset += CAPABILITY_ENTRY_HEADER_LENGTH + size;
  }
  // What is left is [more capabilities flag, message id]. A non-zero flag means the unit has an
  // additional response, asked for with GetCapabilitiesCommand::additional.
  if (length - offset >= 2)
    capabilities.additional_capabilities = payload[offset] != 0;
}

// Louver angle nibbles of the status payload, as degrees. Only the nibbles midea-lan can map to an angle
// are used: 0, 1, 3, 5, 7 and 9.
static bool parse_louver_angle(uint8_t nibble, uint8_t &angle) {
  switch (nibble) {
    case 0:
    case 1:
      angle = nibble;
      return true;
    case 3:
      angle = 25;
      return true;
    case 5:
      angle = 50;
      return true;
    case 7:
      angle = 75;
      return true;
    case 9:
      angle = 100;
      return true;
    default:
      return false;
  }
}

static bool temperature_in_range(float temperature) { return temperature >= 10.0f && temperature <= 40.0f; }

// midea-lan: the temperatures of model 22013279, which keeps its state response temperatures stale.
// Returns false, and writes nothing, if they are not plausible.
static bool parse_new_protocol_temperatures(const uint8_t *data, size_t length, State &state) {
  if (length <= STATUS_TEMPERATURE_MIN_LENGTH)
    return false;
  const uint8_t raw = data[1];
  float target = 11.5f + (raw & 0x3F) / 2.0f + ((raw & 0x40) ? 0.5f : 0.0f);
  if (!temperature_in_range(target)) {
    // Some payloads still use the state response's mapping in byte 3
    target = (static_cast<int>(data[3]) - 50) / 2.0f;
    if (!temperature_in_range(target))
      return false;
  }
  const float indoor = std::round(((static_cast<int>(data[40]) - 50) / 2.0f + data[41] * 0.1f) * 10.0f) / 10.0f;
  if (!temperature_in_range(indoor))
    return false;
  state.target_temperature = target;
  state.indoor_temperature = indoor;
  state.outdoor_temperature = NAN;  // not available locally on this model
  return true;
}

// The value of property 0x7E. Index 0 is a head byte, so byte N of the unit's own layout is index N + 1.
void parse_status_payload(const uint8_t *data, size_t length, State &state, const ParseOptions &options) {
  if (length > STATUS_DEGERMING_INDEX)
    state.degerming = data[STATUS_DEGERMING_INDEX] & 0x02;
  if (length > STATUS_LIGHT_SENSITIVE_INDEX) {
    state.light_sensitive = (data[STATUS_LIGHT_SENSITIVE_INDEX] & 0xC0) != 0;
    state.power_on_timer = parse_countdown_timer(data[4], data[6] >> 4);
    state.power_off_timer = parse_countdown_timer(data[5], data[6] & 0x0F);
    state.self_clean = data[8] & 0x04;
  }

  if (!options.new_protocol_temperature) {
    if (length > STATUS_LOUVER_INDEX) {
      state.swing_mode = data[7] & 0x0F;
      uint8_t angle;
      if (parse_louver_angle(data[STATUS_LOUVER_INDEX] >> 4, angle))
        state.swing_horizontal_angle = angle;
      if (parse_louver_angle(data[STATUS_LOUVER_INDEX] & 0x0F, angle))
        state.swing_vertical_angle = angle;
    }
    if (length > STATUS_HUMIDITY_INDEX) {
      state.power_on = data[1] & 0x01;
      state.operational_mode = data[2] >> 5;
      state.fan_speed = data[3] & 0x7F;
      state.breeze_away = data[14] & 0x40;
      // 0 means no reading, and a value above 100 is not one: keep what the properties said
      if (data[STATUS_HUMIDITY_INDEX] != 0 && data[STATUS_HUMIDITY_INDEX] <= 100)
        state.indoor_humidity = data[STATUS_HUMIDITY_INDEX];
    }
    if (length > STATUS_TEMPERATURE_MIN_LENGTH) {
      const uint8_t raw = data[1];
      const float target = ((raw & 0x3E) >> 1) + 12.0f + ((raw & 0x40) ? 0.5f : 0.0f);
      const float indoor = parse_state_temperature(data[40], data[41] & 0x0F);
      if (temperature_in_range(target))
        state.target_temperature = target;
      if (!std::isnan(indoor) && temperature_in_range(indoor))
        state.indoor_temperature = indoor;
    }
  }

  if (options.new_protocol_temperature && parse_new_protocol_temperatures(data, length, state))
    state.has_new_protocol_temperature = true;
}

// B1 and B0 entries report live values. B5 entries are the same ids in a notification, where some say what
// the unit supports instead of what it is doing.
void parse_properties(const uint8_t *payload, size_t length, State &state, const ParseOptions &options) {
  if (length < 2)
    return;
  const bool notification = payload[0] == static_cast<uint8_t>(ResponseId::RESPONSE_ID_CAPABILITIES);
  PropertyReader reader(payload, length);
  PropertyEntry entry;
  while (reader.next(entry)) {
    const uint8_t *data = entry.data;
    const uint8_t v = data[0];
    const PropertyId id = static_cast<PropertyId>(entry.id);
    switch (id) {
      case PropertyId::PROPERTY_ID_SWING_UD_ANGLE:
        state.swing_vertical_angle = v;
        break;
      case PropertyId::PROPERTY_ID_SWING_LR_ANGLE:
        state.swing_horizontal_angle = v;
        break;
      case PropertyId::PROPERTY_ID_INDOOR_HUMIDITY:
        // Decoded as midea-lan; msmart-ng does not decode it (C-07)
        state.indoor_humidity = v;
        break;
      case PropertyId::PROPERTY_ID_SCREEN_DISPLAY:
        state.display_on = v > 0;
        break;
      case PropertyId::PROPERTY_ID_ERROR_CODE:
        state.error_code = v;
        break;
      case PropertyId::PROPERTY_ID_BREEZE_AWAY:
        state.breeze_away = v == 2;
        break;
      case PropertyId::PROPERTY_ID_BREEZELESS:
        state.breezeless = v != 0;
        break;
      case PropertyId::PROPERTY_ID_BREEZE_CONTROL:
        state.breeze_control = v;
        break;
      case PropertyId::PROPERTY_ID_BREEZE_AWAY_DIRECTION:
        state.breeze_away_direction = v;
        break;
      case PropertyId::PROPERTY_ID_CASCADE:
        if (entry.length >= 2)
          state.cascade = v ? data[1] : 0;
        break;
      case PropertyId::PROPERTY_ID_RATE_SELECT:
        state.rate_select = v;
        break;
      case PropertyId::PROPERTY_ID_FLASH:
        state.flash = v != 0;
        break;
      case PropertyId::PROPERTY_ID_SOUND:
        state.sound = v != 0;
        break;
      case PropertyId::PROPERTY_ID_OUT_SILENT:
        // On whatever was silenced (1, 2 or 3), as Midea's app and midea-lan (C-06)
        state.out_silent = v != 0;
        break;
      case PropertyId::PROPERTY_ID_FRESH_AIR:
        // power, fan speed
        if (entry.length >= 2) {
          state.fresh_air_power = v != 0;
          state.fresh_air = v ? data[1] : 0;
        }
        break;
      case PropertyId::PROPERTY_ID_MAIN_HORIZONTAL_GUIDE_STRIP:
      case PropertyId::PROPERTY_ID_SUP_HORIZONTAL_GUIDE_STRIP:
      case PropertyId::PROPERTY_ID_GUIDE_STRIP_TYPE:
        // Not decoded, only noted, so the device layer can warn. Units without them answer these ids with no
        // value, which the reader skips. midea-lan reads 0x0233 as fresh air (C-08).
        state.guide_strips = true;
        break;
      case PropertyId::PROPERTY_ID_STATUS_PAYLOAD:
        parse_status_payload(data, entry.length, state, options);
        break;
      default:
        // In a notification these ids say what the unit supports, not what it is doing
        if (notification)
          break;
        switch (id) {
          case PropertyId::PROPERTY_ID_SELF_CLEAN:
            state.self_clean = v != 0;
            break;
          case PropertyId::PROPERTY_ID_WIND_ON_ME:
            // As Midea's Lua: 1 is wind on me, 2 wind off me (units without 0x0033), 0 both off. midea-lan reads only 1
            // (C-29). A 0x0033 later in
            // the same answer has the last word on wind off me, as in the Lua.
            state.wind_on_me = v == 1;
            state.wind_off_me = v == 2;
            break;
          case PropertyId::PROPERTY_ID_WIND_OFF_ME:
            // On is 1, or 2 (Midea's Lua)
            state.wind_off_me = v != 0;
            break;
          case PropertyId::PROPERTY_ID_DEGERMING:
            state.degerming = v > 0;
            break;
          case PropertyId::PROPERTY_ID_LIGHT_SENSITIVE:
            state.light_sensitive = v > 0;
            break;
          case PropertyId::PROPERTY_ID_IECO:
            if (entry.length >= 2) {
              state.ieco = data[1] != 0;
              state.ieco_number = v;
            }
            break;
          default:
            break;
        }
        break;
    }
  }
}

static uint8_t decode_bcd(uint8_t b) { return 10 * (b >> 4) + (b & 0x0F); }

// A number from big endian bytes: BCD pairs and mixed bytes weigh 100 each, binary bytes 256.
static double read_number(PowerFormat base, const uint8_t *data, size_t count) {
  double value = 0;
  for (size_t i = 0; i < count; i++) {
    switch (base) {
      case PowerFormat::POWER_FORMAT_BCD:
        value = value * 100 + decode_bcd(data[i]);
        break;
      case PowerFormat::POWER_FORMAT_MIXED:
        value = value * 100 + data[i];
        break;
      default:
        value = value * 256 + data[i];
        break;
    }
  }
  return value;
}

// Group 4: total energy in bytes 4 to 7, energy of this run in 12 to 15, power in 16 to 18. Energy is in
// 0.01 kWh and power in 0.1 W unless the format says otherwise.
static void parse_group_four(const uint8_t *payload, State &state, PowerFormat format) {
  const uint8_t *total = payload + 4;
  const uint8_t *current = payload + 12;
  const uint8_t *power = payload + 16;
  switch (format) {
    case PowerFormat::POWER_FORMAT_UNKNOWN: {
      // Not known which one the unit uses: decode both. All zero means no energy monitoring.
      const double total_bcd = read_number(PowerFormat::POWER_FORMAT_BCD, total, 4) / 100;
      const double current_bcd = read_number(PowerFormat::POWER_FORMAT_BCD, current, 4) / 100;
      const double power_bcd = read_number(PowerFormat::POWER_FORMAT_BCD, power, 3) / 10;
      const bool valid = total_bcd != 0 || current_bcd != 0 || power_bcd != 0;
      state.total_energy = valid ? total_bcd : NAN;
      state.current_energy = valid ? current_bcd : NAN;
      state.real_time_power = valid ? power_bcd : NAN;
      state.total_energy_binary = valid ? read_number(PowerFormat::POWER_FORMAT_BINARY, total, 4) / 10 : NAN;
      state.current_energy_binary = valid ? read_number(PowerFormat::POWER_FORMAT_BINARY, current, 4) / 10 : NAN;
      state.real_time_power_binary = valid ? read_number(PowerFormat::POWER_FORMAT_BINARY, power, 3) / 10 : NAN;
      break;
    }
    case PowerFormat::POWER_FORMAT_BCD:
    case PowerFormat::POWER_FORMAT_MIXED:
    case PowerFormat::POWER_FORMAT_BINARY:
    case PowerFormat::POWER_FORMAT_BINARY_CENTI:
    case PowerFormat::POWER_FORMAT_BCD_ENERGY_BINARY_POWER: {
      const bool mixed_energy_base_bcd = format == PowerFormat::POWER_FORMAT_BCD_ENERGY_BINARY_POWER;
      const PowerFormat energy_base = mixed_energy_base_bcd ? PowerFormat::POWER_FORMAT_BCD : format;
      const PowerFormat power_base = mixed_energy_base_bcd ? PowerFormat::POWER_FORMAT_BINARY : format;
      const double divisor = format == PowerFormat::POWER_FORMAT_BINARY ? 10 : 100;
      state.total_energy = static_cast<float>(read_number(energy_base, total, 4) / divisor);
      state.current_energy = static_cast<float>(read_number(energy_base, current, 4) / divisor);
      state.real_time_power = static_cast<float>(read_number(power_base == PowerFormat::POWER_FORMAT_BINARY_CENTI
                                                                 ? PowerFormat::POWER_FORMAT_BINARY
                                                                 : power_base,
                                                             power, 3) /
                                                 10);
      break;
    }
    default:
      // Not a format that exists, midea-lan reads every value as 0
      state.total_energy = 0;
      state.current_energy = 0;
      state.real_time_power = 0;
      break;
  }
}

// Group 5 in the layout midea-lan verified on a Q11: header c1 21 01 45 and a 21 byte payload
static bool is_diagnostic_group_five(const uint8_t *payload, size_t length) {
  return length == GROUP_FIVE_DIAGNOSTIC_LENGTH && payload[1] == 0x21 && payload[2] == 0x01;
}

static ResponseType parse_group(FrameType frame_type, const uint8_t *payload, size_t length, State &state,
                                const ParseOptions &options) {
  if (length <= GROUP_BYTE_INDEX)
    return ResponseType::RESPONSE_TYPE_OTHER;
  // The group is selected with 0x40 | group number; group 3 also answers with plain 3
  const uint8_t selector = payload[GROUP_BYTE_INDEX];
  if ((selector & 0xF0) != 0x40 && selector != 0x03)
    return ResponseType::RESPONSE_TYPE_OTHER;

  switch (selector & 0x0F) {
    case 1:
      if (length < 15)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.compressor_frequency = payload[4];
      state.target_compressor_frequency = payload[5];
      state.compressor_current = payload[7];
      state.compressor_voltage = payload[8];
      // T1 and T2 are half degrees above -15, T3 and T4 above -25. TP is in degrees.
      state.indoor_ambient_temperature = (payload[10] - 30) / 2.0f;
      state.indoor_coil_temperature = (payload[11] - 30) / 2.0f;
      state.outdoor_coil_temperature = (payload[12] - 50) / 2.0f;
      state.outdoor_ambient_temperature = (payload[13] - 50) / 2.0f;
      state.discharge_pipe_temperature = payload[14];
      return ResponseType::RESPONSE_TYPE_GROUP_1;
    case 2:
      if (length < 9)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.indoor_fan_target_speed = payload[4] * 8;
      state.indoor_fan_actual_speed = payload[5] * 8;
      // Could also be the float switch (tank full) that makes the pump run
      state.water_pump_running = payload[8] & 0x10;
      return ResponseType::RESPONSE_TYPE_GROUP_2;
    case 3:
      if (length < 11)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.outdoor_fan_actual_speed = payload[10] * 8;
      return ResponseType::RESPONSE_TYPE_GROUP_3;
    case 4:
      if (length < 19)
        return ResponseType::RESPONSE_TYPE_OTHER;
      parse_group_four(payload, state, options.power_format);
      return ResponseType::RESPONSE_TYPE_GROUP_4;
    case 5:
      if (length < 5)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.indoor_humidity = payload[4];  // 0 when the unit has no sensor
      if (length > 10)
        state.defrost = payload[10] != 0;
      if (frame_type == FrameType::FRAME_TYPE_QUERY && is_diagnostic_group_five(payload, length)) {
        // C-09: byte 8 is the target (msmart-ng reads it as the speed, in every layout). The actual speed
        // is in group 3.
        state.outdoor_fan_target_speed = payload[8] * 8;
        state.compressor_current_runtime = payload[13] * 64;  // 64 second steps
        state.defrost_phase = payload[10] <= DEFROST_PHASE_ENDING ? payload[10] : DEFROST_PHASE_UNKNOWN;
        const uint16_t hours = payload[14] | (payload[15] << 8);
        state.compressor_cumulative_hours = hours == 0xFFFF ? 0 : hours;  // 0 is unknown
      }
      return ResponseType::RESPONSE_TYPE_GROUP_5;
    case 7:
      if (length < 12)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.outdoor_unit_power = payload[10] | (payload[11] << 8);
      return ResponseType::RESPONSE_TYPE_GROUP_7;
    case 11:
      if (length < 13)
        return ResponseType::RESPONSE_TYPE_OTHER;
      state.horizontal_louvers_angle = payload[9];
      state.vertical_louvers_angle = payload[12];
      return ResponseType::RESPONSE_TYPE_GROUP_11;
    default:
      return ResponseType::RESPONSE_TYPE_OTHER;
  }
}

ResponseType parse_group_data(const uint8_t *payload, size_t length, State &state, const ParseOptions &options) {
  return parse_group(FrameType::FRAME_TYPE_QUERY, payload, length, state, options);
}

// midea-lan: the unrequested state report, a payload of at least 17 bytes
void parse_state_report(const uint8_t *payload, size_t length, State &state) {
  if (length < 17)
    return;
  state.power_on = payload[1] & 0x01;
  state.target_temperature = ((payload[1] & 0x3E) >> 1) + 12.0f + ((payload[1] & 0x40) ? 0.5f : 0.0f);
  state.operational_mode = payload[2] >> 5;
  state.fan_speed = payload[3] & 0x7F;
  state.swing_mode = payload[7] & 0x0F;
  state.turbo = (payload[8] & 0x20) || (payload[10] & 0x02);
  state.power_saving = payload[8] & 0x08;
  state.pmv = (payload[11] >> 4) * 0.5f - 3.5f;
  state.display_on = ((payload[14] >> 4) & 0x07) != 0x07 && state.power_on;
  state.smart_eye = payload[9] & 0x01;
  state.dry = payload[9] & 0x04;
  state.aux_heat = payload[9] & 0x08;
  // Both smart eye (byte 9) and independent aux heat (byte 11) are in the report, midea-lan #1127
  state.independent_aux_heat = payload[11] & 0x08;
  state.ioniser = payload[9] & 0x20;
  state.eco = payload[9] & 0x10;
  state.sleep = payload[10] & 0x01;
  state.natural_wind = payload[10] & 0x40;
  state.filter_alert = payload[13] & 0x20;
  state.comfort_mode = payload[14] & 0x01;
  if (length >= 29) {
    state.fresh_filter_time_total = payload[24] | (payload[25] << 8);
    state.fresh_filter_time_use = payload[15] | (payload[16] << 8);
    state.fresh_filter_timeout = payload[13] & 0x40;
  }
}

// The unrequested sensor report: temperatures with tenths in byte 18, and the humidity
void parse_sensor_report(const uint8_t *payload, size_t length, State &state) {
  if (length < 17)
    return;
  const uint8_t tenths = length >= 20 ? payload[18] : 0;
  state.indoor_temperature = parse_state_temperature(payload[13], tenths & 0x0F);
  state.outdoor_temperature = parse_state_temperature(payload[14], tenths >> 4);
  if (length > 17)
    state.indoor_humidity = payload[17];  // 0 when there is no sensor
}

// The outdoor unit report. Byte 1 and byte 3 both carry the compressor frequency; a payload where they
// differ is from another model.
bool parse_outdoor_unit_report(const uint8_t *payload, size_t length, State &state) {
  if (length < 26 || payload[1] != payload[3])
    return false;
  const uint8_t frequency = payload[1];
  state.compressor_frequency = frequency;
  // The power keeps an offset of about 470 W with the compressor off
  state.real_time_power = frequency > 0 ? (payload[8] | (payload[9] << 8)) : 0;
  state.indoor_coil_temperature = (payload[23] - 50) / 2.0f;
  state.outdoor_coil_temperature = (payload[24] - 50) / 2.0f;
  state.discharge_pipe_temperature = payload[25];
  return true;
}

// The sub-protocol: BB, length, 00, FF, FF, data type, then the data. The offsets below are into the data.
void parse_sub_protocol(const uint8_t *payload, size_t length, State &state) {
  if (length < 6)
    return;
  const uint8_t data_type = payload[5];
  const uint8_t *data = payload + 6;
  const size_t n = length - 6;

  if (data_type == 0x11 || data_type == 0x20) {
    if (n <= 7)
      return;
    static const uint8_t MODES[] = {0, 3, 1, 2, 4, 5};
    state.power_on = data[0] & 0x01;
    state.dry = data[0] & 0x10;
    state.turbo = data[0] & 0x20;
    state.aux_heat = data[1] & 0x40;
    state.sleep = data[2] & 0x80;
    state.operational_mode = 0;
    for (size_t i = 0; i < sizeof(MODES); i++) {
      if (MODES[i] == data[5] + 1) {
        state.operational_mode = i;
        break;
      }
    }
    state.target_temperature = (data[6] - 30) / 2.0f;
    state.fan_speed = data[7];
    if (n > 9)
      state.follow_me = data[8] & 0x80;
    if (data_type == 0x11 && n > 14) {
      state.humidify = data[4] & 0x01;
      state.target_humidity = data[13];  // 0 when unknown
    }
    state.timer = n > 27 ? (data[25] & 0x04) : false;
    state.eco = n > 27 ? (data[25] & 0x40) : false;
    if (n > 47) {
      state.fresh_air_power = data[45] & 0x01;
      state.fresh_air = data[46];
      state.fresh_air_exhaust = data[45] & 0x02;
      state.fresh_air_exhaust_speed = data[47];
    }
  } else if (data_type == 0x10) {
    // midea-lan reads the temperature as an unsigned number of hundredths, even though it tests the sign
    if (n > 8)
      state.indoor_temperature = (data[7] | (data[8] << 8)) / 100.0f;
    if (n > 30)
      state.indoor_humidity = data[30];
    if (n > 80)
      state.sn8_flag = data[80] == 0x31;
  } else if (data_type == 0x30) {
    if (n > 6)
      state.outdoor_temperature = (data[5] | (data[6] << 8)) / 100.0f;
    if (n > 11) {
      state.target_compressor_frequency = data[10];
      state.compressor_frequency = data[11];
    }
  }
}

}  // namespace esphome::mideai_protocol
