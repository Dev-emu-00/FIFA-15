#include <jni.h>
#include <cstdint>
#include <cstddef>
#include <sstream>
#include <iomanip>
#include <string>
#include <algorithm>
#include <limits>

static uint16_t readBE16(const uint8_t* data, size_t offset) {
    return (static_cast<uint16_t>(data[offset]) << 8) |
           static_cast<uint16_t>(data[offset + 1]);
}

static uint32_t readBE32(const uint8_t* data, size_t offset) {
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
           static_cast<uint32_t>(data[offset + 3]);
}

static std::string hexValue(uint32_t value) {
    std::ostringstream out;

    out << "0x"
        << std::uppercase
        << std::hex
        << std::setw(8)
        << std::setfill('0')
        << value;

    return out.str();
}

static std::string hexValue64(uint64_t value) {
    std::ostringstream out;

    out << "0x"
        << std::uppercase
        << std::hex
        << value;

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

    for (size_t i = 0; i < size; i++) {
        if (i > 0) {
            out << " ";
        }

        out << std::uppercase
            << std::hex
            << std::setw(2)
            << std::setfill('0')
            << static_cast<unsigned int>(data[i]);
    }

    return out.str();
}

static std::string describeOptionalHeader(uint32_t sizeClass) {
    if (sizeClass == 0x00) {
        return "Valor de 32 bits armazenado diretamente";
    }

    if (sizeClass == 0x01) {
        return "Valor inline (4 bytes)";
    }

    if (sizeClass == 0xFF) {
        return "Estrutura externa de tamanho variavel";
    }

    return "Estrutura externa de tamanho fixo";
}

static const char* describeSectionType(uint32_t type) {
    switch (type) {
        case 1: return "Codigo";
        case 2: return "Dados";
        case 3: return "Dados somente leitura";
        default: return "Tipo nao identificado";
    }
}

static const char* describeEncryption(uint16_t type) {
    switch (type) {
        case 0: return "NONE - sem criptografia";
        case 1: return "NORMAL - criptografia AES";
        default: return "Tipo desconhecido";
    }
}

static const char* describeCompression(uint16_t type) {
    switch (type) {
        case 0: return "NONE - sem compressao";
        case 1: return "BASIC - blocos com preenchimento de zeros";
        case 2: return "NORMAL - compressao LZX";
        case 3: return "DELTA - atualizacao diferencial";
        default: return "Tipo desconhecido";
    }
}

static const char* describeRegion(uint32_t region) {
    switch (region) {
        case 0x000000FF: return "NTSC-U";
        case 0x000000FE: return "NTSC-J";
        case 0x000000FD: return "PAL";
        default: return "Regiao nao identificada";
    }
}

// ANALISE DO CABECALHO DE FORMATO

