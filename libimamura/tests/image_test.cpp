#include "image/image.h"

#include <algorithm>
#include <string>

#include "image_builder.h"
#include "test.h"

using namespace Imamura;

// Opens an image in memory. It has to outlive the result.
static Image* Open(const std::string& data, std::string* message = nullptr) {
    const char* error = nullptr;
    Image* image = OpenImage(SDL_IOFromConstMem(data.data(), data.size()), &error);
    CHECK((image == nullptr) == (error != nullptr));
    if (message) {
        *message = error ? error : "";
    }
    return image;
}

static bool FailsWith(const std::string& data, const char* expected) {
    std::string message;
    Image* image = Open(data, &message);
    CHECK(!image);
    return message.find(expected) != std::string::npos;
}

static ImageBuilder Example() {
    ImageBuilder builder;
    builder.files = {{"/top.txt", "at the top"}, {"/b/two.bin", std::string(5000, 'x') + "end"}, {"/b/one.bin", ""},
                     {"/a/deep/er/three", "3"}, {"/a/four", "44"}};
    return builder;
}

static void Hash() {
    const auto hash = [](const std::string& text, std::size_t part) {
        Sha256 sha;
        for (std::size_t i = 0; i < text.size(); i += part) {
            sha.Add(text.data() + i, std::min(part, text.size() - i));
        }
        unsigned char result[kSha256Size];
        sha.Finish(result);
        std::string digits;
        for (const unsigned char byte : result) {
            char pair[3];
            std::snprintf(pair, sizeof(pair), "%02x", byte);
            digits += pair;
        }
        return digits;
    };
    // The examples published with the standard
    CHECK(hash("", 1) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hash("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(hash(std::string(1000000, 'a'), 977) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    for (int length = 50; length < 130; length++) {
        CHECK(hash(std::string(length, 'q'), 1) == hash(std::string(length, 'q'), 64));
    }
}

static void Files() {
    for (const bool isCartridge : {true, false}) {
        ImageBuilder builder = Example();
        builder.isCartridge = isCartridge;
        const std::string data = builder.Build();
        Image* image = Open(data);
        CHECK(image);
        ImageInfo info;
        GetImageInfo(image, &info);
        CHECK(info.titleId == builder.titleId && builder.productCode == info.productCode);
        const char* paths[] = {"/a/deep/er/three", "/a/four", "/b/one.bin", "/b/two.bin", "/top.txt"};
        CHECK(GetImageFileCount(image) == 5);
        for (int i = 0; i < 5; i++) {
            CHECK(std::string(GetImageFilePath(image, i)) == paths[i]);
        }
        CHECK(GetImageFileSize(image, 2) == 0 && GetImageFileSize(image, 3) == 5003);
        char text[8] = {};
        CHECK(ReadImageFile(image, 3, 4999, text, 4) && std::string(text) == "xend");
        CHECK(!ReadImageFile(image, 3, 5000, text, 4) && !ReadImageFile(image, 3, ~0ull, text, 2));
        CHECK(ReadImageFile(image, 2, 0, text, 0) && !ReadImageFile(image, 2, 0, text, 1));
        CloseImage(image);
    }
    ImageBuilder empty;
    const std::string data = empty.Build();
    Image* image = Open(data);
    CHECK(image && GetImageFileCount(image) == 0);
    CloseImage(image);
}

static void Refused() {
    ImageBuilder builder = Example();
    const std::string data = builder.Build();
    CHECK(FailsWith("", "too short"));
    CHECK(FailsWith(std::string(0x1000, 'z'), "not a .3ds"));
    CHECK(FailsWith(data.substr(0, data.size() - 0x200), "cut short"));
    builder.isEncrypted = true;
    CHECK(FailsWith(builder.Build(), "encrypted"));
    std::string changed = data;
    changed[changed.find(builder.code)] ^= 1;
    CHECK(FailsWith(changed, "executable is damaged"));
    changed = data;
    changed[changed.find("IVFC")] ^= 1;
    CHECK(FailsWith(changed, "no files"));
    const char* error = nullptr;
    CHECK(!OpenImage("no/such/file.3ds", &error) && error);
}

static void UnsafeNames() {
    for (const char* path : {"/..", "/../up", "/a/./b", "/a\\b", "/c:", "/a/new\nline", "/what?"}) {
        ImageBuilder builder;
        builder.files = {{path, "data"}};
        CHECK(FailsWith(builder.Build(), "damaged"));
    }
    ImageBuilder builder;
    builder.files = {{"/a/Name", "1"}, {"/A/nAME", "2"}};
    CHECK(FailsWith(builder.Build(), "damaged"));
}

// Whatever is wrong with an image, opening it and reading what it lists gives an error or some bytes, and
// nothing worse.
static void Damaged() {
    const std::string data = Example().Build();
    const auto readAll = [](const std::string& changed) {
        Image* image = Open(changed);
        if (!image) {
            return;
        }
        std::string buffer;
        for (int i = 0; i < GetImageFileCount(image); i++) {
            buffer.resize(GetImageFileSize(image, i));
            CHECK(buffer.size() <= changed.size());
            CHECK(ReadImageFile(image, i, 0, buffer.data(), buffer.size()));
        }
        CloseImage(image);
    };
    for (std::size_t size = 0; size < data.size(); size += 97) {
        readAll(data.substr(0, size));
    }
    for (std::size_t i = 0; i < data.size(); i++) {
        if (data[i] == 'x' || (i > 0x1200 && data[i] == 0 && i % 4 != 0)) {
            continue; // the contents of a file, and most of the padding
        }
        for (const int change : {0x01, 0x04, 0x80, 0xFF}) {
            std::string changed = data;
            changed[i] = static_cast<char>(changed[i] ^ change);
            readAll(changed);
        }
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"hash", Hash},       {"files", Files}, {"refused", Refused}, {"unsafe_names", UnsafeNames},
        {"damaged", Damaged},
    };
    return RunCase(cases, argc, argv);
}
