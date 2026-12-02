// huffman.cpp - Practica: Algoritmos Voraces y Codificacion Huffman
// Compilar: g++ -O2 -std=c++17 -o huff huffman.cpp
#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <memory>
#include <cstdint>
#include <string>
#include <chrono>
#include <cmath>
#include "bitio.hpp"

struct HuffmanNode {
    uint8_t character;
    uint64_t frequency;
    std::shared_ptr<HuffmanNode> left, right;
    HuffmanNode(uint8_t ch, uint64_t freq) : character(ch), frequency(freq) {}
    HuffmanNode(std::shared_ptr<HuffmanNode> l, std::shared_ptr<HuffmanNode> r)
        : character(0), frequency(l->frequency + r->frequency), left(l), right(r) {}
    bool is_leaf() const { return !left && !right; }
};
using NodePtr = std::shared_ptr<HuffmanNode>;

struct NodeComparator {
    bool operator()(const NodePtr& a, const NodePtr& b) const { return a->frequency > b->frequency; }
};

// AUDITORIA del codigo base: HuffmanNode(single, nullptr) evalua r->frequency con r==nullptr
// (desreferencia nula -> segfault) cuando solo hay 1 simbolo distinto. Correccion: devolver la
// hoja como raiz y tratar ese caso aparte (codigo de 1 bit "0" por simbolo).
NodePtr build_huffman_tree(const std::vector<uint64_t>& freq) {
    std::priority_queue<NodePtr, std::vector<NodePtr>, NodeComparator> heap;
    for (int i = 0; i < 256; ++i)
        if (freq[i] > 0) heap.push(std::make_shared<HuffmanNode>(static_cast<uint8_t>(i), freq[i]));
    if (heap.empty()) return nullptr;
    if (heap.size() == 1) return heap.top();           // raiz = hoja
    while (heap.size() > 1) {
        auto l = heap.top(); heap.pop();
        auto r = heap.top(); heap.pop();
        heap.push(std::make_shared<HuffmanNode>(l, r));
    }
    return heap.top();
}

struct Code { uint64_t bits = 0; int len = 0; };
void build_codes(const NodePtr& n, uint64_t bits, int len, std::vector<Code>& t) {
    if (!n) return;
    if (n->is_leaf()) { t[n->character] = {bits, len == 0 ? 1 : len}; return; } // 1 simbolo -> "0"
    build_codes(n->left, bits << 1, len + 1, t);
    build_codes(n->right, (bits << 1) | 1, len + 1, t);
}

// Serializacion en preorden: 1 bit (0 interno / 1 hoja) + 8 bits del caracter si es hoja
void write_tree(const NodePtr& n, BitWriter& w) {
    if (n->is_leaf()) { w.write_bit(1); w.write_bits(n->character, 8); return; }
    w.write_bit(0); write_tree(n->left, w); write_tree(n->right, w);
}
NodePtr read_tree(BitReader& r) {
    if (r.read_bit()) return std::make_shared<HuffmanNode>(static_cast<uint8_t>(r.read_bits(8)), 0);
    auto l = read_tree(r); auto rr = read_tree(r);
    return std::make_shared<HuffmanNode>(l, rr);
}

std::vector<uint8_t> read_file(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("no se pudo abrir " + p);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}
void write_file(const std::string& p, const std::vector<uint8_t>& d) {
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(d.data()), d.size());
}

// Formato: "HUF1"(4B) | n = total de caracteres, uint64 little-endian (8B) | [arbol preorden + datos] en bits
std::vector<uint8_t> compress(const std::vector<uint8_t>& in, int* valid_last = nullptr, uint64_t* stream_bits = nullptr) {
    std::vector<uint64_t> freq(256, 0);
    for (uint8_t c : in) ++freq[c];
    std::vector<uint8_t> out = {'H','U','F','1'};
    uint64_t n = in.size();
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>(n >> (8 * i)));
    if (n == 0) return out;
    auto root = build_huffman_tree(freq);
    std::vector<Code> table(256);
    build_codes(root, 0, 0, table);
    BitWriter w;
    write_tree(root, w);
    for (uint8_t c : in) w.write_bits(table[c].bits, table[c].len);
    if (stream_bits) *stream_bits = w.bit_count();
    int v = w.flush();
    if (valid_last) *valid_last = v;
    out.insert(out.end(), w.bytes().begin(), w.bytes().end());
    return out;
}