static std::string analyzeFileFormat(
    const uint8_t* data,
    size_t size,
    uint32_t optionalCount,
    uint64_t tableEnd,
    uint32_t imageSize
) {
    std::ostringstream out;

    out << "\n=== FORMATO DO ARQUIVO XEX2 ===\n";

    if (optionalCount > 8192 || tableEnd > size) {
        out << "Tabela opcional indisponivel para pesquisa.\n";
        return out.str();
    }

    bool found = false;

    for (uint32_t i = 0; i < optionalCount; i++) {

        const size_t entryOffset = 24 + i * 8;

        const uint32_t key = readBE32(data, entryOffset);

        const uint32_t headerId = key >> 8;
        const uint32_t sizeClass = key & 0xFF;

        // CORRECAO:
        // O ID E 0x03, NAO A CHAVE COMPLETA 0x000003FF.

        if (headerId != 0x00000003) {
            continue;
        }

        found = true;

        out << "Cabecalho identificado: FILE_FORMAT (ID 0x03)\n";

        out << "Chave completa: "
            << hexValue(key) << "\n";

        out << "Classe de tamanho: "
            << hexValue(sizeClass) << "\n";

        if (sizeClass != 0xFF) {
            out << "Erro: classe inesperada para o formato do arquivo.\n";
            continue;
        }

        const uint32_t offset =
            readBE32(data, entryOffset + 4);

        out << "Offset da estrutura: "
            << hexValue(offset) << "\n";

        if (!isRangeValid(size, offset, 8)) {
            out << "Estrutura incompleta nos bytes recebidos.\n";
            continue;
        }

        const uint32_t infoSize =
            readBE32(data, offset);

        out << "Tamanho das informacoes: "
            << infoSize << " bytes\n";

        if (infoSize < 8) {
            out << "Erro: tamanho minimo da estrutura nao atendido.\n";
            continue;
        }

        if (!isRangeValid(size, offset, infoSize)) {
            out << "Estrutura nao esta totalmente disponivel.\n";
            out << "Nao e possivel interpretar todos os campos.\n";
            continue;
        }

        const uint16_t encryptionType =
            readBE16(data, offset + 4);

        const uint16_t compressionType =
            readBE16(data, offset + 6);

        out << "\n--- CONFIGURACAO ---\n";

        out << "Tipo de criptografia: "
            << encryptionType << "\n";

        out << "Descricao: "
            << describeEncryption(encryptionType) << "\n";

        out << "Tipo de compressao: "
            << compressionType << "\n";

        out << "Descricao: "
            << describeCompression(compressionType) << "\n";

        if (encryptionType > 1) {
            out << "Aviso: tipo de criptografia ainda nao suportado.\n";
        }

        if (compressionType == 0) {

            out << "\nImagem declarada sem compressao.\n";
        }
        else if (compressionType == 1) {

            out << "\n--- BLOCOS DE COMPRESSAO BASIC ---\n";

            const uint32_t blockDataBytes = infoSize - 8;

            const uint32_t blockCount =
                blockDataBytes / 8;

            const uint32_t remainingBytes =
                blockDataBytes % 8;

            out << "Quantidade de blocos: "
                << blockCount << "\n";

            out << "Bytes restantes: "
                << remainingBytes << "\n";

            if (blockCount == 0) {
                out << "Erro: nenhum bloco encontrado.\n";
                continue;
            }

            if (blockCount > 4096) {
                out << "Erro: quantidade de blocos acima do limite.\n";
                continue;
            }

            uint64_t totalDataSize = 0;
            uint64_t totalZeroSize = 0;
            uint64_t totalOutputSize = 0;

            bool overflowDetected = false;

            for (uint32_t b = 0; b < blockCount; b++) {

                const uint64_t blockOffset =
                    static_cast<uint64_t>(offset) +
                    8ULL +
                    static_cast<uint64_t>(b) * 8ULL;

                if (!isRangeValid(size, blockOffset, 8)) {
                    out << "Erro: bloco fora dos dados recebidos.\n";
                    overflowDetected = true;
                    break;
                }

                const uint32_t dataSize =
                    readBE32(data, static_cast<size_t>(blockOffset));

                const uint32_t zeroSize =
                    readBE32(data, static_cast<size_t>(blockOffset + 4));

                const uint64_t outputSize =
                    static_cast<uint64_t>(dataSize) + zeroSize;

                if (totalDataSize >
                    std::numeric_limits<uint64_t>::max() - dataSize ||
                    totalZeroSize >
                    std::numeric_limits<uint64_t>::max() - zeroSize ||
                    totalOutputSize >
                    std::numeric_limits<uint64_t>::max() - outputSize) {

                    out << "Erro: estouro numerico nos tamanhos.\n";
                    overflowDetected = true;
                    break;
                }

                totalDataSize += dataSize;
                totalZeroSize += zeroSize;
                totalOutputSize += outputSize;

                out << "\nBloco " << (b + 1) << "\n";

                out << "Data size: "
                    << dataSize << " bytes ("
                    << hexValue(dataSize) << ")\n";

                out << "Zero size: "
                    << zeroSize << " bytes ("
                    << hexValue(zeroSize) << ")\n";

                out << "Saida do bloco: "
                    << outputSize << " bytes\n";
            }

            if (overflowDetected) {
                out << "\nAnalise dos blocos interrompida.\n";
                continue;
            }

            out << "\n--- RESUMO DA COMPRESSAO ---\n";

            out << "Total de dados armazenados: "
                << totalDataSize << " bytes\n";

            out << "Total de preenchimento com zeros: "
                << totalZeroSize << " bytes\n";

            out << "Tamanho descomprimido calculado: "
                << totalOutputSize << " bytes\n";

            out << "Tamanho hexadecimal: "
                << hexValue64(totalOutputSize) << "\n";

            if (remainingBytes != 0) {
                out << "Aviso: estrutura possui bytes residuais.\n";
            }

            if (imageSize != 0) {

                out << "\n--- COMPARACAO COM A IMAGEM ---\n";

                out << "Tamanho declarado: "
                    << imageSize << " bytes\n";

                out << "Tamanho calculado: "
                    << totalOutputSize << " bytes\n";

                if (totalOutputSize == imageSize) {
                    out << "Resultado: tamanhos iguais.\n";
                }
                else {
                    out << "Resultado: tamanhos diferentes.\n";
                    out << "A diferenca precisa ser investigada.\n";
                }
            }
        }
        else if (compressionType == 2) {

            out << "\nCompressao NORMAL (LZX) identificada.\n";
            out << "Interpretacao dos blocos LZX ainda nao implementada.\n";
        }
        else if (compressionType == 3) {

            out << "\nCompressao DELTA identificada.\n";
            out << "Interpretacao diferencial ainda nao implementada.\n";
        }
        else {

            out << "\nTipo de compressao desconhecido.\n";
        }
    }

    if (!found) {
        out << "Cabecalho de formato do arquivo nao encontrado.\n";
    }

    return out.str();
}

