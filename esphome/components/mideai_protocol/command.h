#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "frame.h"
#include "state.h"

// Air conditioner commands and the ids they use. The catalogue follows msmart-ng
// (https://github.com/mill1000/midea-msmart, MIT), see THIRD_PARTY_NOTICES.md.
//
// A command payload is: body, message id, CRC-8 of body and message id. The frame checksum follows.

namespace esphome::mideai_protocol {

// First payload byte of a response.
enum class ResponseId : uint8_t {
  RESPONSE_ID_STATE_REPORT = 0xA0,         // unrequested state, a shorter form of RESPONSE_ID_STATE
  RESPONSE_ID_SENSOR_REPORT = 0xA1,        // unrequested temperatures and humidity
  RESPONSE_ID_OUTDOOR_UNIT_REPORT = 0xA5,  // unrequested outdoor unit power and temperatures
  RESPONSE_ID_PROPERTIES_ACK = 0xB0,       // answer to SetPropertiesCommand
  RESPONSE_ID_PROPERTIES = 0xB1,
  RESPONSE_ID_CAPABILITIES = 0xB5,
  RESPONSE_ID_SUB_PROTOCOL = 0xBB,  // answer to SubProtocolQueryCommand
  RESPONSE_ID_STATE = 0xC0,
  RESPONSE_ID_GROUP_DATA = 0xC1,
};

// Ids in a capabilities response. Names in comments are other names used for the same id.
enum class CapabilityId : uint16_t {
  CAPABILITY_ID_SWING_UD_ANGLE = 0x0009,
  CAPABILITY_ID_SWING_LR_ANGLE = 0x000A,
  CAPABILITY_ID_SLEEP_CURVE_3D = 0x0011,  // 3D power saving
  CAPABILITY_ID_BREEZELESS = 0x0018,      // no wind sense
  CAPABILITY_ID_SMART_EYE = 0x0030,
  CAPABILITY_ID_WIND_ON_ME = 0x0032,      // wind straight
  CAPABILITY_ID_WIND_OFF_ME = 0x0033,     // wind avoid
  CAPABILITY_ID_SELF_CLEAN = 0x0039,      // active clean
  CAPABILITY_ID_UNKNOWN_0040 = 0x0040,    // seen in many logs, meaning unknown
  CAPABILITY_ID_BREEZE_AWAY = 0x0042,     // prevent straight wind
  CAPABILITY_ID_BREEZE_CONTROL = 0x0043,  // FA no wind sense
  CAPABILITY_ID_RATE_SELECT = 0x0048,
  CAPABILITY_ID_FSU_SMART_COOL = 0x0049,  // floor-standing unit, prevent super cool
  CAPABILITY_ID_FRESH_AIR = 0x004B,
  CAPABILITY_ID_PARENT_CONTROL = 0x0051,
  CAPABILITY_ID_BREEZE_AWAY_DIRECTION = 0x0058,  // prevent straight wind select
  CAPABILITY_ID_CASCADE = 0x0059,                // wind around
  CAPABILITY_ID_FSU_STERILIZE = 0x005A,          // floor-standing unit, shares its id with ambient light
  CAPABILITY_ID_FLASH = 0x0067,                  // jet cool
  CAPABILITY_ID_CONTROL_HUMIDITY = 0x007C,
  CAPABILITY_ID_GENTLE_WIND_SENSE = 0x0086,
  CAPABILITY_ID_FSU_COOL_POWER_SAVING = 0x0089,
  CAPABILITY_ID_CONTINUOUS_WIND = 0x008C,
  CAPABILITY_ID_ICHECK = 0x0091,
  CAPABILITY_ID_AUX_FAN_SPEED_CONTROL = 0x0093,       // emergent heat wind
  CAPABILITY_ID_AUX_HEAT_FAN_SPEED_CONTROL = 0x0094,  // heat PTC wind
  CAPABILITY_ID_CVP = 0x0098,
  CAPABILITY_ID_NEW_WIND_SENSE = 0x00AA,
  CAPABILITY_ID_PWHP_COMFORT = 0x00AD,
  CAPABILITY_ID_TURBO_PLUS = 0x00B3,  // quick cool heat
  CAPABILITY_ID_SLEEP_CURVE_3D_OSD = 0x00C0,
  CAPABILITY_ID_MEETING_MODE = 0x00C1,
  CAPABILITY_ID_BREEZE_AWAY_SPEED = 0x00CB,
  CAPABILITY_ID_OUT_SILENT = 0x00CD,  // PortaSplit outdoor silent mode
  CAPABILITY_ID_FAN_MODE_SPEED_CONTROL = 0x00CE,
  CAPABILITY_ID_SMART_COOL_2 = 0x00D2,
  CAPABILITY_ID_IMAX_WIND = 0x00D3,
  CAPABILITY_ID_PRESET_IECO = 0x00E3,
  CAPABILITY_ID_EZ_INSTA_COOL = 0x00F6,
  CAPABILITY_ID_EZ_REAL_TIME_POWER_DISPLAY = 0x00F7,
  CAPABILITY_ID_FAN_SPEED_CONTROL = 0x0210,
  CAPABILITY_ID_PRESET_ECO = 0x0212,
  CAPABILITY_ID_PRESET_FREEZE_PROTECTION = 0x0213,
  CAPABILITY_ID_MODES = 0x0214,
  CAPABILITY_ID_SWING_MODES = 0x0215,
  CAPABILITY_ID_ENERGY = 0x0216,
  CAPABILITY_ID_FILTER_REMIND = 0x0217,
  CAPABILITY_ID_AUX_ELECTRIC_HEAT = 0x0219,  // PTC
  CAPABILITY_ID_PRESET_TURBO = 0x021A,
  CAPABILITY_ID_ANION = 0x021E,
  CAPABILITY_ID_HUMIDITY = 0x021F,
  CAPABILITY_ID_FILTER_CHECK = 0x0221,
  CAPABILITY_ID_FAHRENHEIT = 0x0222,
  CAPABILITY_ID_DISPLAY_CONTROL = 0x0224,
  CAPABILITY_ID_TEMPERATURES = 0x0225,
  CAPABILITY_ID_SOUND = 0x022C,
  CAPABILITY_ID_MAIN_HORIZONTAL_GUIDE_STRIP = 0x0230,
  CAPABILITY_ID_SUP_HORIZONTAL_GUIDE_STRIP = 0x0231,
  CAPABILITY_ID_TWINS_MACHINE = 0x0232,
  CAPABILITY_ID_GUIDE_STRIP_TYPE = 0x0233,
  CAPABILITY_ID_BODY_CHECK = 0x0234,
};

// Ids read with GetPropertiesCommand and written with SetPropertiesCommand.
enum class PropertyId : uint16_t {
  PROPERTY_ID_SWING_UD_ANGLE = 0x0009,
  PROPERTY_ID_SWING_LR_ANGLE = 0x000A,
  PROPERTY_ID_POWER_ON_TIMER = 0x000B,   // midea-lan
  PROPERTY_ID_POWER_OFF_TIMER = 0x000C,  // midea-lan
  PROPERTY_ID_INDOOR_HUMIDITY = 0x0015,
  PROPERTY_ID_SCREEN_DISPLAY = 0x0017,  // midea-lan
  PROPERTY_ID_BREEZELESS = 0x0018,
  PROPERTY_ID_BUZZER = 0x001A,  // midea-lan calls it prompt tone
  // Wind on me and wind off me: the airflow follows or avoids the person the unit sees (Midea's Lua: wind straight and
  // wind avoid; midea-lan). One byte each, 1 on and 0 off. Some units (Midea's Lua names their SN8, the YB series) have
  // no 0x0033 and report and take wind off me as 2 in 0x0032 (C-29).
  PROPERTY_ID_WIND_ON_ME = 0x0032,
  PROPERTY_ID_WIND_OFF_ME = 0x0033,
  PROPERTY_ID_SELF_CLEAN = 0x0039,
  PROPERTY_ID_ERROR_CODE = 0x003F,  // midea-lan
  PROPERTY_ID_BREEZE_AWAY = 0x0042,
  PROPERTY_ID_BREEZE_CONTROL = 0x0043,
  PROPERTY_ID_RATE_SELECT = 0x0048,
  PROPERTY_ID_FRESH_AIR = 0x004B,
  PROPERTY_ID_BREEZE_AWAY_DIRECTION = 0x0058,
  PROPERTY_ID_CASCADE = 0x0059,
  PROPERTY_ID_DEGERMING = 0x005A,  // midea-lan; msmart-ng names the capability with this id FSU_STERILIZE
  PROPERTY_ID_FLASH = 0x0067,
  // midea-lan: a block of live state, in B1 responses and in B5 notifications. See parse_status_payload.
  PROPERTY_ID_STATUS_PAYLOAD = 0x007E,
  PROPERTY_ID_OUT_SILENT = 0x00CD,
  PROPERTY_ID_IECO = 0x00E3,
  PROPERTY_ID_LIGHT_SENSITIVE = 0x0208,  // midea-lan
  PROPERTY_ID_ANION = 0x021E,
  PROPERTY_ID_SOUND = 0x022C,
  // Guide strips: the separately driven louvres of four-way cassette units, four on the main unit (0x0230)
  // and four on a twin's second unit (0x0231), one byte each, as Midea's Lua and app read them. 0x0233 is one
  // byte, the guide strip type. Not supported; a unit that reports them sets State::guide_strips (C-08).
  PROPERTY_ID_MAIN_HORIZONTAL_GUIDE_STRIP = 0x0230,
  PROPERTY_ID_SUP_HORIZONTAL_GUIDE_STRIP = 0x0231,
  // midea-lan reads this id as fresh air (fresh_air_1); Midea's Lua and app as the guide strip type (C-08)
  PROPERTY_ID_GUIDE_STRIP_TYPE = 0x0233,
};

// One property value to write. ieco_number is only used by PROPERTY_ID_IECO: the unit's iECO variant,
// sent back as the unit reports it, since the write replaces the whole 13-byte value; 0 means not given
// and sends 1 (C-14). The caller fills it from the unit's report or Capabilities::ieco_number(). on_value is the byte
// PROPERTY_ID_OUT_SILENT sends for on, as the unit reports it in its capabilities (midea-lan); 0 sends
// 0x03.
struct PropertySetting {
  PropertyId id;
  uint8_t value{0};
  uint8_t ieco_number{0};
  uint8_t on_value{0};
};

static constexpr size_t MAX_PROPERTY_LENGTH = 13;

// Writes the raw form of a property value. Returns the number of bytes written, or 0 if the
// property cannot be encoded.
size_t encode_property(const PropertySetting &setting, uint8_t *out, size_t capacity);

// Reads a raw property value. Flags decode to 0 or 1. Empty for properties that are not decoded.
std::optional<uint8_t> decode_property(PropertyId id, const uint8_t *data, size_t length);

// One entry of a properties or capabilities payload. Capabilities entries (0xB5) have no result byte.
struct PropertyEntry {
  uint16_t id{0};
  uint8_t result{0};  // non-zero when the unit could not read or write the property
  const uint8_t *data{nullptr};
  uint8_t length{0};
};

// Walks the entries of a 0xB0, 0xB1 or 0xB5 payload, whose first byte is the response id and second
// the entry count. Stops at the count or at the first entry that does not fit. Skips empty entries.
class PropertyReader {
 public:
  PropertyReader(const uint8_t *payload, size_t length);
  // False when there are no more entries.
  bool next(PropertyEntry &entry);

