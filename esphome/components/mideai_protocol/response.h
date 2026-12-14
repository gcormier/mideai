#pragma once

#include <cstddef>
#include <cstdint>

#include "capabilities.h"
#include "frame.h"
#include "state.h"

namespace esphome::mideai_protocol {

enum class ResponseType : uint8_t {
  RESPONSE_TYPE_NONE = 0,  // the frame was rejected
  RESPONSE_TYPE_OTHER,     // a valid frame that is not decoded
  RESPONSE_TYPE_STATE,
  RESPONSE_TYPE_CAPABILITIES,
  RESPONSE_TYPE_PROPERTIES,
  RESPONSE_TYPE_SENSOR_REPORT,        // 0xA1
  RESPONSE_TYPE_OUTDOOR_UNIT_REPORT,  // 0xA5
  RESPONSE_TYPE_SUB_PROTOCOL,         // 0xBB
  RESPONSE_TYPE_GROUP_1,
  RESPONSE_TYPE_GROUP_2,
  RESPONSE_TYPE_GROUP_3,
  RESPONSE_TYPE_GROUP_4,
  RESPONSE_TYPE_GROUP_5,
  RESPONSE_TYPE_GROUP_7,
  RESPONSE_TYPE_GROUP_11,
};

// How a unit encodes group 4 energy. Which one a unit uses is not in the frame (midea-lan keeps it per
// model). Unless stated, energy is in 0.01 kWh and power in 0.1 W.
enum class PowerFormat : uint8_t {
  // Not known: decode both BCD and binary, into the plain and the _binary fields (msmart-ng).
  POWER_FORMAT_UNKNOWN = 0,
  POWER_FORMAT_BCD = 1,
  POWER_FORMAT_BINARY = 2,  // energy in 0.1 kWh
  POWER_FORMAT_MIXED = 3,   // each byte is a number 0 to 99; midea-lan's default
  POWER_FORMAT_BINARY_CENTI = 12,
  POWER_FORMAT_BCD_ENERGY_BINARY_POWER = 101,
};

struct ParseOptions {
  // With a known format, group 4 writes total_energy, current_energy and real_time_power only.
  PowerFormat power_format{PowerFormat::POWER_FORMAT_UNKNOWN};
  // midea-lan: some models report their temperatures in the status payload (0x7E) in another layout.
  bool new_protocol_temperature{false};
};

// midea-lan: the answer to GetApplianceInfoCommand.
struct ApplianceInfo {
  uint8_t device_type{0};
  uint16_t subtype{0};
};

struct ParseResult {
  FrameError error{FrameError::FRAME_ERROR_NONE};
  ResponseType type{ResponseType::RESPONSE_TYPE_NONE};
};

// Validates a whole air conditioner frame and decodes it into state or capabilities. The payload
// CRC is not checked for properties responses, because some units send a wrong one, and a CRC-8 of 00 after
// a message id of 00 is accepted, as some units send that now and then (C-32). Capabilities
// are only decoded from query frames; some units send unrequested ones with another frame type.
ParseResult parse_frame(const uint8_t *frame, size_t length, State &state, Capabilities &capabilities,
                        const ParseOptions &options = {});

// Decodes a payload by its frame type and response id, without checking it. parse_frame calls it once
// the frame is valid.
ResponseType parse_payload(FrameType frame_type, const uint8_t *payload, size_t length, State &state,
                           Capabilities &capabilities, const ParseOptions &options = {});

// Reads an appliance info frame (frame type 0xA0). False if it is not one.
bool parse_appliance_info(const uint8_t *frame, size_t length, ApplianceInfo &info);

// The functions below take a payload: the frame without header, CRC and checksum. Its first byte is
// the response id.
void parse_state(const uint8_t *payload, size_t length, State &state);
void parse_capabilities(const uint8_t *payload, size_t length, Capabilities &capabilities);
void parse_properties(const uint8_t *payload, size_t length, State &state, const ParseOptions &options = {});
// Returns the group that was decoded, or RESPONSE_TYPE_OTHER for a group that is not decoded.
ResponseType parse_group_data(const uint8_t *payload, size_t length, State &state, const ParseOptions &options = {});
// midea-lan: unrequested reports and the sub-protocol.
void parse_state_report(const uint8_t *payload, size_t length, State &state);
void parse_sensor_report(const uint8_t *payload, size_t length, State &state);
// False when the payload is rejected (too short, or its frequency echo does not match).
bool parse_outdoor_unit_report(const uint8_t *payload, size_t length, State &state);
void parse_sub_protocol(const uint8_t *payload, size_t length, State &state);
// midea-lan: the value of a PROPERTY_ID_STATUS_PAYLOAD entry.
void parse_status_payload(const uint8_t *data, size_t length, State &state, const ParseOptions &options = {});

}  // namespace esphome::mideai_protocol
