#include <string>

#include "assets/archive.h"
#include "assets/compression.h"
#include "assets/vertex_colors.h"
#include "test.h"

using namespace std::string_literals;
using Assets::Archive;

static std::string Word(std::size_t value) {
    std::string word;
    for (int i = 0; i < 4; i++) {
        word += static_cast<char>(value >> (8 * i));
    }
    return word;
}

static std::string Packed(const std::string& stream, std::size_t size) {
    return "LzS\1"s + Word(0) + Word(size) + Word(stream.size()) + stream;
}

// Packs text the simple way: the longest copy of what the window holds, if any is worth it.
static std::string Pack(const std::string& text) {
    std::string window(0x1000, '\0');
    std::size_t next = 0xFEE;
    std::string stream, group;
    int flags = 0, count = 0;
    const auto put = [&](char value) {
        window[next] = value;
        next = (next + 1) % window.size();
    };
    for (std::size_t at = 0; at < text.size();) {
        std::size_t best = 0, from = 0;
        for (std::size_t start = 0; start < window.size(); start++) {
            // Stops ahead of what this copy itself writes.
            std::size_t length = 0;
            while (length < 18 && at + length < text.size() && (start + length) % window.size() != next &&
                   window[(start + length) % window.size()] == text[at + length]) {
                length++;
            }
            if (length > best) {
                best = length, from = start;
            }
        }
        if (best >= 3) {
            group += static_cast<char>(from & 0xFF);
            group += static_cast<char>((from >> 4 & 0xF0) | (best - 3));
        } else {
            best = 1;
            flags |= 1 << count;
            group += text[at];
        }
        for (std::size_t i = 0; i < best; i++) {
            put(text[at++]);
        }
        if (++count == 8 || at == text.size()) {
            stream += static_cast<char>(flags) + group;
            group.clear();
            flags = count = 0;
        }
    }
    return Packed(stream, text.size());
}

static void Unpack() {
    std::string result;
    // Three bytes as they are, then nine from where the first of them went, which runs into the bytes it writes
    CHECK(Assets::Unpack(Packed("\x07" "abc" "\xEE\xF6"s, 12), result) == "" && result == "abcabcabcabc");
    // What the window holds before anything is unpacked
    CHECK(Assets::Unpack(Packed("\0\x00\x00"s, 3), result) == "" && result == "\0\0\0"s);
    CHECK(Assets::Unpack(Packed("", 0), result) == "" && result == "");

    std::string text;
    for (int i = 0; i < 3000; i++) {
        text += "line " + std::to_string(i * i % 977) + "\n";
    }
    const std::string packed = Pack(text);
    CHECK(packed.size() < text.size());
    CHECK(Assets::IsPacked(packed) && !Assets::IsPacked(text));
    CHECK(Assets::Unpack(packed, result) == "" && result == text);
}

static void UnpackDamaged() {
    std::string text;
    for (int i = 0; i < 60; i++) {
        text += std::to_string(i * i % 31) + " ";
    }
    const std::string packed = Pack(text);
    std::string result;
    for (std::size_t size = 0; size < packed.size(); size++) {
        CHECK(Assets::Unpack(packed.substr(0, size), result) != "");
    }
    CHECK(Assets::Unpack(Packed("\0\x00\x0F"s, 4), result) == "it unpacks to more than its size");
    CHECK(Assets::Unpack(Packed("\0\x00\x0F"s, 0xFFFFFFFF), result) == "its size is damaged");
    for (std::size_t i = 0; i < packed.size(); i++) {
        for (int bit = 0; bit < 8; bit++) {
            std::string changed = packed;
            changed[i] = static_cast<char>(changed[i] ^ 1 << bit);
            Assets::Unpack(changed, result);
            CHECK(result.size() <= packed.size() * 9);
        }
    }
}

static Archive Example() {
    Archive archive;
    archive.types = {{"unknown", {}}, {"txt", {2, 0}}, {"dat", {1}}};
    archive.files = {{"first", "first.txt", "11111"}, {"second", "second.dat", ""}, {"third", "third.txt", "3333"}};
    return archive;
}

static bool IsSame(const Archive& a, const Archive& b) {
    bool isSame = a.types.size() == b.types.size() && a.files.size() == b.files.size();
    for (std::size_t i = 0; isSame && i < a.types.size(); i++) {
        isSame = a.types[i].name == b.types[i].name && a.types[i].files == b.types[i].files;
    }
    for (std::size_t i = 0; isSame && i < a.files.size(); i++) {
        isSame = a.files[i].name == b.files[i].name && a.files[i].path == b.files[i].path &&
                 a.files[i].data == b.files[i].data;
    }
    return isSame;
}

