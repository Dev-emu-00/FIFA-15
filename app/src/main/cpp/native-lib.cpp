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

// ============================================================
// LEITURA DE VALORES
// ============================================================

static uint16_t readBE16(const uint8_t* p) {
    return (static_cast<uint16_t>(p[0]) << 8) |
           static_cast<uint16_t>(p[1]);
}

static uint32_t readBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

static uint16_t readLE16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) |
           (static_cast<uint16_t>(p[1]) << 8);
}

static uint32_t readLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

static std::string hexValue(uint32_t value) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex
        << std::setw(8) << std::setfill('0') << value;
    return out.str();
}

static bool isRangeValid(
    size_t totalSize,
    uint64_t offset,
    uint64_t length
) {
    return offset <= totalSize &&
           length <= static_cast<uint64_t>(totalSize) - offset;
}

static std::string hexPreview(
    const uint8_t* data,
    size_t size
) {
    std::ostringstream out;

    for (size_t i = 0; i < size; ++i) {
        if (i != 0) out << " ";

        out << std::uppercase << std::hex
            << std::setw(2) << std::setfill('0')
            << static_cast<unsigned int>(data[i]);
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
    return static_cast<uint8_t>(
        (value << count) | (value >> (8 - count))
    );
}

static uint8_t gfPower(uint8_t value, unsigned int exponent) {
    uint8_t result = 1;

    while (exponent != 0) {
        if (exponent & 1) {
            result = gfMultiply(result, value);
        }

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

            const uint8_t inverse =
                value == 0 ? 0 : gfPower(value, 254);

            const uint8_t substituted =
                inverse ^
                rotateByte(inverse, 1) ^
                rotateByte(inverse, 2) ^
                rotateByte(inverse, 3) ^
                rotateByte(inverse, 4) ^
                0x63;

            sbox[i] = substituted;
            inverseSbox[substituted] = value;
        }
    }
};

static const AesTables& getAesTables() {
    static const AesTables tables;
    return tables;
}

static void aesExpandKey(
    const uint8_t key[16],
    uint8_t expanded[176]
) {
    const AesTables& tables = getAesTables();

    for (int i = 0; i < 16; ++i) {
        expanded[i] = key[i];
    }

    uint8_t rcon = 1;
    int generated = 16;
    uint8_t temp[4];

    while (generated < 176) {
        for (int i = 0; i < 4; ++i) {
            temp[i] = expanded[generated - 4 + i];
        }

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
            expanded[generated] =
                expanded[generated - 16] ^ temp[i];

            ++generated;
        }
    }
}

static void aesAddRoundKey(
    uint8_t state[16],
    const uint8_t* roundKey
) {
    for (int i = 0; i < 16; ++i) {
        state[i] ^= roundKey[i];
    }
}

static void aesInverseSubBytes(uint8_t state[16]) {
    const AesTables& tables = getAesTables();

    for (int i = 0; i < 16; ++i) {
        state[i] = tables.inverseSbox[state[i]];
    }
}

static void aesInverseShiftRows(uint8_t state[16]) {
    uint8_t temp;

    temp = state[13];
    state[13] = state[9];
    state[9] = state[5];
    state[5] = state[1];
    state[1] = temp;

    temp = state[2];
    state[2] = state[10];
    state[10] = temp;

    temp = state[6];
    state[6] = state[14];
    state[14] = temp;

    temp = state[3];
    state[3] = state[7];
    state[7] = state[11];
    state[11] = state[15];
    state[15] = temp;
}

static void aesInverseMixColumns(uint8_t state[16]) {
    for (int column = 0; column < 4; ++column) {
        const int i = column * 4;

        const uint8_t a = state[i];
        const uint8_t b = state[i + 1];
        const uint8_t c = state[i + 2];
        const uint8_t d = state[i + 3];

        state[i] =
            gfMultiply(a, 14) ^
            gfMultiply(b, 11) ^
            gfMultiply(c, 13) ^
            gfMultiply(d, 9);

        state[i + 1] =
            gfMultiply(a, 9) ^
            gfMultiply(b, 14) ^
            gfMultiply(c, 11) ^
            gfMultiply(d, 13);

        state[i + 2] =
            gfMultiply(a, 13) ^
            gfMultiply(b, 9) ^
            gfMultiply(c, 14) ^
            gfMultiply(d, 11);

        state[i + 3] =
            gfMultiply(a, 11) ^
            gfMultiply(b, 13) ^
            gfMultiply(c, 9) ^
            gfMultiply(d, 14);
    }
}

static void aesDecryptBlock(
    const uint8_t input[16],
    uint8_t output[16],
    const uint8_t expandedKey[176]
) {
    uint8_t state[16];

    for (int i = 0; i < 16; ++i) {
        state[i] = input[i];
    }

    aesAddRoundKey(state, expandedKey + 160);

    for (int round = 9; round >= 1; --round) {
        aesInverseShiftRows(state);
        aesInverseSubBytes(state);

        aesAddRoundKey(
            state,
            expandedKey + round * 16
        );

        aesInverseMixColumns(state);
    }

    aesInverseShiftRows(state);
    aesInverseSubBytes(state);
    aesAddRoundKey(state, expandedKey);

    for (int i = 0; i < 16; ++i) {
        output[i] = state[i];
    }
}

static bool aesCbcDecrypt(
    const uint8_t* input,
    uint8_t* output,
    size_t size,
    const uint8_t key[16],
    uint8_t iv[16]
) {
    if ((size % 16) != 0) {
        return false;
    }

    uint8_t expandedKey[176];
    aesExpandKey(key, expandedKey);

    uint8_t encryptedBlock[16];
    uint8_t decryptedBlock[16];

    for (size_t offset = 0; offset < size; offset += 16) {
        std::memcpy(
            encryptedBlock,
            input + offset,
            16
        );

        aesDecryptBlock(
            encryptedBlock,
            decryptedBlock,
            expandedKey
        );

        for (int i = 0; i < 16; ++i) {
            output[offset + i] =
                decryptedBlock[i] ^ iv[i];
        }

        std::memcpy(iv, encryptedBlock, 16);
    }

    return true;
}

// ============================================================
// CHAVE RETAIL XBOX 360
// ============================================================

static const uint8_t RETAIL_SYSTEM_KEY[16] = {
    0x20, 0xB1, 0x85, 0xA5,
    0x9D, 0x28, 0xFD, 0xC3,
    0x40, 0x58, 0x3F, 0xBB,
    0x08, 0x96, 0xBF, 0x91
};

// ============================================================
// ESTRUTURAS XEX
// ============================================================

struct BasicBlock {
    uint32_t dataSize = 0;
    uint32_t zeroSize = 0;
};

struct XexInfo {
    uint32_t imageDataOffset = 0;
    uint32_t securityOffset = 0;
    uint32_t imageSize = 0;
    uint32_t pageCount = 0;

    uint16_t encryptionType = 0;
    uint16_t compressionType = 0;

    uint32_t fileFormatOffset = 0;
    uint32_t fileFormatSize = 0;

    std::vector<BasicBlock> blocks;
};

