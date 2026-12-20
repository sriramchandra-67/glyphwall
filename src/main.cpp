#include <glyphfall/app.hpp>
#include <iostream>
#include <algorithm>
using namespace gf;
int main(int argc, char** argv) {
    try {
        Args args(argv + 1, argv + argc);
        if (args.empty() || std::find(args.begin(), args.end(), "--help") != args.end()) {
            std::cout << R"(glyphfall • live ASCII backgrounds
  glyphfall daemon [--backend auto|wayland|x11] [settings]
  glyphfall set FILE [settings] [--output NAME] [--replay]
  glyphfall playlist DIRECTORY [settings] [--output NAME]
  glyphfall next|prev [settings] [--output NAME]
  glyphfall pause|resume|toggle|stop
  glyphfall status [--json]
  glyphfall capture [--from OLD] --to NEW --dir DIR [settings]
            [--size 1920x1080] [--times 0,0.55,1.45,2.8 | --seconds 3.5]
            [--old-cols N] [--old-mono] [--old-time SEC] [--bench]
Settings
  --transition fall|wipe|none   --direction left-to-right|right-to-left
  --duration-ms 2800            --start-cols 80    --cols N (8..1024)
  --fit cover|contain           --mono | --color   --spaces
  --fps 60 (1..240)             --seed 42
Use absolute or relative local paths. Quote paths containing spaces.
)";
            return 0;
        }
        if (args[0] == "--version") {
            std::cout << "glyphfall " GF_VERSION "\n";
            return 0;
        }
        Options o(args);
        Path root = GF_ROOT;
        std::error_code ec;
        auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec && exe.parent_path().filename() == "bin" &&
            std::filesystem::exists(exe.parent_path().parent_path() / "shaders/ascii/analyze.comp"))
            root = exe.parent_path().parent_path();
        if (auto custom = getenv("GLYPHFALL_ROOT"))
            root = custom;
        if (o.command == "capture")
            return capture(o, root);
        if (o.command == "daemon")
            return gf::daemon(o, root);
        return client(o);
    } catch (const std::invalid_argument& e) {
        std::cerr << "glyphfall: " << e.what() << ". See --help\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "glyphfall: " << e.what() << "\n";
        return 1;
    }
}
