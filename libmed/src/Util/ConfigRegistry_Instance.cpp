// ConfigRegistry::instance (0x4B6EA0, classified util; the class is
// io.config's, med/ConfigSetting.h).
#include "med/ConfigSetting.h"
#include "med/MEDRegistryKey.h"

namespace med {

// 0x4B6EA0: a function-local static (guard DC9D7C, object DC9D60, atexit
// 0xB564C0 runs ~ConfigRegistry).
ConfigRegistry& ConfigRegistry::instance()
{
    static ConfigRegistry registry;
    return registry;
}

} // namespace med
