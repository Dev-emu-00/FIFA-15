#include <jni.h>
#include <cstdint>
#include <cstddef>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include <algorithm>
#include <limits>
#include <cstring>
#include <stdexcept>
#include <set>
#include <map>

// ============================================================
// LEITURA DE VALORES
// ============================================================

static uint16_t readBE16(const uint8_t* p) {
    return (static_cast<uint16_t>(p[0]) << 8) | static_cast<uint16_t>(p[1]);
}
static uint32_t readBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
static uint16_t readLE16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}
static uint32_t readLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
static std::string hexValue(uint32_t value) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex << std::setw(8)
        << std::setfill('0') << value;
    return out.str();
}
static bool isRangeValid(size_t totalSize, uint64_t offset, uint64_t length) {
    return offset <= totalSize &&
           length <= static_cast<uint64_t>(totalSize) - offset;
}
static std::string hexPreview(const uint8_t* data, size_t size) {
    std::ostringstream out;
    for (size_t i = 0; i < size; ++i) {
        if (i) out << " ";
        out << std::uppercase << std::hex << std::setw(2)
            << std::setfill('0') << static_cast<unsigned int>(data[i]);
    }
    return out.str();
}

// ============================================================
// AES-128
// ============================================================

static uint8_t gfMultiply(uint8_t a, uint8_t b) {
    uint8_t result = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1) result ^= a;
        const bool highBit = (a & 0x80) != 0;
        a <<= 1;
        if (highBit) a ^= 0x1B;
        b >>= 1;
    }
    return result;
}
static uint8_t rotateByte(uint8_t value, unsigned int count) {
    return static_cast<uint8_t>((value << count) | (value >> (8 - count)));
}
static uint8_t gfPower(uint8_t value, unsigned int exponent) {
    uint8_t result = 1;
    while (exponent != 0) {
        if (exponent & 1) result = gfMultiply(result, value);
        value = gfMultiply(value, value);
        exponent >>= 1;
    }
    return result;
}
struct AesTables {
    uint8_t sbox[256];
    uint8_t inverseSbox[256];
    AesTables() {
        for (unsigned int i = 0; i < 256; ++i) {
            const uint8_t value = static_cast<uint8_t>(i);
            const uint8_t inverse = value == 0 ? 0 : gfPower(value, 254);
            const uint8_t substituted = inverse ^ rotateByte(inverse, 1) ^
                rotateByte(inverse, 2) ^ rotateByte(inverse, 3) ^
                rotateByte(inverse, 4) ^ 0x63;
            sbox[i] = substituted;
            inverseSbox[substituted] = value;
        }
    }
};
static const AesTables& getAesTables() {
    static const AesTables tables;
    return tables;
}
static void aesExpandKey(const uint8_t key[16], uint8_t expanded[176]) {
    const AesTables& tables = getAesTables();
    for (int i = 0; i < 16; ++i) expanded[i] = key[i];
    uint8_t rcon = 1;
    int generated = 16;
    uint8_t temp[4];
    while (generated < 176) {
        for (int i = 0; i < 4; ++i) temp[i] = expanded[generated - 4 + i];
        if (generated % 16 == 0) {
            const uint8_t first = temp[0];
            temp[0] = tables.sbox[temp[1]];
            temp[1] = tables.sbox[temp[2]];
            temp[2] = tables.sbox[temp[3]];
            temp[3] = tables.sbox[first];
            temp[0] ^= rcon;
            rcon = gfMultiply(rcon, 2);
        }
        for (int i = 0; i < 4; ++i) {
            expanded[generated] = expanded[generated - 16] ^ temp[i];
            ++generated;
        }
    }
}
static void aesAddRoundKey(uint8_t state[16], const uint8_t* roundKey) {
    for (int i = 0; i < 16; ++i) state[i] ^= roundKey[i];
}
static void aesInverseSubBytes(uint8_t state[16]) {
    const AesTables& tables = getAesTables();
    for (int i = 0; i < 16; ++i) state[i] = tables.inverseSbox[state[i]];
}
static void aesInverseShiftRows(uint8_t state[16]) {
    uint8_t temp;
    temp = state[13]; state[13] = state[9]; state[9] = state[5];
    state[5] = state[1]; state[1] = temp;
    temp = state[2]; state[2] = state[10]; state[10] = temp;
    temp = state[6]; state[6] = state[14]; state[14] = temp;
    temp = state[3]; state[3] = state[7]; state[7] = state[11];
    state[11] = state[15]; state[15] = temp;
}
static void aesInverseMixColumns(uint8_t state[16]) {
    for (int column = 0; column < 4; ++column) {
        const int i = column * 4;
        const uint8_t a = state[i], b = state[i + 1], c = state[i + 2], d = state[i + 3];
        state[i] = gfMultiply(a, 14) ^ gfMultiply(b, 11) ^ gfMultiply(c, 13) ^ gfMultiply(d, 9);
        state[i + 1] = gfMultiply(a, 9) ^ gfMultiply(b, 14) ^ gfMultiply(c, 11) ^ gfMultiply(d, 13);
        state[i + 2] = gfMultiply(a, 13) ^ gfMultiply(b, 9) ^ gfMultiply(c, 14) ^ gfMultiply(d, 11);
        state[i + 3] = gfMultiply(a, 11) ^ gfMultiply(b, 13) ^ gfMultiply(c, 9) ^ gfMultiply(d, 14);
    }
}
static void aesDecryptBlock(const uint8_t input[16], uint8_t output[16],
                            const uint8_t expandedKey[176]) {
    uint8_t state[16];
    for (int i = 0; i < 16; ++i) state[i] = input[i];
    aesAddRoundKey(state, expandedKey + 160);
    for (int round = 9; round >= 1; --round) {
        aesInverseShiftRows(state);
        aesInverseSubBytes(state);
        aesAddRoundKey(state, expandedKey + round * 16);
        aesInverseMixColumns(state);
    }
    aesInverseShiftRows(state);
    aesInverseSubBytes(state);
    aesAddRoundKey(state, expandedKey);
    for (int i = 0; i < 16; ++i) output[i] = state[i];
}
static bool aesCbcDecrypt(const uint8_t* input, uint8_t* output, size_t size,
                          const uint8_t key[16], uint8_t iv[16]) {
    if ((size % 16) != 0) return false;
    uint8_t expandedKey[176];
    aesExpandKey(key, expandedKey);
    uint8_t encryptedBlock[16], decryptedBlock[16];
    for (size_t offset = 0; offset < size; offset += 16) {
        std::memcpy(encryptedBlock, input + offset, 16);
        aesDecryptBlock(encryptedBlock, decryptedBlock, expandedKey);
        for (int i = 0; i < 16; ++i) output[offset + i] = decryptedBlock[i] ^ iv[i];
        std::memcpy(iv, encryptedBlock, 16);
    }
    return true;
}

// ============================================================
// CHAVE RETAIL XBOX 360
// ============================================================

static const uint8_t RETAIL_SYSTEM_KEY[16] = {
    0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3,
    0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91
};

struct BasicBlock { uint32_t dataSize = 0; uint32_t zeroSize = 0; };
struct XexInfo {
    uint32_t imageDataOffset = 0, securityOffset = 0, imageSize = 0, pageCount = 0;
    uint16_t encryptionType = 0, compressionType = 0;
    uint32_t fileFormatOffset = 0, fileFormatSize = 0;
    std::vector<BasicBlock> blocks;
};

static bool findFileFormat(const uint8_t* data, size_t size,
                           uint32_t optionalCount, XexInfo& info) {
    if (optionalCount > 8192) return false;
    const uint64_t tableEnd = 24ULL + static_cast<uint64_t>(optionalCount) * 8ULL;
    if (tableEnd > size) return false;
    for (uint32_t i = 0; i < optionalCount; ++i) {
        const size_t entryOffset = 24 + i * 8;
        const uint32_t key = readBE32(data + entryOffset);
        const uint32_t headerId = key >> 8, sizeClass = key & 0xFF;
        if (headerId != 0x03 || sizeClass != 0xFF) continue;
        const uint32_t offset = readBE32(data + entryOffset + 4);
        if (!isRangeValid(size, offset, 8)) return false;
        const uint32_t infoSize = readBE32(data + offset);
        if (infoSize < 8 || !isRangeValid(size, offset, infoSize)) return false;
        info.fileFormatOffset = offset;
        info.fileFormatSize = infoSize;
        info.encryptionType = readBE16(data + offset + 4);
        info.compressionType = readBE16(data + offset + 6);
        if (info.compressionType == 1) {
            const uint32_t blockBytes = infoSize - 8;
            if (blockBytes % 8 != 0) return false;
            const uint32_t blockCount = blockBytes / 8;
            if (blockCount == 0 || blockCount > 4096) return false;
            info.blocks.clear();
            for (uint32_t b = 0; b < blockCount; ++b) {
                const size_t blockOffset = static_cast<size_t>(offset) + 8 + b * 8;
                BasicBlock block;
                block.dataSize = readBE32(data + blockOffset);
                block.zeroSize = readBE32(data + blockOffset + 4);
                info.blocks.push_back(block);
            }
        }
        return true;
    }
    return false;
}

