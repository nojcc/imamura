// Checks the code against the player's own copy of the game, which IMAMURA_IMAGE names. Without it, every case is
// skipped. Prints counts only.
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string>
#include <string_view>

#include "assets/archive.h"
#include "assets/compression.h"
#include "assets/extract.h"
#include "test.h"

using namespace Imamura;

static const char* imagePath;

static Image* Open() {
    const char* error = nullptr;
    Image* image = OpenImage(imagePath, &error);
    if (!image) {
        std::fprintf(stderr, "IMAMURA_IMAGE: %s\n", error);
    }
    CHECK(image);
    CHECK(Assets::CheckVersion(image, Assets::kUsa11) == "");
    return image;
}

// Every file starts like one of the formats docs/asset_tools.md lists.
static void Formats() {
    using namespace std::string_view_literals;
    constexpr std::string_view kMagics[] = {"GAR\2"sv, "LzS\1"sv, "ZSI\t"sv, "ctxb"sv, "GMSG"sv, "GZFX"sv, "MFPJ"sv,
                                            "scd\1"sv, "JHNT"sv, "JSLD"sv, "CSAR"sv, "CSTM"sv, "DVLB"sv,
                                            "\x4C\x32\xAA\xAB"sv};
    int counts[std::size(kMagics)] = {};
    int others = 0;
    unsigned long long total = 0;
    Image* image = Open();
    const int count = GetImageFileCount(image);
    for (int i = 0; i < count; i++) {
        char start[4];
        CHECK(ReadImageFile(image, i, 0, start, 4));
        const auto found = std::ranges::find(kMagics, std::string_view(start, 4));
        if (found != std::end(kMagics)) {
            counts[found - kMagics]++;
        } else {
            const std::string_view path = GetImageFilePath(image, i);
            CHECK(path.ends_with(".raw") || path.ends_with(".ptxb"));
            others++;
        }
        total += GetImageFileSize(image, i);
    }
    CloseImage(image);
    std::printf("%d files, %llu bytes, %d without a magic\n", count, total, others);
    CHECK(count == 1851 && total == 645180086 && others == 7);
    CHECK(counts[0] == 515 && counts[1] == 400 && counts[2] == 242);
}

// Every packed file unpacks to the size it gives, and every archive is written back with the bytes it was read from, so
// nothing in it is left unexplained.
static void Archives() {
    int packed = 0, archives = 0, files = 0;
    unsigned long long total = 0;
    Image* image = Open();
    std::string data, unpacked;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        data.resize(GetImageFileSize(image, i));
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
            packed++;
            total += data.size();
            CHECK(!Assets::IsPacked(data));
        }
        if (Assets::IsArchive(data)) {
            Assets::Archive archive;
            CHECK(Assets::ReadArchive(data, archive) == "" && Assets::WriteArchive(archive) == data);
            archives++;
            files += static_cast<int>(archive.files.size());
        }
    }
    CloseImage(image);
    std::printf("%d packed files, %llu bytes unpacked; %d archives, %d files in them\n", packed, total,
                archives, files);
    CHECK(packed == 400 && total == 137121800 && archives == 623);
}

// Extracts the game, checks the folder and removes it again.
static void Extract() {
    const std::filesystem::path folder = std::filesystem::current_path() / "local_test_game";
    Image* image = Open();
    const std::string error = Assets::Extract(image, Assets::kUsa11, folder);
    std::printf("%s\n", error.empty() ? "extracted" : error.c_str());
    CHECK(error.empty() && Assets::CheckFolder(folder, Assets::kUsa11) == "");
    CloseImage(image);
    std::filesystem::remove_all(folder);
}

int main(int argc, char** argv) {
    imagePath = std::getenv("IMAMURA_IMAGE");
    if (!imagePath || !*imagePath) {
        std::printf("IMAMURA_IMAGE is not set\n");
        return 77;
    }
    const TestCase cases[] = {{"formats", Formats}, {"archives", Archives}, {"extract", Extract}};
    return RunCase(cases, argc, argv);
}
