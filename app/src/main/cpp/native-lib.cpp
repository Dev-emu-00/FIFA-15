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

static std::string describeOptionalHeader(uint32_t dataSize) {
    if (dataSize == 0xFF) {
        return "Dados externos de tamanho variavel";
    }

    if (dataSize <= 4) {
        return "Valor armazenado diretamente na entrada";
    }

    return "Dados armazenados em offset externo";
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
    const uint32_t peOffset = readBE32(data, 8);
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
    report << "Offset PE: " << hexValue(peOffset) << "\n";
    report << "Reservado: " << hexValue(reserved) << "\n";

    report << "Offset de seguranca: "
           << hexValue(securityOffset) << "\n";

    report << "Quantidade de cabecalhos opcionais: "
           << optionalCount << "\n\n";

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

    // TABELA DE CABECALHOS OPCIONAIS

    report << "\n=== CABECALHOS OPCIONAIS ===\n";

    const uint64_t tableEnd =
        24ULL +
        static_cast<uint64_t>(optionalCount) * 8ULL;

    if (optionalCount > 8192 ||
        tableEnd > static_cast<uint64_t>(size)) {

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
            const uint32_t dataSize = key & 0xFF;

            report << "\n--------------------------------\n";

            report << "Entrada " << (i + 1) << "\n";

            report << "Chave: "
                   << hexValue(key) << "\n";

            report << "ID: "
                   << hexValue(headerId) << "\n";

            report << "Tamanho declarado: ";

            if (dataSize == 0xFF) {
                report << "Variavel (0xFF)\n";
            } else {
                report << dataSize << " bytes\n";
            }

            report << "Valor ou offset: "
                   << hexValue(value) << "\n";

            report << "Armazenamento: "
                   << describeOptionalHeader(dataSize)
                   << "\n";

            // VALOR DIRETO NA ENTRADA

            if (dataSize <= 4) {

                report << "Dados inline: "
                       << hexValue(value)
                       << "\n";
            }

            // ESTRUTURA EXTERNA

            else {

                const uint64_t externalOffset = value;

                uint64_t previewLength;

                if (dataSize == 0xFF) {
                    previewLength = 32;
                } else {
                    previewLength = std::min<uint64_t>(
                        static_cast<uint64_t>(dataSize),
                        static_cast<uint64_t>(32)
                    );
                }

                report << "Offset externo: "
                       << hexValue(value)
                       << "\n";

                if (externalOffset >=
                    static_cast<uint64_t>(size)) {

                    report << "Estado: offset fora dos dados recebidos.\n";

                } else {

                    const uint64_t available =
                        static_cast<uint64_t>(size) -
                        externalOffset;

                    const uint64_t actualLength =
                        std::min<uint64_t>(
                            previewLength,
                            available
                        );

                    if (isRangeValid(
                        static_cast<size_t>(size),
                        externalOffset,
                        actualLength
                    )) {

                        report << "Previa hexadecimal ("
                               << actualLength
                               << " bytes):\n";

                        report << hexPreview(
                            data + static_cast<size_t>(externalOffset),
                            static_cast<size_t>(actualLength)
                        ) << "\n";

                        if (actualLength < previewLength) {
                            report << "Aviso: dados recebidos insuficientes para a previa completa.\n";
                        }

                    } else {
                        report << "Erro: intervalo externo invalido.\n";
                    }
                }
            }
        }
    }

    // ANALISE DO OFFSET PE

    report << "\n=== ANALISE DA IMAGEM PE ===\n";

    if (isRangeValid(
        static_cast<size_t>(size),
        peOffset,
        4
    )) {

        const uint32_t peSignature =
            readBE32(data, peOffset);

        report << "Offset PE acessivel.\n";

        report << "Assinatura encontrada: "
               << hexValue(peSignature)
               << "\n";

        if (peSignature == 0x00004550) {
            report << "Assinatura PE (PE\\0\\0) reconhecida.\n";
        } else {
            report << "Assinatura PE esperada nao encontrada nesse offset.\n";
        }

    } else {
        report << "Offset PE fora dos dados recebidos.\n";
    }

    // ANALISE INICIAL DA ESTRUTURA DE SEGURANCA

    report << "\n=== ESTRUTURA DE SEGURANCA ===\n";

    if (isRangeValid(
        static_cast<size_t>(size),
        securityOffset,
        4
    )) {

        report << "Offset de seguranca acessivel.\n";

        report << "Primeiros bytes: "
               << hexPreview(
                   data + securityOffset,
                   4
               )
               << "\n";

        report << "A estrutura completa ainda precisa ser decodificada.\n";

    } else {
        report << "Offset de seguranca fora dos dados recebidos.\n";
    }

    // RESULTADO

    report << "\n=== RESULTADO ===\n";

    report << "Cabecalho XEX2 reconhecido.\n";

    report << "Entradas opcionais verificadas: ";

    if (tableEnd <= static_cast<uint64_t>(size) &&
        optionalCount <= 8192) {

        report << optionalCount << "\n";

    } else {
        report << "Tabela incompleta.\n";
    }

    report << "Previa de estruturas externas implementada.\n";

    report << "Decodificacao completa da imagem PE ainda pendente.\n";

    report << "Decodificacao completa dos dados de seguranca ainda pendente.\n";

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