static bool reconstructBasicImage(const uint8_t* fileData, size_t fileSize,
                                  const XexInfo& info, std::vector<uint8_t>& image,
                                  std::string& error) {
    if (info.compressionType != 1) { error = "A compressao nao e BASIC."; return false; }
    if (info.encryptionType > 1) { error = "Tipo de criptografia nao suportado."; return false; }
    if (info.imageSize == 0 || info.imageSize > 128U * 1024U * 1024U) {
        error = "Tamanho da imagem fora do limite de seguranca."; return false;
    }
    if (!isRangeValid(fileSize, info.securityOffset, 0x184)) {
        error = "Cabecalho de seguranca incompleto."; return false;
    }
    uint8_t sessionKey[16] = {};
    if (info.encryptionType == 1) {
        const size_t security = static_cast<size_t>(info.securityOffset);
        const uint8_t* encryptedSessionKey = fileData + security + 0x150;
        uint8_t keyIv[16] = {};
        if (!aesCbcDecrypt(encryptedSessionKey, sessionKey, 16, RETAIL_SYSTEM_KEY, keyIv)) {
            error = "Falha ao derivar a chave AES de sessao."; return false;
        }
    }
    uint64_t totalDataSize = 0, totalOutputSize = 0;
    for (const BasicBlock& block : info.blocks) {
        const uint64_t data = block.dataSize, zeros = block.zeroSize;
        if (totalDataSize > std::numeric_limits<uint64_t>::max() - data) {
            error = "Overflow no tamanho dos dados."; return false;
        }
        if (data + zeros > std::numeric_limits<uint64_t>::max() - totalOutputSize) {
            error = "Overflow no tamanho final."; return false;
        }
        totalDataSize += data;
        totalOutputSize += data + zeros;
    }
    if (totalOutputSize != info.imageSize) {
        error = "O tamanho calculado dos blocos nao corresponde ao tamanho da imagem."; return false;
    }
    if (totalDataSize > std::numeric_limits<size_t>::max()) {
        error = "Dados armazenados excedem o limite do dispositivo."; return false;
    }
    if (!isRangeValid(fileSize, info.imageDataOffset, totalDataSize)) {
        error = "Os dados dos blocos ultrapassam o arquivo recebido."; return false;
    }
    if (info.encryptionType == 1) {
        for (const BasicBlock& block : info.blocks) {
            if (block.dataSize % 16 != 0) {
                error = "Um bloco possui tamanho incompativel com AES-CBC."; return false;
            }
        }
    }
    try { image.assign(info.imageSize, 0); }
    catch (...) { error = "Memoria insuficiente para reconstruir a imagem."; return false; }
    uint64_t sourceOffset = info.imageDataOffset, destinationOffset = 0;
    uint8_t iv[16] = {};
    for (const BasicBlock& block : info.blocks) {
        if (block.dataSize != 0) {
            const uint8_t* source = fileData + static_cast<size_t>(sourceOffset);
            uint8_t* destination = image.data() + static_cast<size_t>(destinationOffset);
            if (info.encryptionType == 1) {
                if (!aesCbcDecrypt(source, destination, block.dataSize, sessionKey, iv)) {
                    error = "Falha na descriptografia do bloco BASIC.";
                    image.clear(); return false;
                }
            } else {
                std::memcpy(destination, source, block.dataSize);
            }
        }
        sourceOffset += block.dataSize;
        destinationOffset += static_cast<uint64_t>(block.dataSize) + block.zeroSize;
    }
    if (destinationOffset != info.imageSize) {
        error = "O tamanho final reconstruido esta incorreto.";
        image.clear(); return false;
    }
    return true;
}

// ============================================================
// VALIDACAO PE
// ============================================================

struct PeSection {
    std::string name;
    uint32_t virtualSize = 0, virtualAddress = 0, rawSize = 0, rawOffset = 0;
    uint32_t characteristics = 0;
};
static std::string machineName(uint16_t machine) {
    switch (machine) {
        case 0x01F0: return "PowerPC";
        case 0x01F1: return "PowerPC com ponto flutuante";
        case 0x01F2: return "PowerPC Big Endian";
        case 0x8664: return "AMD64 / x86-64";
        case 0x014C: return "Intel x86";
        case 0xAA64: return "ARM64";
        default: return "Arquitetura desconhecida";
    }
}
static std::string sectionName(const uint8_t* data) {
    std::string name;
    for (int i = 0; i < 8 && data[i] != 0; ++i) name.push_back(static_cast<char>(data[i]));
    return name;
}
static bool isPowerPcMachine(uint16_t machine) {
    return machine == 0x01F0 || machine == 0x01F1 || machine == 0x01F2;
}
static bool validatePeImage(const std::vector<uint8_t>& image, std::string& details) {
    std::ostringstream report;
    if (image.size() < 0x40) { details = "Imagem pequena demais para validar o PE."; return false; }
    if (image[0] != 'M' || image[1] != 'Z') { details = "Assinatura MZ nao encontrada."; return false; }
    const uint32_t peOffset = readLE32(image.data() + 0x3C);
    if (!isRangeValid(image.size(), peOffset, 24)) { details = "Cabecalho PE/COFF fora dos limites da imagem."; return false; }
    const uint8_t* pe = image.data() + peOffset;
    if (pe[0] != 'P' || pe[1] != 'E' || pe[2] != 0 || pe[3] != 0) {
        details = "Assinatura PE invalida."; return false;
    }
    const uint8_t* coff = pe + 4;
    const uint16_t machine = readLE16(coff), sectionCount = readLE16(coff + 2);
    const uint32_t timestamp = readLE32(coff + 4);
    const uint16_t optionalHeaderSize = readLE16(coff + 16);
    const uint16_t characteristics = readLE16(coff + 18);
    if (sectionCount == 0 || sectionCount > 96) { details = "Quantidade de secoes PE invalida."; return false; }
    report << "Assinaturas DOS e PE: validas\n--- CABECALHO COFF ---\n";
    report << "Machine: " << hexValue(machine) << "\nArquitetura: " << machineName(machine)
           << "\nQuantidade de secoes: " << sectionCount << "\nTimestamp: " << hexValue(timestamp)
           << "\nOptional Header: " << optionalHeaderSize << " bytes\nCharacteristics: "
           << hexValue(characteristics) << "\n";
    if (!isPowerPcMachine(machine)) report << "AVISO: arquitetura diferente de PowerPC.\n";
    const uint64_t optionalOffset = static_cast<uint64_t>(peOffset) + 24;
    if (!isRangeValid(image.size(), optionalOffset, optionalHeaderSize)) {
        details = "Optional Header ultrapassa os limites da imagem."; return false;
    }
    if (optionalHeaderSize < 64) { details = "Optional Header pequeno demais."; return false; }
    const uint8_t* optional = image.data() + optionalOffset;
    const uint16_t optionalMagic = readLE16(optional);
    uint32_t entryPoint = 0;
    uint64_t imageBase = 0;
    if (optionalMagic == 0x010B) {
        if (optionalHeaderSize < 96) { details = "Optional Header PE32 incompleto."; return false; }
        entryPoint = readLE32(optional + 16); imageBase = readLE32(optional + 28);
        report << "\nFormato: PE32\n";
    } else if (optionalMagic == 0x020B) {
        if (optionalHeaderSize < 112) { details = "Optional Header PE32+ incompleto."; return false; }
        entryPoint = readLE32(optional + 16);
        imageBase = static_cast<uint64_t>(readLE32(optional + 24)) |
                    (static_cast<uint64_t>(readLE32(optional + 28)) << 32);
        report << "\nFormato: PE32+\n";
    } else { details = "Magic do Optional Header nao reconhecido."; return false; }
    const uint32_t sectionAlignment = readLE32(optional + 32), fileAlignment = readLE32(optional + 36);
    const uint32_t sizeOfImage = readLE32(optional + 56), sizeOfHeaders = readLE32(optional + 60);
    report << "Image Base: " << hexValue(static_cast<uint32_t>(imageBase))
           << "\nEntry Point: " << hexValue(entryPoint)
           << "\nSection Alignment: " << sectionAlignment << "\nFile Alignment: " << fileAlignment
           << "\nSize Of Image: " << sizeOfImage << "\nSize Of Headers: " << sizeOfHeaders << "\n";
    if (sectionAlignment == 0 || fileAlignment == 0) { details = "Alinhamento PE invalido."; return false; }
    if (sizeOfImage == 0 || sizeOfHeaders == 0) { details = "Tamanho de imagem ou cabecalhos invalido."; return false; }
    if (sizeOfHeaders > image.size()) { details = "Size Of Headers ultrapassa o arquivo."; return false; }
    if (sizeOfImage > image.size()) report << "AVISO: Size Of Image maior que o tamanho do arquivo reconstruido.\n";
    const uint64_t sectionTableOffset = optionalOffset + optionalHeaderSize;
    const uint64_t sectionTableSize = static_cast<uint64_t>(sectionCount) * 40;
    if (!isRangeValid(image.size(), sectionTableOffset, sectionTableSize)) {
        details = "Tabela de secoes incompleta."; return false;
    }
    report << "\n--- SECOES PE ---\n";
    std::vector<PeSection> sections;
    bool textFound = false, executableSectionFound = false;
    uint64_t totalRawSize = 0;
    for (uint16_t i = 0; i < sectionCount; ++i) {
        const uint64_t offset = sectionTableOffset + static_cast<uint64_t>(i) * 40;
        const uint8_t* section = image.data() + offset;
        PeSection item;
        item.name = sectionName(section);
        item.virtualSize = readLE32(section + 8);
        item.virtualAddress = readLE32(section + 12);
        item.rawSize = readLE32(section + 16);
        item.rawOffset = readLE32(section + 20);
        item.characteristics = readLE32(section + 36);
        report << "\nSecao " << (i + 1) << "\nNome: " << item.name
               << "\nVirtual Size: " << item.virtualSize
               << "\nVirtual Address: " << hexValue(item.virtualAddress)
               << "\nRaw Size: " << item.rawSize
               << "\nRaw Offset: " << hexValue(item.rawOffset)
               << "\nCharacteristics: " << hexValue(item.characteristics) << "\n";
        if (item.name == ".text") { textFound = true; report << "Identificada como secao de codigo.\n"; }
        const bool executable = (item.characteristics & 0x20000000) != 0;
        if (executable) { executableSectionFound = true; report << "Contem atributo EXECUTE.\n"; }
        if (item.rawSize != 0) {
            if (!isRangeValid(image.size(), item.rawOffset, item.rawSize)) {
                details = "A secao " + item.name + " ultrapassa os limites do arquivo."; return false;
            }
            totalRawSize += item.rawSize;
        }
        const uint64_t virtualExtent = std::max(item.virtualSize, item.rawSize);
        if (virtualExtent != 0) {
            const uint64_t virtualEnd = static_cast<uint64_t>(item.virtualAddress) + virtualExtent;
            if (virtualEnd > sizeOfImage) { details = "A secao " + item.name + " ultrapassa Size Of Image."; return false; }
        }
        sections.push_back(item);
    }
    bool entryPointValid = false;
    for (const PeSection& section : sections) {
        const uint64_t extent = std::max(section.virtualSize, section.rawSize);
        const uint64_t start = section.virtualAddress, end = start + extent;
        if (entryPoint >= start && entryPoint < end &&
            (section.characteristics & 0x20000000) != 0) { entryPointValid = true; break; }
    }
    report << "\n--- VALIDACAO DO ENTRY POINT ---\n";
    if (entryPoint == 0) report << "Entry Point nao definido.\n";
    else if (entryPointValid) report << "Entry Point localizado em secao executavel.\n";
    else report << "AVISO: Entry Point nao localizado em secao executavel.\n";
    report << "\n--- RESUMO PE ---\nTotal de secoes: " << sections.size()
           << "\nTotal Raw Size: " << totalRawSize << " bytes\nSecao .text: "
           << (textFound ? "encontrada" : "nao encontrada")
           << "\nSecao executavel: " << (executableSectionFound ? "encontrada" : "nao encontrada")
           << "\nArquitetura PowerPC: " << (isPowerPcMachine(machine) ? "reconhecida" : "nao confirmada") << "\n";
    if (!executableSectionFound) { details = report.str() + "\nErro: nenhuma secao executavel encontrada."; return false; }
    if (!isPowerPcMachine(machine)) { details = report.str() + "\nErro: arquitetura nao identificada como PowerPC."; return false; }
    details = "Validacao estrutural PE concluida.\n" + report.str();
    return true;
}

