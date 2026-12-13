# Tests from midea-local

The files `midea_local_*.cpp` in this folder are derived from midea-local (see docs/DECISIONS.md, D-013).
midea-lan continues midea-local, so most of midea-local is in midea-lan already, and its tests are taken
from midea-lan (`midea_lan.md`). Only what midea-lan lacks is taken here.

- Project: midea-local, https://github.com/chemelli74/midea-local
- Taken from: `tests/devices/ac/message_ac_test.py` at commit `1a3b82b426b8c8e133782823abba248ed294ab4b`
- License: MIT. The copyright notice is in `THIRD_PARTY_NOTICES.md` at the root of this repository.

What was taken: the filter reset bits of set state (`reset_filter` in `test_general_set_body`, added in
midea-local's commit `b8fc9b1`). The test code is written fresh in C++.

## Compared with midea-lan

At the commits above, midea-local has nothing else midea-lan lacks that `mideai` needs. Every short-frame
test of midea-local is in midea-lan, some under another name, and is ported from there.

Not taken:

- The reset through set properties (`test_reset_filter`: properties 0x00B8, 0x003D, 0x0085 and 0x00CC) and
  through the sub-protocol (`AB`, `C0 01`). No other source, and not Midea's Lua, has them, and the tests
  are synthetic.
- Property 0x003D read as the filter full flag in the properties response (`test_message_b1_filter_status`):
  no other source has it, and Midea's Lua reads the filter from property 0x0409 (level and value).
  `filter_alert` comes from the state.
- A truncated group 3 answer read as fan speed 0 (`test_message_query_c1_0x03_short_body`): midea-lan leaves
  the field as it was, and `mideai` does the same.
- An unknown sub-protocol data type (`test_message_query_bb_unknown_subprotocol`): the same behaviour as
  midea-lan's `test_message_query_bb_unimplemented`, which is ported.

## Conflicts

Where midea-local disagrees with another source, the test says so in a comment starting with `CONFLICT:`.
midea-local is part of C-28.
