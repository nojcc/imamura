// Writes an image of a made-up game to the file its argument names.
#include <fstream>

#include "image_builder.h"

int main(int argc, char** argv) {
    ImageBuilder builder;
    builder.files = {{"/a/file", "contents"}};
    const std::string data = builder.Build();
    return argc == 2 && std::ofstream(argv[1], std::ios::binary).write(data.data(), data.size()) ? 0 : 1;
}
