// The 3DS system calls that compat/armcc.h gives the game's code, with the results the 3DS gives. 3dbrew's SVC page
// describes both.
#pragma once

namespace SystemCalls {

const int kSuccess = 0;
const int kTimedOut = 0x09401BFE;
// The handle does not exist, or is not of the kind the call needs.
const int kInvalidHandle = static_cast<int>(0xD8E007F7);

// A value is outside the range the call knows.
const int kInvalidEnumValue = static_cast<int>(0xD8E007ED);

} // namespace SystemCalls

extern "C" {
int Imamura_ClearEvent(unsigned int handle);  // 0x19
int Imamura_CloseHandle(unsigned int handle); // 0x23
// 0x32 sends a command to a 3DS service. There are none here, so no handle is a session with one.
int Imamura_SendSyncRequest(unsigned int session);
}