 protected:
  const uint8_t *payload_;
  size_t length_;
  size_t offset_{2};
  uint8_t remaining_{0};
};

// Writes one entry: id (little endian), a zero result byte if with_result, the length, the value.
// Returns the bytes written, or 0 if it does not fit.
size_t write_property_entry(uint16_t id, const uint8_t *value, size_t length, bool with_result, uint8_t *out,
                            size_t capacity);

// Builds an air conditioner frame from a command body: appends the message id and the CRC-8.
Frame build_command_frame(FrameType frame_type, const uint8_t *body, size_t length, uint8_t message_id);

// The capabilities query (C-18): b5 01 00, or b5 01 01 01 for the second page. No message id: the CRC-8
// follows the data, as Midea's own Wi-Fi module and its 2024 plugin send it (C-15).
struct GetCapabilitiesCommand {
  // The second capabilities query, sent when the first answer says there are more.
  bool additional{false};
  // node-mideahvac: which additional page to ask for
  uint8_t page{1};

  Frame to_frame() const;
};

// The state query (C-10): 41 81 00 ff and 16 zeros, as Midea's own Wi-Fi module and its 2024 plugin send it.
// msmart-ng, MideaUART and node-mideahvac send 03 ff 00 02 and a trailing 03, from Midea's 2018 plugin; the
// units answer both the same way.
struct GetStateCommand {
  Frame to_frame(uint8_t message_id) const;
};

// Follow me temperature (C-22): the state query (GetStateCommand) with byte 4 = 1 and byte 5 = the room
// temperature, as Midea's wall controller sends it (blaueis-hvacshark). The unit answers with its state.
// The official way, as Midea's own devices do it: set state with follow_me first, then this. The unit
// shows follow me active once the temperature arrives, and drops it after about 7 minutes without one, on
// set state without follow_me, and on a mode change. 41 21 (MideaUART) and 41 23 (msmart-ng) work too.
struct SetFollowMeTemperatureCommand {
  float temperature{NAN};  // NAN or infinity sends "no temperature"

