// bitio.hpp - BitWriter / BitReader con desplazamientos y mascaras (MSB primero)
#pragma once
#include <cstdint>
#include <vector>
#include <stdexcept>

class BitWriter {
    std::vector<uint8_t> buf_;
    uint8_t cur_ = 0;     // byte en construccion
    int nbits_ = 0;       // bits ya ocupados en cur_ (0..7)
    uint64_t total_ = 0;  // bits totales escritos
public:
    void write_bit(unsigned bit) {
        cur_ = static_cast<uint8_t>((cur_ << 1) | (bit & 1u)); // desplaza y mete el bit
        ++total_;
        if (++nbits_ == 8) { buf_.push_back(cur_); cur_ = 0; nbits_ = 0; }
    }
    // escribe los n bits menos significativos de value, del mas al menos significativo
    void write_bits(uint64_t value, int n) {
        for (int i = n - 1; i >= 0; --i) write_bit(static_cast<unsigned>((value >> i) & 1u));
    }
    // rellena con ceros el ultimo byte; devuelve cuantos bits VALIDOS tenia (1..8, 0 si vacio)
    int flush() {
        int valid = nbits_;
        if (nbits_ > 0) {
            cur_ = static_cast<uint8_t>(cur_ << (8 - nbits_));  // padding de ceros
            buf_.push_back(cur_); cur_ = 0; nbits_ = 0;
        }
        return valid;
    }
    uint64_t bit_count() const { return total_; }
    const std::vector<uint8_t>& bytes() const { return buf_; }
};

class BitReader {
    const uint8_t* p_; size_t nbytes_; size_t pos_ = 0; // posicion en bits
public:
    BitReader(const uint8_t* p, size_t n) : p_(p), nbytes_(n) {}
    bool eof() const { return pos_ >= nbytes_ * 8; }
    uint64_t bits_left() const { return nbytes_ * 8 - pos_; }
    unsigned read_bit() {
        if (eof()) throw std::runtime_error("lectura mas alla del buffer");
        unsigned b = (p_[pos_ >> 3] >> (7 - (pos_ & 7))) & 1u; // mascara del bit pos
        ++pos_; return b;
    }
    uint64_t read_bits(int n) {
        uint64_t v = 0;
        for (int i = 0; i < n; ++i) v = (v << 1) | read_bit();
        return v;
    }
};
