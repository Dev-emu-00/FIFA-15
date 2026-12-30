#include <jni.h>
#include <cstdint>
#include <cstddef>
#include <sstream>
#include <iomanip>
#include <string>
#include <algorithm>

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
        return "Valor inline com semantica de ponteiro";
    }

    if (sizeClass == 0xFF) {
        return "Estrutura externa de tamanho variavel";
    }

    return "Estrutura externa de tamanho fixo";
}

static const char* describeSectionType(uint32_t type) {
    switch (type) {
        case 0:
            return "Codigo";
        case 1:
            return "Dados somente leitura";
        case 2:
            return "Dados";
        case 3:
            return "Dados de descarte";
        default:
            return "Tipo nao identificado";
    }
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

    jbyte* bytes = env->GetByteArrayElements(input, nullptr);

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
    report << "Flags: " << hexValue(moduleFlags) << "\n";

    report << "Offset dos dados da imagem: "
           << hexValue(imageDataOffset) << "\n";

    report << "Reservado: "
           << hexValue(reserved) << "\n";

    report << "Offset de seguranca: "
           << hexValue(securityOffset) << "\n";

    report << "Quantidade de cabecalhos opcionais: "
           << optionalCount << "\n";

    report << "\n";

    // FLAGS DO MODULO

    report << "=== FLAGS DO MODULO ===\n";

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
            report << "- " << flagNames[i] << "\n";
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

    } else {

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
            report << "Entrada " << (i + 1) << "\n";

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

            // VALORES INLINE

            if (sizeClass == 0x00 ||
                sizeClass == 0x01) {

                report << "Valor inline: "
                       << hexValue(value) << "\n";

                continue;
            }

            // ESTRUTURAS EXTERNAS

            const uint64_t externalOffset = value;

            uint64_t structureSize = 0;

            if (sizeClass == 0xFF) {

                // ESTRUTURA DE TAMANHO VARIAVEL:
                // PRIMEIRO U32 CONTEM O TAMANHO.

                if (!isRangeValid(
                    static_cast<size_t>(size),
                    externalOffset,
                    4
                )) {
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

            } else {

                // TAMANHO FIXO:
                // CLASSE MULTIPLICADA POR 4 BYTES.

                structureSize =
                    static_cast<uint64_t>(sizeClass) * 4ULL;
            }

            report << "Offset externo: "
                   << hexValue(value) << "\n";

            report << "Tamanho da estrutura: "
                   << structureSize << " bytes\n";

            if (!isRangeValid(
                static_cast<size_t>(size),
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
                   << previewLength
                   << " bytes):\n";

            report << hexPreview(
                data + static_cast<size_t>(externalOffset),
                static_cast<size_t>(previewLength)
            ) << "\n";
        }
    }

    // OFFSET DOS DADOS DA IMAGEM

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

    } else {

        report << "Offset fora dos dados recebidos.\n";
    }

    // ESTRUTURA DE SEGURANCA XEX2

    report << "\n=== ESTRUTURA DE SEGURANCA XEX2 ===\n";

    constexpr uint64_t SECURITY_FIXED_SIZE = 0x184;
    constexpr uint64_t PAGE_DESCRIPTOR_SIZE = 0x18;

    if (!isRangeValid(
        static_cast<size_t>(size),
        securityOffset,
        SECURITY_FIXED_SIZE
    )) {

        report << "Estrutura de seguranca incompleta nos dados recebidos.\n";

        report << "Bytes necessarios: "
               << SECURITY_FIXED_SIZE << "\n";

    } else {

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

        report << "Endereco de carregamento: "
               << hexValue(loadAddress) << "\n";

        report << "Quantidade de imports: "
               << importCount << "\n";

        report << "Tabela de exports: "
               << hexValue(exportTable) << "\n";

        report << "Regiao: "
               << hexValue(region) << "\n";

        report << "Midias permitidas: "
               << hexValue(allowedMedia) << "\n";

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

        // HASH DA TABELA DE IMPORTACAO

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
                static_cast<size_t>(size),
                descriptorsOffset,
                descriptorsSize
            );

        if (pageCount == 0) {

            report << "Nenhum descritor declarado.\n";

        } else if (!descriptorsValid) {

            report << "Tabela de descritores incompleta nos dados recebidos.\n";

            if (descriptorsOffset < static_cast<uint64_t>(size)) {
                report << "Bytes disponiveis: "
                       << (static_cast<uint64_t>(size) - descriptorsOffset)
                       << "\n";
            }

            report << "Bytes necessarios: "
                   << descriptorsSize << "\n";

        } else {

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

                report << "\nDescritor " << (i + 1) << "\n";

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
    } else {
        report << "incompleta.\n";
    }

    report << "Interpretacao das classes de tamanho corrigida.\n";

    report << "Estrutura de seguranca XEX2 analisada quando disponivel.\n";

    report << "Descritores de pagina analisados quando disponiveis.\n";

    report << "Descriptografia e descompressao da imagem ainda pendentes.\n";

    report << "\nAVISO:\n";

    report << "A analise esta limitada aos "
           << size
           << " bytes recebidos pelo aplicativo.\n";

    report << "Nenhum dado fora desse intervalo foi acessado.\n";

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    const std::string result = report.str();

    return env->NewStringUTF(result.c_str());
}
