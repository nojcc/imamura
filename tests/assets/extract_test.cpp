#include "assets/extract.h"

#include <fstream>
#include <iterator>
#include <string>

#include "image_builder.h"
#include "test.h"

namespace fs = std::filesystem;
using namespace Imamura;

static std::string HashText(const std::string& text) {
    Sha256 hash;
    hash.Add(text.data(), text.size());
    unsigned char result[kSha256Size];
    hash.Finish(result);
    return Assets::FormatHash(result);
}

static void Write(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << contents;
}

static std::string Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

// A made-up game in an image file, in a folder of its own.
struct Game {
    fs::path folder;
    std::string codeHash, filesHash;
    Assets::GameVersion version;
    Image* image = nullptr;

    explicit Game(const char* name) : folder(fs::current_path() / "made_up_games" / name) {
        fs::remove_all(folder);
        ImageBuilder builder;
        builder.files = {{"/a/deep/one", std::string(3000, '1')}, {"/a/two", ""}, {"/three", "33"},
                         {"/zipped.lzs", std::string("LzS\1\0\0\0\0\5\0\0\0\4\0\0\0\3ab\xEE\xF0", 21)}};
        std::string all;
        for (const auto& [path, data] : builder.files) {
            all += path + '\0' + data;
        }
        codeHash = HashText(builder.code);
        filesHash = HashText(all);
        version = {"Made-up Game 1.0", "test-1.0", builder.titleId, codeHash.c_str(), filesHash.c_str()};
        Write(folder / "image", builder.Build());
        const char* error = nullptr;
        image = OpenImage((folder / "image").string().c_str(), &error);
        CHECK(image);
    }
    ~Game() { CloseImage(image); }

    fs::path Output() const { return folder / "output"; }
    std::string Extract() { return Assets::Extract(image, version, Output()); }
    // Nothing but the image and, if it is there, the output.
    bool IsClean() const {
        return !fs::exists(folder / "output.partial") && !fs::exists(folder / "output.old");
    }
};

static void Copies() {
    Game game("copies");
    int calls = 0;
    // A separator at the end changes nothing.
    CHECK(Assets::Extract(game.image, game.version, game.Output() / "", [&](int done, int count) {
        CHECK(done == ++calls && count == 4);
    }) == "");
    CHECK(calls == 4 && game.IsClean());
    CHECK(Read(game.Output() / "romfs/a/deep/one") == std::string(3000, '1'));
    CHECK(Read(game.Output() / "romfs/a/two") == "" && Read(game.Output() / "romfs/three") == "33");
    CHECK(Read(game.Output() / "manifest.txt") == "imamura-game 2\ntest-1.0\n3000 /a/deep/one\n0 /a/two\n2 /three\n"
                                                 "5 /zipped.lzs\n");
    CHECK(Read(game.Output() / "romfs/zipped.lzs") == "ababa");
    CHECK(std::distance(fs::directory_iterator(game.Output()), {}) == 2);
    CHECK(Assets::CheckFolder(game.Output(), game.version) == "");
}

static void Replaces() {
    Game game("replaces");
    CHECK(game.Extract() == "");
    Write(game.Output() / "romfs/extra", "from before");
    // What a stopped run leaves
    Write(game.folder / "output.partial/unfinished", "");
    Write(game.folder / "output.partial/romfs/half", "half");
    CHECK(game.Extract() == "" && game.IsClean());
    CHECK(!fs::exists(game.Output() / "romfs/extra") && !fs::exists(game.Output() / "romfs/half"));

    fs::remove_all(game.Output());
    fs::create_directory(game.Output());
    CHECK(game.Extract() == "");
}

static void LeavesOthers() {
    for (const char* name : {"output", "output.partial", "output.old"}) {
        Game game("leaves_others");
        Write(game.folder / name / "mine.txt", "mine");
        CHECK(game.Extract().find("not made by this program") != std::string::npos);
        CHECK(Read(game.folder / name / "mine.txt") == "mine");
    }
    {
        // Something of the player's in a folder that was extracted
        Game game("leaves_others");
        CHECK(game.Extract() == "");
        Write(game.Output() / "image.3ds", "mine");
        CHECK(game.Extract().find("not made by this program") != std::string::npos);
        CHECK(Read(game.Output() / "image.3ds") == "mine");
    }
    Game game("leaves_others");
    Write(game.Output(), "a file");
    CHECK(game.Extract().find("not made by this program") != std::string::npos);
    CHECK(Read(game.Output()) == "a file");
}

