#include "app/src/main/cpp/native-lib.cpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <cstdint>
#include <exception>
#include <sstream>
#include <algorithm>

static bool writeTextFile(const std::string& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Nao foi possivel criar: " << path << "\n";
        return false;
    }

    file << content;
    file.close();

    if (!file) {
        std::cerr << "Erro ao gravar: " << path << "\n";
        return false;
    }

    return true;
}

static bool writeBinaryFile(
    const std::string& path,
    const std::vector<uint8_t>& data
) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Nao foi possivel criar: " << path << "\n";
        return false;
    }

    if (!data.empty()) {
        file.write(
            reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size())
        );
    }

    file.close();

    if (!file) {
        std::cerr << "Erro ao gravar: " << path << "\n";
        return false;
    }

    return true;
}

static std::string extractSection(
    const std::string& report,
    const std::string& startMarker,
    const std::string& endMarker,
    const std::string& title
) {
    const size_t start = report.find(startMarker);
    if (start == std::string::npos) {
        return title + "\n\nSecao nao encontrada no relatorio CFG.\n";
    }

    const size_t contentStart = start + startMarker.size();
    size_t end = std::string::npos;

    if (!endMarker.empty()) {
        end = report.find(endMarker, contentStart);
    }

    std::string result = title + "\n\n";
    if (end == std::string::npos) {
        result += report.substr(contentStart);
    } else {
        result += report.substr(contentStart, end - contentStart);
    }

    return result;
}

