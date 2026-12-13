# Tests from midea_ac_lan

The file `midea_ac_lan_*.cpp` in this folder is derived from midea_ac_lan, the Home Assistant integration built
on midea-lan (see docs/DECISIONS.md, D-013).

- Project: midea_ac_lan, https://github.com/wuwentao/midea_ac_lan
- Taken from: `tests/ac/test_group5_diagnostics.py` at commit `958dea45be11124e87e6ceccf1a8b2aa5e8279e4`
- License: MIT, the same text as midea-lan. The copyright notice is in `THIRD_PARTY_NOTICES.md` at the root of
  this repository.

What was taken: the eight group 5 frames of two units and the values midea_ac_lan reads from them (defrost
phase, outdoor fan target speed, runtime, cumulative hours). The test code is written fresh in C++. The rest
of that file tests Home Assistant entities, which `mideai` does not have, and its short and unknown-phase
cases are covered by `midea_lan_group_data_response.cpp` already.

The frames are whole and valid (frame checksum and CRC-8), so they go through `parse_frame`.
