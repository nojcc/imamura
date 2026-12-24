// The SHA-256 of a stream of bytes, which 3DS images use to protect their parts.
#ifndef IMAMURA_SHA256_H
#define IMAMURA_SHA256_H

namespace Imamura {

const int kSha256Size = 32;

class Sha256 {
  public:
    Sha256();
    void Add(const void* data, unsigned long long size);
    // Writes the hash of everything added. Nothing may be added after it.
    void Finish(unsigned char (&hash)[kSha256Size]);

  private:
    void AddBlock(const unsigned char* block);

    unsigned int state[8];
    unsigned char pending[64];
    unsigned long long total;
};

} // namespace Imamura

#endif
