#include "files_host.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "host.h"
#include "imamura/file.h"

namespace fs = std::filesystem;

static fs::path folder;

static void Write(const fs::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    file.close();
    CHECK(file.good());
}

void MakeFiles(const char* name) {
    folder = fs::path("files_test_folders") / name; // tests run at the same time
    fs::remove_all(folder);
    fs::create_directories(folder / "scenes");
    Write(folder / "scenes" / "short.zsi", "short");
    std::string contents;
    for (int i = 0; i < kLongSize; i++) {
        contents += GetLongByte(i);
    }
    Write(folder / "long.bin", contents);
    CHECK(Imamura::MountFolder("rom", folder.string().c_str()));
}

char GetLongByte(int position) {
    return static_cast<char>(position * position >> 7);
}

void CutLongFile() {
    fs::resize_file(folder / "long.bin", 1);
}
