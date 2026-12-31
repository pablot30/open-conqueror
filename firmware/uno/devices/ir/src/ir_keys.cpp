#include "ir.h"

namespace oc {

// ===========================================================================
// OUR REMOTE'S KEY CODES. This is the one place to change them.
//
// Recorded on our robot on 2026-11-15 with the robot test ir_keys, using the
// remote that came with the kit. Another remote may send other codes: record
// it with `conq ir record` or tests/robot/ir_keys.py and paste the lines here.
//
// Format: {key, address, command, known}. The address is the first two
// bytes of the frame (first byte in the low half), as the `{K,...}` message
// reports it; the command is the third byte.
//
// Recorded for the mode keys, not used yet (address 0xFF00):
// 5: 0x18, 6: 0x5E.
// ===========================================================================
namespace {
const KeyEntry kKeyTable[] = {
    {Key::kUp, 0xFF00U, 0x46U, true},
    {Key::kDown, 0xFF00U, 0x15U, true},
    {Key::kLeft, 0xFF00U, 0x44U, true},
    {Key::kRight, 0xFF00U, 0x43U, true},
    {Key::kOk, 0xFF00U, 0x40U, true},
    {Key::kOne, 0xFF00U, 0x16U, true},
    {Key::kTwo, 0xFF00U, 0x19U, true},
    {Key::kThree, 0xFF00U, 0x0DU, true},
    {Key::kFour, 0xFF00U, 0x0CU, true},
};
}  // namespace
// ===========================================================================

Key keyFor(const IrCode& code) {
  return lookupKey(kKeyTable, static_cast<uint8_t>(sizeof(kKeyTable) / sizeof(kKeyTable[0])), code);
}

}  // namespace oc
