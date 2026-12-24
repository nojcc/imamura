#include "assets/textures.h"

#include <algorithm>
#include <iterator>
#include <set>

#include "assets/archive.h"
#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

constexpr std::string_view kArchive = "GAR\2"sv;
constexpr std::string_view kModel = "cmb "sv;
constexpr std::string_view kTexture = "ctxb"sv;
constexpr std::string_view kScene = "ZSI\t"sv;
constexpr std::string_view kSlide = "JSLD"sv;
constexpr std::string_view kFont = "GZFX"sv;
constexpr std::string_view kEffects = "gfb\5"sv;
constexpr std::string_view kEffects6 = "gfb\6"sv;

constexpr std::size_t kEntrySize = 0x24;
constexpr std::size_t kNameSize = 0x10;

struct PixelFormat {
    std::uint32_t format;
    std::uint32_t type;
    Imamura::TextureFormat result;
};

// What the game's function at 0x15AF78 makes of the two numbers of an entry. It takes HILO8 with any type.
constexpr PixelFormat kPixelFormats[] = {
    {0x6752, 0x1401, Imamura::kRgba8},    {0x6754, 0x1401, Imamura::kRgb8},  {0x6752, 0x8034, Imamura::kRgba5551},
    {0x6754, 0x8363, Imamura::kRgb565},   {0x6752, 0x8033, Imamura::kRgba4}, {0x6758, 0x1401, Imamura::kLa8},
    {0x6759, 0x1401, Imamura::kHilo8},    {0x6757, 0x1401, Imamura::kL8},    {0x6756, 0x1401, Imamura::kA8},
    {0x6758, 0x6760, Imamura::kLa4},      {0x6757, 0x6761, Imamura::kL4},    {0x6756, 0x6761, Imamura::kA4},
    {0x675A, 0x0000, Imamura::kEtc1},     {0x675B, 0x0000, Imamura::kEtc1A4},
};

// Goes through one file. The offsets it is given count from the start of the file; the functions throw why they fail.
class Reader {
  public:
    Reader(std::string_view data, std::vector<Texture>& textures) : data(data), textures(textures) {}

    // A file, or one in an archive, which takes size bytes.
    void ReadFile(std::size_t start, std::size_t size, const std::string& name) {
        const std::string_view magic = data.substr(start, std::min<std::size_t>(size, 4));
        if (magic == kModel) {
            ReadBlock(start, 0x30, 0x44, name);
        } else if (magic == kTexture) {
            ReadBlock(start, 0x10, 0x14, name);
        } else if (magic == kScene) {
            ReadScene(start, name);
        } else if (magic == kSlide) {
            Require(Get32(start + 0x14) == Read32(kTexture, 0), "the texture of a slide is not one");
            ReadBlock(start + 0x14, 0x10, 0x14, name);
        } else if (magic == kEffects || magic == kEffects6) {
            ReadEffects(start, name);
        } else if (magic == kFont) {
            ReadFont(start, name);
        }
    }

  private:
    std::uint32_t Get32(std::size_t offset) const {
        Require(Contains(data, offset, 4), "an offset is outside it");
        return Read32(data, offset);
    }

    std::uint32_t Get16(std::size_t offset) const {
        Require(Contains(data, offset, 2), "an offset is outside it");
        return Read16(data, offset);
    }

    static void Require(bool condition, const char* error) {
        if (!condition) {
            throw error;
        }
    }

    void Add(Texture texture, std::size_t offset, std::size_t size) {
        std::size_t needed = 0;
        for (int level = 0; level < texture.levels; level++) {
            const std::size_t part =
                Imamura::GetTextureSize(texture.format, texture.width >> level, texture.height >> level);
            Require(part != 0, "a texture has a size that cannot be");
            needed += part;
        }
        Require(needed == size, "a texture does not have the size it gives");
        Require(Contains(data, offset, size), "a texture is outside it");
        texture.offset = offset;
        texture.size = size;
        textures.push_back(std::move(texture));
    }

    // The block of texture entries of a model or a texture file, which gives the offsets of the block and of the pixels
    // in its header.
    void ReadBlock(std::size_t start, std::size_t blockField, std::size_t pixelsField, const std::string& name) {
        const std::size_t block = start + Get32(start + blockField);
        const std::size_t pixels = start + Get32(start + pixelsField);
        const std::uint32_t count = Get32(block + 8);
        Require(data.substr(block, 4) == "tex "sv, "its list of textures is damaged");
        Require(Contains(data, block + 12, std::uint64_t{count} * kEntrySize), "its list of textures is damaged");
        for (std::uint32_t i = 0; i < count; i++) {
            const std::size_t entry = block + 12 + i * kEntrySize;
            const std::uint32_t formatNumber = Get16(entry + 0x0C);
            const std::uint32_t type = Get16(entry + 0x0E);
            const auto found = std::ranges::find_if(kPixelFormats, [&](const PixelFormat& known) {
                return known.format == formatNumber && (known.type == type || known.result == Imamura::kHilo8);
            });
            Require(found != std::end(kPixelFormats), "a texture has a format that is not known");
            const std::uint32_t levels = Get16(entry + 4);
            Require(levels >= 1 && levels <= 8, "a texture has a number of levels that cannot be");

            Texture texture{};
            std::string_view own = data.substr(entry + 0x14, kNameSize);
            own = own.substr(0, own.find('\0'));
            texture.name = name + (name.empty() || own.empty() ? "" : "/") + std::string(own);
            texture.format = found->result;
            texture.width = static_cast<int>(Get16(entry + 0x08));
            texture.height = static_cast<int>(Get16(entry + 0x0A));
            texture.levels = static_cast<int>(levels);
            Add(std::move(texture), pixels + Get32(entry + 0x10), Get32(entry));
        }
    }