// ============================================================
// LOCALIZAR FILE_FORMAT
// ============================================================

static bool findFileFormat(
    const uint8_t* data,
    size_t size,
    uint32_t optionalCount,
    XexInfo& info
) {
    if (optionalCount > 8192) return false;

    const uint64_t tableEnd =
        24ULL + static_cast<uint64_t>(optionalCount) * 8ULL;

    if (tableEnd > size) return false;

    for (uint32_t i = 0; i < optionalCount; ++i) {
        const size_t entryOffset = 24 + i * 8;

        const uint32_t key = readBE32(data + entryOffset);
        const uint32_t headerId = key >> 8;
        const uint32_t sizeClass = key & 0xFF;

        if (headerId != 0x03 || sizeClass != 0xFF) {
            continue;
        }

        const uint32_t offset =
            readBE32(data + entryOffset + 4);

        if (!isRangeValid(size, offset, 8)) {
            return false;
        }

        const uint32_t infoSize = readBE32(data + offset);

        if (infoSize < 8 ||
            !isRangeValid(size, offset, infoSize)) {
            return false;
        }

        info.fileFormatOffset = offset;
        info.fileFormatSize = infoSize;

        info.encryptionType =
            readBE16(data + offset + 4);

        info.compressionType =
            readBE16(data + offset + 6);

        if (info.compressionType == 1) {
            const uint32_t blockBytes = infoSize - 8;

            if (blockBytes % 8 != 0) {
                return false;
            }

            const uint32_t blockCount = blockBytes / 8;

            if (blockCount == 0 || blockCount > 4096) {
                return false;
            }

            info.blocks.clear();

            for (uint32_t b = 0; b < blockCount; ++b) {
                const size_t blockOffset =
                    static_cast<size_t>(offset) + 8 + b * 8;

                BasicBlock block;

                block.dataSize =
                    readBE32(data + blockOffset);

                block.zeroSize =
                    readBE32(data + blockOffset + 4);

                info.blocks.push_back(block);
            }
        }

        return true;
    }

    return false;
}

// ============================================================
// RECONSTRUCAO DA IMAGEM BASIC
// ============================================================

static bool reconstructBasicImage(
    const uint8_t* fileData,
    size_t fileSize,
    const XexInfo& info,
    std::vector<uint8_t>& image,
    std::string& error
) {
    if (info.compressionType != 1) {
        error = "A compressao nao e BASIC.";
        return false;
    }

    if (info.encryptionType > 1) {
        error = "Tipo de criptografia nao suportado.";
        return false;
    }

    if (info.imageSize == 0 ||
        info.imageSize > 128U * 1024U * 1024U) {
        error = "Tamanho da imagem fora do limite de seguranca.";
        return false;
    }

    if (!isRangeValid(
        fileSize,
        info.securityOffset,
        0x184
    )) {
        error = "Cabecalho de seguranca incompleto.";
        return false;
    }

    uint8_t sessionKey[16] = {};

    if (info.encryptionType == 1) {
        const size_t security =
            static_cast<size_t>(info.securityOffset);

        const uint8_t* encryptedSessionKey =
            fileData + security + 0x150;

        uint8_t keyIv[16] = {};

        if (!aesCbcDecrypt(
            encryptedSessionKey,
            sessionKey,
            16,
            RETAIL_SYSTEM_KEY,
            keyIv
        )) {
            error = "Falha ao derivar a chave AES de sessao.";
            return false;
        }
    }

    uint64_t totalDataSize = 0;
    uint64_t totalOutputSize = 0;

    for (const BasicBlock& block : info.blocks) {
        const uint64_t data = block.dataSize;
        const uint64_t zeros = block.zeroSize;

        if (totalDataSize >
            std::numeric_limits<uint64_t>::max() - data) {
            error = "Overflow no tamanho dos dados.";
            return false;
        }

        if (data + zeros >
            std::numeric_limits<uint64_t>::max() - totalOutputSize) {
            error = "Overflow no tamanho final.";
            return false;
        }

        totalDataSize += data;
        totalOutputSize += data + zeros;
    }

    if (totalOutputSize != info.imageSize) {
        error = "O tamanho calculado dos blocos nao corresponde ao tamanho da imagem.";
        return false;
    }

    if (totalDataSize >
        std::numeric_limits<size_t>::max()) {
        error = "Dados armazenados excedem o limite do dispositivo.";
        return false;
    }

    if (!isRangeValid(
        fileSize,
        info.imageDataOffset,
        totalDataSize
    )) {
        error = "Os dados dos blocos ultrapassam o arquivo recebido.";
        return false;
    }

    if (info.encryptionType == 1) {
        for (const BasicBlock& block : info.blocks) {
            if (block.dataSize % 16 != 0) {
                error = "Um bloco possui tamanho incompativel com AES-CBC.";
                return false;
            }
        }
    }

    try {
        image.assign(info.imageSize, 0);
    }
    catch (...) {
        error = "Memoria insuficiente para reconstruir a imagem.";
        return false;
    }

    uint64_t sourceOffset = info.imageDataOffset;
    uint64_t destinationOffset = 0;

    uint8_t iv[16] = {};

    for (const BasicBlock& block : info.blocks) {
        if (block.dataSize != 0) {
            const uint8_t* source =
                fileData + static_cast<size_t>(sourceOffset);

            uint8_t* destination =
                image.data() + static_cast<size_t>(destinationOffset);

            if (info.encryptionType == 1) {
                if (!aesCbcDecrypt(
                    source,
                    destination,
                    block.dataSize,
                    sessionKey,
                    iv
                )) {
                    error = "Falha na descriptografia do bloco BASIC.";
                    image.clear();
                    return false;
                }
            } else {
                std::memcpy(
                    destination,
                    source,
                    block.dataSize
                );
            }
        }

        sourceOffset += block.dataSize;

        destinationOffset +=
            static_cast<uint64_t>(block.dataSize) +
            block.zeroSize;
    }

    if (destinationOffset != info.imageSize) {
        error = "O tamanho final reconstruido esta incorreto.";
        image.clear();
        return false;
    }

    return true;
}

// ============================================================
// VALIDACAO E ANALISE ESTRUTURAL PE
// ============================================================

struct PeSection {
    std::string name;
    uint32_t virtualSize = 0;
    uint32_t virtualAddress = 0;
    uint32_t rawSize = 0;
    uint32_t rawOffset = 0;
    uint32_t characteristics = 0;
};

static std::string machineName(uint16_t machine) {
    switch (machine) {
        case 0x01F0:
            return "PowerPC";

        case 0x01F1:
            return "PowerPC com ponto flutuante";

        case 0x01F2:
            return "PowerPC Big Endian";

        case 0x8664:
            return "AMD64 / x86-64";

        case 0x014C:
            return "Intel x86";

        case 0xAA64:
            return "ARM64";

        default:
            return "Arquitetura desconhecida";
    }
}

static std::string sectionName(const uint8_t* data) {
    std::string name;

    for (int i = 0; i < 8 && data[i] != 0; ++i) {
        name.push_back(static_cast<char>(data[i]));
    }

    return name;
}

