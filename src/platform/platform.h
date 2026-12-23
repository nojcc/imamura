// What each platform provides. src/platform/<name> implements it; nothing outside src/platform includes a system
// header or tests for a platform.
#pragma once

namespace Platform {

// The platform's name, for display.
const char* GetName();

} // namespace Platform
