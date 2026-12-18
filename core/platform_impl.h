// Internal: what the device and simulator backends share.
#pragma once
#include <vector>

#include "platform.h"

namespace zc::impl {
void rememberFrame(const uint16_t* px);  // for saveShot()
void loadScript();                        // parse ZC_SCRIPT (call from open())
double nextScriptTime();                  // when the next script step is due
bool runScript(std::vector<KeyEvent>& out);  // run due steps; false on `quit`
}  // namespace zc::impl
