#include "imamura/storage.h"

#include <filesystem>
#include <string>

#include "test.h"

// The test's environment moves the home folder, so nothing is made in the real one.
static void Folder() {
    char folder[1024];
    CHECK(Imamura::GetDataFolder("Imamura Test", folder, sizeof(folder)));
    const std::string path = folder;
    // The system may write the same folder in another way, so this compares the folders and not their names.
    bool isInHome = false;
    for (std::filesystem::path parent = path; parent != parent.parent_path(); parent = parent.parent_path()) {
        isInHome = isInHome || std::filesystem::equivalent(parent, std::getenv("IMAMURA_TEST_HOME"));
    }
    CHECK(isInHome);
    CHECK(path.find("Imamura Test") == path.size() - 13);
    CHECK(std::filesystem::is_directory(path));
    CHECK(!Imamura::GetDataFolder("Imamura Test", folder, static_cast<int>(path.size())));
    CHECK(Imamura::GetDataFolder("Imamura Test", folder, static_cast<int>(path.size()) + 1));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"folder", Folder}};
    return RunCase(cases, argc, argv);
}