static void ArchiveLayout() {
    Archive archive;
    archive.types = {{"none", {}}, {"t", {0}}};
    archive.files = {{"f", "f.t", "abcde"}};
    const std::string expected = "GAR\2"s + Word(0x70) + "\x02\0\x01\0"s + Word(0x20) + Word(0x50) + Word(0x64) +
                                 "jenkins\0"s +
                                 Word(0) + Word(0xFFFFFFFF) + Word(0x40) + Word(0xFFFFFFFF) + // none
                                 Word(1) + Word(0x48) + Word(0x4C) + Word(0xFFFFFFFF) +       // t
                                 "none\0\0\0\0"s + Word(0) + "t\0\0\0"s +
                                 Word(5) + Word(0x60) + Word(0x5C) + // f
                                 "f.t\0f\0\0\0"s + Word(0x68) + "abcde\0\0\0"s;
    CHECK(Assets::WriteArchive(archive) == expected);
}

static void ArchiveFiles() {
    const Archive archive = Example();
    const std::string data = Assets::WriteArchive(archive);
    Archive read;
    CHECK(Assets::IsArchive(data) && Assets::ReadArchive(data, read) == "" && IsSame(archive, read));

    CHECK(Assets::FindFile(read, "txt", 0)->data == "3333" && Assets::FindFile(read, "txt", 1)->data == "11111");
    CHECK(Assets::FindFile(read, "dat", 0) == &read.files[1] && !Assets::FindFile(read, "txt", 2));
    CHECK(!Assets::FindFile(read, "unknown", 0) && !Assets::FindFile(read, "cmb", 0));

    // A larger file in place of another
    read.files[0].data = std::string(1001, 'x');
    Archive again;
    CHECK(Assets::ReadArchive(Assets::WriteArchive(read), again) == "" && IsSame(read, again));
    CHECK(again.files[2].data == "3333" && again.files[1].data == "");

    CHECK(Assets::ReadArchive(Assets::WriteArchive({}), read) == "" && read.types.empty() && read.files.empty());
}

static void ArchiveDamaged() {
    const std::string data = Assets::WriteArchive(Example());
    Archive read;
    for (std::size_t size = 0; size < data.size(); size++) {
        CHECK(Assets::ReadArchive(data.substr(0, size), read) != "");
    }
    for (std::size_t i = 0; i < data.size(); i++) {
        for (int value = 0; value < 256; value++) {
            std::string changed = data;
            changed[i] = static_cast<char>(value);
            if (Assets::ReadArchive(changed, read) == "") {
                Assets::WriteArchive(read);
            }
        }
    }
}

static void VertexColors() {
    const auto make = [](std::size_t size, std::size_t count, const std::string& colors) {
        return "colb" + Word(size) + Word(count) + Word(0) + colors;
    };
    const auto fails = [](const std::string& data) {
        std::string_view colors = "as before";
        const std::string error = Assets::ReadVertexColors(data, colors);
        CHECK(!error.empty() && colors == "as before");
        return error;
    };
    std::string_view colors;
    const std::string two = make(24, 2, "\1\2\3\4\5\6\7\0"s);
    CHECK(Assets::ReadVertexColors(two, colors) == "" && colors == "\1\2\3\4\5\6\7\0"s);
    CHECK(colors.data() == two.data() + 16);
    const std::string none = make(16, 0, "");
    CHECK(Assets::ReadVertexColors(none, colors) == "" && colors.empty());

    CHECK(fails("") == "it has no colours" && fails(two.substr(0, 15)) == "it has no colours");
    CHECK(fails("cola" + two.substr(4)) == "it has no colours");
    constexpr const char* kWrong = "its size is not the one it gives";
    CHECK(fails(two.substr(0, 23)) == kWrong && fails(two + "\0"s) == kWrong);
    CHECK(fails(make(20, 2, "12345678")) == kWrong && fails(make(28, 2, "12345678")) == kWrong);
    CHECK(fails(make(24, 1, "12345678")) == kWrong && fails(make(24, 3, "12345678")) == kWrong);
    CHECK(fails(make(24, 0x40000002, "12345678")) == kWrong);
    CHECK(fails(make(26, 2, "1234567890")) == kWrong);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"unpack", Unpack},
        {"unpack_damaged", UnpackDamaged},
        {"archive_layout", ArchiveLayout},
        {"archive_files", ArchiveFiles},
        {"archive_damaged", ArchiveDamaged},
        {"vertex_colors", VertexColors},
    };
    return RunCase(cases, argc, argv);
}