// ============================================================
// DECODIFICACAO POWERPC
// ============================================================

struct PpcHit {
    uint32_t rva = 0, instruction = 0, sectionIndex = 0;
    std::string type;
    uint64_t target = 0;
    bool hasTarget = false;
    uint32_t bo = 0, bi = 0;
};
static uint32_t readPpcInstruction(const uint8_t* data) { return readBE32(data); }
static uint32_t getPpcSpr(uint32_t instruction) {
    return ((instruction >> 16) & 0x1F) | ((instruction >> 6) & 0x3E0);
}
static bool isPpcMtctr(uint32_t instruction) {
    return (instruction >> 26) == 31 && ((instruction >> 1) & 0x3FF) == 467 &&
           getPpcSpr(instruction) == 9;
}
static bool isPpcBctr(uint32_t instruction) {
    return (instruction >> 26) == 19 && ((instruction >> 1) & 0x3FF) == 528 &&
           (instruction & 1) == 0;
}
static bool isPpcBctrl(uint32_t instruction) {
    return (instruction >> 26) == 19 && ((instruction >> 1) & 0x3FF) == 528 &&
           (instruction & 1) == 1;
}
static bool isPpcBlr(uint32_t instruction) { return instruction == 0x4E800020; }
static bool isPpcBclr(uint32_t instruction) {
    return (instruction >> 26) == 19 && ((instruction >> 1) & 0x3FF) == 16 &&
           (instruction & 1) == 0;
}
static bool isPpcBclrl(uint32_t instruction) {
    return (instruction >> 26) == 19 && ((instruction >> 1) & 0x3FF) == 16 &&
           (instruction & 1) == 1;
}
static int64_t signExtendPpc(uint32_t value, unsigned int bits) {
    const uint32_t signBit = 1U << (bits - 1);
    if (value & signBit) return static_cast<int64_t>(value) -
                                  (static_cast<int64_t>(1) << bits);
    return static_cast<int64_t>(value);
}
static std::string formatPpcAddress(uint64_t address) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex << std::setw(8)
        << std::setfill('0') << static_cast<uint32_t>(address);
    return out.str();
}

// O Xbox 360 usa enderecos PowerPC de 32 bits. A soma dos desvios
// deve preservar o wrap-around de 32 bits, inclusive em branches absolutos.
static uint64_t calculatePpcBranchTarget(uint32_t instruction, uint32_t rva,
                                         uint64_t imageBase, bool conditional) {
    const uint32_t encodedDisplacement = conditional
        ? ((instruction >> 2) & 0x3FFFu)
        : ((instruction >> 2) & 0x00FFFFFFu);
    const unsigned int displacementBits = conditional ? 14u : 24u;
    const int64_t signedDisplacement =
        signExtendPpc(encodedDisplacement, displacementBits) * 4;
    const uint32_t displacement = static_cast<uint32_t>(signedDisplacement);

    if (instruction & 0x2u) {
        // AA=1: destino absoluto, com LI/BD sign-extended e alinhado.
        return static_cast<uint32_t>(displacement);
    }

    const uint32_t currentAddress =
        static_cast<uint32_t>(static_cast<uint32_t>(imageBase) + rva);
    return static_cast<uint32_t>(currentAddress + displacement);
}

static bool parsePpcPe(const std::vector<uint8_t>& image, uint64_t& imageBase,
                       uint32_t& entryPoint, std::vector<PeSection>& sections,
                       uint16_t& machine, std::string& error) {
    if (image.size() < 0x40 || image[0] != 'M' || image[1] != 'Z') {
        error = "Imagem PE/MZ invalida."; return false;
    }
    const uint32_t peOffset = readLE32(image.data() + 0x3C);
    if (!isRangeValid(image.size(), peOffset, 24)) { error = "Cabecalho PE/COFF invalido."; return false; }
    const uint8_t* pe = image.data() + peOffset;
    if (pe[0] != 'P' || pe[1] != 'E' || pe[2] || pe[3]) { error = "Assinatura PE invalida."; return false; }
    const uint8_t* coff = pe + 4;
    machine = readLE16(coff);
    const uint16_t count = readLE16(coff + 2), optionalSize = readLE16(coff + 16);
    if (!isPowerPcMachine(machine)) { error = "A imagem nao e PowerPC."; return false; }
    if (!count || count > 96) { error = "Quantidade de secoes invalida."; return false; }
    const uint64_t optionalOffset = static_cast<uint64_t>(peOffset) + 24;
    if (!isRangeValid(image.size(), optionalOffset, optionalSize) || optionalSize < 64) {
        error = "Optional Header incompleto."; return false;
    }
    const uint8_t* optional = image.data() + optionalOffset;
    const uint16_t magic = readLE16(optional);
    if (magic == 0x010B) {
        if (optionalSize < 96) { error = "Optional Header PE32 incompleto."; return false; }
        imageBase = readLE32(optional + 28);
    } else if (magic == 0x020B) {
        if (optionalSize < 112) { error = "Optional Header PE32+ incompleto."; return false; }
        imageBase = static_cast<uint64_t>(readLE32(optional + 24)) |
                    (static_cast<uint64_t>(readLE32(optional + 28)) << 32);
    } else { error = "Formato PE nao reconhecido."; return false; }
    entryPoint = readLE32(optional + 16);
    const uint64_t table = optionalOffset + optionalSize;
    if (!isRangeValid(image.size(), table, static_cast<uint64_t>(count) * 40)) {
        error = "Tabela de secoes incompleta."; return false;
    }
    sections.clear();
    for (uint16_t i = 0; i < count; ++i) {
        const uint8_t* s = image.data() + table + static_cast<uint64_t>(i) * 40;
        PeSection item;
        item.name = sectionName(s);
        item.virtualSize = readLE32(s + 8);
        item.virtualAddress = readLE32(s + 12);
        item.rawSize = readLE32(s + 16);
        item.rawOffset = readLE32(s + 20);
        item.characteristics = readLE32(s + 36);
        if (item.rawSize && !isRangeValid(image.size(), item.rawOffset, item.rawSize)) {
            error = "Dados de uma secao ultrapassam a imagem."; return false;
        }
        sections.push_back(item);
    }
    return true;
}