static void Refuses() {
    Game game("refuses");
    CHECK(game.Extract() == "");
    const std::string manifest = Read(game.Output() / "manifest.txt");
    const Assets::GameVersion good = game.version;

    game.version.titleId++;
    CHECK(game.Extract().find("it is title 0004000000ABCDEF (CTR-P-TEST), not Made-up Game 1.0") == 0);
    game.version = good;
    game.version.codeHash = good.filesHash;
    CHECK(game.Extract().find("another version of the game") != std::string::npos);
    game.version = good;
    game.version.filesHash = good.codeHash;
    CHECK(game.Extract().find("damaged") != std::string::npos);
    // The folder from before is still there.
    CHECK(game.IsClean() && Read(game.Output() / "manifest.txt") == manifest);
    CHECK(Assets::CheckFolder(game.Output(), good) == "");
}

static void Check() {
    Game game("check");
    const auto fails = [&](const char* expected) {
        return Assets::CheckFolder(game.Output(), game.version).find(expected) != std::string::npos;
    };
    CHECK(fails("does not hold the game's files"));
    CHECK(game.Extract() == "");
    Write(game.Output() / "romfs/three", "333");
    CHECK(fails("/three is missing"));
    fs::remove(game.Output() / "romfs/three");
    CHECK(fails("/three is missing"));
    game.version.id = "test-1.1";
    CHECK(fails("does not hold Made-up Game"));
    Write(game.Output() / "manifest.txt", "imamura-game 1\ntest-1.1\n");
    CHECK(fails("another version of the program"));
}

// Tells which of the folders is used, by the one that holds what a program needs. The environment moves the usual one.
static void Finds() {
    const Assets::GameVersion version = {"Made-up Game 1.0", "test-1.0", 0, "", ""};
    const fs::path usual = Assets::GetDefaultFolder();
    const fs::path named = std::getenv("IMAMURA_GAME");
    CHECK(usual.string().find("made_up_home") != std::string::npos && !named.empty());
    fs::path found;
    const auto finds = [&](const char* given, const fs::path& expected) {
        return Assets::FindFolder(given, version, found) == "" && found == expected;
    };
    const auto fails = [&](const char* given, const std::string& expected) {
        const std::string error = Assets::FindFolder(given, version, found);
        return error.find(expected) != std::string::npos;
    };
    for (const fs::path& folder : {usual, named, fs::path("given game")}) {
        fs::remove_all(folder);
    }
    CHECK(fails("given game", "\"given game\" cannot be used: it does not hold the game's files"));
    CHECK(fails(nullptr, named.string() + "\" cannot be used"));
    Write(usual / "manifest.txt", "imamura-game 2\ntest-1.0\n");
    CHECK(finds("", usual) && fails(nullptr, "imamura_extract --output \"" + named.string() + "\" IMAGE"));
    Write(named / "manifest.txt", "imamura-game 2\ntest-1.0\n");
    CHECK(finds(nullptr, named) && fails("given game", "imamura_extract --output \"given game\" IMAGE"));
    Write("given game/manifest.txt", "imamura-game 2\ntest-1.0\n");
    CHECK(finds("given game", "given game") && finds(nullptr, named));

    // The usual folder needs no name in the command.
    Write(usual / "manifest.txt", "imamura-game 1\ntest-1.0\n");
    CHECK(fails("", "made by another version of the program.\nThis makes it from an image of Made-up Game 1.0:\n"
                    "    imamura_extract IMAGE"));
    fs::remove_all(usual);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"copies", Copies},   {"replaces", Replaces}, {"leaves_others", LeavesOthers},
        {"refuses", Refuses}, {"check", Check},       {"finds", Finds},
    };
    return RunCase(cases, argc, argv);
}