static bool isPowerPcMachine(uint16_t machine) {
    return machine == 0x01F0 ||
           machine == 0x01F1 ||
           machine == 0x01F2;
}

static bool validatePeImage(
    const std::vector<uint8_t>& image,
    std::string& details
) {
    std::ostringstream report;

    if (image.size() < 0x40) {
        details = "Imagem pequena demais para validar o PE.";
        return false;
    }

    if (image[0] != 'M' || image[1] != 'Z') {
        details = "Assinatura MZ nao encontrada.";
        return false;
    }

    const uint32_t peOffset =
        readLE32(image.data() + 0x3C);

    if (!isRangeValid(image.size(), peOffset, 24)) {
        details = "Cabecalho PE/COFF fora dos limites da imagem.";
        return false;
    }

    const uint8_t* pe = image.data() + peOffset;

    if (pe[0] != 'P' ||
        pe[1] != 'E' ||
        pe[2] != 0 ||
        pe[3] != 0) {
        details = "Assinatura PE invalida.";
        return false;
    }

    const uint8_t* coff = pe + 4;

    const uint16_t machine = readLE16(coff);
    const uint16_t sectionCount = readLE16(coff + 2);
    const uint32_t timestamp = readLE32(coff + 4);
    const uint16_t optionalHeaderSize = readLE16(coff + 16);
    const uint16_t characteristics = readLE16(coff + 18);

    if (sectionCount == 0 || sectionCount > 96) {
        details = "Quantidade de secoes PE invalida.";
        return false;
    }

    report << "Assinaturas DOS e PE: validas\n";
    report << "\n--- CABECALHO COFF ---\n";
    report << "Machine: " << hexValue(machine) << "\n";
    report << "Arquitetura: " << machineName(machine) << "\n";
    report << "Quantidade de secoes: " << sectionCount << "\n";
    report << "Timestamp: " << hexValue(timestamp) << "\n";
    report << "Optional Header: " << optionalHeaderSize << " bytes\n";
    report << "Characteristics: " << hexValue(characteristics) << "\n";

    if (!isPowerPcMachine(machine)) {
        report << "AVISO: arquitetura diferente de PowerPC.\n";
    }

    const uint64_t optionalOffset =
        static_cast<uint64_t>(peOffset) + 24;

    if (!isRangeValid(
        image.size(),
        optionalOffset,
        optionalHeaderSize
    )) {
        details = "Optional Header ultrapassa os limites da imagem.";
        return false;
    }

    if (optionalHeaderSize < 64) {
        details = "Optional Header pequeno demais.";
        return false;
    }

    const uint8_t* optional =
        image.data() + optionalOffset;

    const uint16_t optionalMagic = readLE16(optional);

    uint32_t entryPoint = 0;
    uint64_t imageBase = 0;

    if (optionalMagic == 0x010B) {
        if (optionalHeaderSize < 96) {
            details = "Optional Header PE32 incompleto.";
            return false;
        }

        entryPoint = readLE32(optional + 16);
        imageBase = readLE32(optional + 28);

        report << "\nFormato: PE32\n";
    }
    else if (optionalMagic == 0x020B) {
        if (optionalHeaderSize < 112) {
            details = "Optional Header PE32+ incompleto.";
            return false;
        }

        entryPoint = readLE32(optional + 16);

        imageBase =
            static_cast<uint64_t>(readLE32(optional + 24)) |
            (static_cast<uint64_t>(readLE32(optional + 28)) << 32);

        report << "\nFormato: PE32+\n";
    }
    else {
        details = "Magic do Optional Header nao reconhecido.";
        return false;
    }

    const uint32_t sectionAlignment = readLE32(optional + 32);
    const uint32_t fileAlignment = readLE32(optional + 36);
    const uint32_t sizeOfImage = readLE32(optional + 56);
    const uint32_t sizeOfHeaders = readLE32(optional + 60);

    report << "Image Base: "
           << hexValue(static_cast<uint32_t>(imageBase)) << "\n";
    report << "Entry Point: " << hexValue(entryPoint) << "\n";
    report << "Section Alignment: " << sectionAlignment << "\n";
    report << "File Alignment: " << fileAlignment << "\n";
    report << "Size Of Image: " << sizeOfImage << "\n";
    report << "Size Of Headers: " << sizeOfHeaders << "\n";

    if (sectionAlignment == 0 || fileAlignment == 0) {
        details = "Alinhamento PE invalido.";
        return false;
    }

    if (sizeOfImage == 0 || sizeOfHeaders == 0) {
        details = "Tamanho de imagem ou cabecalhos invalido.";
        return false;
    }

    if (sizeOfHeaders > image.size()) {
        details = "Size Of Headers ultrapassa o arquivo.";
        return false;
    }

    if (sizeOfImage > image.size()) {
        report << "AVISO: Size Of Image maior que o tamanho "
               << "do arquivo reconstruido.\n";
    }

    const uint64_t sectionTableOffset =
        optionalOffset + optionalHeaderSize;

    const uint64_t sectionTableSize =
        static_cast<uint64_t>(sectionCount) * 40;

    if (!isRangeValid(
        image.size(),
        sectionTableOffset,
        sectionTableSize
    )) {
        details = "Tabela de secoes incompleta.";
        return false;
    }

    report << "\n--- SECOES PE ---\n";

    std::vector<PeSection> sections;

    bool textFound = false;
    bool executableSectionFound = false;
    uint64_t totalRawSize = 0;

    for (uint16_t i = 0; i < sectionCount; ++i) {
        const uint64_t offset =
            sectionTableOffset + static_cast<uint64_t>(i) * 40;

        const uint8_t* section = image.data() + offset;

        PeSection item;

        item.name = sectionName(section);
        item.virtualSize = readLE32(section + 8);
        item.virtualAddress = readLE32(section + 12);
        item.rawSize = readLE32(section + 16);
        item.rawOffset = readLE32(section + 20);
        item.characteristics = readLE32(section + 36);

        report << "\nSecao " << (i + 1) << "\n";
        report << "Nome: " << item.name << "\n";
        report << "Virtual Size: " << item.virtualSize << "\n";
        report << "Virtual Address: "
               << hexValue(item.virtualAddress) << "\n";
        report << "Raw Size: " << item.rawSize << "\n";
        report << "Raw Offset: " << hexValue(item.rawOffset) << "\n";
        report << "Characteristics: "
               << hexValue(item.characteristics) << "\n";

        if (item.name == ".text") {
            textFound = true;
            report << "Identificada como secao de codigo.\n";
        }

        const bool executable =
            (item.characteristics & 0x20000000) != 0;

        if (executable) {
            executableSectionFound = true;
            report << "Contem atributo EXECUTE.\n";
        }

        if (item.rawSize != 0) {
            if (!isRangeValid(
                image.size(),
                item.rawOffset,
                item.rawSize
            )) {
                details =
                    "A secao " + item.name +
                    " ultrapassa os limites do arquivo.";
                return false;
            }

            totalRawSize += item.rawSize;
        }

        const uint64_t virtualExtent =
            std::max(item.virtualSize, item.rawSize);

        if (virtualExtent != 0) {
            const uint64_t virtualEnd =
                static_cast<uint64_t>(item.virtualAddress) +
                virtualExtent;

            if (virtualEnd > sizeOfImage) {
                details =
                    "A secao " + item.name +
                    " ultrapassa Size Of Image.";
                return false;
            }
        }

        sections.push_back(item);
    }

    bool entryPointValid = false;

    for (const PeSection& section : sections) {
        const uint64_t extent =
            std::max(section.virtualSize, section.rawSize);

        const uint64_t start = section.virtualAddress;
        const uint64_t end = start + extent;

        if (entryPoint >= start &&
            entryPoint < end &&
            (section.characteristics & 0x20000000) != 0) {
            entryPointValid = true;
            break;
        }
    }

    report << "\n--- VALIDACAO DO ENTRY POINT ---\n";

    if (entryPoint == 0) {
        report << "Entry Point nao definido.\n";
    }
    else if (entryPointValid) {
        report << "Entry Point localizado em secao executavel.\n";
    }
    else {
        report << "AVISO: Entry Point nao localizado em secao "
               << "executavel.\n";
    }

    report << "\n--- RESUMO PE ---\n";
    report << "Total de secoes: " << sections.size() << "\n";
    report << "Total Raw Size: " << totalRawSize << " bytes\n";
    report << "Secao .text: "
           << (textFound ? "encontrada" : "nao encontrada") << "\n";
    report << "Secao executavel: "
           << (executableSectionFound ? "encontrada" : "nao encontrada")
           << "\n";
    report << "Arquitetura PowerPC: "
           << (isPowerPcMachine(machine) ? "reconhecida" : "nao confirmada")
           << "\n";

    if (!executableSectionFound) {
        details = report.str() +
            "\nErro: nenhuma secao executavel encontrada.";
        return false;
    }

    if (!isPowerPcMachine(machine)) {
        details = report.str() +
            "\nErro: arquitetura nao identificada como PowerPC.";
        return false;
    }

    details =
        "Validacao estrutural PE concluida.\n" +
        report.str();

    return true;
}

