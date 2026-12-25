#include "graphics/draw.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "graphics/device.h"
#include "graphics/list.h"
#include "graphics/metal.h"
#include "graphics/program.h"
#include "graphics/settings.h"
#include "graphics/vertices.h"
#include "imamura/commands.h"
#include "imamura/graphics.h"
#include "imamura/texture.h"

namespace Imamura {
namespace Graphics {
namespace {

constexpr SDL_GPUTextureFormat kColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr int kProgramInputs = 16;

// Vertices are given up when this many command lists did not draw them. The game runs about 23 lists a frame.
constexpr unsigned kListsToKeep = 1024;

// A picture the chip draws to, by its address. It is on the graphics card alone: the memory at its address keeps what
// it was filled with last.
struct Picture {
    SDL_GPUTexture* texture;
    int width;
    int height;
    bool isDepth;
    unsigned bytesPerPixel;
    bool needsClearing;
};

struct LoadedTexture {
    SDL_GPUTexture* texture;
    unsigned size; // in the graphics memory, with all levels
};

struct VertexShader {
    SDL_GPUShader* shader;
    unsigned inputs; // the ones it has a value for
};

// The vertices and indices of several draws, in a buffer each
struct Batch {
    std::vector<Vector> vertices;
    std::vector<unsigned> indices;
    SDL_GPUBuffer* vertexBuffer = nullptr;
    SDL_GPUBuffer* indexBuffer = nullptr;

