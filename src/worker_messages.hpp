// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

namespace worker {

// A plugin can continuously invalidate or post messages. Return to the
// handle wait regularly, including when messages were already peeked.
inline DWORD waitForEvents(DWORD count, const HANDLE* events, DWORD timeout) {
	// A nonempty queue can satisfy MWMO_INPUTAVAILABLE immediately.
	// Give IPC handles priority even under continuous repaint.
	const DWORD signaled = WaitForMultipleObjects(count, events, FALSE, 0);
	if (signaled != WAIT_TIMEOUT)
		return signaled;
	return MsgWaitForMultipleObjectsEx(count, events, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

inline bool pumpMessages() {
	MSG message;
	for (unsigned i = 0; i < 32 && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE); ++i) {
		if (message.message == WM_QUIT)
			return false;
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	return true;
}

} // namespace worker