// ============================================================
// ANALISE DE INSTRUCOES POWERPC
// ============================================================

struct PpcHit {
    uint32_t rva = 0;
    uint32_t instruction = 0;
    uint32_t sectionIndex = 0;
    std::string type;
    uint64_t target = 0;
    bool hasTarget = false;
    uint32_t bo = 0;
    uint32_t bi = 0;
};

static uint32_t readPpcInstruction(
    const uint8_t* data
) {
    return readBE32(data);
}

static uint32_t getPpcSpr(uint32_t instruction) {
    return ((instruction >> 16) & 0x1F) |
           ((instruction >> 6) & 0x3E0);
}

static bool isPpcMtctr(uint32_t instruction) {
    const uint32_t primaryOpcode = instruction >> 26;
    const uint32_t extendedOpcode = (instruction >> 1) & 0x3FF;
    const uint32_t spr = getPpcSpr(instruction);

    return primaryOpcode == 31 &&
           extendedOpcode == 467 &&
           spr == 9;
}

static bool isPpcBctr(uint32_t instruction) {
    const uint32_t primaryOpcode = instruction >> 26;
    const uint32_t extendedOpcode = (instruction >> 1) & 0x3FF;
    const uint32_t link = instruction & 1;

    return primaryOpcode == 19 &&
           extendedOpcode == 528 &&
           link == 0;
}

static bool isPpcBctrl(uint32_t instruction) {
    const uint32_t primaryOpcode = instruction >> 26;
    const uint32_t extendedOpcode = (instruction >> 1) & 0x3FF;
    const uint32_t link = instruction & 1;

    return primaryOpcode == 19 &&
           extendedOpcode == 528 &&
           link == 1;
}

static bool isPpcBlr(uint32_t instruction) {
    return instruction == 0x4E800020;
}

static bool isPpcBclr(uint32_t instruction) {
    const uint32_t primaryOpcode = instruction >> 26;
    const uint32_t extendedOpcode = (instruction >> 1) & 0x3FF;
    const uint32_t link = instruction & 1;

    return primaryOpcode == 19 &&
           extendedOpcode == 16 &&
           link == 0;
}

static bool isPpcBclrl(uint32_t instruction) {
    const uint32_t primaryOpcode = instruction >> 26;
    const uint32_t extendedOpcode = (instruction >> 1) & 0x3FF;
    const uint32_t link = instruction & 1;

    return primaryOpcode == 19 &&
           extendedOpcode == 16 &&
           link == 1;
}

static int64_t signExtendPpc(
    uint32_t value,
    unsigned int bits
) {
    const uint32_t signBit = 1U << (bits - 1);

    if ((value & signBit) != 0) {
        return static_cast<int64_t>(value) -
               (static_cast<int64_t>(1) << bits);
    }

    return static_cast<int64_t>(value);
}

static std::string formatPpcAddress(uint64_t address) {
    std::ostringstream out;

    out << "0x"
        << std::uppercase << std::hex
        << std::setw(8) << std::setfill('0')
        << address;

    return out.str();
}

static uint64_t calculatePpcBranchTarget(
    uint32_t instruction,
    uint32_t rva,
    uint64_t imageBase,
    bool conditional
) {
    int64_t displacement = 0;

    if (conditional) {
        const uint32_t bd =
            (instruction >> 2) & 0x3FFF;

        displacement = signExtendPpc(bd, 14) * 4;
    } else {
        const uint32_t li =
            (instruction >> 2) & 0x00FFFFFF;

        displacement = signExtendPpc(li, 24) * 4;
    }

    const bool absoluteAddress =
        (instruction & 2) != 0;

    if (absoluteAddress) {
        return static_cast<uint64_t>(displacement);
    }

    const int64_t currentAddress =
        static_cast<int64_t>(imageBase) +
        static_cast<int64_t>(rva);

    const int64_t target =
        currentAddress + displacement;

    return static_cast<uint64_t>(target);
}

