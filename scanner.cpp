#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <sys/types.h>
#include <cerrno>
#include <cstring>

// O scanner reutiliza o parser XEX/PE e as analises PowerPC do projeto.
#include "app/src/main/cpp/native-lib.cpp"

// Camada adicional de recuperacao heuristica, prologos/epilogos,
// grafo de chamadas, CTR e desvios ainda nao resolvidos.
#include "ppc_advanced_analysis.h"

static bool ensureDirectory(const std::string& path) {
    if (::mkdir(path.c_str(), 0755) == 0) return true;
    return errno == EEXIST;
}

static bool writeBinaryFile(const std::string& path,
                            const std::vector<uint8_t>& data) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
    }
    return static_cast<bool>(out);
}

static bool writeTextFile(const std::string& path,
                          const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(out);
}

static std::vector<uint8_t> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Nao foi possivel abrir: " + path);

    in.seekg(0, std::ios::end);
    const std::streamoff length = in.tellg();
    if (length <= 0) throw std::runtime_error("Arquivo vazio ou invalido: " + path);
    in.seekg(0, std::ios::beg);

    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    in.read(reinterpret_cast<char*>(bytes.data()), length);
    if (!in) throw std::runtime_error("Falha ao ler o arquivo: " + path);
    return bytes;
}

static uint32_t readBE32Checked(const std::vector<uint8_t>& data,
                                size_t offset,
                                const char* fieldName) {
    if (offset > data.size() || data.size() - offset < 4) {
        throw std::runtime_error(std::string("Cabecalho XEX truncado ao ler ") +
                                 fieldName);
    }
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
            static_cast<uint32_t>(data[offset + 3]);
}

static void writeOrThrow(const std::string& name,
                         const std::string& content) {
    const std::string path = "output/" + name;
    if (!writeTextFile(path, content)) {
        throw std::runtime_error("Nao foi possivel gravar " + path);
    }
}

static int runScanner(const std::string& xexPath) {
    if (!ensureDirectory("output")) {
        throw std::runtime_error("Nao foi possivel criar a pasta output/");
    }

    const std::vector<uint8_t> xex = readFile(xexPath);

    // Cabecalho XEX2:
    // +0x00 magic, +0x08 endereco/offset dos dados PE,
    // +0x10 offset da estrutura de seguranca, +0x14 numero de headers opcionais.
    if (xex.size() < 24) {
        throw std::runtime_error("Arquivo pequeno demais para ser um XEX2.");
    }

    const uint32_t magic = readBE32Checked(xex, 0, "magic");
    if (magic != 0x58455832u) {
        std::ostringstream msg;
        msg << "Magic XEX2 invalida: 0x" << std::hex << magic;
        throw std::runtime_error(msg.str());
    }

    const uint32_t imageDataOffset = readBE32Checked(xex, 8, "imageDataOffset");
    const uint32_t securityOffset = readBE32Checked(xex, 16, "securityOffset");
    const uint32_t optionalCount = readBE32Checked(xex, 20, "optionalCount");

    if (imageDataOffset >= xex.size()) {
        throw std::runtime_error("imageDataOffset aponta para fora do arquivo.");
    }
    if (securityOffset > xex.size() || xex.size() - securityOffset < 8) {
        throw std::runtime_error("securityOffset aponta para uma estrutura invalida.");
    }

    XexInfo info{};
    info.imageDataOffset = imageDataOffset;
    info.securityOffset = securityOffset;

    // O tamanho da imagem fica no campo Image Size da estrutura de seguranca.
    // O parser findFileFormat completa os metadados de formato/blocos.
    info.imageSize = readBE32Checked(xex, static_cast<size_t>(securityOffset) + 4,
                                     "security.ImageSize");
    info.pageCount = (info.imageSize + 0xFFFu) / 0x1000u;

    if (!findFileFormat(xex.data(), xex.size(), optionalCount, info)) {
        throw std::runtime_error(
            "findFileFormat nao conseguiu identificar o formato dos dados XEX.");
    }

    std::vector<uint8_t> reconstructed;
    std::string reconstructionError;
    if (!reconstructBasicImage(xex.data(), xex.size(), info,
                               reconstructed, reconstructionError)) {
        throw std::runtime_error(
            "Falha ao reconstruir a imagem PE: " + reconstructionError);
    }

    std::string peDetails;
    if (!validatePeImage(reconstructed, peDetails)) {
        throw std::runtime_error(
            "A imagem reconstruida nao passou na validacao PE:\n" + peDetails);
    }

    if (!writeBinaryFile("output/default_reconstructed.exe", reconstructed)) {
        throw std::runtime_error(
            "Nao foi possivel gravar output/default_reconstructed.exe");
    }

    // Relatorios basicos que ja existiam no scanner.
    const std::string scan = analyzePowerPcImage(reconstructed);
    const std::string functions = analyzePowerPcFunctions(reconstructed);
    const std::string controlFlow = analyzePowerPcControlFlow(reconstructed);

    std::ostringstream scanReport;
    scanReport << "FIFA 15 - ANALISE POWERPC\n\n"
               << "Arquivo de entrada: " << xexPath << "\n"
               << "Tamanho XEX: " << xex.size() << " bytes\n"
               << "Tamanho PE reconstruido: " << reconstructed.size() << " bytes\n"
               << "Image data offset: 0x" << std::hex << imageDataOffset << "\n"
               << "Security offset: 0x" << std::hex << securityOffset << "\n\n"
               << peDetails << "\n" << scan;

    writeOrThrow("scan.txt", scanReport.str());
    writeOrThrow("functions.txt", functions);
    writeOrThrow("control_flow.txt", controlFlow);

    // Relatorios avancados integrados ao mesmo scanner.
    fifa15_ppc_advanced::Reports advanced;
    std::string advancedError;
    if (!fifa15_ppc_advanced::generate(reconstructed, advanced, advancedError)) {
        throw std::runtime_error(
            "A analise PowerPC avancada falhou: " + advancedError);
    }

    writeOrThrow("function_recovery.txt", advanced.recovery);
    writeOrThrow("function_prologues.txt", advanced.prologues);
    writeOrThrow("function_epilogues.txt", advanced.epilogues);
    writeOrThrow("call_graph.txt", advanced.callGraph);
    writeOrThrow("ctr_analysis.txt", advanced.ctr);
    writeOrThrow("unresolved_branches.txt", advanced.unresolved);

    std::ostringstream execution;
    execution << "Scanner concluido.\n"
              << "XEX: " << xexPath << "\n"
              << "Bytes XEX: " << xex.size() << "\n"
              << "Bytes PE reconstruido: " << reconstructed.size() << "\n"
              << "Relatorios gerados: 9\n"
              << " - scan.txt\n"
              << " - functions.txt\n"
              << " - control_flow.txt\n"
              << " - function_recovery.txt\n"
              << " - function_prologues.txt\n"
              << " - function_epilogues.txt\n"
              << " - call_graph.txt\n"
              << " - ctr_analysis.txt\n"
              << " - unresolved_branches.txt\n";
    writeOrThrow("execution.log", execution.str());

    std::cout << execution.str();
    return 0;
}

int main(int argc, char** argv) {
    try {
        if (argc < 2 || argc > 2) {
            std::cerr << "Uso: " << argv[0] << " <caminho-para-default.xex>\n";
            return 2;
        }
        return runScanner(argv[1]);
    } catch (const std::exception& e) {
        std::cerr << "ERRO: " << e.what() << "\n";
        return 1;
    }
}
