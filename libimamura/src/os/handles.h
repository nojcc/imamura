// The table of handles. It needs the scheduler's lock.
#pragma once

#include <memory>

#include "os/scheduler.h"

namespace Imamura::Os {

Handle AddHandle(std::shared_ptr<Object> object);

// Null when the handle names nothing. kCurrentThread is not in the table.
std::shared_ptr<Object> FindObject(Handle handle);

} // namespace Imamura::Os