static std::string analyzePowerPcImage(
    const std::vector<uint8_t>& image,
    size_t maxDetails = 0
) {
    std::ostringstream report;

    report << "FIFA 15 - ANALISE ESTATICA POWERPC\n\n";

    if (image.size() < 0x40) {
        return "Erro: imagem PE pequena demais.";
    }

    if (image[0] != 'M' || image[1] != 'Z') {
        return "Erro: assinatura MZ nao encontrada.";
    }

    const uint32_t peOffset =
        readLE32(image.data() + 0x3C);

    if (!isRangeValid(image.size(), peOffset, 24)) {
        return "Erro: cabecalho PE/COFF invalido.";
    }

    const uint8_t* pe = image.data() + peOffset;

    if (pe[0] != 'P' || pe[1] != 'E' ||
        pe[2] != 0 || pe[3] != 0) {
        return "Erro: assinatura PE invalida.";
    }

    const uint8_t* coff = pe + 4;

    const uint16_t machine = readLE16(coff);
    const uint16_t sectionCount = readLE16(coff + 2);
    const uint16_t optionalHeaderSize = readLE16(coff + 16);

    if (!isPowerPcMachine(machine)) {
        return "Erro: a imagem nao e identificada como PowerPC.";
    }

    if (sectionCount == 0 || sectionCount > 96) {
        return "Erro: quantidade de secoes invalida.";
    }

    const uint64_t optionalOffset =
        static_cast<uint64_t>(peOffset) + 24;

    if (!isRangeValid(
        image.size(),
        optionalOffset,
        optionalHeaderSize
    )) {
        return "Erro: Optional Header incompleto.";
    }

    if (optionalHeaderSize < 64) {
        return "Erro: Optional Header pequeno demais.";
    }

    const uint8_t* optional =
        image.data() + optionalOffset;

    const uint16_t optionalMagic = readLE16(optional);

    if (optionalMagic != 0x010B &&
        optionalMagic != 0x020B) {
        return "Erro: formato PE nao reconhecido.";
    }

    const uint32_t entryPoint = readLE32(optional + 16);

    uint64_t imageBase = 0;

    if (optionalMagic == 0x010B) {
        if (optionalHeaderSize < 96) {
            return "Erro: cabecalho PE32 incompleto.";
        }

        imageBase = readLE32(optional + 28);
    } else {
        if (optionalHeaderSize < 112) {
            return "Erro: cabecalho PE32+ incompleto.";
        }

        imageBase =
            static_cast<uint64_t>(readLE32(optional + 24)) |
            (static_cast<uint64_t>(readLE32(optional + 28)) << 32);
    }

    const uint64_t sectionTableOffset =
        optionalOffset + optionalHeaderSize;

    const uint64_t sectionTableSize =
        static_cast<uint64_t>(sectionCount) * 40;

    if (!isRangeValid(
        image.size(),
        sectionTableOffset,
        sectionTableSize
    )) {
        return "Erro: tabela de secoes fora dos limites.";
    }

    report << "Arquitetura: " << machineName(machine) << "\n";
    report << "Machine: " << hexValue(machine) << "\n";
    report << "Image Base: " << formatPpcAddress(imageBase) << "\n";
    report << "Entry Point RVA: " << hexValue(entryPoint) << "\n";
    report << "Quantidade de secoes: " << sectionCount << "\n";

    uint64_t totalExecutableBytes = 0;
    uint64_t totalInstructions = 0;

    uint64_t mtctrCount = 0;
    uint64_t bctrCount = 0;
    uint64_t bctrlCount = 0;
    uint64_t bclrCount = 0;
    uint64_t bclrlCount = 0;
    uint64_t blrCount = 0;
    uint64_t bCount = 0;
    uint64_t blCount = 0;
    uint64_t bcCount = 0;
    uint64_t bclCount = 0;

    std::vector<PpcHit> hits;
    hits.reserve(5000);

    report << "\n=== SECOES EXECUTAVEIS ===\n";

    for (uint16_t i = 0; i < sectionCount; ++i) {
        const uint64_t sectionOffset =
            sectionTableOffset +
            static_cast<uint64_t>(i) * 40;

        const uint8_t* section =
            image.data() + sectionOffset;

        const std::string name = sectionName(section);

        const uint32_t virtualSize = readLE32(section + 8);
        const uint32_t virtualAddress = readLE32(section + 12);
        const uint32_t rawSize = readLE32(section + 16);
        const uint32_t rawOffset = readLE32(section + 20);
        const uint32_t characteristics = readLE32(section + 36);

        const bool executable =
            (characteristics & 0x20000000) != 0;

        if (!executable || rawSize == 0) {
            continue;
        }

        if (!isRangeValid(image.size(), rawOffset, rawSize)) {
            report << "\nSecao " << name
                   << ": dados fora dos limites. Ignorada.\n";
            continue;
        }

        report << "\nSecao: " << name << "\n";
        report << "RVA: " << hexValue(virtualAddress) << "\n";
        report << "Raw Offset: " << hexValue(rawOffset) << "\n";
        report << "Raw Size: " << rawSize << " bytes\n";
        report << "Virtual Size: " << virtualSize << " bytes\n";

        totalExecutableBytes += rawSize;

        const uint32_t instructionCount = rawSize / 4;
        const uint32_t remainingBytes = rawSize % 4;

        totalInstructions += instructionCount;

        const uint8_t* code =
            image.data() + rawOffset;

        for (uint32_t instructionIndex = 0;
             instructionIndex < instructionCount;
             ++instructionIndex) {

            const uint64_t byteOffset =
                static_cast<uint64_t>(instructionIndex) * 4;

            const uint32_t instruction =
                readPpcInstruction(code + byteOffset);

            const uint64_t rva64 =
                static_cast<uint64_t>(virtualAddress) +
                byteOffset;

            if (rva64 > std::numeric_limits<uint32_t>::max()) {
                continue;
            }

            const uint32_t rva =
                static_cast<uint32_t>(rva64);

            const uint32_t primaryOpcode =
                instruction >> 26;

            const uint32_t extendedOpcode =
                (instruction >> 1) & 0x3FF;

            const uint32_t link =
                instruction & 1;

            std::string type;
            bool hasTarget = false;
            bool conditional = false;
            uint64_t target = 0;

            uint32_t bo = 0;
            uint32_t bi = 0;

            if (isPpcMtctr(instruction)) {
                ++mtctrCount;
                type = "MTCTR";
            }
            else if (isPpcBctr(instruction)) {
                ++bctrCount;
                type = "BCTR";
            }
            else if (isPpcBctrl(instruction)) {
                ++bctrlCount;
                type = "BCTRL";
            }
            else if (isPpcBlr(instruction)) {
                ++blrCount;
                type = "BLR";
            }
            else if (isPpcBclrl(instruction)) {
                ++bclrlCount;
                type = "BCLRL";
                bo = (instruction >> 21) & 0x1F;
                bi = (instruction >> 16) & 0x1F;
            }
            else if (isPpcBclr(instruction)) {
                ++bclrCount;
                type = "BCLR";
                bo = (instruction >> 21) & 0x1F;
                bi = (instruction >> 16) & 0x1F;
            }
            else if (primaryOpcode == 18) {
                if (link != 0) {
                    ++blCount;
                    type = "BL";
                } else {
                    ++bCount;
                    type = "B";
                }

                target = calculatePpcBranchTarget(
                    instruction,
                    rva,
                    imageBase,
                    false
                );

                hasTarget = true;
            }
            else if (primaryOpcode == 16) {
                conditional = true;

                bo = (instruction >> 21) & 0x1F;
                bi = (instruction >> 16) & 0x1F;

                if (link != 0) {
                    ++bclCount;
                    type = "BCL";
                } else {
                    ++bcCount;
                    type = "BC";
                }

                target = calculatePpcBranchTarget(
                    instruction,
                    rva,
                    imageBase,
                    true
                );

                hasTarget = true;
            }

            if (!type.empty()) {
                PpcHit hit;

                hit.rva = rva;
                hit.instruction = instruction;
                hit.sectionIndex = i;
                hit.type = type;
                hit.target = target;
                hit.hasTarget = hasTarget;
                hit.bo = bo;
                hit.bi = bi;

                hits.push_back(hit);
            }
        }

        if (remainingBytes != 0) {
            report << "Bytes finais nao alinhados: "
                   << remainingBytes << "\n";
        }
    }

    report << "\n=== RESULTADO DA VARREDURA ===\n";

    report << "Bytes executaveis examinados: "
           << totalExecutableBytes << "\n";

    report << "Instrucoes de 32 bits examinadas: "
           << totalInstructions << "\n";

    report << "\n--- CONTAGEM DE INSTRUCOES ---\n";

    report << "MTCTR: " << mtctrCount << "\n";
    report << "BCTR: " << bctrCount << "\n";
    report << "BCTRL: " << bctrlCount << "\n";
    report << "BCLR: " << bclrCount << "\n";
    report << "BCLRL: " << bclrlCount << "\n";
    report << "BLR: " << blrCount << "\n";
    report << "B: " << bCount << "\n";
    report << "BL: " << blCount << "\n";
    report << "BC: " << bcCount << "\n";
    report << "BCL: " << bclCount << "\n";

    report << "\nTotal de ocorrencias reconhecidas: "
           << hits.size() << "\n";

    report << "\n=== OCORRENCIAS ENCONTRADAS ===\n";

    size_t displayed = 0;

    for (const PpcHit& hit : hits) {
        if (maxDetails != 0 && displayed >= maxDetails) {
            break;
        }

        ++displayed;

        const uint64_t virtualAddress =
            imageBase + hit.rva;

        report << "\nTipo: " << hit.type << "\n";
        report << "RVA: " << hexValue(hit.rva) << "\n";
        report << "Endereco virtual: "
               << formatPpcAddress(virtualAddress) << "\n";

        report << "Instrucao: "
               << hexValue(hit.instruction) << "\n";

        if (hit.hasTarget) {
            report << "Destino calculado: "
                   << formatPpcAddress(hit.target) << "\n";
        }

        if (hit.type == "BC" || hit.type == "BCL" ||
            hit.type == "BCLR" || hit.type == "BCLRL") {
            report << "BO: " << hit.bo << "\n";
            report << "BI: " << hit.bi << "\n";
        }
    }

    if (maxDetails != 0 && hits.size() > displayed) {
        report << "\nDetalhes limitados a "
               << displayed << " ocorrencias.\n";

        report << "Ocorrencias adicionais nao exibidas: "
               << (hits.size() - displayed) << "\n";
    }

    report << "\n=== POSSIVEIS PARES DE DESVIO ===\n";

    uint64_t pairCount = 0;
    size_t displayedPairs = 0;

    for (size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].type != "MTCTR") {
            continue;
        }

        for (size_t j = i + 1; j < hits.size(); ++j) {
            if (hits[j].sectionIndex != hits[i].sectionIndex) {
                break;
            }

            if (hits[j].rva <= hits[i].rva) {
                continue;
            }

            const uint32_t distance =
                hits[j].rva - hits[i].rva;

            if (distance > 32) {
                break;
            }

            if (hits[j].type != "BCTR" &&
                hits[j].type != "BCTRL") {
                continue;
            }

            ++pairCount;

            if (maxDetails != 0 &&
                displayedPairs >= maxDetails) {
                continue;
            }

            ++displayedPairs;

            report << "\nPossivel par " << pairCount << "\n";

            report << "MTCTR em: "
                   << hexValue(hits[i].rva) << "\n";

            report << hits[j].type << " em: "
                   << hexValue(hits[j].rva) << "\n";

            report << "Distancia: "
                   << distance << " bytes\n";
        }
    }

    if (pairCount == 0) {
        report << "Nenhum par proximo encontrado.\n";
    }

    if (maxDetails != 0 && pairCount > displayedPairs) {
        report << "\nDetalhes de pares limitados a "
               << displayedPairs << ".\n";
    }

    report << "\nTotal de possiveis pares: "
           << pairCount << "\n";

    report << "\n=== LIMITACOES DA ANALISE ===\n";

    report << "A varredura identifica instrucoes PowerPC em secoes "
           << "executaveis.\n";

    report << "Os pares mtctr + bctr/bctrl sao apenas candidatos "
           << "heuristicos.\n";

    report << "Os destinos de B, BL, BC e BCL sao calculados "
           << "a partir dos campos de deslocamento da instrucao.\n";

    report << "O calculo de destino nao confirma que o endereco "
           << "aponta para codigo valido.\n";

    report << "Nao existe ainda analise completa de fluxo de controle.\n";
    report << "Nao existe ainda recuperacao completa de jump tables.\n";
    report << "Nao existe ainda identificacao completa de funcoes.\n";
    report << "Nenhum codigo PowerPC foi traduzido para C++ nesta etapa.\n";

    report << "\n=== PROXIMA ETAPA ===\n";

    report << "Preparar a integracao do XenonRecomp para traduzir "
           << "o codigo PowerPC do FIFA 15.\n";

    return report.str();
}