static std::string analyzePowerPcImage(const std::vector<uint8_t>& image,
                                       size_t maxDetails = 0) {
    std::ostringstream report;
    report << "FIFA 15 - ANALISE ESTATICA POWERPC\n\n";
    uint64_t imageBase = 0;
    uint32_t entryPoint = 0;
    uint16_t machine = 0;
    std::vector<PeSection> sections;
    std::string error;
    if (!parsePpcPe(image, imageBase, entryPoint, sections, machine, error))
        return "Erro: " + error;
    report << "Arquitetura: " << machineName(machine) << "\nMachine: " << hexValue(machine)
           << "\nImage Base: " << formatPpcAddress(imageBase)
           << "\nEntry Point RVA: " << hexValue(entryPoint)
           << "\nQuantidade de secoes: " << sections.size() << "\n";
    uint64_t totalBytes = 0, totalInstructions = 0;
    uint64_t mtctr = 0, bctr = 0, bctrl = 0, bclr = 0, bclrl = 0, blr = 0;
    uint64_t b = 0, bl = 0, bc = 0, bcl = 0;
    std::vector<PpcHit> hits;
    hits.reserve(5000);
    for (size_t si = 0; si < sections.size(); ++si) {
        const PeSection& s = sections[si];
        if (!(s.characteristics & 0x20000000) || !s.rawSize) continue;
        report << "\nSecao: " << s.name << "\nRVA: " << hexValue(s.virtualAddress)
               << "\nRaw Offset: " << hexValue(s.rawOffset)
               << "\nRaw Size: " << s.rawSize << "\nVirtual Size: " << s.virtualSize << "\n";
        totalBytes += s.rawSize;
        const uint32_t count = s.rawSize / 4;
        totalInstructions += count;
        const uint8_t* code = image.data() + s.rawOffset;
        for (uint32_t n = 0; n < count; ++n) {
            const uint64_t rva64 = static_cast<uint64_t>(s.virtualAddress) + static_cast<uint64_t>(n) * 4;
            if (rva64 > UINT32_MAX) continue;
            const uint32_t rva = static_cast<uint32_t>(rva64);
            const uint32_t ins = readPpcInstruction(code + static_cast<size_t>(n) * 4);
            const uint32_t op = ins >> 26, xo = (ins >> 1) & 0x3FF, lk = ins & 1;
            PpcHit h; h.rva = rva; h.instruction = ins; h.sectionIndex = static_cast<uint32_t>(si);
            if (isPpcMtctr(ins)) { ++mtctr; h.type = "MTCTR"; }
            else if (isPpcBctr(ins)) { ++bctr; h.type = "BCTR"; }
            else if (isPpcBctrl(ins)) { ++bctrl; h.type = "BCTRL"; }
            else if (isPpcBlr(ins)) { ++blr; h.type = "BLR"; }
            else if (isPpcBclrl(ins)) { ++bclrl; h.type = "BCLRL"; h.bo = (ins >> 21) & 31; h.bi = (ins >> 16) & 31; }
            else if (isPpcBclr(ins)) { ++bclr; h.type = "BCLR"; h.bo = (ins >> 21) & 31; h.bi = (ins >> 16) & 31; }
            else if (op == 18) {
                if (lk) { ++bl; h.type = "BL"; } else { ++b; h.type = "B"; }
                h.target = calculatePpcBranchTarget(ins, rva, imageBase, false); h.hasTarget = true;
            } else if (op == 16) {
                h.bo = (ins >> 21) & 31; h.bi = (ins >> 16) & 31;
                if (lk) { ++bcl; h.type = "BCL"; } else { ++bc; h.type = "BC"; }
                h.target = calculatePpcBranchTarget(ins, rva, imageBase, true); h.hasTarget = true;
            }
            if (!h.type.empty()) hits.push_back(h);
        }
        if (s.rawSize % 4) report << "Bytes finais nao alinhados: " << (s.rawSize % 4) << "\n";
    }
    report << "\n=== RESULTADO DA VARREDURA ===\nBytes executaveis examinados: " << totalBytes
           << "\nInstrucoes de 32 bits examinadas: " << totalInstructions
           << "\n\n--- CONTAGEM ---\nMTCTR: " << mtctr << "\nBCTR: " << bctr
           << "\nBCTRL: " << bctrl << "\nBCLR: " << bclr << "\nBCLRL: " << bclrl
           << "\nBLR: " << blr << "\nB: " << b << "\nBL: " << bl
           << "\nBC: " << bc << "\nBCL: " << bcl
           << "\nTotal de ocorrencias reconhecidas: " << hits.size() << "\n";
    report << "\n=== OCORRENCIAS ENCONTRADAS ===\n";
    size_t shown = 0;
    for (const PpcHit& h : hits) {
        if (maxDetails && shown >= maxDetails) break;
        ++shown;
        report << "\nTipo: " << h.type << "\nRVA: " << hexValue(h.rva)
               << "\nEndereco virtual: " << formatPpcAddress(imageBase + h.rva)
               << "\nInstrucao: " << hexValue(h.instruction) << "\n";
        if (h.hasTarget) report << "Destino calculado: " << formatPpcAddress(h.target) << "\n";
        if (h.type == "BC" || h.type == "BCL" || h.type == "BCLR" || h.type == "BCLRL")
            report << "BO: " << h.bo << "\nBI: " << h.bi << "\n";
    }
    if (maxDetails && hits.size() > shown)
        report << "\nDetalhes limitados a " << shown << "; omitidos: " << (hits.size() - shown) << "\n";
    uint64_t pairs = 0;
    size_t shownPairs = 0;
    report << "\n=== POSSIVEIS PARES MTCTR + BCTR/BCTRL ===\n";
    for (size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].type != "MTCTR") continue;
        for (size_t j = i + 1; j < hits.size(); ++j) {
            if (hits[j].sectionIndex != hits[i].sectionIndex) break;
            if (hits[j].rva <= hits[i].rva) continue;
            const uint32_t distance = hits[j].rva - hits[i].rva;
            if (distance > 32) break;
            if (hits[j].type != "BCTR" && hits[j].type != "BCTRL") continue;
            ++pairs;
            if (maxDetails && shownPairs >= maxDetails) continue;
            ++shownPairs;
            report << "\nPar " << pairs << ": MTCTR " << hexValue(hits[i].rva)
                   << " -> " << hits[j].type << " " << hexValue(hits[j].rva)
                   << " (distancia " << distance << " bytes)\n";
        }
    }
    if (!pairs) report << "Nenhum par proximo encontrado.\n";
    report << "Total de possiveis pares: " << pairs << "\n";
    report << "\nLIMITACOES: varredura estatica; destinos nao provam codigo valido; "
           << "nao resolve jump tables nem fluxo de controle completo; nenhum PowerPC foi traduzido.\n";
    return report.str();
}

// ============================================================
// ANALISE HEURISTICA DE FUNCOES E BLOCOS BASICOS
// ============================================================

struct PpcExecutableSection {
    size_t index = 0;
    PeSection section;
    uint64_t virtualEnd = 0;
    uint64_t rawEnd = 0;
};
static bool isPpcTerminator(uint32_t ins) {
    return isPpcBlr(ins) || isPpcBclr(ins) || isPpcBclrl(ins) ||
           isPpcBctr(ins) || isPpcBctrl(ins) ||
           ((ins >> 26) == 18 && (ins & 1) == 0) ||
           ((ins >> 26) == 16 && (ins & 1) == 0);
}
static bool ppcIsConditionalBranch(uint32_t ins);