    Batch() = default;
    Batch(const Batch&) = delete;
    Batch& operator=(const Batch&) = delete;
    ~Batch() {
        SDL_ReleaseGPUBuffer(GetDevice(), vertexBuffer);
        SDL_ReleaseGPUBuffer(GetDevice(), indexBuffer);
    }
};

// The vertices of a draw. They stay on the graphics card when a second list draws them too.
struct LoadedVertices {
    std::shared_ptr<Batch> batch; // null after the first list
    unsigned inputs = 0;
    unsigned firstVertex = 0; // in the batch, in numbers of four floats
    unsigned firstIndex = 0;
    unsigned indexCount = 0;
    std::vector<MemoryRange> memory; // that they were read from
    unsigned lastList = 0;           // the number of the last one that had them
};

// What is kept for the graphics card, by the numbers it was made from
struct Drawings {
    std::map<unsigned, Picture> pictures;
    std::map<std::vector<unsigned>, LoadedTexture> textures; // the address comes first
    std::map<std::vector<unsigned>, LoadedVertices> vertices;
    unsigned listCount = 0;
    std::map<std::vector<unsigned>, SDL_GPUSampler*> samplers;
    std::map<std::vector<unsigned>, VertexShader> vertexShaders;
    // The ones that the program in the chip was used with, without its code in the numbers
    std::map<std::vector<unsigned>, const VertexShader*> currentShaders;
    unsigned currentCode = 0; // its version
    std::map<std::vector<unsigned>, SDL_GPUGraphicsPipeline*> pipelines;
    SDL_GPUShader* pixelShader = nullptr;
    SDL_GPUTexture* emptyTexture = nullptr;
    SDL_GPUTextureFormat depthFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
};

// Never destroyed, because a program may end while other threads still run.
Drawings& drawings = *new Drawings;
State& state = *new State;
std::vector<const char*>& missingFeatures = *new std::vector<const char*>;

// A draw that is ready for the graphics card
struct Draw {
    unsigned colorAddress;
    unsigned depthAddress;
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUViewport viewport;
    SDL_Rect scissor;
    SDL_FColor blendColor;
    Uint8 stencilReference;
    SDL_GPUTextureSamplerBinding textures[kTextureCount];
    VertexData vertexData;
    PixelData pixelData;
    const LoadedVertices* vertices;
};

unsigned ReadFirstPixel(unsigned address, unsigned size) {
    unsigned value = 0;
    std::memcpy(&value, GetGraphicsMemory(address, size), size);
    return value;
}

// What the memory of a picture was filled with, with red in the lowest byte. The memory has the alpha there.
unsigned ReadFillColor(unsigned address) {
    return SDL_Swap32(ReadFirstPixel(address, 4));
}

SDL_FColor UnpackColor(unsigned color) {
    const auto part = [&](int shift) { return static_cast<float>(color >> shift & 0xFF) / 255; };
    return {part(0), part(8), part(16), part(24)};
}

SDL_GPUCompareOp Convert(Compare compare) {
    constexpr SDL_GPUCompareOp kCompares[] = {
        SDL_GPU_COMPAREOP_NEVER,   SDL_GPU_COMPAREOP_ALWAYS, SDL_GPU_COMPAREOP_EQUAL,
        SDL_GPU_COMPAREOP_NOT_EQUAL, SDL_GPU_COMPAREOP_LESS, SDL_GPU_COMPAREOP_LESS_OR_EQUAL,
        SDL_GPU_COMPAREOP_GREATER, SDL_GPU_COMPAREOP_GREATER_OR_EQUAL};
    return kCompares[static_cast<int>(compare)];
}

SDL_GPUStencilOp Convert(StencilOperation operation) {
    constexpr SDL_GPUStencilOp kOperations[] = {
        SDL_GPU_STENCILOP_KEEP,   SDL_GPU_STENCILOP_ZERO,
        SDL_GPU_STENCILOP_REPLACE, SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP,
        SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP, SDL_GPU_STENCILOP_INVERT,
        SDL_GPU_STENCILOP_INCREMENT_AND_WRAP, SDL_GPU_STENCILOP_DECREMENT_AND_WRAP};
    return kOperations[static_cast<int>(operation)];
}

SDL_GPUBlendOp Convert(BlendOperation operation) {
    constexpr SDL_GPUBlendOp kOperations[] = {SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDOP_SUBTRACT,
                                              SDL_GPU_BLENDOP_REVERSE_SUBTRACT, SDL_GPU_BLENDOP_MIN,
                                              SDL_GPU_BLENDOP_MAX};
    return kOperations[static_cast<int>(operation)];
}

SDL_GPUBlendFactor Convert(BlendFactor factor) {
    switch (factor) {
        case BlendFactor::kZero: return SDL_GPU_BLENDFACTOR_ZERO;
        case BlendFactor::kOne: return SDL_GPU_BLENDFACTOR_ONE;
        case BlendFactor::kSourceColor: return SDL_GPU_BLENDFACTOR_SRC_COLOR;
        case BlendFactor::kOneMinusSourceColor: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
        case BlendFactor::kTargetColor: return SDL_GPU_BLENDFACTOR_DST_COLOR;
        case BlendFactor::kOneMinusTargetColor: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
        case BlendFactor::kSourceAlpha: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        case BlendFactor::kOneMinusSourceAlpha: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::kTargetAlpha: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
        case BlendFactor::kOneMinusTargetAlpha: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
        // The colour that stands for the constant alpha has it in every part.
        case BlendFactor::kConstantColor:
        case BlendFactor::kConstantAlpha: return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
        case BlendFactor::kOneMinusConstantColor:
        case BlendFactor::kOneMinusConstantAlpha: return SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR;
        default: return SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    }
}

bool UsesFactor(const Settings& settings, BlendFactor factor, BlendFactor inverse) {
    return settings.isBlending &&
           (settings.colorBlending.source == factor || settings.colorBlending.source == inverse ||
            settings.colorBlending.target == factor || settings.colorBlending.target == inverse);
}

SDL_GPUTexture* CreateTexture(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int width, int height,
                              int levels) {
    SDL_GPUTextureCreateInfo description{};
    description.format = format;
    description.usage = usage;
    description.width = static_cast<Uint32>(width);
    description.height = static_cast<Uint32>(height);
    description.layer_count_or_depth = 1;
    description.num_levels = static_cast<Uint32>(levels);
    return SDL_CreateGPUTexture(GetDevice(), &description);
}

SDL_GPUShader* CreateShader(const char* text, const char* function, SDL_GPUShaderStage stage, Uint32 bufferCount) {
    SDL_GPUShaderCreateInfo description{};
    description.code = reinterpret_cast<const Uint8*>(text);
    description.code_size = std::strlen(text);
    description.entrypoint = function;
    description.format = SDL_GPU_SHADERFORMAT_MSL;
    description.stage = stage;
    description.num_uniform_buffers = 1;
    description.num_storage_buffers = bufferCount;
    description.num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? kTextureCount : 0;
    return SDL_CreateGPUShader(GetDevice(), &description);
}

// Copies data to a buffer or a texture on the graphics card, in the order of the calls.
template <typename Function> bool Upload(const void* data, std::size_t size, Function copy) {
    SDL_GPUTransferBufferCreateInfo description{};
    description.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    description.size = static_cast<Uint32>(size);
    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(GetDevice(), &description);
    void* memory = buffer ? SDL_MapGPUTransferBuffer(GetDevice(), buffer, false) : nullptr;
    bool isDone = false;
    if (memory) {
        std::memcpy(memory, data, size);
        SDL_UnmapGPUTransferBuffer(GetDevice(), buffer);
        if (SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(GetDevice())) {
            SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
            copy(pass, buffer);
            SDL_EndGPUCopyPass(pass);
            isDone = SDL_SubmitGPUCommandBuffer(commands);
        }
    }
    SDL_ReleaseGPUTransferBuffer(GetDevice(), buffer);
    return isDone;
}

SDL_GPUBuffer* CreateBuffer(const void* data, std::size_t size, SDL_GPUBufferUsageFlags usage) {
    SDL_GPUBufferCreateInfo description{};
    description.usage = usage;
    description.size = static_cast<Uint32>(size);
    SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(GetDevice(), &description);
    const bool isFilled = buffer && Upload(data, size, [&](SDL_GPUCopyPass* pass, SDL_GPUTransferBuffer* source) {
        const SDL_GPUTransferBufferLocation from{source, 0};
        const SDL_GPUBufferRegion to{buffer, 0, description.size};
        SDL_UploadToGPUBuffer(pass, &from, &to, false);
    });
    if (!isFilled) {
        SDL_ReleaseGPUBuffer(GetDevice(), buffer);
        return nullptr;
    }
    return buffer;
}

bool UploadLevel(SDL_GPUTexture* texture, int level, int width, int height, const std::vector<unsigned char>& pixels) {
    return Upload(pixels.data(), pixels.size(), [&](SDL_GPUCopyPass* pass, SDL_GPUTransferBuffer* source) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = source;
        SDL_GPUTextureRegion to{};
        to.texture = texture;
        to.mip_level = static_cast<Uint32>(level);
        to.w = static_cast<Uint32>(width);
        to.h = static_cast<Uint32>(height);
        to.d = 1;
        SDL_UploadToGPUTexture(pass, &from, &to, false);
    });
}

// Draws the draws of one list.
class Painter {
public:
    bool Add(bool isIndexed) {
        if (!m_error.empty()) {
            return false;
        }
        Settings settings;
        const std::vector<const char*> missing = ReadSettings(state, &settings);
        if (UsesFactor(settings, BlendFactor::kConstantAlpha, BlendFactor::kOneMinusConstantAlpha) &&
            UsesFactor(settings, BlendFactor::kConstantColor, BlendFactor::kOneMinusConstantColor)) {
            AddMissing("blending with both the constant colour and its alpha");
            return true;
        }
        for (const char* feature : missing) {
            AddMissing(feature);
        }
        if (!missing.empty()) {
            return true;
        }

        const bool isLit = settings.lighting.lightCount > 0;
        const LoadedVertices* vertices = FindVertices(isIndexed, isLit);
        if (!vertices) {
            return false;
        }
        if (vertices->indexCount == 0 || settings.scissorWidth == 0 || settings.scissorHeight == 0) {
            return true;
        }
        Draw draw{};
        draw.colorAddress = settings.colorAddress;
        draw.depthAddress = settings.depthAddress;
        if (!FindPicture(settings.colorAddress, settings, false) ||
            !FindPicture(settings.depthAddress, settings, true) || !FindTextures(settings, &draw)) {
            return false;
        }
        const VertexShader* shader = FindVertexShader(vertices->inputs, isLit);
        draw.pipeline = shader ? FindPipeline(settings, *shader) : nullptr;
        if (!draw.pipeline) {
            return false;
        }
        SetNumbers(settings, &draw);
        SetTables(settings, &draw.pixelData);
        draw.vertexData.firstVertex = vertices->firstVertex;
        draw.vertices = vertices;
        m_draws.push_back(draw);
        return true;
    }