// ============================================================
// DESCRICOES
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
// ANALISE JNI DO CABECALHO XEX2
// ============================================================

extern "C"
JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzeHeader(
    JNIEnv* env,
    jobject,
    jbyteArray input
) {
    if (input == nullptr) {
        return env->NewStringUTF("Erro: arquivo nao recebido.");
    }

    const jsize inputSize = env->GetArrayLength(input);

    if (inputSize < 24) {
        return env->NewStringUTF(
            "Erro: arquivo muito pequeno para um cabecalho XEX."
        );
    }

    jbyte* bytes =
        env->GetByteArrayElements(input, nullptr);

    if (bytes == nullptr) {
        return env->NewStringUTF(
            "Erro: nao foi possivel acessar os dados."
        );
    }

    const uint8_t* data =
        reinterpret_cast<const uint8_t*>(bytes);

    const size_t size =
        static_cast<size_t>(inputSize);

    std::ostringstream report;

    if (readBE32(data) != 0x58455832) {
        env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);

        return env->NewStringUTF(
            "Formato invalido: assinatura XEX2 nao encontrada."
        );
    }

    const uint32_t moduleFlags = readBE32(data + 4);
    const uint32_t imageDataOffset = readBE32(data + 8);
    const uint32_t reserved = readBE32(data + 12);
    const uint32_t securityOffset = readBE32(data + 16);
    const uint32_t optionalCount = readBE32(data + 20);

    report << "FIFA 15 - Analisador XEX2\n\n";
    report << "Formato: Xbox 360 XEX2\n";
    report << "Bytes recebidos: " << size << "\n\n";

    report << "=== CABECALHO PRINCIPAL ===\n";
    report << "Assinatura: XEX2\n";
    report << "Flags: " << hexValue(moduleFlags) << "\n";
    report << "Offset PE/imagem: " << hexValue(imageDataOffset) << "\n";
    report << "Reservado: " << hexValue(reserved) << "\n";
    report << "Offset de seguranca: " << hexValue(securityOffset) << "\n";
    report << "Cabecalhos opcionais: " << optionalCount << "\n";

    const uint64_t tableEnd =
        24ULL + static_cast<uint64_t>(optionalCount) * 8ULL;

    const bool optionalValid =
        optionalCount <= 8192 && tableEnd <= size;

    report << "\n=== CABECALHOS OPCIONAIS ===\n";

    if (!optionalValid) {
        report << "Tabela incompleta ou invalida.\n";
    } else {
        for (uint32_t i = 0; i < optionalCount; ++i) {
            const size_t entry = 24 + i * 8;

            const uint32_t key = readBE32(data + entry);
            const uint32_t value = readBE32(data + entry + 4);

            const uint32_t headerId = key >> 8;
            const uint32_t sizeClass = key & 0xFF;

            report << "\nEntrada " << (i + 1) << "\n";
            report << "Chave: " << hexValue(key) << "\n";
            report << "ID: " << hexValue(headerId) << "\n";
            report << "Classe: " << hexValue(sizeClass) << "\n";
            report << "Valor/offset: " << hexValue(value) << "\n";

            if (sizeClass == 0 || sizeClass == 1) {
                report << "Valor inline: " << hexValue(value) << "\n";
                continue;
            }

            uint64_t structureSize = 0;

            if (sizeClass == 0xFF) {
                if (!isRangeValid(size, value, 4)) {
                    report << "Estrutura fora do arquivo.\n";
                    continue;
                }

                structureSize = readBE32(data + value);
            } else {
                structureSize =
                    static_cast<uint64_t>(sizeClass) * 4ULL;
            }

            if (structureSize == 0 ||
                !isRangeValid(size, value, structureSize)) {
                report << "Estrutura incompleta.\n";
                continue;
            }

            const size_t preview =
                static_cast<size_t>(
                    std::min<uint64_t>(structureSize, 32)
                );

            report << "Tamanho: " << structureSize << " bytes\n";
            report << "Previa: "
                   << hexPreview(data + value, preview)
                   << "\n";
        }
    }

    XexInfo info;

    info.imageDataOffset = imageDataOffset;
    info.securityOffset = securityOffset;

    report << "\n=== ESTRUTURA DE SEGURANCA ===\n";

    const bool securityValid =
        isRangeValid(size, securityOffset, 0x184);

    if (securityValid) {
        const size_t sec = securityOffset;

        const uint32_t securityHeaderSize =
            readBE32(data + sec);

        info.imageSize =
            readBE32(data + sec + 4);

        const uint32_t imageFlags =
            readBE32(data + sec + 0x10C);

        const uint32_t loadAddress =
            readBE32(data + sec + 0x110);

        const uint32_t importCount =
            readBE32(data + sec + 0x128);

        const uint32_t region =
            readBE32(data + sec + 0x178);

        const uint32_t allowedMedia =
            readBE32(data + sec + 0x17C);

        info.pageCount =
            readBE32(data + sec + 0x180);

        report << "Tamanho do cabecalho de seguranca: "
               << hexValue(securityHeaderSize) << "\n";

        report << "Tamanho da imagem: "
               << info.imageSize << " bytes\n";

        report << "Endereco de carregamento: "
               << hexValue(loadAddress) << "\n";

        report << "Quantidade de imports: "
               << importCount << "\n";

        report << "Regiao: "
               << hexValue(region) << " - "
               << describeRegion(region) << "\n";

        report << "Flags da imagem: "
               << hexValue(imageFlags) << "\n";

        report << "Midias permitidas: "
               << hexValue(allowedMedia) << "\n";

        report << "Descritores de pagina: "
               << info.pageCount << "\n";

        report << "\nChave AES armazenada: "
               << hexPreview(data + sec + 0x150, 16)
               << "\n";

        const uint64_t descriptorOffset =
            static_cast<uint64_t>(securityOffset) + 0x184;

        const uint64_t descriptorSize =
            static_cast<uint64_t>(info.pageCount) * 0x18;

        if (info.pageCount > 0 &&
            isRangeValid(size, descriptorOffset, descriptorSize)) {

            const uint32_t shown =
                std::min<uint32_t>(info.pageCount, 16);

            report << "\n--- DESCRITORES DE PAGINA ---\n";

            for (uint32_t i = 0; i < shown; ++i) {
                const size_t offset =
                    static_cast<size_t>(descriptorOffset + i * 0x18);

                const uint32_t value = readBE32(data + offset);

                const uint32_t sectionType = value & 0x0F;
                const uint32_t pages = value >> 4;

                report << "Descritor " << (i + 1) << "\n";
                report << "Tipo: " << sectionType << " - "
                       << describeSectionType(sectionType) << "\n";
                report << "Paginas: " << pages << "\n";
                report << "Hash: "
                       << hexPreview(data + offset + 4, 20)
                       << "\n\n";
            }

            if (info.pageCount > shown) {
                report << "Exibidos apenas os primeiros "
                       << shown << " descritores.\n";
            }
        } else {
            report << "Tabela de descritores incompleta.\n";
        }
    } else {
        report << "Cabecalho de seguranca incompleto.\n";
    }

    report << "\n=== FORMATO DO ARQUIVO ===\n";

    const bool formatFound =
        optionalValid &&
        findFileFormat(data, size, optionalCount, info);

    if (formatFound) {
        report << "FILE_FORMAT encontrado.\n";

        report << "Offset: "
               << hexValue(info.fileFormatOffset) << "\n";

        report << "Tamanho: "
               << info.fileFormatSize << " bytes\n";

        report << "Criptografia: "
               << info.encryptionType << " - "
               << describeEncryption(info.encryptionType) << "\n";

        report << "Compressao: "
               << info.compressionType << " - "
               << describeCompression(info.compressionType) << "\n";

        if (info.compressionType == 1) {
            uint64_t totalData = 0;
            uint64_t totalZero = 0;
            uint64_t totalOutput = 0;

            report << "\n--- BLOCOS BASIC ---\n";

            for (size_t i = 0; i < info.blocks.size(); ++i) {
                const BasicBlock& block = info.blocks[i];

                totalData += block.dataSize;
                totalZero += block.zeroSize;
                totalOutput +=
                    static_cast<uint64_t>(block.dataSize) +
                    block.zeroSize;

                report << "\nBloco " << (i + 1) << "\n";
                report << "Data size: " << block.dataSize << "\n";
                report << "Zero size: " << block.zeroSize << "\n";
            }

            report << "\nTotal armazenado: "
                   << totalData << " bytes\n";

            report << "Total de zeros: "
                   << totalZero << " bytes\n";

            report << "Saida calculada: "
                   << totalOutput << " bytes\n";

            report << "Imagem declarada: "
                   << info.imageSize << " bytes\n";

            report << "Resultado: "
                   << (totalOutput == info.imageSize
                       ? "tamanhos iguais"
                       : "tamanhos diferentes")
                   << "\n";
        }
    } else {
        report << "FILE_FORMAT nao encontrado ou incompleto.\n";
    }

    report << "\n=== RECONSTRUCAO DA IMAGEM ===\n";

    if (!securityValid) {
        report << "Nao executada: estrutura de seguranca invalida.\n";
    }
    else if (!formatFound) {
        report << "Nao executada: FILE_FORMAT indisponivel.\n";
    }
    else if (info.compressionType != 1) {
        report << "Nao executada: esta etapa suporta apenas BASIC.\n";
    }
    else if (info.encryptionType > 1) {
        report << "Nao executada: criptografia nao suportada.\n";
    }
    else {
        std::vector<uint8_t> reconstructed;
        std::string error;

        const bool success =
            reconstructBasicImage(
                data,
                size,
                info,
                reconstructed,
                error
            );

        if (!success) {
            report << "Falha: " << error << "\n";
        } else {
            report << "Descriptografia AES: concluida.\n";
            report << "Reconstrucao BASIC: concluida.\n";
            report << "Tamanho reconstruido: "
                   << reconstructed.size() << " bytes\n";

            std::string peDetails;

            const bool peValid =
                validatePeImage(reconstructed, peDetails);

            report << "\n--- VALIDACAO PE ---\n";
            report << peDetails << "\n";

            if (peValid) {
                report << "Resultado: validacao estrutural PE concluida.\n";
            } else {
                report << "Resultado: imagem reconstruida, "
                       << "mas PE nao validado.\n";
            }
        }
    }

    report << "\n=== DADOS DA IMAGEM ===\n";

    report << "Offset: "
           << hexValue(imageDataOffset) << "\n";

    if (imageDataOffset < size) {
        report << "Bytes disponiveis: "
               << (size - imageDataOffset) << "\n";
    } else {
        report << "Offset fora dos dados recebidos.\n";
    }

    report << "\n=== RESULTADO ===\n";
    report << "Cabecalho XEX2 reconhecido.\n";

    report << "Tabela opcional: "
           << (optionalValid ? "completa" : "incompleta")
           << "\n";

    report << "Analise de metadados concluida.\n";
    report << "Reconstrucao BASIC AES: implementada.\n";
    report << "Validacao estrutural PE: implementada.\n";
    report << "Analise estatica PowerPC: disponivel em funcao JNI separada.\n";
    report << "LZX e DELTA: ainda nao implementados.\n";
    report << "XenonRecomp: ainda nao executado.\n";

    report << "\nAVISO:\n";
    report << "A imagem reconstruida ainda nao e um jogo Android.\n";
    report << "A traducao PowerPC e o ambiente de execucao Xbox "
           << "ainda precisam ser implementados.\n";

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    const std::string result = report.str();

    return env->NewStringUTF(result.c_str());
}