    // The models of a room are in the entries of its mesh header, which command 0A names. Command 18 lists other
    // headers for the same room, which can have the only mesh. A scene has no mesh.
    void ReadScene(std::size_t start, const std::string& name) {
        const std::size_t base = start + 0x10;
        std::vector<std::size_t> headers = {base};
        std::set<std::size_t> models;
        for (std::size_t i = 0; i < headers.size(); i++) {
            for (std::size_t command = headers[i];; command += 8) {
                Require(Contains(data, command, 8), "its commands do not end");
                const unsigned number = static_cast<unsigned char>(data[command]);
                const unsigned count = static_cast<unsigned char>(data[command + 1]);
                const std::size_t target = base + Read32(data, command + 4);
                if (number == 0x14) {
                    break;
                }
                if (number == 0x18) {
                    for (std::size_t field = target; field < target + count * 4; field += 4) {
                        const std::size_t header = base + Get32(field);
                        if (header != base && std::ranges::find(headers, header) == headers.end()) {
                            headers.push_back(header);
                        }
                    }
                } else if (number == 0x0A) {
                    ReadMesh(base, target, models);
                }
            }
        }
        for (const std::size_t model : models) {
            Require(Get32(model) == Read32(kModel, 0), "a model of a room is not one");
            ReadBlock(model, 0x30, 0x44, name);
        }
    }

    void ReadMesh(std::size_t base, std::size_t mesh, std::set<std::size_t>& models) const {
        const std::size_t entries = base + Get32(mesh + 4);
        const unsigned count = static_cast<unsigned char>(data[mesh + 1]);
        for (std::size_t entry = entries; entry < entries + count * 16; entry += 16) {
            for (const std::uint32_t model : {Get32(entry + 8), Get32(entry + 12)}) {
                if (model != 0) {
                    models.insert(base + model);
                }
            }
        }
    }

    void ReadEffects(std::size_t start, const std::string& name) {
        const std::uint32_t count = Get32(start + 4);
        Require(Contains(data, start + 0x10, std::uint64_t{count} * 4), "its list of parts is damaged");
        for (std::uint32_t i = 0; i < count; i++) {
            const std::size_t part = start + Get32(start + 0x10 + 4 * i);
            const std::size_t texture = part + Get32(part + 0x2C);
            Require(Get32(texture) == Read32(kTexture, 0), "the texture of a part is not one");
            ReadBlock(texture, 0x10, 0x14, name);
        }
    }

    void ReadFont(std::size_t start, const std::string& name) {
        Require(Get16(start + 0x1C) == 2, "the font has a format that is not known");
        const std::size_t table = start + Get16(start + 0x08);
        const std::uint32_t rowSize = Get16(start + 0x0A);
        const std::uint32_t count = Get32(start + 0x10);
        Require(rowSize >= 8 && Contains(data, table, std::uint64_t{count} * rowSize), "its list of sheets is damaged");
        for (std::uint32_t i = 0; i < count; i++) {
            const std::size_t row = table + i * rowSize;
            Texture texture{};
            texture.name = name + (name.empty() ? "" : "/") + "sheet " + std::to_string(i);
            texture.format = Imamura::kA4;
            texture.width = static_cast<int>(Get16(row + 4));
            texture.height = static_cast<int>(Get16(row + 6));
            texture.levels = 1;
            const std::size_t size = Imamura::GetTextureSize(texture.format, texture.width, texture.height);
            Add(std::move(texture), start + Get32(row), size);
        }
    }

    std::string_view data;
    std::vector<Texture>& textures;
};

} // namespace

bool CanHoldTextures(std::string_view start) {
    const auto magics = {kArchive, kModel, kTexture, kScene, kSlide, kFont, kEffects, kEffects6};
    return std::ranges::any_of(magics, [&](std::string_view magic) { return start.starts_with(magic); });
}

std::string ListTextures(std::string_view data, std::vector<Texture>& textures) {
    textures.clear();
    Reader reader(data, textures);
    std::string name;
    try {
        if (IsArchive(data)) {
            Archive archive;
            if (const std::string error = ReadArchive(data, archive); !error.empty()) {
                return error;
            }
            for (const Archive::File& file : archive.files) {
                // In an archive this format holds the collision of an actor and nothing else. Most lack a last
                // command.
                if (file.data.starts_with(kScene)) {
                    continue;
                }
                name = file.path;
                reader.ReadFile(file.offset, file.data.size(), name);
            }
        } else {
            reader.ReadFile(0, data.size(), "");
        }
    } catch (const char* error) {
        textures.clear();
        return name.empty() ? error : name + ": " + error;
    }
    return "";
}

std::vector<unsigned char> DecodeLevel(std::string_view data, const Texture& texture, int level) {
    std::size_t offset = texture.offset;
    for (int i = 0; i < level; i++) {
        offset += Imamura::GetTextureSize(texture.format, texture.width >> i, texture.height >> i);
    }
    const int width = texture.width >> level;
    const int height = texture.height >> level;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
    if (!Contains(data, offset, Imamura::GetTextureSize(texture.format, width, height)) ||
        !Imamura::DecodeTexture(texture.format, width, height, data.data() + offset, data.size() - offset,
                                pixels.data())) {
        return {};
    }
    return pixels;
}

} // namespace Assets