static std::string analyzePowerPcFunctions(const std::vector<uint8_t>& image,
                                           size_t maxDetails = 2000) {
    std::ostringstream out;
    uint64_t imageBase = 0;
    uint32_t entryPoint = 0;
    uint16_t machine = 0;
    std::vector<PeSection> sections;
    std::string error;
    if (!parsePpcPe(image, imageBase, entryPoint, sections, machine, error))
        return "Erro: " + error;

    std::vector<PpcExecutableSection> executable;
    std::set<uint32_t> functionCandidates;
    std::map<size_t, std::set<uint32_t> > leaders;
    uint64_t instructionCount = 0, branchTargets = 0;
    uint64_t directCalls = 0, conditionalCalls = 0, indirectCalls = 0;
    uint64_t returnInstructions = 0, indirectBranches = 0;
    uint64_t basicBlocks = 0;

    auto findSectionByRva = [&](uint32_t rva) -> int {
        for (size_t i = 0; i < executable.size(); ++i) {
            if (static_cast<uint64_t>(rva) >= executable[i].section.virtualAddress &&
                static_cast<uint64_t>(rva) < executable[i].virtualEnd)
                return static_cast<int>(i);
        }
        return -1;
    };

    for (size_t i = 0; i < sections.size(); ++i) {
        const PeSection& s = sections[i];
        if (!(s.characteristics & 0x20000000) || !s.rawSize) continue;
        PpcExecutableSection e;
        e.index = i;
        e.section = s;
        e.virtualEnd = static_cast<uint64_t>(s.virtualAddress) +
                       std::max(s.virtualSize, s.rawSize);
        e.rawEnd = static_cast<uint64_t>(s.rawOffset) + s.rawSize;
        if (e.virtualEnd > (1ULL << 32) ||
            !isRangeValid(image.size(), s.rawOffset, s.rawSize))
            continue;
        executable.push_back(e);
    }
    if (executable.empty()) return "Erro: nenhuma secao executavel valida encontrada.";

    for (size_t i = 0; i < executable.size(); ++i) {
        const PeSection& s = executable[i].section;
        leaders[i].insert(s.virtualAddress);
        const uint32_t count = s.rawSize / 4;
        instructionCount += count;
        const uint8_t* code = image.data() + s.rawOffset;
        for (uint32_t n = 0; n < count; ++n) {
            const uint64_t rva64 = static_cast<uint64_t>(s.virtualAddress) +
                                   static_cast<uint64_t>(n) * 4;
            if (rva64 > UINT32_MAX) break;
            const uint32_t rva = static_cast<uint32_t>(rva64);
            const uint32_t ins = readPpcInstruction(code + static_cast<size_t>(n) * 4);
            const uint32_t op = ins >> 26;
            const bool link = (ins & 1) != 0;
            const bool directUnconditional = op == 18 && !link;
            const bool directConditional = op == 16 && !link && ppcIsConditionalBranch(ins);
            const bool directCall = op == 18 && link;
            const bool conditionalCall = op == 16 && link;

            if (directCall) ++directCalls;
            if (conditionalCall) ++conditionalCalls;
            if (isPpcBctrl(ins) || isPpcBclrl(ins)) ++indirectCalls;
            if (isPpcBlr(ins) || isPpcBclr(ins) || isPpcBclrl(ins)) ++returnInstructions;
            if (isPpcBctr(ins) || isPpcBctrl(ins)) ++indirectBranches;

            if (directCall || conditionalCall || directUnconditional || directConditional) {
                const uint64_t target = calculatePpcBranchTarget(
                    ins, rva, imageBase, op == 16);
                const uint64_t targetRva64 = target >= imageBase ? target - imageBase : UINT64_MAX;
                if (targetRva64 <= UINT32_MAX) {
                    const uint32_t targetRva = static_cast<uint32_t>(targetRva64);
                    const int targetSection = findSectionByRva(targetRva);
                    if (targetSection >= 0) {
                        const PeSection& ts = executable[static_cast<size_t>(targetSection)].section;
                        const uint64_t delta = targetRva64 - ts.virtualAddress;
                        if ((delta & 3) == 0 && delta < ts.rawSize) {
                            leaders[static_cast<size_t>(targetSection)].insert(targetRva);
                            ++branchTargets;
                            if (directCall || conditionalCall)
                                functionCandidates.insert(targetRva);
                        }
                    }
                }
                const uint64_t nextRva = static_cast<uint64_t>(rva) + 4;
                if ((directCall || conditionalCall || directConditional) &&
                    nextRva < executable[i].virtualEnd && nextRva <= UINT32_MAX)
                    leaders[i].insert(static_cast<uint32_t>(nextRva));
            } else if (isPpcBlr(ins) || isPpcBclr(ins) || isPpcBclrl(ins) ||
                       isPpcBctr(ins) || isPpcBctrl(ins)) {
                const bool hasFallthrough =
                    isPpcBclrl(ins) ||
                    isPpcBctrl(ins) ||
                    ((isPpcBclr(ins) || isPpcBctr(ins)) &&
                     ppcIsConditionalBranch(ins));
                const uint64_t nextRva = static_cast<uint64_t>(rva) + 4;

                if (hasFallthrough &&
                    nextRva < executable[i].virtualEnd &&
                    nextRva <= UINT32_MAX) {
                    leaders[i].insert(static_cast<uint32_t>(nextRva));
                }
            }
        }
    }

    const int entrySection = findSectionByRva(entryPoint);
    bool entryValid = false;
    if (entryPoint != 0 && entrySection >= 0) {
        const PeSection& s = executable[static_cast<size_t>(entrySection)].section;
        const uint64_t delta = static_cast<uint64_t>(entryPoint) - s.virtualAddress;
        entryValid = (delta & 3) == 0 && delta < s.rawSize;
        if (entryValid) {
            functionCandidates.insert(entryPoint);
            leaders[static_cast<size_t>(entrySection)].insert(entryPoint);
        }
    }

    out << "FIFA 15 - ANALISE HEURISTICA DE FUNCOES POWERPC\n\n";
    out << "Machine: " << hexValue(machine) << " (" << machineName(machine) << ")\n";
    out << "Image Base: " << formatPpcAddress(imageBase) << "\n";
    out << "Entry Point RVA: " << hexValue(entryPoint) << "\n";
    out << "Entry Point em codigo executavel: " << (entryValid ? "sim" : "nao confirmado") << "\n";
    out << "Secoes executaveis analisadas: " << executable.size() << "\n";
    out << "Instrucoes de 32 bits examinadas: " << instructionCount << "\n";
    out << "Chamadas diretas BL: " << directCalls << "\n";
    out << "Chamadas condicionais BCL: " << conditionalCalls << "\n";
    out << "Chamadas indiretas BCTRL/BCLRL: " << indirectCalls << "\n";
    out << "Instrucoes de retorno/ramo via LR (BLR/BCLR/BCLRL): " << returnInstructions << "\n";
    out << "Desvios indiretos via CTR (BCTR/BCTRL): " << indirectBranches << "\n";
    out << "Destinos de desvios diretos alinhados em secoes executaveis: " << branchTargets << "\n";
    out << "Candidatos a inicio de funcao (Entry Point + destinos BL/BCL): "
        << functionCandidates.size() << "\n\n";
    out << "OBSERVACAO: candidatos nao sao funcoes comprovadas. O PowerPC nao possui "
        << "marcadores universais de inicio/fim de funcao; chamadas, tail calls, "
        << "jump tables e codigo inline podem confundir esta heuristica.\n";

    out << "\n=== CANDIDATOS A FUNCAO ===\n";
    size_t shownFunctions = 0;
    for (uint32_t rva : functionCandidates) {
        if (maxDetails && shownFunctions >= maxDetails) break;
        ++shownFunctions;
        out << "Candidato " << shownFunctions << ": RVA " << hexValue(rva)
            << " | VA " << formatPpcAddress(imageBase + rva);
        if (rva == entryPoint) out << " | Entry Point";
        out << "\n";
    }
    if (maxDetails && functionCandidates.size() > shownFunctions)
        out << "Candidatos omitidos: " << (functionCandidates.size() - shownFunctions) << "\n";

    out << "\n=== BLOCOS BASICOS APROXIMADOS ===\n";
    size_t shownBlocks = 0;
    for (size_t si = 0; si < executable.size(); ++si) {
        const PeSection& s = executable[si].section;
        std::vector<uint32_t> starts(leaders[si].begin(), leaders[si].end());
        starts.erase(std::remove_if(starts.begin(), starts.end(),
            [&](uint32_t rva) {
                const uint64_t d = static_cast<uint64_t>(rva) - s.virtualAddress;
                return rva < s.virtualAddress || (d & 3) || d >= s.rawSize;
            }), starts.end());
        for (size_t k = 0; k < starts.size(); ++k) {
            const uint32_t start = starts[k];
            const uint64_t delta = static_cast<uint64_t>(start) - s.virtualAddress;
            const uint64_t startOffset = delta;
            uint64_t endOffset = s.rawSize;
            if (k + 1 < starts.size())
                endOffset = static_cast<uint64_t>(starts[k + 1]) - s.virtualAddress;
            if (endOffset <= startOffset) continue;
            uint64_t lastInstructionOffset = endOffset >= 4 ? endOffset - 4 : startOffset;
            uint32_t lastInstruction = readPpcInstruction(image.data() + s.rawOffset +
                                                           static_cast<size_t>(lastInstructionOffset));
            // O bloco pode terminar antes do proximo leader por um desvio/retorno.
            uint64_t actualEnd = endOffset;
            for (uint64_t off = startOffset; off + 4 <= endOffset; off += 4) {
                const uint32_t ins = readPpcInstruction(image.data() + s.rawOffset +
                                                         static_cast<size_t>(off));
                if (isPpcTerminator(ins)) {
                    actualEnd = off + 4;
                    lastInstruction = ins;
                    break;
                }
            }
            if (actualEnd <= startOffset) continue;
            ++basicBlocks;
            if (maxDetails && shownBlocks >= maxDetails) continue;
            ++shownBlocks;
            out << "Bloco " << basicBlocks << ": " << hexValue(start)
                << " - " << hexValue(static_cast<uint32_t>(
                    static_cast<uint64_t>(s.virtualAddress) + actualEnd - 4))
                << " | " << ((actualEnd < endOffset) ? "terminado por desvio/retorno" :
                             "limite por leader/proxima regiao");
            if (isPpcBlr(lastInstruction)) out << " | termina em BLR";
            else if (isPpcBclr(lastInstruction) || isPpcBclrl(lastInstruction)) out << " | termina em BCLR";
            else if (isPpcBctr(lastInstruction) || isPpcBctrl(lastInstruction)) out << " | termina em CTR";
            else if ((lastInstruction >> 26) == 18) out << " | termina em B";
            else if ((lastInstruction >> 26) == 16) out << " | termina em BC";
            out << "\n";
        }
    }
    out << "\nTotal de blocos basicos aproximados: " << basicBlocks << "\n";
    if (maxDetails && basicBlocks > shownBlocks)
        out << "Blocos nao exibidos por limite de detalhes: " << (basicBlocks - shownBlocks) << "\n";
    out << "\n=== LIMITACOES ===\n";
    out << "Esta etapa nao descompila nem traduz instrucoes para C++.\n";
    out << "Nao recupera integralmente funcoes, prologos/epilogos, jump tables ou fluxo indireto.\n";
    out << "A identificacao de blocos e limites e aproximada e deve ser validada pelo XenonRecomp.\n";
    return out.str();
}

// ============================================================
// GRAFO DE FLUXO DE CONTROLE (CFG) E REFERENCIAS CRUZADAS
// ============================================================

struct PpcCfgBlock {
    uint32_t startRva = 0;
    uint32_t endRva = 0;
    size_t sectionIndex = 0;
    uint32_t lastInstruction = 0;
};

struct PpcCfgEdge {
    uint32_t sourceRva = 0;
    uint32_t targetRva = 0;
    std::string kind;
    bool targetValid = false;
    bool targetKnown = false;
};

static bool ppcIsConditionalBranch(uint32_t ins) {
    const uint32_t op = ins >> 26;

    if (op == 16 ||
        isPpcBclr(ins) ||
        isPpcBclrl(ins) ||
        isPpcBctr(ins) ||
        isPpcBctrl(ins)) {
        const uint32_t bo = (ins >> 21) & 31;
        return (bo & 0x14u) != 0x14u;
    }

    return false;
}

static bool ppcIsControlTransfer(uint32_t ins) {
    const uint32_t op = ins >> 26;
    return op == 16 || op == 18 ||
           isPpcBlr(ins) || isPpcBclr(ins) || isPpcBclrl(ins) ||
           isPpcBctr(ins) || isPpcBctrl(ins);
}

