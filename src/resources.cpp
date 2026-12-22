#include <glyphfall/core.hpp>
#include <cstdlib>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif

namespace gf {
Path resourceRoot() {
#ifdef _WIN32
    if (auto overridePath = _wgetenv(L"GLYPHFALL_ROOT"))
        return overridePath;
    std::wstring file(32768, 0);
    auto count = GetModuleFileNameW(nullptr, file.data(), DWORD(file.size()));
    if (!count || count >= file.size())
        throw std::runtime_error("Cannot locate executable");
    file.resize(count);
    return Path(file).parent_path();
#else
    if (auto custom = std::getenv("GLYPHFALL_ROOT"))
        return custom;
    std::error_code ec;
    auto dir = std::filesystem::read_symlink("/proc/self/exe", ec).parent_path();
    if (!ec && dir.filename() == "bin" &&
        std::filesystem::exists(dir.parent_path() / "shaders/ascii/analyze.comp"))
        return dir.parent_path();
    return GF_ROOT;
#endif
}
} // namespace gf