// use_count=false reproduce el decodificador INGENUO (bug del ultimo byte): decodifica hasta agotar bits.
std::vector<uint8_t> decompress(const std::vector<uint8_t>& in, bool use_count = true) {
    if (in.size() < 12 || in[0]!='H' || in[1]!='U' || in[2]!='F' || in[3]!='1')
        throw std::runtime_error("formato invalido");
    uint64_t n = 0;
    for (int i = 0; i < 8; ++i) n |= static_cast<uint64_t>(in[4 + i]) << (8 * i);
    std::vector<uint8_t> out;
    if (n == 0) return out;
    BitReader r(in.data() + 12, in.size() - 12);
    auto root = read_tree(r);
    if (use_count) out.reserve(n);
    if (root->is_leaf()) {                     // alfabeto de 1 simbolo: 1 bit por caracter
        uint64_t cnt = use_count ? n : r.bits_left();
        out.assign(cnt, root->character);
        return out;
    }
    while (use_count ? out.size() < n : r.bits_left() > 0) {
        const HuffmanNode* cur = root.get();
        while (!cur->is_leaf()) {
            if (r.eof()) return out;           // (solo ocurre en el modo ingenuo)
            cur = r.read_bit() ? cur->right.get() : cur->left.get();
        }
        out.push_back(cur->character);
    }
    return out;
}

// ---- Version INGENUA (Fase 2.1): cadenas "0101..." en std::string ----
size_t naive_compress(const std::vector<uint8_t>& in, const std::string& path, size_t* peak_cap = nullptr) {
    std::vector<uint64_t> freq(256, 0);
    for (uint8_t c : in) ++freq[c];
    auto root = build_huffman_tree(freq);
    std::vector<Code> table(256);
    build_codes(root, 0, 0, table);
    std::vector<std::string> codes(256);
    for (int i = 0; i < 256; ++i)
        for (int b = table[i].len - 1; b >= 0; --b) codes[i] += ((table[i].bits >> b) & 1) ? '1' : '0';
    std::string big;
    for (uint8_t c : in) big += codes[c];      // una std::string temporal por caracter + realocaciones
    std::ofstream f(path, std::ios::binary);
    f.write(big.data(), big.size());
    if (peak_cap) *peak_cap = big.capacity();
    return big.size();
}

int main(int argc, char** argv) {
    if (argc < 4) { std::cerr << "uso: huff {c|d|bd|naive} entrada salida\n"; return 1; }
    std::string mode = argv[1];
    try {
        auto t0 = std::chrono::steady_clock::now();
        auto in = read_file(argv[2]);
        if (mode == "c") {
            int v = 0; uint64_t sb = 0;
            auto out = compress(in, &v, &sb);
            write_file(argv[3], out);
            double ratio = in.empty() ? 0 : 100.0 * out.size() / in.size();
            std::cout << "original=" << in.size() << " comprimido=" << out.size()
                      << " ratio=" << ratio << "% bits_flujo=" << sb << " bits_validos_ultimo_byte=" << v << "\n";
        } else if (mode == "d" || mode == "bd") {
            auto out = decompress(in, mode == "d");
            write_file(argv[3], out);
            std::cout << "descomprimido=" << out.size() << " bytes\n";
        } else if (mode == "naive") {
            size_t cap = 0;
            size_t n = naive_compress(in, argv[3], &cap);
            std::cout << "original=" << in.size() << " archivo_naive=" << n << " capacity_string=" << cap
                      << " factor=" << (double)n / in.size() << "\n";
        }
        auto t1 = std::chrono::steady_clock::now();
        std::cout << "tiempo_ms=" << std::chrono::duration<double, std::milli>(t1 - t0).count() << "\n";
    } catch (const std::exception& e) { std::cerr << "error: " << e.what() << "\n"; return 2; }
}