static std::string analyzePowerPcControlFlow(const std::vector<uint8_t>& image,
                                             size_t maxDetails = 3000) {
    uint64_t imageBase = 0;
    uint32_t entryPoint = 0;
    uint16_t machine = 0;
    std::vector<PeSection> sections;
    std::string error;
    if (!parsePpcPe(image, imageBase, entryPoint, sections, machine, error))
        return "Erro: " + error;

    std::vector<PpcExecutableSection> executable;
    std::vector<std::set<uint32_t> > leaders;
    auto findSectionByRva = [&](uint32_t rva) -> int {
        for (size_t i = 0; i < executable.size(); ++i) {
            const PeSection& sec = executable[i].section;
            const uint64_t delta = static_cast<uint64_t>(rva) - sec.virtualAddress;
            if (rva >= sec.virtualAddress && delta < sec.rawSize && (delta & 3) == 0)
                return static_cast<int>(i);
        }
        return -1;
    };

    for (size_t i = 0; i < sections.size(); ++i) {
        const PeSection& sec = sections[i];
        if (!(sec.characteristics & 0x20000000) || sec.rawSize < 4) continue;
        if (!isRangeValid(image.size(), sec.rawOffset, sec.rawSize)) continue;
        PpcExecutableSection item;
        item.index = i;
        item.section = sec;
        item.virtualEnd = static_cast<uint64_t>(sec.virtualAddress) + sec.rawSize;
        item.rawEnd = static_cast<uint64_t>(sec.rawOffset) + sec.rawSize;
        executable.push_back(item);
        leaders.emplace_back();
        leaders.back().insert(sec.virtualAddress);
    }
    if (executable.empty())
        return "Erro: nenhuma secao executavel valida encontrada.";

    uint64_t scannedInstructions = 0;
    uint64_t directBranches = 0, directCalls = 0, conditionalBranches = 0;
    uint64_t indirectBranches = 0, indirectCalls = 0, returns = 0;
    uint64_t unresolvedTargets = 0;

    // Primeira passagem: localizar leaders (inicios de blocos).
    for (size_t si = 0; si < executable.size(); ++si) {
        const PeSection& sec = executable[si].section;
        const uint32_t count = sec.rawSize / 4;
        const uint8_t* code = image.data() + sec.rawOffset;
        scannedInstructions += count;
        for (uint32_t n = 0; n < count; ++n) {
            const uint64_t rva64 = static_cast<uint64_t>(sec.virtualAddress) +
                                   static_cast<uint64_t>(n) * 4;
            if (rva64 > UINT32_MAX) break;
            const uint32_t rva = static_cast<uint32_t>(rva64);
            const uint32_t ins = readPpcInstruction(code + static_cast<size_t>(n) * 4);
            const uint32_t op = ins >> 26;
            const bool link = (ins & 1) != 0;
            const bool direct = op == 18 || op == 16;
            if (direct) {
                const uint64_t target = calculatePpcBranchTarget(ins, rva, imageBase, op == 16);
                uint64_t targetRva64 = UINT64_MAX;
                if (target >= imageBase) targetRva64 = target - imageBase;
                if (targetRva64 <= UINT32_MAX) {
                    const uint32_t targetRva = static_cast<uint32_t>(targetRva64);
                    const int targetSection = findSectionByRva(targetRva);
                    if (targetSection >= 0)
                        leaders[static_cast<size_t>(targetSection)].insert(targetRva);
                    else
                        ++unresolvedTargets;
                } else {
                    ++unresolvedTargets;
                }
                // BL/BCL retornam ao endereco seguinte; BC tambem pode seguir.
                if (link || (op == 16 && ppcIsConditionalBranch(ins))) {
                    const uint64_t next = rva64 + 4;
                    if (next < executable[si].virtualEnd && next <= UINT32_MAX)
                        leaders[si].insert(static_cast<uint32_t>(next));
                }
            } else if (ppcIsControlTransfer(ins)) {
                const bool hasFallthrough =
                    isPpcBctrl(ins) ||
                    isPpcBclrl(ins) ||
                    ((isPpcBclr(ins) || isPpcBctr(ins)) &&
                     ppcIsConditionalBranch(ins));
                const uint64_t next = rva64 + 4;

                if (hasFallthrough &&
                    next < executable[si].virtualEnd &&
                    next <= UINT32_MAX) {
                    leaders[si].insert(static_cast<uint32_t>(next));
                }
            }
        }
    }

    if (entryPoint != 0) {
        const int epSection = findSectionByRva(entryPoint);
        if (epSection >= 0) leaders[static_cast<size_t>(epSection)].insert(entryPoint);
    }

    // Materializar blocos a partir dos leaders, parando no primeiro terminador.
    std::vector<PpcCfgBlock> blocks;
    std::map<uint32_t, size_t> blockByStart;
    for (size_t si = 0; si < executable.size(); ++si) {
        const PeSection& sec = executable[si].section;
        std::vector<uint32_t> starts(leaders[si].begin(), leaders[si].end());
        for (size_t k = 0; k < starts.size(); ++k) {
            const uint32_t start = starts[k];
            if (start < sec.virtualAddress) continue;
            const uint64_t startDelta = static_cast<uint64_t>(start) - sec.virtualAddress;
            if ((startDelta & 3) || startDelta >= sec.rawSize) continue;
            uint64_t limit = sec.rawSize;
            if (k + 1 < starts.size()) {
                const uint64_t nextDelta = static_cast<uint64_t>(starts[k + 1]) - sec.virtualAddress;
                if (nextDelta > startDelta) limit = std::min(limit, nextDelta);
            }
            uint64_t end = startDelta;
            uint32_t last = 0;
            while (end + 4 <= limit) {
                last = readPpcInstruction(image.data() + sec.rawOffset +
                                          static_cast<size_t>(end));
                end += 4;
                if (ppcIsControlTransfer(last)) break;
            }
            if (end <= startDelta) continue;
            PpcCfgBlock block;
            block.startRva = start;
            block.endRva = static_cast<uint32_t>(
                static_cast<uint64_t>(sec.virtualAddress) + end - 4);
            block.sectionIndex = si;
            block.lastInstruction = last;
            blockByStart[block.startRva] = blocks.size();
            blocks.push_back(block);
        }
    }

    std::vector<PpcCfgEdge> edges;
    auto addEdge = [&](uint32_t source, uint64_t target, const std::string& kind) {
        PpcCfgEdge edge;
        edge.sourceRva = source;
        edge.kind = kind;

        if (target <= UINT32_MAX) {
            edge.targetKnown = true;
            edge.targetRva = static_cast<uint32_t>(target);
            edge.targetValid =
                blockByStart.find(edge.targetRva) != blockByStart.end();
        }

        edges.push_back(edge);
    };

    // Segunda passagem: criar arestas explicitas entre blocos.
    for (const PpcCfgBlock& block : blocks) {
        const PeSection& sec = executable[block.sectionIndex].section;
        const uint64_t offset = static_cast<uint64_t>(block.endRva) - sec.virtualAddress;
        const uint32_t ins = readPpcInstruction(image.data() + sec.rawOffset +
                                                static_cast<size_t>(offset));
        const uint32_t op = ins >> 26;
        const bool link = (ins & 1) != 0;
        const uint64_t nextRva = static_cast<uint64_t>(block.endRva) + 4;
        const bool hasNext = nextRva <= UINT32_MAX &&
                             blockByStart.find(static_cast<uint32_t>(nextRva)) != blockByStart.end();

        if (op == 18 || op == 16) {
            const uint64_t target = calculatePpcBranchTarget(ins, block.endRva,
                                                             imageBase, op == 16);
            uint64_t targetRva = UINT64_MAX;
            if (target >= imageBase) targetRva = target - imageBase;
            const int targetSection = targetRva <= UINT32_MAX
                ? findSectionByRva(static_cast<uint32_t>(targetRva)) : -1;

            if (op == 18 && !link) {
                ++directBranches;
                addEdge(block.endRva, targetRva <= UINT32_MAX ? targetRva : UINT64_MAX, "branch");
            } else if (op == 18 && link) {
                ++directCalls;
                addEdge(block.endRva, targetRva <= UINT32_MAX ? targetRva : UINT64_MAX, "call");
                if (hasNext) addEdge(block.endRva, nextRva, "fallthrough");
            } else if (op == 16 && !link) {
                const bool conditional = ppcIsConditionalBranch(ins);
                if (conditional) {
                    ++conditionalBranches;
                    addEdge(block.endRva,
                            targetRva <= UINT32_MAX ? targetRva : UINT64_MAX,
                            "conditional-taken");
                    if (hasNext) addEdge(block.endRva, nextRva, "fallthrough");
                } else {
                    ++directBranches;
                    addEdge(block.endRva,
                            targetRva <= UINT32_MAX ? targetRva : UINT64_MAX,
                            "branch");
                }
            } else {
                ++directCalls;
                const bool conditional = ppcIsConditionalBranch(ins);
                addEdge(block.endRva,
                        targetRva <= UINT32_MAX ? targetRva : UINT64_MAX,
                        conditional ? "conditional-call" : "call");
                if (hasNext) addEdge(block.endRva, nextRva, "fallthrough");
            }
        } else if (isPpcBctrl(ins) || isPpcBclrl(ins)) {
            ++indirectCalls;
            addEdge(block.endRva, UINT64_MAX, "indirect-call-unresolved");
            // Instrucoes com link podem retornar ao endereco seguinte.
            if (hasNext) addEdge(block.endRva, nextRva, "fallthrough");
        } else if (isPpcBctr(ins)) {
            ++indirectBranches;
            addEdge(block.endRva, UINT64_MAX, "indirect-branch-unresolved");
            if (ppcIsConditionalBranch(ins) && hasNext)
                addEdge(block.endRva, nextRva, "fallthrough");
        } else if (isPpcBlr(ins) || isPpcBclr(ins)) {
            ++returns;
            addEdge(block.endRva, UINT64_MAX, "return-via-LR");
            if (isPpcBclr(ins) && ppcIsConditionalBranch(ins) && hasNext)
                addEdge(block.endRva, nextRva, "fallthrough");
        } else if (hasNext) {
            addEdge(block.endRva, nextRva, "fallthrough");
        }
    }

    std::map<std::string, uint64_t> edgeCounts;
    for (const PpcCfgEdge& edge : edges) ++edgeCounts[edge.kind];

    std::ostringstream out;
    out << "FIFA 15 - GRAFO DE FLUXO DE CONTROLE POWERPC (CFG)\n\n";
    out << "Machine: " << hexValue(machine) << " (" << machineName(machine) << ")\n";
    out << "Image Base: " << formatPpcAddress(imageBase) << "\n";
    out << "Entry Point RVA: " << hexValue(entryPoint) << "\n";
    out << "Instrucoes examinadas: " << scannedInstructions << "\n";
    out << "Secoes executaveis: " << executable.size() << "\n";
    out << "Blocos basicos construidos: " << blocks.size() << "\n";
    out << "Arestas do CFG: " << edges.size() << "\n\n";
    out << "=== CONTAGEM DE TRANSFERENCIAS ===\n";
    out << "Desvios diretos B: " << directBranches << "\n";
    out << "Chamadas diretas BL/BCL: " << directCalls << "\n";
    out << "Desvios condicionais BC: " << conditionalBranches << "\n";
    out << "Chamadas indiretas BCTRL/BCLRL: " << indirectCalls << "\n";
    out << "Desvios indiretos BCTR: " << indirectBranches << "\n";
    out << "Retornos via LR: " << returns << "\n";
    out << "Destinos diretos fora de secoes executaveis/alinhadas: "
        << unresolvedTargets << "\n\n";

    out << "=== ARESTAS POR TIPO ===\n";
    for (const auto& item : edgeCounts)
        out << item.first << ": " << item.second << "\n";

    out << "\n=== BLOCOS BASICOS ===\n";
    const size_t blockLimit = maxDetails ? std::min(maxDetails, blocks.size()) : blocks.size();
    for (size_t i = 0; i < blockLimit; ++i) {
        const PpcCfgBlock& b = blocks[i];
        out << "BB" << i << ": RVA " << hexValue(b.startRva)
            << " - " << hexValue(b.endRva)
            << " | ultima instrucao " << hexValue(b.lastInstruction);
        if (b.startRva == entryPoint) out << " | ENTRY POINT";
        out << "\n";
    }
    if (blocks.size() > blockLimit)
        out << "Blocos omitidos por limite de detalhes: " << (blocks.size() - blockLimit) << "\n";

    out << "\n=== ARESTAS / REFERENCIAS CRUZADAS ===\n";
    const size_t edgeLimit = maxDetails ? std::min(maxDetails, edges.size()) : edges.size();
    for (size_t i = 0; i < edgeLimit; ++i) {
        const PpcCfgEdge& e = edges[i];
        out << hexValue(e.sourceRva) << " --" << e.kind << "--> ";
        if (!e.targetKnown)
            out << "DESTINO DINAMICO/NAO RESOLVIDO";
        else if (e.targetValid)
            out << hexValue(e.targetRva);
        else
            out << "DESTINO FORA DO CFG " << hexValue(e.targetRva);
        out << "\n";
    }
    if (edges.size() > edgeLimit)
        out << "Arestas omitidas por limite de detalhes: " << (edges.size() - edgeLimit) << "\n";

    out << "\n=== LIMITACOES ===\n";
    out << "CFG estatico aproximado; destinos diretos sao mapeados somente quando "
        << "caem em blocos identificados de secoes executaveis.\n";
    out << "BCTR/BCTRL e retornos via LR permanecem sem destino concreto sem analise "
        << "de registradores, CTR/LR, tabelas de saltos e fluxo de dados.\n";
    out << "BO/BI de BC/BCLR ainda nao foram modelados integralmente; "
        << "nenhuma instrucao foi traduzida para C++ nesta etapa.\n";
    return out.str();
}

