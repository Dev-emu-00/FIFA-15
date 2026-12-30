#include <jni.h>
#include <cstdint>
#include <sstream>
#include <iomanip>
#include <string>

static uint32_t readBE32(const uint8_t* data, size_t offset) {
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
           static_cast<uint32_t>(data[offset + 3]);
}

static std::string hexValue(uint32_t value) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex
        << std::setw(8) << std::setfill('0') << value;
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
        return env->NewStringUTF("Erro: arquivo não recebido.");
    }

    const jsize size = env->GetArrayLength(input);

    if (size < 24) {
        return env->NewStringUTF(
            "Erro: arquivo muito pequeno para um cabeçalho XEX."
        );
    }

    jbyte* bytes = env->GetByteArrayElements(input, nullptr);

    if (bytes == nullptr) {
        return env->NewStringUTF(
            "Erro: não foi possível acessar os dados."
        );
    }

    const uint8_t* data =
        reinterpret_cast<const uint8_t*>(bytes);

    std::ostringstream report;

    const uint32_t magic = readBE32(data, 0);

    if (magic != 0x58455832) {
        env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);
        return env->NewStringUTF(
            "Formato inválido: o arquivo não possui assinatura XEX2."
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

    report << "=== CABECALHO PRINCIPAL ===\n";

    report << "Assinatura: XEX2\n";
    report << "Flags: " << hexValue(moduleFlags) << "\n";
    report << "Offset PE: " << hexValue(peOffset) << "\n";
    report << "Reservado: " << hexValue(reserved) << "\n";
    report << "Offset de seguranca: "
           << hexValue(securityOffset) << "\n";

    report << "Quantidade de cabecalhos opcionais: "
           << optionalCount << "\n\n";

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

    report << "\n=== CABECALHOS OPCIONAIS ===\n";

    const uint64_t tableEnd =
        24ULL + static_cast<uint64_t>(optionalCount) * 8ULL;

    if (optionalCount > 8192 || tableEnd > static_cast<uint64_t>(size)) {
        report << "Tabela incompleta ou fora dos dados recebidos.\n";
        report << "Entradas declaradas: " << optionalCount << "\n";
        report << "Bytes necessarios: " << tableEnd << "\n";
    } else {

        for (uint32_t i = 0; i < optionalCount; i++) {

            const size_t offset = 24 + static_cast<size_t>(i) * 8;

            const uint32_t key = readBE32(data, offset);
            const uint32_t value = readBE32(data, offset + 4);

            const uint32_t headerId = key >> 8;
            const uint32_t dataType = key & 0xFF;

            report << "\nEntrada " << (i + 1) << "\n";

            report << "Chave: " << hexValue(key) << "\n";
            report << "ID: " << hexValue(headerId) << "\n";
            report << "Tipo/tamanho: " << dataType << "\n";
            report << "Valor ou offset: " << hexValue(value) << "\n";

            if (dataType == 0xFF) {
                report << "Armazenamento: estrutura em offset externo.\n";
            } else if (dataType == 0x00 || dataType == 0x01) {
                report << "Armazenamento: valor inline.\n";
            } else {
                report << "Armazenamento: estrutura de tamanho fixo.\n";
            }
        }
    }

    report << "\n=== RESULTADO ===\n";
    report << "Cabecalho XEX2 reconhecido.\n";
    report << "Analise estrutural inicial concluida.\n";
    report << "A imagem PE e os dados de seguranca ainda nao foram decodificados.\n";

    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);

    return env->NewStringUTF(report.str().c_str());
}