// ============================================================
// ANALISE POWERPC VIA JNI
// ============================================================

extern "C"
JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzePowerPcImage(
    JNIEnv* env,
    jobject,
    jbyteArray input
) {
    if (input == nullptr) {
        return env->NewStringUTF(
            "Erro: imagem PE nao recebida."
        );
    }

    const jsize inputSize =
        env->GetArrayLength(input);

    if (inputSize <= 0 ||
        inputSize > 128 * 1024 * 1024) {
        return env->NewStringUTF(
            "Erro: tamanho da imagem invalido."
        );
    }

    jbyte* bytes =
        env->GetByteArrayElements(input, nullptr);

    if (bytes == nullptr) {
        return env->NewStringUTF(
            "Erro: memoria JNI indisponivel."
        );
    }

    std::string result;

    try {
        std::vector<uint8_t> image(
            reinterpret_cast<uint8_t*>(bytes),
            reinterpret_cast<uint8_t*>(bytes) + inputSize
        );

        // No Android, limita somente os detalhes exibidos.
        // Os contadores continuam considerando todas as ocorrencias.
        result = analyzePowerPcImage(image, 3000);
    }
    catch (const std::exception& e) {
        result =
            std::string("Erro na analise PowerPC: ") + e.what();
    }
    catch (...) {
        result =
            "Erro inesperado durante a analise PowerPC.";
    }

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    return env->NewStringUTF(result.c_str());
}

