#include "assets/textures.h"

#include "assets/archive.h"
#include "test.h"
#include "texture_builder.h"

using Assets::Texture;

// 8 bits a pixel, all of the same level.
static MadeTexture Plain(const std::string& name, int level, int width = 8, int height = 8) {
    return {name, 0x6757, 0x1401, width, height, 1, std::string(width * height, static_cast<char>(level))};
}

static std::vector<Texture> List(const std::string& data) {
    std::vector<Texture> textures;
    const std::string error = Assets::ListTextures(data, textures);
    if (!error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
    }
    CHECK(error.empty());
    return textures;
}

static std::string Fail(const std::string& data) {
    std::vector<Texture> textures(1);
    const std::string error = Assets::ListTextures(data, textures);
    CHECK(!error.empty() && textures.empty());
    return error;
}

// Checks the names, and that every texture has the level Plain gave it.
static void CheckPlain(const std::string& data, const std::vector<std::pair<std::string, int>>& expected) {
    const std::vector<Texture> textures = List(data);
    CHECK(textures.size() == expected.size());
    for (std::size_t i = 0; i < textures.size(); i++) {
        CHECK(textures[i].name == expected[i].first);
        const std::vector<unsigned char> pixels = Assets::DecodeLevel(data, textures[i], 0);
        CHECK(pixels.size() == static_cast<std::size_t>(textures[i].width * textures[i].height * 4));
        CHECK(pixels.front() == expected[i].second && pixels[pixels.size() - 2] == expected[i].second);
    }
}

static std::string FontSheet() {
    return MakeFont({{"", 0, 0, 16, 8, 1, std::string(64, '\x11')}, {"", 0, 0, 8, 8, 1, std::string(32, '\x22')}});
}

static void Holders() {
    CheckPlain(MakeTextureFile(Plain("one", 1)), {{"one", 1}});
    CheckPlain(MakeTextureFile(Plain("", 2)), {{"", 2}});
    CheckPlain(MakeTextureFile(Plain("sixteen letters!", 3)), {{"sixteen letters!", 3}});
    CheckPlain(MakeModel({Plain("a", 4), Plain("b", 5, 16, 8), Plain("c", 6)}), {{"a", 4}, {"b", 5}, {"c", 6}});
    CheckPlain(MakeModel({}), {});
    CheckPlain(MakeSlide(Plain("slide", 7)), {{"slide", 7}});
    CheckPlain(MakeEffects({Plain("x", 8), Plain("y", 9)}), {{"x", 8}, {"y", 9}});
    CheckPlain(MakeRoom({MakeModel({Plain("wall", 10), Plain("floor", 11)}), MakeModel({Plain("water", 12)}),
                         MakeModel({Plain("sky", 13)})}),
               {{"wall", 10}, {"floor", 11}, {"water", 12}, {"sky", 13}});
    CheckPlain(MakeRoom({}), {});

    // A room whose own header is empty, and whose list has the header with the mesh, a missing one and itself
    Bytes room{MakeRoom({MakeModel({Plain("late", 14)})})};
    const std::size_t list = room.Size();
    room.Put(0x28, 0x14, 1);
    room.data.replace(0x20, 8, room.data, 0x18, 8);
    room.Put(0x18, 0x14, 1);
    room.Put(0x10, 0x18, 1);
    room.Put(0x11, 3, 1);
    room.Put32(0x14, list - 0x10);
    room.Put32(list, 0);
    room.Put32(list + 4, 0x10);
    room.Put32(list + 8, 0x10);
    CheckPlain(room.data, {{"late", 14}});
    CheckPlain("another format", {});
    CheckPlain("", {});

    const std::string font = FontSheet();
    const std::vector<Texture> sheets = List(font);
    CHECK(sheets.size() == 2 && sheets[0].name == "sheet 0" && sheets[0].width == 16 && sheets[1].height == 8);
    CHECK(sheets[1].format == Imamura::kA4 && Assets::DecodeLevel(font, sheets[1], 0)[3] == 0x22);

    Assets::Archive archive;
    archive.types = {{"cmb", {0}}, {"ctxb", {2}}, {"gfb", {3}}, {"unknown", {1}}, {"zsi", {4}}};
    archive.files = {{"m", "m.cmb", MakeModel({Plain("skin", 20), Plain("", 21)})}, {"t", "t.txt", "text"},
                     {"i", "i.ctxb", MakeTextureFile(Plain("", 22))}, {"e", "e.gfb", MakeEffects({Plain("fx", 23)})},
                     {"c", "c.zsi", std::string("ZSI\t").append(12, 'n').append(1, '\3').append(15, '\0')}};
    CheckPlain(Assets::WriteArchive(archive), {{"m.cmb/skin", 20}, {"m.cmb", 21}, {"i.ctxb", 22}, {"e.gfb/fx", 23}});

    CHECK(Assets::CanHoldTextures("GAR\2") && Assets::CanHoldTextures("ZSI\t") && Assets::CanHoldTextures(font));
    CHECK(!Assets::CanHoldTextures("CSTM") && !Assets::CanHoldTextures("GAR") && !Assets::CanHoldTextures(""));
}