  // The byte reaches -25 to 102 C. Clamped tighter, with room to spare: the units we know clamp to -9.5 to
  // 69.5 C themselves.
  static constexpr float MIN_TEMPERATURE = -20.0f;
  static constexpr float MAX_TEMPERATURE = 99.0f;
  static constexpr uint8_t NO_TEMPERATURE = 0xFF;

  Frame to_frame(uint8_t message_id) const;

  // T * 2 + 50, clamped to MIN_TEMPERATURE to MAX_TEMPERATURE, rounded to the nearest half degree.
  // NO_TEMPERATURE for NAN and infinity.
  static uint8_t encode_temperature(float temperature);
};

// A group data query (C-11): 41 21 01, 0x40 + the group, 16 zeros, then the message id and CRC-8, as Midea's
// own Wi-Fi module and its 2024 plugin send it.
struct GetGroupDataCommand {
  uint8_t group{0};

  Frame to_frame(uint8_t message_id) const;
};

// Set state, msmart-ng's layout with midea-lan's extra fields. As Midea's own Wi-Fi module, byte 1 has the
// control source bit 0x02 (C-12) and byte 22 has no 0x80 (C-19). Timers are left alone: the timer flag (byte
// 3 bit 7) is never set, so the unit ignores bytes 4 to 6 and keeps a timer set with the remote (C-13,
// tested on authors_first_dimstal_unit). Timers are read from the state, not written.
struct SetStateCommand {
  // The target sent while the unit has reported none
  static constexpr float DEFAULT_TARGET_TEMPERATURE = 24.0f;
  // What byte 18 carries for every unit: the target minus 12, 13 to 37 C as 1 to 25. Midea's Lua reads 26 to 31
  // as 7 to 12 C, but authors_first_dimstal_unit takes them as 38 to 43 C and heats at its maximum (C-02), and
  // so does any target that wraps: 5 C would go out as 37 C. A target outside is clamped; NAN sends the default.
  static constexpr float MIN_TARGET_TEMPERATURE = 13.0f;
  static constexpr float MAX_TARGET_TEMPERATURE = 37.5f;