// ============================================================
// RECONSTRUIR E DEVOLVER A IMAGEM PE
// ============================================================

extern "C"
JNIEXPORT jbyteArray JNICALL
Java_com_fifa15_android_MainActivity_reconstructImage(
    JNIEnv* env,
    jobject,
    jbyteArray input
) {
    if (input == nullptr) {
        return nullptr;
    }

    const jsize inputSize =
        env->GetArrayLength(input);

    if (inputSize < 24) {
        return nullptr;
    }

    jbyte* bytes =
        env->GetByteArrayElements(input, nullptr);

    if (bytes == nullptr) {
        return nullptr;
    }

    jbyteArray result = nullptr;

    try {
        const uint8_t* data =
            reinterpret_cast<const uint8_t*>(bytes);

        const size_t size =
            static_cast<size_t>(inputSize);

        if (readBE32(data) != 0x58455832) {
            throw std::runtime_error(
                "Assinatura XEX2 invalida."
            );
        }

        const uint32_t imageDataOffset =
            readBE32(data + 8);

        const uint32_t securityOffset =
            readBE32(data + 16);

        const uint32_t optionalCount =
            readBE32(data + 20);

        if (optionalCount > 8192) {
            throw std::runtime_error(
                "Quantidade de cabecalhos opcionais invalida."
            );
        }

        if (!isRangeValid(size, securityOffset, 0x184)) {
            throw std::runtime_error(
                "Cabecalho de seguranca incompleto."
            );
        }

        XexInfo info;

        info.imageDataOffset = imageDataOffset;
        info.securityOffset = securityOffset;

        const size_t security =
            static_cast<size_t>(securityOffset);

        info.imageSize =
            readBE32(data + security + 4);

        info.pageCount =
            readBE32(data + security + 0x180);

        if (!findFileFormat(
            data,
            size,
            optionalCount,
            info
        )) {
            throw std::runtime_error(
                "FILE_FORMAT nao encontrado ou invalido."
            );
        }

        if (info.compressionType != 1) {
            throw std::runtime_error(
                "Este arquivo nao usa compressao BASIC."
            );
        }

        if (info.encryptionType > 1) {
            throw std::runtime_error(
                "Tipo de criptografia nao suportado."
            );
        }

        std::vector<uint8_t> reconstructed;
        std::string error;

        if (!reconstructBasicImage(
            data,
            size,
            info,
            reconstructed,
            error
        )) {
            throw std::runtime_error(error);
        }

        std::string peDetails;

        if (!validatePeImage(reconstructed, peDetails)) {
            throw std::runtime_error(
                std::string(
                    "Imagem reconstruida, mas PE nao validado: "
                ) + peDetails
            );
        }

        if (reconstructed.size() >
            static_cast<size_t>(
                std::numeric_limits<jsize>::max()
            )) {
            throw std::runtime_error(
                "Imagem grande demais para retornar ao Android."
            );
        }

        result = env->NewByteArray(
            static_cast<jsize>(reconstructed.size())
        );

        if (result == nullptr) {
            throw std::runtime_error(
                "Nao foi possivel alocar o array JNI."
            );
        }

        env->SetByteArrayRegion(
            result,
            0,
            static_cast<jsize>(reconstructed.size()),
            reinterpret_cast<const jbyte*>(
                reconstructed.data()
            )
        );

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            env->DeleteLocalRef(result);
            result = nullptr;
        }
    }
    catch (const std::exception&) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }

        result = nullptr;
    }
    catch (...) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }

        result = nullptr;
    }

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    return result;
}