    // Sends everything that was added to the graphics card. False, with the reason, when something went wrong.
    bool Finish(std::string* error) {
        const bool isLoaded = Load(m_passing.get()) && Load(m_lasting.get());
        if (!isLoaded) {
            Fail("the graphics card refused the vertices");
        }
        if (isLoaded && !m_draws.empty()) {
            SDL_GPUBuffer* tables = CreateBuffer(m_tables.data(), m_tables.size() * sizeof(unsigned),
                                                 SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
            SDL_GPUCommandBuffer* commands = tables ? SDL_AcquireGPUCommandBuffer(GetDevice()) : nullptr;
            if (commands) {
                RunDraws(commands, tables);
            }
            if (!commands || !SDL_SubmitGPUCommandBuffer(commands)) {
                Fail("the graphics card refused the draws");
            }
            SDL_ReleaseGPUBuffer(GetDevice(), tables);
        }
        ForgetVertices(isLoaded);
        *error = m_error;
        return m_error.empty();
    }

private:
    // Copies a batch to the graphics card.
    static bool Load(Batch* batch) {
        if (batch->indices.empty()) {
            return true;
        }
        batch->vertexBuffer = CreateBuffer(batch->vertices.data(), batch->vertices.size() * sizeof(Vector),
                                           SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        batch->indexBuffer = CreateBuffer(batch->indices.data(), batch->indices.size() * sizeof(unsigned),
                                          SDL_GPU_BUFFERUSAGE_INDEX);
        batch->vertices = {};
        batch->indices = {};
        return batch->vertexBuffer && batch->indexBuffer;
    }

    // Gives up the vertices that only this list had, and those that no list had for a while.
    void ForgetVertices(bool isLoaded) {
        for (LoadedVertices* vertices : m_newVertices) {
            vertices->batch = nullptr;
        }
        if (!isLoaded) {
            drawings.vertices.clear();
        }
        if (++drawings.listCount % kListsToKeep == 0) {
            std::erase_if(drawings.vertices, [](const auto& entry) {
                return drawings.listCount - entry.second.lastList > kListsToKeep;
            });
        }
    }

    bool Fail(const std::string& reason) {
        if (m_error.empty()) {
            m_error = reason + ": " + SDL_GetError();
        }
        return false;
    }

    static void AddMissing(const char* feature) {
        const auto isSame = [&](const char* other) { return std::strcmp(feature, other) == 0; };
        if (std::none_of(missingFeatures.begin(), missingFeatures.end(), isSame)) {
            missingFeatures.push_back(feature);
        }
    }

    // Reads the vertices of a draw, unless they are on the graphics card or an earlier draw of the list has the same.
    // A lit draw has three of its own for each triangle.
    const LoadedVertices* FindVertices(bool isIndexed, bool isLit) {
        std::vector<unsigned> key = DescribeVertices(state, isIndexed);
        key.push_back(isLit);
        const auto [found, isNew] = drawings.vertices.try_emplace(std::move(key));
        LoadedVertices& loaded = found->second;
        loaded.lastList = drawings.listCount;
        if (loaded.batch) {
            return &loaded;
        }
        Vertices vertices;
        if (!ReadVertices(state, isIndexed, &vertices, &m_error)) {
            drawings.vertices.erase(found);
            return nullptr;
        }
        if (isLit) {
            SeparateVertices(&vertices);
        }
        if (isNew) {
            m_newVertices.push_back(&loaded);
        }
        loaded.batch = isNew ? m_passing : m_lasting;
        loaded.inputs = vertices.inputs;
        loaded.firstVertex = static_cast<unsigned>(loaded.batch->vertices.size());
        loaded.firstIndex = static_cast<unsigned>(loaded.batch->indices.size());
        loaded.indexCount = static_cast<unsigned>(vertices.indices.size());
        loaded.memory = std::move(vertices.memory);
        std::vector<Vector>& values = loaded.batch->vertices;
        std::vector<unsigned>& indices = loaded.batch->indices;
        values.insert(values.end(), vertices.values.begin(), vertices.values.end());
        indices.insert(indices.end(), vertices.indices.begin(), vertices.indices.end());
        return &loaded;
    }

    bool FindPicture(unsigned address, const Settings& settings, bool isDepth) {
        const unsigned depthKind = state.registers[kDepthFormat] & 3;
        const unsigned bytesPerPixel = !isDepth || depthKind == 3 ? 4 : depthKind == 2 ? 3 : 2;
        const unsigned size = static_cast<unsigned>(settings.width * settings.height) * bytesPerPixel;
        if (!GetGraphicsMemory(address, size)) {
            m_error = "a picture to draw to is not in the graphics memory";
            return false;
        }
        const auto found = drawings.pictures.find(address);
        if (found != drawings.pictures.end()) {
            const Picture& picture = found->second;
            if (picture.width == settings.width && picture.height == settings.height && picture.isDepth == isDepth &&
                picture.bytesPerPixel == bytesPerPixel) {
                return true;
            }
            SDL_ReleaseGPUTexture(GetDevice(), picture.texture);
            drawings.pictures.erase(found);
        }
        if (drawings.depthFormat == SDL_GPU_TEXTUREFORMAT_INVALID) {
            // Every card has one of the two.
            const bool hasInteger =
                SDL_GPUTextureSupportsFormat(GetDevice(), SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
                                             SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
            drawings.depthFormat = hasInteger ? SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT
                                              : SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
        }
        SDL_GPUTexture* texture = CreateTexture(isDepth ? drawings.depthFormat : kColorFormat,
                                                isDepth ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET
                                                        : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                                settings.width, settings.height, 1);
        if (!texture) {
            return Fail("a picture could not be made");
        }
        drawings.pictures[address] = {texture, settings.width, settings.height, isDepth, bytesPerPixel, true};
        return true;
    }

    bool FindTextures(const Settings& settings, Draw* draw) {
        for (int i = 0; i < kTextureCount; i++) {
            const TextureSettings& texture = settings.textures[i];
            draw->textures[i] = {texture.isOn ? FindTexture(texture) : FindEmptyTexture(),
                                 texture.isOn ? FindSampler(texture) : FindSampler({})};
            if (!draw->textures[i].texture || !draw->textures[i].sampler) {
                return Fail("a texture could not be made");
            }
        }
        return true;
    }

    // Something has to be there for a texture that is off.
    static SDL_GPUTexture* FindEmptyTexture() {
        if (!drawings.emptyTexture) {
            drawings.emptyTexture = CreateTexture(kColorFormat, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1);
            if (drawings.emptyTexture) {
                UploadLevel(drawings.emptyTexture, 0, 1, 1, {0, 0, 0, 0});
            }
        }
        return drawings.emptyTexture;
    }

    SDL_GPUTexture* FindTexture(const TextureSettings& settings) {
        const std::vector<unsigned> key = {settings.address, settings.format, static_cast<unsigned>(settings.width),
                                           static_cast<unsigned>(settings.height),
                                           static_cast<unsigned>(settings.levels)};
        const auto found = drawings.textures.find(key);
        if (found != drawings.textures.end()) {
            return found->second.texture;
        }
        SDL_GPUTexture* texture =
            CreateTexture(kColorFormat, SDL_GPU_TEXTUREUSAGE_SAMPLER, settings.width, settings.height, settings.levels);
        unsigned offset = 0;
        for (int level = 0; texture && level < settings.levels; level++) {
            const int width = settings.width >> level;
            const int height = settings.height >> level;
            const auto format = static_cast<TextureFormat>(settings.format);
            const unsigned size = static_cast<unsigned>(GetTextureSize(format, width, height));
            const void* data = size ? GetGraphicsMemory(settings.address + offset, size) : nullptr;
            std::vector<unsigned char> pixels(data ? static_cast<std::size_t>(width) * height * 4 : 0);
            if (!data || !DecodeTexture(format, width, height, data, size, pixels.data())) {
                m_error = data || !size ? "a texture has a size or a format that the chip does not have"
                                        : "a texture is not in the graphics memory";
            }
            if (!m_error.empty() || !UploadLevel(texture, level, width, height, pixels)) {
                SDL_ReleaseGPUTexture(GetDevice(), texture);
                return nullptr;
            }
            offset += size;
        }
        if (texture) {
            drawings.textures[key] = {texture, offset};
        }
        return texture;
    }

    static SDL_GPUSampler* FindSampler(const TextureSettings& settings) {
        const std::vector<unsigned> key = {settings.isSmoothLarger,
                                           settings.isSmoothSmaller,
                                           settings.blendsLevels,
                                           static_cast<unsigned>(settings.wrapX),
                                           static_cast<unsigned>(settings.wrapY),
                                           static_cast<unsigned>(settings.firstLevel),
                                           static_cast<unsigned>(settings.levels)};
        SDL_GPUSampler*& sampler = drawings.samplers[key];
        if (!sampler) {
            const auto wrap = [](Wrap kind) {
                return kind == Wrap::kRepeat   ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT
                       : kind == Wrap::kMirror ? SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT
                                               : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            };
            SDL_GPUSamplerCreateInfo description{};
            description.mag_filter = settings.isSmoothLarger ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            description.min_filter = settings.isSmoothSmaller ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            description.mipmap_mode =
                settings.blendsLevels ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            description.address_mode_u = wrap(settings.wrapX);
            description.address_mode_v = wrap(settings.wrapY);
            description.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            // SDL does not hand the bias of the levels on to Metal, so the pixel program has it.
            description.min_lod = static_cast<float>(settings.firstLevel);
            // At 0 the card would take every texture as larger than its pixels and never use the other filter. A
            // quarter of a level is still the first one.
            description.max_lod = std::max(static_cast<float>(settings.levels - 1), 0.25f);
            sampler = SDL_CreateGPUSampler(GetDevice(), &description);
        }
        return sampler;
    }

    const VertexShader* FindVertexShader(unsigned inputs, bool isLit) {
        const auto& registers = state.registers;
        std::vector<unsigned> key = {inputs | (isLit ? 1u << kProgramInputs : 0), registers[kProgramStart] & 0xFFFF,
                                     registers[kOutputMask] & 0xFFFF};
        const unsigned outputCount = std::min(registers[kOutputCount] & 7, 7u);
        const std::vector<unsigned> outputs(&registers[kOutputCount + 1], &registers[kOutputCount + 1] + outputCount);
        key.insert(key.end(), outputs.begin(), outputs.end());
        if (drawings.currentCode != state.codeVersion) {
            drawings.currentCode = state.codeVersion;
            drawings.currentShaders.clear();
        }
        const VertexShader*& current = drawings.currentShaders[key];
        if (!current) {
            current = TranslateProgram(std::move(key), outputs, inputs, isLit);
        }
        return current;
    }

    // Two programs with the same code are the same one, whichever was in the chip between them.
    const VertexShader* TranslateProgram(std::vector<unsigned> key, const std::vector<unsigned>& outputs,
                                         unsigned inputs, bool isLit) {
        key.insert(key.end(), state.descriptors.begin(), state.descriptors.end());
        key.insert(key.end(), state.code.begin(), state.code.end());
        const auto found = drawings.vertexShaders.find(key);
        if (found != drawings.vertexShaders.end()) {
            return &found->second;
        }
        Program program;
        if (!DecodeProgram(state, key[1], &program, &m_error)) {
            return nullptr;
        }
        const std::string text = WriteMetalVertexProgram(program, key[2], outputs, inputs, isLit);
        SDL_GPUShader* shader =
            CreateShader(text.c_str(), kMetalVertexFunction, SDL_GPU_SHADERSTAGE_VERTEX, isLit ? 1 : 0);
        if (!shader) {
            Fail("a vertex program could not be translated");
            return nullptr;
        }
        return &(drawings.vertexShaders[key] = {shader, inputs});
    }

    SDL_GPUGraphicsPipeline* FindPipeline(const Settings& settings, const VertexShader& shader) {
        if (!drawings.pixelShader) {
            drawings.pixelShader =
                CreateShader(GetMetalPixelProgram(), kMetalPixelFunction, SDL_GPU_SHADERSTAGE_FRAGMENT, 1);
        }
        const auto number = [](auto value) { return static_cast<unsigned>(value); };
        const std::uintptr_t shaderNumber = reinterpret_cast<std::uintptr_t>(shader.shader);
        std::vector<unsigned> key = {number(shaderNumber), number(std::uint64_t{shaderNumber} >> 32),
                                     number(settings.culling), number(settings.depthCompare), settings.writesDepth,
                                     settings.colorWrites, settings.isBlending, settings.hasStencilTest};
        if (settings.isBlending) {
            for (const BlendSettings& blending : {settings.colorBlending, settings.alphaBlending}) {
                key.insert(key.end(), {number(blending.operation), number(blending.source), number(blending.target)});
            }
        }
        if (settings.hasStencilTest) {
            key.insert(key.end(), {number(settings.stencilCompare), settings.stencilReadMask,
                                   settings.stencilWriteMask, number(settings.stencilFails),
                                   number(settings.depthFails), number(settings.bothPass)});
        }
        SDL_GPUGraphicsPipeline*& pipeline = drawings.pipelines[key];
        if (!pipeline && drawings.pixelShader) {
            pipeline = CreatePipeline(settings, shader);
        }
        if (!pipeline) {
            Fail("the graphics card could not be set up for a draw");
        }
        return pipeline;
    }

    static SDL_GPUGraphicsPipeline* CreatePipeline(const Settings& settings, const VertexShader& shader) {
        SDL_GPUGraphicsPipelineCreateInfo description{};
        description.vertex_shader = shader.shader;
        description.fragment_shader = drawings.pixelShader;

        SDL_GPUVertexAttribute attributes[kProgramInputs];
        Uint32 count = 0;
        for (Uint32 i = 0; i < kProgramInputs; i++) {
            if (shader.inputs >> i & 1) {
                attributes[count] = {i, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
                                     count * static_cast<Uint32>(sizeof(Vector))};
                count++;
            }
        }
        const SDL_GPUVertexBufferDescription buffer{0, count * static_cast<Uint32>(sizeof(Vector)),
                                                    SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        description.vertex_input_state = {&buffer, 1, attributes, count};
        description.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;

        // The vertex program does the clipping, because the chip's limits are not the same as the card's.
        description.rasterizer_state.enable_depth_clip = false;
        description.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        description.rasterizer_state.cull_mode = settings.culling == Culling::kNothing ? SDL_GPU_CULLMODE_NONE
                                                 : settings.culling == Culling::kCounterClockwise
                                                     ? SDL_GPU_CULLMODE_FRONT
                                                     : SDL_GPU_CULLMODE_BACK;

        SDL_GPUDepthStencilState& depth = description.depth_stencil_state;
        // The card writes no depth without a test. One that always passes makes no difference.
        depth.enable_depth_test = settings.depthCompare != Compare::kAlways || settings.writesDepth;
        depth.enable_depth_write = settings.writesDepth;
        depth.compare_op = Convert(settings.depthCompare);
        depth.enable_stencil_test = settings.hasStencilTest;
        depth.compare_mask = static_cast<Uint8>(settings.stencilReadMask);
        depth.write_mask = static_cast<Uint8>(settings.stencilWriteMask);
        depth.front_stencil_state = {Convert(settings.stencilFails), Convert(settings.bothPass),
                                     Convert(settings.depthFails), Convert(settings.stencilCompare)};
        depth.back_stencil_state = depth.front_stencil_state;

        SDL_GPUColorTargetDescription target{};
        target.format = kColorFormat;
        target.blend_state.enable_blend = settings.isBlending;
        target.blend_state.color_blend_op = Convert(settings.colorBlending.operation);
        target.blend_state.src_color_blendfactor = Convert(settings.colorBlending.source);
        target.blend_state.dst_color_blendfactor = Convert(settings.colorBlending.target);
        target.blend_state.alpha_blend_op = Convert(settings.alphaBlending.operation);
        target.blend_state.src_alpha_blendfactor = Convert(settings.alphaBlending.source);
        target.blend_state.dst_alpha_blendfactor = Convert(settings.alphaBlending.target);
        target.blend_state.enable_color_write_mask = true;
        target.blend_state.color_write_mask = static_cast<SDL_GPUColorComponentFlags>(settings.colorWrites);
        description.target_info.color_target_descriptions = &target;
        description.target_info.num_color_targets = 1;
        description.target_info.depth_stencil_format = drawings.depthFormat;
        description.target_info.has_depth_stencil_target = true;
        return SDL_CreateGPUGraphicsPipeline(GetDevice(), &description);
    }

    static void SetNumbers(const Settings& settings, Draw* draw) {
        // The chip's rows start at the bottom and the card's at the top.
        const float top = static_cast<float>(settings.height) - settings.viewportY - settings.viewportHeight;
        draw->viewport = {settings.viewportX, top, settings.viewportWidth, settings.viewportHeight, 0, 1};
        draw->scissor = {settings.scissorX, settings.height - settings.scissorY - settings.scissorHeight,
                         settings.scissorWidth, settings.scissorHeight};
        draw->blendColor = UnpackColor(settings.blendColor);
        if (UsesFactor(settings, BlendFactor::kConstantAlpha, BlendFactor::kOneMinusConstantAlpha)) {
            const float alpha = draw->blendColor.a;
            draw->blendColor = {alpha, alpha, alpha, alpha};
        }
        draw->stencilReference = static_cast<Uint8>(settings.stencilReference);

        VertexData& vertex = draw->vertexData;
        vertex.constants = state.constants;
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                vertex.integers[i][j] = static_cast<int>(state.registers[kIntegers + i] >> (8 * j) & 0xFF);
            }
        }
        vertex.switches = state.registers[kSwitches] & 0xFFFF;
        vertex.depthScale = settings.depthScale;
        vertex.depthOffset = settings.depthOffset;
        vertex.hasClippingPlane = settings.hasClippingPlane;
        vertex.clippingPlane = settings.clippingPlane;

        PixelData& pixel = draw->pixelData;
        std::copy(settings.stages.begin(), settings.stages.end(), pixel.stages);
        pixel.bufferUpdates = settings.bufferUpdates;
        pixel.bufferColor = settings.bufferColor;
        for (int i = 0; i < kTextureCount; i++) {
            pixel.texturesOn |= settings.textures[i].isOn ? 1u << i : 0;
            pixel.coordinates[i] = static_cast<unsigned>(settings.textures[i].coordinates);
            pixel.levelBiases[i] = settings.textures[i].levelBias;
        }
        pixel.alphaCompare = static_cast<unsigned>(settings.alphaCompare);
        pixel.alphaReference = static_cast<unsigned>(settings.alphaReference);
        pixel.lighting = settings.lighting;
        pixel.fog = settings.fog;
    }

    // Finds the tables that a draw uses.
    void SetTables(const Settings& settings, PixelData* data) {
        const LightingSettings& lighting = settings.lighting;
        const auto add = [&](int table) { data->lightTables[table] = FindTable(table, state.lightTables[table]); };
        for (int use : {kHighlight0, kHighlight1, kFresnel, kReflectBlue, kReflectGreen, kReflectRed}) {
            if (lighting.lightCount > 0 && lighting.tables[use].isOn) {
                add(use); // these have the same number as their tables
            }
        }
        for (unsigned i = 0; i < lighting.lightCount; i++) {
            const int number = static_cast<int>(lighting.lights[i].number);
            if (lighting.lights[i].hasSpot) {
                add(kSpotTable0 + number);
            }
            if (lighting.lights[i].hasDistance) {
                add(kDistanceTable0 + number);
            }
        }
        if (settings.fog.isOn) {
            data->fogTable = FindTable(kLightTableCount, state.fogTable);
        }
    }

    // Returns where a table starts in the ones of all draws. One that is as it was at the last draw is there already.
    template <std::size_t N> unsigned FindTable(int number, const std::array<unsigned, N>& table) {
        unsigned& start = m_tableStarts[static_cast<std::size_t>(number)];
        if (start == 0 || !std::equal(table.begin(), table.end(), &m_tables[start])) {
            start = static_cast<unsigned>(m_tables.size());
            m_tables.insert(m_tables.end(), table.begin(), table.end());
        }
        return start;
    }

    // Starts drawing to a pair of pictures, with the values their memory was filled with if that is new.
    static SDL_GPURenderPass* BeginPass(SDL_GPUCommandBuffer* commands, const Draw& draw) {
        Picture& color = drawings.pictures.at(draw.colorAddress);
        Picture& depth = drawings.pictures.at(draw.depthAddress);
        SDL_GPUColorTargetInfo colorTarget{};
        colorTarget.texture = color.texture;
        colorTarget.store_op = SDL_GPU_STOREOP_STORE;
        colorTarget.load_op = SDL_GPU_LOADOP_LOAD;
        if (color.needsClearing) {
            colorTarget.load_op = SDL_GPU_LOADOP_CLEAR;
            colorTarget.clear_color = UnpackColor(ReadFillColor(draw.colorAddress));
        }
        SDL_GPUDepthStencilTargetInfo depthTarget{};
        depthTarget.texture = depth.texture;
        depthTarget.store_op = depthTarget.stencil_store_op = SDL_GPU_STOREOP_STORE;
        depthTarget.load_op = depthTarget.stencil_load_op = SDL_GPU_LOADOP_LOAD;
        if (depth.needsClearing) {
            const unsigned value = ReadFirstPixel(draw.depthAddress, depth.bytesPerPixel);
            const unsigned highest = depth.bytesPerPixel == 2 ? 0xFFFF : 0xFFFFFF;
            depthTarget.load_op = depthTarget.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
            depthTarget.clear_depth = static_cast<float>(value & highest) / static_cast<float>(highest);
            depthTarget.clear_stencil = static_cast<Uint8>(depth.bytesPerPixel == 4 ? value >> 24 : 0);
        }
        color.needsClearing = depth.needsClearing = false;
        return SDL_BeginGPURenderPass(commands, &colorTarget, 1, &depthTarget);
    }

    void RunDraws(SDL_GPUCommandBuffer* commands, SDL_GPUBuffer* tables) {
        SDL_GPURenderPass* pass = nullptr;
        const Draw* last = nullptr;
        for (const Draw& draw : m_draws) {
            if (!last || last->colorAddress != draw.colorAddress || last->depthAddress != draw.depthAddress) {
                if (pass) {
                    SDL_EndGPURenderPass(pass);
                }
                pass = BeginPass(commands, draw);
            }
            last = &draw;
            const Batch& batch = *draw.vertices->batch;
            const SDL_GPUBufferBinding vertices{batch.vertexBuffer,
                                                draw.vertices->firstVertex * static_cast<Uint32>(sizeof(Vector))};
            const SDL_GPUBufferBinding indices{batch.indexBuffer, 0};
            SDL_BindGPUGraphicsPipeline(pass, draw.pipeline);
            SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
            SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_BindGPUVertexStorageBuffers(pass, 0, &batch.vertexBuffer, 1);
            SDL_BindGPUFragmentStorageBuffers(pass, 0, &tables, 1);
            SDL_BindGPUFragmentSamplers(pass, 0, draw.textures, kTextureCount);
            SDL_SetGPUViewport(pass, &draw.viewport);
            SDL_SetGPUScissor(pass, &draw.scissor);
            SDL_SetGPUBlendConstants(pass, draw.blendColor);
            SDL_SetGPUStencilReference(pass, draw.stencilReference);
            SDL_PushGPUVertexUniformData(commands, 0, &draw.vertexData, sizeof(draw.vertexData));
            SDL_PushGPUFragmentUniformData(commands, 0, &draw.pixelData, sizeof(draw.pixelData));
            SDL_DrawGPUIndexedPrimitives(pass, draw.vertices->indexCount, 1, draw.vertices->firstIndex, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
    }

    std::vector<Draw> m_draws;
    std::shared_ptr<Batch> m_passing = std::make_shared<Batch>(); // the vertices that no list had before
    std::shared_ptr<Batch> m_lasting = std::make_shared<Batch>(); // the others that are not on the graphics card yet
    std::vector<LoadedVertices*> m_newVertices;                   // those of the first one
    std::vector<unsigned> m_tables{0}; // starts with a gap, so that none is at 0
    std::array<unsigned, kLightTableCount + 1> m_tableStarts{}; // that of the fog is the last one
    std::string m_error;
};

} // namespace

void ForgetDrawings() {
    SDL_GPUDevice* device = GetDevice();
    for (const auto& [address, picture] : drawings.pictures) {
        SDL_ReleaseGPUTexture(device, picture.texture);
    }
    for (const auto& [key, texture] : drawings.textures) {
        SDL_ReleaseGPUTexture(device, texture.texture);
    }
    for (const auto& [key, sampler] : drawings.samplers) {
        SDL_ReleaseGPUSampler(device, sampler);
    }
    for (const auto& [key, pipeline] : drawings.pipelines) {
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    for (const auto& [key, shader] : drawings.vertexShaders) {
        SDL_ReleaseGPUShader(device, shader.shader);
    }
    SDL_ReleaseGPUShader(device, drawings.pixelShader);
    SDL_ReleaseGPUTexture(device, drawings.emptyTexture);
    drawings = {};
    state = {};
    missingFeatures.clear();
}

} // namespace Graphics

using namespace Graphics;

bool RunCommandList(unsigned address, unsigned size) {
    Painter painter;
    std::string listError;
    std::string drawError = "the graphics are not open";
    const bool isRun = GetDevice() && RunList(&state, address, size,
                                              [&](const State&, bool isIndexed) { painter.Add(isIndexed); },
                                              &listError);
    const bool isDrawn = GetDevice() && painter.Finish(&drawError);
    if (!isRun || !isDrawn) {
        std::fprintf(stderr, "A command list could not be run: %s\n", (isDrawn ? listError : drawError).c_str());
    }
    return isRun && isDrawn;
}

const char* GetMissingFeature(int index) {
    return index >= 0 && index < static_cast<int>(missingFeatures.size()) ? missingFeatures[index] : nullptr;
}

bool FillGraphicsMemory(unsigned address, unsigned end, unsigned value, int valueSize) {
    const bool isPossible = valueSize >= 2 && valueSize <= 4 && end >= address;
    auto* memory = static_cast<unsigned char*>(isPossible ? GetGraphicsMemory(address, end - address) : nullptr);
    if (!memory) {
        std::fprintf(stderr, "Memory could not be filled: 0x%08X to 0x%08X is not in the graphics memory\n", address,
                     end);
        return false;
    }
    const unsigned size = end - address;
    unsigned filled = 0;
    for (; filled < std::min(static_cast<unsigned>(valueSize), size); filled++) {
        memory[filled] = static_cast<unsigned char>(value >> (8 * filled));
    }
    // Each time twice as much is there, always with whole values in front.
    while (filled < size) {
        const unsigned next = std::min(filled, size - filled);
        std::memcpy(memory + filled, memory, next);
        filled += next;
    }
    FlushGraphicsMemory(address, size);
    for (auto& [start, picture] : drawings.pictures) {
        const unsigned pictureSize = static_cast<unsigned>(picture.width * picture.height) * picture.bytesPerPixel;
        if (start >= address && start + pictureSize <= end) {
            picture.needsClearing = true;
        }
    }
    return true;
}

void FlushGraphicsMemory(unsigned address, unsigned size) {
    const auto isChanged = [&](const MemoryRange& range) {
        return range.address < address ? address - range.address < range.size : range.address - address < size;
    };
    std::erase_if(drawings.textures, [&](const auto& entry) {
        if (!isChanged({entry.first[0], entry.second.size})) {
            return false;
        }
        SDL_ReleaseGPUTexture(GetDevice(), entry.second.texture);
        return true;
    });
    std::erase_if(drawings.vertices, [&](const auto& entry) {
        return std::any_of(entry.second.memory.begin(), entry.second.memory.end(), isChanged);
    });
}

bool TransferPicture(unsigned address, int width, int height, bool isHalved, unsigned char* pixels) {
    const auto found = drawings.pictures.find(address);
    if (found == drawings.pictures.end() || found->second.isDepth || found->second.width != width ||
        found->second.height != height) {
        std::fprintf(stderr, "There is no drawn picture of %d by %d at 0x%08X\n", width, height, address);
        return false;
    }
    std::vector<unsigned char> drawn;
    if (found->second.needsClearing) { // nothing was drawn since it was filled
        const unsigned color = ReadFillColor(address);
        for (int i = 0; i < width * height * 4; i++) {
            drawn.push_back(static_cast<unsigned char>(color >> (8 * (i % 4))));
        }
    } else {
        drawn = ReadPicture(found->second.texture, width, height);
    }
    if (drawn.empty()) {
        return false;
    }
    // The first row of the picture is the screen's left column, from the bottom up.
    const int merged = isHalved ? 2 : 1;
    const int rows = width / merged;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < height; x++) {
            const unsigned char* source = &drawn[(x * width + (rows - 1 - y) * merged) * 4];
            unsigned char* target = &pixels[(y * height + x) * 4];
            for (int i = 0; i < 4; i++) {
                target[i] = static_cast<unsigned char>((source[i] + source[i + (merged - 1) * 4]) / 2);
            }
        }
    }
    return true;
}

} // namespace Imamura