  float target_temperature{25.0f};
  uint8_t operational_mode{0};
  uint8_t fan_speed{0};
  uint8_t swing_mode{0};
  uint8_t target_humidity{40};  // sent in dry and smart dry mode only (C-24)
  bool beep_on{true};
  bool power_on{false};
  bool eco{true};
  bool turbo{false};
  bool fahrenheit{true};
  bool sleep{false};
  bool freeze_protection{false};
  bool follow_me{false};
  bool ioniser{false};
  bool aux_heat{false};
  bool force_aux_heat{false};
  bool independent_aux_heat{false};
  // midea-lan
  bool power_saving{false};
  bool smart_eye{false};
  bool dry{false};
  bool natural_wind{false};
  bool comfort_mode{false};
  // Byte 10 bit 7: clears the unit's filter reminder (Midea's Lua `common_filter_reset`, midea-local,
  // node-mideahvac's `cleanFanTime`). Never read back: from_state leaves it off.
  bool filter_reset{false};
  Frame to_frame(uint8_t message_id) const;

  // Everything as the unit last reported it (D-018), so a set state changes only what its sender changes.
  // No beep and no forced aux heat, which the state does not carry.
  static SetStateCommand from_state(const State &state);
};

// node-mideahvac: asks the unit for its electronic id (frame type 0x07, device type 0xFF). The unit's
// answer names its device type.
struct GetElectronicIdCommand {
  Frame to_frame() const;
};

// The RAC serial query (frame type 0x65, device type 0xFF), as the original Midea Wi-Fi module sends it at start,
// after the electronic id query (blaueis-hvacshark-traces, session 4): 20 zero bytes, no message id or CRC-8.
// blaueis-hvacshark describes it as the serial number query of multi-split units, where the 0x07 query gets no
// answer. The unit answers with frame type 0x65 and its device type.
struct GetRacSerialCommand {
  Frame to_frame() const;
};

// The dongle's network status (frame type 0x0D), sent at start, every 2 minutes and on the unit's network
// status query (0x63). The unit shows the Wi-Fi symbol while it gets one at least every 2 minutes
// (node-mideahvac's README:
// https://github.com/reneklootwijk/node-mideahvac/blob/c6c8f800bd78a19e7834b469d7d2443d5a9d4a9a/README.md#L265).
//
// The 20 data bytes, as node-mideahvac documents them
// (https://github.com/reneklootwijk/node-mideahvac/blob/c6c8f800bd78a19e7834b469d7d2443d5a9d4a9a/lib/serialbridge.js#L305-L392):
//   0     module type: 0x01 Wi-Fi module
//   1     mode: 0x01 client (0x02 configuration, 0x03 AP)
//   2     Wi-Fi signal: 0 none to 4 strong, 0xFF no Wi-Fi
//   3-6   IP address, last octet first
//   7     RF signal: 0xFF no RF
//   8     router: 0x00 connected (0x01 not connected, 0x02 connecting, 0x03 wrong password, ...)
//   9     cloud: 0x01 not connected (0x00 connected, 0x02 to 0x05 errors)
//   10    LAN: 0x01 a local client is connected
//   11    number of local TCP connections: 1
//   12-19 reserved, 0
// What we send and why (C-21):
// - The values of node-mideahvac and midea-uart: they describe a local LAN bridge truthfully (on the router, no
//   cloud, one local client). MideaUART sends 00 00 00 in bytes 9 to 11 (cloud connected, no client), and
//   both of our units show the Wi-Fi symbol with that too, so the symbol does not follow bytes 9 to 11.
// - No CRC-8 and no message id, as the original Midea Wi-Fi module sends it (blaueis-hvacshark-traces,
//   see docs/CONFLICTS.md, C-21), and node-mideahvac and midea-uart. MideaUART appends a CRC-8; units
//   take that too.
// - The original module, being on the cloud, sends cloud connected and no local client, and 01 00 09 00 03
//   in bytes 12 to 16 (meaning unknown).
struct NetworkStatusCommand {
  std::array<uint8_t, 4> ip{127, 0, 0, 1};
  uint8_t signal_strength{4};  // 0 none to 4 strong, 0xFF no Wi-Fi
  // The answer to the unit's network status query: the same data with frame type 0x63, as the original module
  // and midea-uart send it (C-16, C-17).
  bool answer{false};