static std::string buildIndirectCallsReport(const std::string& cfgReport) {
    const std::string startMarker = "=== ARESTAS / REFERENCIAS CRUZADAS ===";
    const size_t start = cfgReport.find(startMarker);

    std::ostringstream out;
    out << "FIFA 15 - TRANSFERENCIAS INDIRETAS POWERPC\n\n";

    if (start == std::string::npos) {
        out << "Secao de arestas nao encontrada no relatorio CFG.\n";
        return out.str();
    }

    const size_t contentStart = start + startMarker.size();
    size_t end = cfgReport.find("=== LIMITACOES ===", contentStart);
    if (end == std::string::npos) end = cfgReport.size();

    std::istringstream lines(cfgReport.substr(contentStart, end - contentStart));
    std::string line;
    size_t matches = 0;

    while (std::getline(lines, line)) {
        std::string lower = line;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (lower.find("indirect") != std::string::npos ||
            lower.find("bctr") != std::string::npos ||
            lower.find("bctrl") != std::string::npos ||
            lower.find("return-via-lr") != std::string::npos ||
            lower.find("destino dinamico") != std::string::npos) {
            out << line << "\n";
            ++matches;
        }
    }

    if (matches == 0) {
        out << "Nenhuma aresta identificada pelos marcadores de transferencia indireta "
            << "foi encontrada no texto do CFG.\n";
    }

    out << "\nTotal de linhas selecionadas: " << matches << "\n";
    out << "Observacao: relatorio filtrado das arestas do CFG; nao representa "
        << "resolucao de destinos indiretos por analise de registradores.\n";

    return out.str();
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::cerr << "Uso: scanner <arquivo.xex>\n";
            return 1;
        }

        const std::string inputPath = argv[1];

        std::ifstream file(inputPath, std::ios::binary);
        if (!file) {
            std::cerr << "Erro ao abrir XEX: " << inputPath << "\n";
            return 2;
        }

        std::vector<uint8_t> xex(
            (std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>()
        );
        file.close();

        std::cout << "========================================\n";
        std::cout << " FIFA 15 - XEX2 / POWERPC SCANNER\n";
        std::cout << "========================================\n";
        std::cout << "Arquivo XEX: " << inputPath << "\n";
        std::cout << "Tamanho: " << xex.size() << " bytes\n";

        if (xex.size() < 24 ||
            readBE32(xex.data()) != 0x58455832) {
            std::cerr << "Arquivo XEX2 invalido.\n";
            return 3;
        }

        const uint32_t imageDataOffset = readBE32(xex.data() + 8);
        const uint32_t securityOffset = readBE32(xex.data() + 16);
        const uint32_t optionalCount = readBE32(xex.data() + 20);

        if (optionalCount > 8192) {
            std::cerr << "Quantidade de cabecalhos opcionais invalida.\n";
            return 4;
        }

        if (!isRangeValid(xex.size(), securityOffset, 0x184)) {
            std::cerr << "Cabecalho de seguranca incompleto ou fora do arquivo.\n";
            return 5;
        }

        XexInfo info;
        info.imageDataOffset = imageDataOffset;
        info.securityOffset = securityOffset;

        info.imageSize = readBE32(xex.data() + securityOffset + 4);
        info.pageCount = readBE32(xex.data() + securityOffset + 0x180);

        if (!findFileFormat(
                xex.data(),
                xex.size(),
                optionalCount,
                info)) {
            std::cerr << "FILE_FORMAT nao encontrado ou invalido.\n";
            return 6;
        }

        std::cout << "Tipo de compressao: "
                  << info.compressionType << "\n";
        std::cout << "Tipo de criptografia: "
                  << info.encryptionType << "\n";
        std::cout << "Tamanho PE esperado: "
                  << info.imageSize << " bytes\n";
        std::cout << "Paginas: " << info.pageCount << "\n";

        std::vector<uint8_t> reconstructed;
        std::string error;

        std::cout << "\nReconstruindo imagem XEX2...\n";

        if (!reconstructBasicImage(
                xex.data(),
                xex.size(),
                info,
                reconstructed,
                error)) {
            std::cerr << "Falha na reconstrucao: " << error << "\n";
            return 7;
        }

        std::cout << "Imagem reconstruida: "
                  << reconstructed.size() << " bytes\n";

        std::string peDetails;
        if (!validatePeImage(reconstructed, peDetails)) {
            std::cerr << "PE nao validado:\n"
                      << peDetails << "\n";
            return 8;
        }

        if (!writeBinaryFile(
                "output/default_reconstructed.exe",
                reconstructed)) {
            return 9;
        }

        std::cout << "\nExecutando scanner PowerPC...\n";

        const std::string scanReport =
            analyzePowerPcImage(reconstructed);

        if (!writeTextFile(
                "output/scan.txt",
                peDetails + "\n" + scanReport)) {
            return 10;
        }

        std::cout << "Executando analise heuristica de funcoes...\n";

        const std::string functionReport =
            analyzePowerPcFunctions(reconstructed);

        if (!writeTextFile(
                "output/functions.txt",
                peDetails + "\n" + functionReport)) {
            return 11;
        }

        std::cout << "Construindo relatorio de fluxo de controle...\n";

        const std::string controlFlowReport =
            analyzePowerPcControlFlow(reconstructed);

        if (!writeTextFile(
                "output/control_flow.txt",
                peDetails + "\n" + controlFlowReport)) {
            return 12;
        }

        const std::string basicBlocksReport = extractSection(
            controlFlowReport,
            "=== BLOCOS BASICOS ===",
            "=== ARESTAS / REFERENCIAS CRUZADAS ===",
            "FIFA 15 - BLOCOS BASICOS POWERPC"
        );

        if (!writeTextFile("output/basic_blocks.txt",
                           peDetails + "\n" + basicBlocksReport)) {
            return 13;
        }

        const std::string crossReferencesReport = extractSection(
            controlFlowReport,
            "=== ARESTAS / REFERENCIAS CRUZADAS ===",
            "=== LIMITACOES ===",
            "FIFA 15 - REFERENCIAS CRUZADAS POWERPC"
        );

        if (!writeTextFile("output/cross_references.txt",
                           peDetails + "\n" + crossReferencesReport)) {
            return 14;
        }

        const std::string indirectCallsReport =
            buildIndirectCallsReport(controlFlowReport);

        if (!writeTextFile("output/indirect_calls.txt",
                           peDetails + "\n" + indirectCallsReport)) {
            return 15;
        }

        std::cout << "\nAnalise concluida.\n";
        std::cout << "Relatorios gerados:\n";
        std::cout << " - output/scan.txt\n";
        std::cout << " - output/functions.txt\n";
        std::cout << " - output/control_flow.txt\n";
        std::cout << " - output/basic_blocks.txt\n";
        std::cout << " - output/cross_references.txt\n";
        std::cout << " - output/indirect_calls.txt\n";
        std::cout << " - output/default_reconstructed.exe\n";
        std::cout << "\nATENCAO: as analises de funcoes, blocos e fluxo de controle\n";
        std::cout << "sao estaticas/heuristicas e ainda nao representam traducao PowerPC.\n";

        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "Erro inesperado: " << e.what() << "\n";
        return 20;
    }
    catch (...) {
        std::cerr << "Erro desconhecido.\n";
        return 21;
    }
}