// ============================================================
// DESCRICOES XEX
// ============================================================

static const char* describeEncryption(uint16_t type) {
    switch (type) {
        case 0: return "NONE - sem criptografia";
        case 1: return "NORMAL - AES";
        default: return "Tipo desconhecido";
    }
}
static const char* describeCompression(uint16_t type) {
    switch (type) {
        case 0: return "NONE - sem compressao";
        case 1: return "BASIC - blocos e preenchimento zero";
        case 2: return "NORMAL - LZX";
        case 3: return "DELTA - diferencial";
        default: return "Tipo desconhecido";
    }
}
static const char* describeSectionType(uint32_t type) {
    switch (type) {
        case 1: return "Codigo";
        case 2: return "Dados";
        case 3: return "Dados somente leitura";
        default: return "Tipo nao identificado";
    }
}
static const char* describeRegion(uint32_t region) {
    switch (region) {
        case 0xFF: return "NTSC-U";
        case 0xFE: return "NTSC-J";
        case 0xFD: return "PAL";
        default: return "Nao identificada";
    }
}

// ============================================================
// JNI: ANALISE DO CABECALHO XEX2
// ============================================================

extern "C" JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzeHeader(JNIEnv* env, jobject, jbyteArray input) {
    if (!input) return env->NewStringUTF("Erro: arquivo nao recebido.");
    const jsize inputSize = env->GetArrayLength(input);
    if (inputSize < 24) return env->NewStringUTF("Erro: arquivo muito pequeno para um cabecalho XEX.");
    jbyte* bytes = env->GetByteArrayElements(input, nullptr);
    if (!bytes) return env->NewStringUTF("Erro: nao foi possivel acessar os dados.");
    const uint8_t* data = reinterpret_cast<const uint8_t*>(bytes);
    const size_t size = static_cast<size_t>(inputSize);
    std::ostringstream report;
    if (readBE32(data) != 0x58455832) {
        env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
        return env->NewStringUTF("Formato invalido: assinatura XEX2 nao encontrada.");
    }
    const uint32_t moduleFlags = readBE32(data + 4), imageDataOffset = readBE32(data + 8);
    const uint32_t reserved = readBE32(data + 12), securityOffset = readBE32(data + 16);
    const uint32_t optionalCount = readBE32(data + 20);
    report << "FIFA 15 - Analisador XEX2\n\nFormato: Xbox 360 XEX2\nBytes recebidos: "
           << size << "\n\n=== CABECALHO PRINCIPAL ===\nAssinatura: XEX2\nFlags: "
           << hexValue(moduleFlags) << "\nOffset PE/imagem: " << hexValue(imageDataOffset)
           << "\nReservado: " << hexValue(reserved) << "\nOffset de seguranca: "
           << hexValue(securityOffset) << "\nCabecalhos opcionais: " << optionalCount << "\n";
    const uint64_t tableEnd = 24ULL + static_cast<uint64_t>(optionalCount) * 8ULL;
    const bool optionalValid = optionalCount <= 8192 && tableEnd <= size;
    report << "\n=== CABECALHOS OPCIONAIS ===\n";
    if (!optionalValid) report << "Tabela incompleta ou invalida.\n";
    else {
        for (uint32_t i = 0; i < optionalCount; ++i) {
            const size_t entry = 24 + i * 8;
            const uint32_t key = readBE32(data + entry), value = readBE32(data + entry + 4);
            const uint32_t headerId = key >> 8, sizeClass = key & 0xFF;
            report << "\nEntrada " << (i + 1) << "\nChave: " << hexValue(key)
                   << "\nID: " << hexValue(headerId) << "\nClasse: " << hexValue(sizeClass)
                   << "\nValor/offset: " << hexValue(value) << "\n";
            if (sizeClass == 0 || sizeClass == 1) { report << "Valor inline: " << hexValue(value) << "\n"; continue; }
            uint64_t structureSize = 0;
            if (sizeClass == 0xFF) {
                if (!isRangeValid(size, value, 4)) { report << "Estrutura fora do arquivo.\n"; continue; }
                structureSize = readBE32(data + value);
            } else structureSize = static_cast<uint64_t>(sizeClass) * 4ULL;
            if (!structureSize || !isRangeValid(size, value, structureSize)) {
                report << "Estrutura incompleta.\n"; continue;
            }
            const size_t preview = static_cast<size_t>(std::min<uint64_t>(structureSize, 32));
            report << "Tamanho: " << structureSize << " bytes\nPrevia: "
                   << hexPreview(data + value, preview) << "\n";
        }
    }
    XexInfo info;
    info.imageDataOffset = imageDataOffset;
    info.securityOffset = securityOffset;
    report << "\n=== ESTRUTURA DE SEGURANCA ===\n";
    const bool securityValid = isRangeValid(size, securityOffset, 0x184);
    if (securityValid) {
        const size_t sec = securityOffset;
        const uint32_t securityHeaderSize = readBE32(data + sec);
        info.imageSize = readBE32(data + sec + 4);
        const uint32_t imageFlags = readBE32(data + sec + 0x10C);
        const uint32_t loadAddress = readBE32(data + sec + 0x110);
        const uint32_t importCount = readBE32(data + sec + 0x128);
        const uint32_t region = readBE32(data + sec + 0x178);
        const uint32_t allowedMedia = readBE32(data + sec + 0x17C);
        info.pageCount = readBE32(data + sec + 0x180);
        report << "Tamanho do cabecalho de seguranca: " << hexValue(securityHeaderSize)
               << "\nTamanho da imagem: " << info.imageSize
               << " bytes\nEndereco de carregamento: " << hexValue(loadAddress)
               << "\nQuantidade de imports: " << importCount
               << "\nRegiao: " << hexValue(region) << " - " << describeRegion(region)
               << "\nFlags da imagem: " << hexValue(imageFlags)
               << "\nMidias permitidas: " << hexValue(allowedMedia)
               << "\nDescritores de pagina: " << info.pageCount
               << "\n\nChave AES armazenada: " << hexPreview(data + sec + 0x150, 16) << "\n";
        const uint64_t descriptorOffset = static_cast<uint64_t>(securityOffset) + 0x184;
        const uint64_t descriptorSize = static_cast<uint64_t>(info.pageCount) * 0x18;
        if (info.pageCount && isRangeValid(size, descriptorOffset, descriptorSize)) {
            const uint32_t shown = std::min<uint32_t>(info.pageCount, 16);
            report << "\n--- DESCRITORES DE PAGINA ---\n";
            for (uint32_t i = 0; i < shown; ++i) {
                const size_t offset = static_cast<size_t>(descriptorOffset + i * 0x18);
                const uint32_t value = readBE32(data + offset);
                const uint32_t sectionType = value & 0x0F, pages = value >> 4;
                report << "Descritor " << (i + 1) << "\nTipo: " << sectionType
                       << " - " << describeSectionType(sectionType) << "\nPaginas: " << pages
                       << "\nHash: " << hexPreview(data + offset + 4, 20) << "\n\n";
            }
            if (info.pageCount > shown) report << "Exibidos apenas os primeiros " << shown << " descritores.\n";
        } else report << "Tabela de descritores incompleta.\n";
    } else report << "Cabecalho de seguranca incompleto.\n";

    report << "\n=== FORMATO DO ARQUIVO ===\n";
    const bool formatFound = optionalValid && findFileFormat(data, size, optionalCount, info);
    if (formatFound) {
        report << "FILE_FORMAT encontrado.\nOffset: " << hexValue(info.fileFormatOffset)
               << "\nTamanho: " << info.fileFormatSize
               << " bytes\nCriptografia: " << info.encryptionType << " - "
               << describeEncryption(info.encryptionType) << "\nCompressao: "
               << info.compressionType << " - " << describeCompression(info.compressionType) << "\n";
        if (info.compressionType == 1) {
            uint64_t totalData = 0, totalZero = 0, totalOutput = 0;
            report << "\n--- BLOCOS BASIC ---\n";
            for (size_t i = 0; i < info.blocks.size(); ++i) {
                const BasicBlock& block = info.blocks[i];
                totalData += block.dataSize; totalZero += block.zeroSize;
                totalOutput += static_cast<uint64_t>(block.dataSize) + block.zeroSize;
                report << "\nBloco " << (i + 1) << "\nData size: " << block.dataSize
                       << "\nZero size: " << block.zeroSize << "\n";
            }
            report << "\nTotal armazenado: " << totalData << " bytes\nTotal de zeros: "
                   << totalZero << " bytes\nSaida calculada: " << totalOutput
                   << " bytes\nImagem declarada: " << info.imageSize
                   << " bytes\nResultado: " << (totalOutput == info.imageSize ? "tamanhos iguais" : "tamanhos diferentes") << "\n";
        }
    } else report << "FILE_FORMAT nao encontrado ou incompleto.\n";

    report << "\n=== RECONSTRUCAO DA IMAGEM ===\n";
    if (!securityValid) report << "Nao executada: estrutura de seguranca invalida.\n";
    else if (!formatFound) report << "Nao executada: FILE_FORMAT indisponivel.\n";
    else if (info.compressionType != 1) report << "Nao executada: esta etapa suporta apenas BASIC.\n";
    else if (info.encryptionType > 1) report << "Nao executada: criptografia nao suportada.\n";
    else {
        std::vector<uint8_t> reconstructed;
        std::string error;
        if (!reconstructBasicImage(data, size, info, reconstructed, error)) report << "Falha: " << error << "\n";
        else {
            report << "Descriptografia AES: concluida.\nReconstrucao BASIC: concluida.\nTamanho reconstruido: "
                   << reconstructed.size() << " bytes\n";
            std::string peDetails;
            const bool peValid = validatePeImage(reconstructed, peDetails);
            report << "\n--- VALIDACAO PE ---\n" << peDetails << "\n";
            report << "Resultado: " << (peValid ? "validacao estrutural PE concluida." :
                       "imagem reconstruida, mas PE nao validado.") << "\n";
        }
    }
    report << "\n=== DADOS DA IMAGEM ===\nOffset: " << hexValue(imageDataOffset) << "\n";
    if (imageDataOffset < size) report << "Bytes disponiveis: " << (size - imageDataOffset) << "\n";
    else report << "Offset fora dos dados recebidos.\n";
    report << "\n=== RESULTADO ===\nCabecalho XEX2 reconhecido.\nTabela opcional: "
           << (optionalValid ? "completa" : "incompleta")
           << "\nAnalise de metadados concluida.\nReconstrucao BASIC AES: implementada.\n"
           << "Validacao estrutural PE: implementada.\nAnalise estatica PowerPC: disponivel em funcao JNI separada.\n"
           << "Analise heuristica de funcoes/blocos: disponivel em funcao JNI separada.\n"
           << "LZX e DELTA: ainda nao implementados.\nXenonRecomp: ainda nao executado.\n\n"
           << "AVISO:\nA imagem reconstruida ainda nao e um jogo Android.\n"
           << "A traducao PowerPC e o ambiente de execucao Xbox ainda precisam ser implementados.\n";
    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
    const std::string result = report.str();
    return env->NewStringUTF(result.c_str());
}

