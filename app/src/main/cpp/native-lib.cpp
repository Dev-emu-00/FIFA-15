#include <jni.h>
#include <string>
#include <sstream>
#include <iomanip>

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

    jsize size = env->GetArrayLength(input);

    if (size == 0) {
        return env->NewStringUTF("Arquivo vazio.");
    }

    jsize count = size < 32 ? size : 32;

    jbyte* bytes = env->GetByteArrayElements(input, nullptr);

    std::ostringstream report;

    report << "Tamanho recebido: " << size << " bytes\n";
    report << "Primeiros bytes: ";

    for (jsize i = 0; i < count; i++) {
        unsigned char value =
            static_cast<unsigned char>(bytes[i]);

        report << std::hex
               << std::uppercase
               << std::setw(2)
               << std::setfill('0')
               << static_cast<int>(value)
               << " ";
    }

    report << "\nFormato identificado: ";

    if (size >= 4 &&
        bytes[0] == 'X' &&
        bytes[1] == 'E' &&
        bytes[2] == 'X' &&
        (bytes[3] == '2' || bytes[3] == '1')) {

        report << "Executável Xbox (XEX)";
    } else {
        report << "Formato ainda não identificado";
    }

    env->ReleaseByteArrayElements(input, bytes, JNI_ABORT);

    return env->NewStringUTF(report.str().c_str());
}