  Frame to_frame() const;
};

// Asks for the appliance info (frame type 0xA0): device type and sub type. As Midea's 2024 Lua plugin
// (a0_query, a0_query_long) and its Wi-Fi module send it (C-25): no payload, or 20 zero bytes; no message
// id or CRC-8. authors_first_dimstal_unit answers only the long form.
struct GetApplianceInfoCommand {
  bool long_form{true};

  Frame to_frame() const;
};

// midea-lan: the BB sub-protocol. Its payload is 0xAA, length, 0x00, 0xFF, 0xFF, type, body, CRC-8 and
// a checksum of the payload; it has no message id.
struct SubProtocolQueryCommand {
  uint8_t query_type{0};

  Frame to_frame() const;
};

// midea-lan: sets the basic state through the BB sub-protocol (type 0x20).
struct SubProtocolSetCommand {
  float target_temperature{20.0f};
  uint8_t operational_mode{0};
  uint8_t fan_speed{102};
  bool beep_on{false};
  bool power_on{false};
  bool turbo{false};
  bool aux_heat{false};
  bool follow_me{false};
  bool dry{false};
  bool eco{false};
  bool sleep{false};
  bool sn8_flag{false};
  bool timer{false};

  Frame to_frame() const;
};

// midea-lan: switches fresh air intake or exhaust through the BB sub-protocol (type 0xC0).
struct SubProtocolFreshAirSetCommand {
  bool power_on{false};
  uint8_t speed{0};  // 1 to 100
  bool exhaust{false};

  Frame to_frame() const;
};

// Switches the display on or off, as Midea's 2024 Lua plugin, its Wi-Fi module and MideaUART send it
// (C-26): 41 61 00 ff 02 00 02, then zeros. No beep option: the unit beeps by itself when the display
// comes on, stays silent when it goes off, and mutes the set state beep while the display is off.
struct ToggleDisplayCommand {
  Frame to_frame(uint8_t message_id) const;
};

static constexpr size_t MAX_PROPERTIES = 16;

struct GetPropertiesCommand {
  std::array<PropertyId, MAX_PROPERTIES> properties{};
  uint8_t count{0};

  // False when the command is full.
  bool add(PropertyId id);
  Frame to_frame(uint8_t message_id) const;
};

struct SetPropertiesCommand {
  std::array<PropertySetting, MAX_PROPERTIES> properties{};
  uint8_t count{0};

  // False when the command is full.
  bool add(const PropertySetting &setting);
  Frame to_frame(uint8_t message_id) const;
};

}  // namespace esphome::mideai_protocol