static void Formats() {
    const struct {
        unsigned format, type;
        Imamura::TextureFormat expected;
    } formats[] = {
        {0x6752, 0x1401, Imamura::kRgba8},  {0x6754, 0x1401, Imamura::kRgb8},  {0x6752, 0x8034, Imamura::kRgba5551},
        {0x6754, 0x8363, Imamura::kRgb565}, {0x6752, 0x8033, Imamura::kRgba4}, {0x6758, 0x1401, Imamura::kLa8},
        {0x6759, 0x1401, Imamura::kHilo8},  {0x6757, 0x1401, Imamura::kL8},    {0x6756, 0x1401, Imamura::kA8},
        {0x6758, 0x6760, Imamura::kLa4},    {0x6757, 0x6761, Imamura::kL4},    {0x6756, 0x6761, Imamura::kA4},
        {0x675A, 0, Imamura::kEtc1},        {0x675B, 0, Imamura::kEtc1A4},         {0x6759, 0, Imamura::kHilo8},
    };
    for (const auto& [format, type, expected] : formats) {
        const std::string pixels(Imamura::GetTextureSize(expected, 8, 16), '\0');
        const std::vector<Texture> textures = List(MakeTextureFile({"t", format, type, 8, 16, 1, pixels}));
        CHECK(textures.size() == 1 && textures[0].format == expected && textures[0].height == 16);
    }
}

static void Levels() {
    const std::string pixels = std::string(32 * 16, '\1') + std::string(16 * 8, '\2');
    const std::string data = MakeModel({Plain("before", 9), {"small", 0x6757, 0x1401, 32, 16, 2, pixels}});
    const std::vector<Texture> textures = List(data);
    CHECK(textures.size() == 2 && textures[1].levels == 2 && textures[1].size == 640);
    for (int level = 0; level < 2; level++) {
        const std::vector<unsigned char> decoded = Assets::DecodeLevel(data, textures[1], level);
        CHECK(decoded.size() == static_cast<std::size_t>((32 >> level) * (16 >> level) * 4));
        CHECK(decoded.front() == level + 1 && decoded[decoded.size() - 2] == level + 1);
    }
    CHECK(Assets::DecodeLevel(data, textures[1], 2).empty());
}

static void Refused() {
    MadeTexture texture = Plain("t", 1);
    texture.type = 0x1402;
    CHECK(Fail(MakeTextureFile(texture)).find("format that is not known") != std::string::npos);
    texture = Plain("t", 1);
    texture.pixels.pop_back();
    CHECK(Fail(MakeTextureFile(texture)).find("size it gives") != std::string::npos);
    texture = Plain("t", 1, 8, 4);
    CHECK(Fail(MakeTextureFile(texture)).find("size that cannot be") != std::string::npos);
    texture = Plain("t", 1);
    texture.levels = 0;
    CHECK(Fail(MakeTextureFile(texture)).find("number of levels") != std::string::npos);
    texture.levels = 2;
    CHECK(Fail(MakeTextureFile(texture)).find("size that cannot be") != std::string::npos);

    Assets::Archive archive;
    archive.types = {{"ctxb", {0}}};
    archive.files = {{"bad", "bad.ctxb", MakeTextureFile(texture)}};
    CHECK(Fail(Assets::WriteArchive(archive)).starts_with("bad.ctxb: "));
}

// Whatever is wrong with a file, it gives an error or textures that decode.
static void Damaged() {
    Assets::Archive archive;
    archive.types = {{"cmb", {0}}};
    archive.files = {{"m", "m.cmb", MakeModel({Plain("skin", 1)})}};
    for (const std::string& data :
         {MakeTextureFile(Plain("t", 1)), MakeModel({Plain("a", 1), Plain("b", 2)}), MakeSlide(Plain("s", 3)),
          MakeEffects({Plain("x", 4), Plain("y", 5)}), MakeRoom({MakeModel({Plain("w", 6)})}), FontSheet(),
          Assets::WriteArchive(archive)}) {
        std::vector<Texture> textures;
        const auto readAll = [&](const std::string& changed) {
            if (Assets::ListTextures(changed, textures) == "") {
                for (const Texture& texture : textures) {
                    for (int level = 0; level < texture.levels; level++) {
                        CHECK(!Assets::DecodeLevel(changed, texture, level).empty());
                    }
                }
            }
        };
        CHECK(Assets::ListTextures(data, textures) == "" && !textures.empty());
        for (std::size_t size = 0; size < data.size(); size++) {
            readAll(data.substr(0, size));
        }
        for (std::size_t i = 0; i < data.size(); i++) {
            for (const int value : {0x00, 0x01, 0x02, 0x04, 0x08, 0x0A, 0x10, 0x14, 0x40, 0x7F, 0x80, 0xFF}) {
                std::string changed = data;
                changed[i] = static_cast<char>(value);
                readAll(changed);
            }
        }
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"holders", Holders}, {"formats", Formats}, {"levels", Levels}, {"refused", Refused}, {"damaged", Damaged},
    };
    return RunCase(cases, argc, argv);
}
