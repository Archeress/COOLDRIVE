#include "MemoryEngine.hpp"
#include <iostream>

namespace aio {

    std::optional<Address> MemoryEngine::FindSignature(const std::string& signature, const std::string& moduleName) {
        if (!m_process) return std::nullopt;

        std::optional<libmem::Module> targetModule;
        if (moduleName.empty()) {
            auto modules = libmem::EnumModules(&*m_process);
            if (modules && !modules->empty()) {
                targetModule = (*modules)[0];
            }
        } else {
            targetModule = libmem::FindModule(&*m_process, moduleName.c_str());
        }

        if (targetModule) {
            return libmem::SigScan(&*m_process, signature.c_str(), targetModule->base, targetModule->size);
        }

        return std::nullopt;
    }

    std::pair<std::string, Address> MemoryEngine::GetModuleRelativeOffset(Address absoluteAddr) {
        if (!m_process) return { "", 0 };
        
        auto modules = libmem::EnumModules(&*m_process);
        if (!modules) return { "UNKNOWN", absoluteAddr };

        for (const auto& mod : *modules) {
            if (absoluteAddr >= mod.base && absoluteAddr < mod.base + mod.size) {
                return { mod.name, absoluteAddr - mod.base };
            }
        }
        return { "UNKNOWN", absoluteAddr };
    }

}
