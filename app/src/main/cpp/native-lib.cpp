#include <jni.h>
#include <string>
#include <sstream>
#include <iomanip>
#include <cstdint>

extern "C"
JNIEXPORT jstring JNICALL
Java_com_fifa15_android_MainActivity_analyzeHeader(
    JNIEnv* env,
    jobject,
    jbyteArray input
) {
    if (input == nullptr) {
        return env->NewStringUTF("Erro: arquivo vazio.");
    }

    const jsize size = env->GetArrayLength(input);

    if (size == 0) {
        return env->NewStringUTF("Arquivo vazio.");
    }

    jbyte* bytes = env->GetByteArrayElements(input, nullptr);

    if (bytes == nullptr) {
        return env->NewStringUTF(
            "Erro: não foi possível acessar os bytes."
        );
    }

    const jsize count = size < 32 ? size : 32;

    std::ostringstream report;

    report << "FIFA 15 - Analisador nativo\n\n";
    report << "Tamanho recebido: " << size << " bytes\n";
    report << "Primeiros bytes: ";

    for (jsize i = 0; i < count; i++) {
        const uint8_t value =
            static_cast<uint8_t>(bytes[i]);

        report << std::hex
               << std::uppercase
               << std::setw(2)
               << std::setfill('0')
               << static_cast<int>(value)
               << " ";
    }

    report << "\n\nFormato identificado: ";

    if (size >= 4 &&
        static_cast<uint8_t>(bytes[0]) == 'X' &&
        static_cast<uint8_t>(bytes[1]) == 'E' &&
        static_cast<uint8_t>(bytes[2]) == 'X' &&
        static_cast<uint8_t>(bytes[3]) == '2') {

        report << "Executável Xbox 360 (XEX2)";

    } else if (size >= 4 &&
               static_cast<uint8_t>(bytes[0]) == 'X' &&
               static_cast<uint8_t>(bytes[1]) == 'E' &&
               static_cast<uint8_t>(bytes[2]) == 'X' &&
               static_cast<uint8_t>(bytes[3]) == '1') {

        report << "Executável Xbox (XEX1)";

    } else {

        report << "Formato não identificado";
    }

    env->ReleaseByteArrayElements(
        input,
        bytes,
        JNI_ABORT
    );

    return env->NewStringUTF(report.str().c_str());
}