extern "C"
JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzeHeader(
    JNIEnv* env,
    jobject,
    jbyteArray input
) {
    if (input == nullptr) {
        return env->NewStringUTF(
            "Erro: arquivo nao recebido."
        );
    }

    const jsize size = env->GetArrayLength(input);

    if (size < 24) {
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

    std::ostringstream report;

    const uint32_t magic = readBE32(data, 0);

    if (magic != 0x58455832) {

        env->ReleaseByteArrayElements(
            input,
            bytes,
            JNI_ABORT
        );

        return env->NewStringUTF(
            "Formato invalido: assinatura XEX2 nao encontrada."
        );
    }

    const uint32_t moduleFlags = readBE32(data, 4);
    const uint32_t imageDataOffset = readBE32(data, 8);
    const uint32_t reserved = readBE32(data, 12);
    const uint32_t securityOffset = readBE32(data, 16);
    const uint32_t optionalCount = readBE32(data, 20);

    report << "FIFA 15 - Analisador XEX2\n\n";

    report << "Formato: Xbox 360 XEX2\n";
    report << "Bytes recebidos: " << size << "\n\n";

    // CABECALHO PRINCIPAL

    report << "=== CABECALHO PRINCIPAL ===\n";

    report << "Assinatura: XEX2\n";

    report << "Flags: "
           << hexValue(moduleFlags) << "\n";

    report << "Offset dos dados da imagem: "
           << hexValue(imageDataOffset) << "\n";

    report << "Reservado: "
           << hexValue(reserved) << "\n";

    report << "Offset de seguranca: "
           << hexValue(securityOffset) << "\n";

    report << "Quantidade de cabecalhos opcionais: "
           << optionalCount << "\n";

    // FLAGS DO MODULO

    report << "\n=== FLAGS DO MODULO ===\n";

    const char* flagNames[] = {
        "Title Module",
        "Exports To Title",
        "System Debugger",
        "DLL Module",
        "Module Patch",
        "Full Patch",
        "Delta Patch",
        "User Mode"
    };

    bool anyFlag = false;

    for (int i = 0; i < 8; i++) {

        if ((moduleFlags & (1u << i)) != 0) {

            report << "- "
                   << flagNames[i] << "\n";

            anyFlag = true;
        }
    }

    if (!anyFlag) {
        report << "Nenhuma flag conhecida ativada.\n";
    }

    // CABECALHOS OPCIONAIS

    report << "\n=== CABECALHOS OPCIONAIS ===\n";

    const uint64_t tableEnd =
        24ULL +
        static_cast<uint64_t>(optionalCount) * 8ULL;

    const bool optionalTableValid =
        optionalCount <= 8192 &&
        tableEnd <= static_cast<uint64_t>(size);

    if (!optionalTableValid) {

        report << "Tabela incompleta ou fora dos dados recebidos.\n";

        report << "Entradas declaradas: "
               << optionalCount << "\n";

        report << "Bytes necessarios: "
               << tableEnd << "\n";
    }
    else {

        for (uint32_t i = 0; i < optionalCount; i++) {

            const size_t entryOffset =
                24 + static_cast<size_t>(i) * 8;

            const uint32_t key =
                readBE32(data, entryOffset);

            const uint32_t value =
                readBE32(data, entryOffset + 4);

            const uint32_t headerId = key >> 8;
            const uint32_t sizeClass = key & 0xFF;

            report << "\n--------------------------------\n";

            report << "Entrada "
                   << (i + 1) << "\n";

            report << "Chave: "
                   << hexValue(key) << "\n";

            report << "ID: "
                   << hexValue(headerId) << "\n";

            report << "Classe de tamanho: "
                   << hexValue(sizeClass) << "\n";

            report << "Valor ou offset: "
                   << hexValue(value) << "\n";

            report << "Armazenamento: "
                   << describeOptionalHeader(sizeClass)
                   << "\n";

            if (sizeClass == 0x00 || sizeClass == 0x01) {

                report << "Valor inline: "
                       << hexValue(value) << "\n";

                continue;
            }

            const uint64_t externalOffset = value;

            uint64_t structureSize = 0;

            if (sizeClass == 0xFF) {

                if (!isRangeValid(size, externalOffset, 4)) {

                    report << "Estado: cabecalho de tamanho fora dos dados recebidos.\n";
                    continue;
                }

                structureSize = readBE32(
                    data,
                    static_cast<size_t>(externalOffset)
                );

                if (structureSize < 4) {

                    report << "Erro: tamanho da estrutura variavel invalido.\n";
                    continue;
                }
            }
            else {

                structureSize =
                    static_cast<uint64_t>(sizeClass) * 4ULL;
            }

            report << "Offset externo: "
                   << hexValue(value) << "\n";

            report << "Tamanho da estrutura: "
                   << structureSize << " bytes\n";

            if (!isRangeValid(
                size,
                externalOffset,
                structureSize
            )) {

                report << "Estado: estrutura incompleta nos dados recebidos.\n";

                if (externalOffset < static_cast<uint64_t>(size)) {

                    report << "Bytes disponiveis: "
                           << (static_cast<uint64_t>(size) - externalOffset)
                           << "\n";
                }

                continue;
            }

            const uint64_t previewLength =
                std::min<uint64_t>(structureSize, 32ULL);

            report << "Previa hexadecimal ("
                   << previewLength << " bytes):\n";

            report << hexPreview(
                data + static_cast<size_t>(externalOffset),
                static_cast<size_t>(previewLength)
            ) << "\n";
        }
    }

    // TAMANHO DA IMAGEM

    uint32_t imageSizeForFormat = 0;

    if (isRangeValid(size, securityOffset, 8)) {

        imageSizeForFormat =
            readBE32(
                data,
                static_cast<size_t>(securityOffset) + 4
            );
    }

    // ANALISE DO FORMATO

    report << analyzeFileFormat(
        data,
        size,
        optionalCount,
        tableEnd,
        imageSizeForFormat
    );

    // DADOS DA IMAGEM

    report << "\n=== DADOS DA IMAGEM ===\n";

    report << "Offset declarado: "
           << hexValue(imageDataOffset) << "\n";

    if (imageDataOffset < static_cast<uint32_t>(size)) {

        report << "Offset acessivel nos dados recebidos.\n";

        report << "Bytes disponiveis a partir do offset: "
               << (static_cast<uint64_t>(size) - imageDataOffset)
               << "\n";

        report << "Este offset indica o inicio dos dados da imagem no XEX.\n";

        report << "Os dados podem estar criptografados ou comprimidos.\n";

        report << "A assinatura PE nao sera validada diretamente neste ponto.\n";
    }
    else {

        report << "Offset fora dos dados recebidos.\n";
    }

    // ESTRUTURA DE SEGURANCA

    report << "\n=== ESTRUTURA DE SEGURANCA XEX2 ===\n";

    constexpr uint64_t SECURITY_FIXED_SIZE = 0x184;
    constexpr uint64_t PAGE_DESCRIPTOR_SIZE = 0x18;

    if (!isRangeValid(
        size,
        securityOffset,
        SECURITY_FIXED_SIZE
    )) {

        report << "Estrutura de seguranca incompleta nos dados recebidos.\n";

        report << "Bytes necessarios: "
               << SECURITY_FIXED_SIZE << "\n";
    }
    else {

        const size_t sec =
            static_cast<size_t>(securityOffset);

        const uint32_t securityHeaderSize =
            readBE32(data, sec);

        const uint32_t imageSize =
            readBE32(data, sec + 0x04);

        const uint32_t infoSize =
            readBE32(data, sec + 0x108);

        const uint32_t imageFlags =
            readBE32(data, sec + 0x10C);

        const uint32_t loadAddress =
            readBE32(data, sec + 0x110);

        const uint32_t importCount =
            readBE32(data, sec + 0x128);

        const uint32_t exportTable =
            readBE32(data, sec + 0x160);

        const uint32_t region =
            readBE32(data, sec + 0x178);

        const uint32_t allowedMedia =
            readBE32(data, sec + 0x17C);

        const uint32_t pageCount =
            readBE32(data, sec + 0x180);

        report << "Estrutura fixa: "
               << SECURITY_FIXED_SIZE << " bytes\n\n";

        report << "Tamanho do cabecalho: "
               << hexValue(securityHeaderSize) << "\n";

        report << "Tamanho da imagem: "
               << hexValue(imageSize) << "\n";

        report << "Tamanho das informacoes: "
               << hexValue(infoSize) << "\n";

        report << "Flags da imagem: "
               << hexValue(imageFlags) << "\n";

        if (imageFlags & 0x08) {
            report << "Flag identificada: XGD2 media only.\n";
        }

        report << "Endereco de carregamento: "
               << hexValue(loadAddress) << "\n";

        report << "Quantidade de imports: "
               << importCount << "\n";

        report << "Tabela de exports: "
               << hexValue(exportTable) << "\n";

        report << "Regiao: "
               << hexValue(region) << " - "
               << describeRegion(region) << "\n";

        report << "Midias permitidas: "
               << hexValue(allowedMedia) << "\n";

        if (allowedMedia & 0x04) {
            report << "Midia identificada: DVD/CD.\n";
        }

        report << "Quantidade de descritores de pagina: "
               << pageCount << "\n";

        // ASSINATURA RSA

        report << "\n--- ASSINATURA RSA ---\n";

        report << hexPreview(
            data + sec + 0x08,
            16
        ) << " ...\n";

        // HASH DA SECAO

        report << "\n--- HASH DA SECAO ---\n";

        report << hexPreview(
            data + sec + 0x114,
            20
        ) << "\n";

        // HASH DOS IMPORTS

        report << "\n--- HASH DOS IMPORTS ---\n";

        report << hexPreview(
            data + sec + 0x12C,
            20
        ) << "\n";

        // MEDIA ID

        report << "\n--- MEDIA ID ---\n";

        report << hexPreview(
            data + sec + 0x140,
            16
        ) << "\n";

        // CHAVE AES

        report << "\n--- CHAVE AES ---\n";

        report << hexPreview(
            data + sec + 0x150,
            16
        ) << "\n";

        // HASH DO CABECALHO

        report << "\n--- HASH DO CABECALHO ---\n";

        report << hexPreview(
            data + sec + 0x164,
            20
        ) << "\n";

        // DESCRITORES DE PAGINA

        report << "\n--- DESCRITORES DE PAGINA ---\n";

        const uint64_t descriptorsOffset =
            static_cast<uint64_t>(securityOffset) +
            SECURITY_FIXED_SIZE;

        const uint64_t descriptorsSize =
            static_cast<uint64_t>(pageCount) *
            PAGE_DESCRIPTOR_SIZE;

        const bool descriptorsValid =
            isRangeValid(
                size,
                descriptorsOffset,
                descriptorsSize
            );

        if (pageCount == 0) {

            report << "Nenhum descritor declarado.\n";
        }
        else if (!descriptorsValid) {

            report << "Tabela de descritores incompleta nos dados recebidos.\n";

            if (descriptorsOffset < static_cast<uint64_t>(size)) {

                report << "Bytes disponiveis: "
                       << (static_cast<uint64_t>(size) - descriptorsOffset)
                       << "\n";
            }

            report << "Bytes necessarios: "
                   << descriptorsSize << "\n";
        }
        else {

            const uint32_t maxDescriptors =
                std::min<uint32_t>(pageCount, 16);

            for (uint32_t i = 0; i < maxDescriptors; i++) {

                const size_t descriptorOffset =
                    static_cast<size_t>(
                        descriptorsOffset +
                        static_cast<uint64_t>(i) *
                        PAGE_DESCRIPTOR_SIZE
                    );

                const uint32_t descriptorValue =
                    readBE32(data, descriptorOffset);

                const uint32_t sectionType =
                    descriptorValue & 0x0F;

                const uint32_t descriptorPages =
                    descriptorValue >> 4;

                report << "\nDescritor "
                       << (i + 1) << "\n";

                report << "Valor: "
                       << hexValue(descriptorValue) << "\n";

                report << "Tipo: "
                       << sectionType << " - "
                       << describeSectionType(sectionType)
                       << "\n";

                report << "Quantidade de paginas: "
                       << descriptorPages << "\n";

                report << "Hash: "
                       << hexPreview(
                           data + descriptorOffset + 4,
                           20
                       ) << "\n";
            }

            if (pageCount > maxDescriptors) {

                report << "\nExibidos apenas os primeiros "
                       << maxDescriptors
                       << " descritores.\n";
            }
        }
    }

    // RESULTADO

    report << "\n=== RESULTADO ===\n";

    report << "Cabecalho XEX2 reconhecido.\n";

    report << "Tabela de cabecalhos opcionais: ";

    if (optionalTableValid) {
        report << "completa nos dados recebidos.\n";
    }
    else {
        report << "incompleta.\n";
    }

    report << "Identificacao do cabecalho FILE_FORMAT corrigida.\n";

    report << "Tipos de descritores de pagina corrigidos.\n";

    report << "Analise de criptografia e compressao implementada.\n";

    report << "Descriptografia e descompressao da imagem ainda pendentes.\n";

    report << "\nAVISO:\n";

    report << "A analise esta limitada aos "
           << size << " bytes recebidos pelo aplicativo.\n";

    report << "Nenhum dado fora desse intervalo foi acessado.\n";

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    const std::string result = report.str();

    return env->NewStringUTF(result.c_str());
}