// ============================================================
// JNI: ANALISE POWERPC
// ============================================================

extern "C" JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzePowerPcImage(JNIEnv* env, jobject, jbyteArray input) {
    if (!input) return env->NewStringUTF("Erro: imagem PE nao recebida.");
    const jsize inputSize = env->GetArrayLength(input);
    if (inputSize <= 0 || inputSize > 128 * 1024 * 1024)
        return env->NewStringUTF("Erro: tamanho da imagem invalido.");
    jbyte* bytes = env->GetByteArrayElements(input, nullptr);
    if (!bytes) return env->NewStringUTF("Erro: memoria JNI indisponivel.");
    std::string result;
    try {
        std::vector<uint8_t> image(reinterpret_cast<uint8_t*>(bytes),
                                   reinterpret_cast<uint8_t*>(bytes) + inputSize);
        result = analyzePowerPcImage(image, 3000);
    } catch (const std::exception& e) {
        result = std::string("Erro na analise PowerPC: ") + e.what();
    } catch (...) { result = "Erro inesperado durante a analise PowerPC."; }
    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
    return env->NewStringUTF(result.c_str());
}

// ============================================================
// JNI: ANALISE HEURISTICA DE FUNCOES POWERPC
// ============================================================

extern "C" JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzePowerPcFunctions(JNIEnv* env, jobject, jbyteArray input) {
    if (!input) return env->NewStringUTF("Erro: imagem PE nao recebida.");
    const jsize inputSize = env->GetArrayLength(input);
    if (inputSize <= 0 || inputSize > 128 * 1024 * 1024)
        return env->NewStringUTF("Erro: tamanho da imagem invalido.");
    jbyte* bytes = env->GetByteArrayElements(input, nullptr);
    if (!bytes) return env->NewStringUTF("Erro: memoria JNI indisponivel.");
    std::string result;
    try {
        std::vector<uint8_t> image(reinterpret_cast<uint8_t*>(bytes),
                                   reinterpret_cast<uint8_t*>(bytes) + inputSize);
        result = analyzePowerPcFunctions(image, 2000);
    } catch (const std::exception& e) {
        result = std::string("Erro na analise de funcoes PowerPC: ") + e.what();
    } catch (...) { result = "Erro inesperado durante a analise de funcoes PowerPC."; }
    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
    return env->NewStringUTF(result.c_str());
}

// ============================================================
// JNI: GRAFO DE FLUXO DE CONTROLE POWERPC
// ============================================================

extern "C" JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzePowerPcControlFlow(
        JNIEnv* env, jobject, jbyteArray input) {
    if (!input) return env->NewStringUTF("Erro: imagem PE nao recebida.");
    const jsize inputSize = env->GetArrayLength(input);
    if (inputSize <= 0 || inputSize > 128 * 1024 * 1024)
        return env->NewStringUTF("Erro: tamanho da imagem invalido.");
    jbyte* bytes = env->GetByteArrayElements(input, nullptr);
    if (!bytes) return env->NewStringUTF("Erro: memoria JNI indisponivel.");
    std::string result;
    try {
        std::vector<uint8_t> image(reinterpret_cast<uint8_t*>(bytes),
                                   reinterpret_cast<uint8_t*>(bytes) + inputSize);
        result = analyzePowerPcControlFlow(image, 3000);
    } catch (const std::exception& e) {
        result = std::string("Erro na analise CFG PowerPC: ") + e.what();
    } catch (...) {
        result = "Erro inesperado durante a analise CFG PowerPC.";
    }
    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
    return env->NewStringUTF(result.c_str());
}

// ============================================================
// JNI: RECONSTRUIR E DEVOLVER A IMAGEM PE
// ============================================================

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_fifa15_android_MainActivity_reconstructImage(JNIEnv* env, jobject, jbyteArray input) {
    if (!input) return nullptr;
    const jsize inputSize = env->GetArrayLength(input);
    if (inputSize < 24) return nullptr;
    jbyte* bytes = env->GetByteArrayElements(input, nullptr);
    if (!bytes) return nullptr;
    jbyteArray result = nullptr;
    try {
        const uint8_t* data = reinterpret_cast<const uint8_t*>(bytes);
        const size_t size = static_cast<size_t>(inputSize);
        if (readBE32(data) != 0x58455832) throw std::runtime_error("Assinatura XEX2 invalida.");
        const uint32_t imageDataOffset = readBE32(data + 8);
        const uint32_t securityOffset = readBE32(data + 16);
        const uint32_t optionalCount = readBE32(data + 20);
        if (optionalCount > 8192) throw std::runtime_error("Quantidade de cabecalhos opcionais invalida.");
        if (!isRangeValid(size, securityOffset, 0x184)) throw std::runtime_error("Cabecalho de seguranca incompleto.");
        XexInfo info;
        info.imageDataOffset = imageDataOffset; info.securityOffset = securityOffset;
        const size_t security = securityOffset;
        info.imageSize = readBE32(data + security + 4);
        info.pageCount = readBE32(data + security + 0x180);
        if (!findFileFormat(data, size, optionalCount, info))
            throw std::runtime_error("FILE_FORMAT nao encontrado ou invalido.");
        if (info.compressionType != 1) throw std::runtime_error("Este arquivo nao usa compressao BASIC.");
        if (info.encryptionType > 1) throw std::runtime_error("Tipo de criptografia nao suportado.");
        std::vector<uint8_t> reconstructed;
        std::string error;
        if (!reconstructBasicImage(data, size, info, reconstructed, error))
            throw std::runtime_error(error);
        std::string peDetails;
        if (!validatePeImage(reconstructed, peDetails))
            throw std::runtime_error(std::string("Imagem reconstruida, mas PE nao validado: ") + peDetails);
        if (reconstructed.size() > static_cast<size_t>(std::numeric_limits<jsize>::max()))
            throw std::runtime_error("Imagem grande demais para retornar ao Android.");
        result = env->NewByteArray(static_cast<jsize>(reconstructed.size()));
        if (!result) throw std::runtime_error("Nao foi possivel alocar o array JNI.");
        env->SetByteArrayRegion(result, 0, static_cast<jsize>(reconstructed.size()),
                                reinterpret_cast<const jbyte*>(reconstructed.data()));
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            env->DeleteLocalRef(result);
            result = nullptr;
        }
    } catch (...) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        result = nullptr;
    }
    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
    return result;
}
