#pragma once
#include "CTRPluginFramework/System/Mutex.hpp"
namespace CTRPluginFramework { using Lock = std::lock_guard<Mutex>; }
