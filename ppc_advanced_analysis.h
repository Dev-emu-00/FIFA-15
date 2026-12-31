#pragma once

// Analise avancada estatica PowerPC para o projeto FIFA 15.
// Incluir DEPOIS de native-lib.cpp no scanner.cpp:
//   #include "app/src/main/cpp/native-lib.cpp"
//   #include "ppc_advanced_analysis.h"
//
// Esta camada reutiliza PeSection, parsePpcPe, readPpcInstruction,
// calculatePpcBranchTarget, formatPpcAddress, isRangeValid e hexValue.
// Os resultados sao heuristicas estaticas; nao substituem XenonRecomp.

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fifa15_ppc_advanced {

struct Instruction {
    uint32_t rva = 0;
    uint32_t word = 0;
    uint32_t op = 0;
    bool link = false;
};

struct SectionView {
    PeSection pe;
    size_t originalIndex = 0;
};

struct Candidate {
    uint32_t rva = 0;
    int score = 0;
    std::set<std::string> evidence;
};

static bool isExecutable(const PeSection& s) {
    return (s.characteristics & 0x20000000u) != 0 && s.rawSize >= 4;
}

static bool getInstruction(const std::vector<uint8_t>& image,
                           const std::vector<SectionView>& sections,
                           uint32_t rva, uint32_t& word) {
    for (const SectionView& v : sections) {
        const PeSection& s = v.pe;
        if (rva < s.virtualAddress) continue;
        const uint64_t delta = static_cast<uint64_t>(rva) - s.virtualAddress;
        if (delta + 4 > s.rawSize || (delta & 3u)) continue;
        if (!isRangeValid(image.size(), s.rawOffset + delta, 4)) return false;
        word = readPpcInstruction(image.data() + s.rawOffset + static_cast<size_t>(delta));
        return true;
    }
    return false;
}

static bool isStwuR1(uint32_t w) {
    // stwu r1, D(r1): opcode 37, RS=1, RA=1.
    return (w >> 26) == 37 && ((w >> 21) & 31u) == 1 &&
           ((w >> 16) & 31u) == 1;
}

static bool isMflrR0(uint32_t w) {
    // mflr r0 = mfspr r0,8.
    return w == 0x7C0802A6u;
}

static bool isMtlrR0(uint32_t w) {
    return w == 0x7C0803A6u;
}

static bool isLwzR0FromStack(uint32_t w) {
    return (w >> 26) == 32 && ((w >> 21) & 31u) == 0 &&
           ((w >> 16) & 31u) == 1;
}

static bool isStwR0ToStack(uint32_t w) {
    return (w >> 26) == 36 && ((w >> 21) & 31u) == 0 &&
           ((w >> 16) & 31u) == 1;
}

static bool isAddiR1R1(uint32_t w) {
    return (w >> 26) == 14 && ((w >> 21) & 31u) == 1 &&
           ((w >> 16) & 31u) == 1;
}

static bool isDirectBranch(uint32_t w) {
    const uint32_t op = w >> 26;
    return op == 18 || op == 16;
}

static uint32_t branchTargetRva(uint32_t w, uint32_t atRva,
                                uint64_t imageBase, bool conditional) {
    const uint64_t va = calculatePpcBranchTarget(w, atRva, imageBase, conditional);
    if (va < imageBase || va - imageBase > UINT32_MAX) return UINT32_MAX;
    return static_cast<uint32_t>(va - imageBase);
}

static bool inExecutable(const std::vector<SectionView>& sections, uint32_t rva) {
    for (const SectionView& v : sections) {
        const PeSection& s = v.pe;
        if (rva < s.virtualAddress) continue;
        const uint64_t d = static_cast<uint64_t>(rva) - s.virtualAddress;
        if (d < s.rawSize && !(d & 3u)) return true;
    }
    return false;
}

static std::vector<SectionView> loadSections(const std::vector<uint8_t>& image,
                                              uint64_t& imageBase,
                                              uint32_t& entryPoint,
                                              uint16_t& machine,
                                              std::string& error) {
    std::vector<PeSection> parsed;
    if (!parsePpcPe(image, imageBase, entryPoint, parsed, machine, error))
        return {};
    std::vector<SectionView> result;
    for (size_t i = 0; i < parsed.size(); ++i) {
        if (!isExecutable(parsed[i])) continue;
        if (!isRangeValid(image.size(), parsed[i].rawOffset, parsed[i].rawSize))
            continue;
        SectionView v;
        v.pe = parsed[i];
        v.originalIndex = i;
        result.push_back(v);
    }
    return result;
}

static std::vector<Instruction> scan(const std::vector<uint8_t>& image,
                                     const std::vector<SectionView>& sections) {
    std::vector<Instruction> result;
    for (const SectionView& v : sections) {
        const PeSection& s = v.pe;
        const uint32_t count = s.rawSize / 4;
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t rva64 = static_cast<uint64_t>(s.virtualAddress) +
                                   static_cast<uint64_t>(i) * 4;
            if (rva64 > UINT32_MAX) break;
            Instruction x;
            x.rva = static_cast<uint32_t>(rva64);
            x.word = readPpcInstruction(image.data() + s.rawOffset +
                                        static_cast<size_t>(i) * 4);
            x.op = x.word >> 26;
            x.link = (x.word & 1u) != 0;
            result.push_back(x);
        }
    }
    return result;
}

static std::map<uint32_t, Candidate> recoverCandidates(
        const std::vector<uint8_t>& image,
        const std::vector<SectionView>& sections,
        const std::vector<Instruction>& instructions,
        uint64_t imageBase, uint32_t entryPoint) {
    std::map<uint32_t, Candidate> candidates;
    auto add = [&](uint32_t rva, int score, const std::string& why) {
        if (rva == UINT32_MAX || !inExecutable(sections, rva)) return;
        Candidate& c = candidates[rva];
        c.rva = rva;
        c.score += score;
        c.evidence.insert(why);
    };

    if (entryPoint && inExecutable(sections, entryPoint))
        add(entryPoint, 5, "entry-point");

    for (size_t i = 0; i < instructions.size(); ++i) {
        const Instruction& x = instructions[i];
        if (isDirectBranch(x.word) && x.link) {
            const uint32_t target = branchTargetRva(
                x.word, x.rva, imageBase, x.op == 16);
            add(target, x.op == 18 ? 3 : 2,
                x.op == 18 ? "destino-de-BL" : "destino-de-BCL");
        }

        // Reconhece padroes de prologo em uma janela curta antes do endereco.
        uint32_t w0 = 0, w1 = 0, w2 = 0, w3 = 0;
        const bool have0 = getInstruction(image, sections, x.rva, w0);
        const bool have1 = x.rva <= UINT32_MAX - 4 &&
                           getInstruction(image, sections, x.rva + 4, w1);
        const bool have2 = x.rva <= UINT32_MAX - 8 &&
                           getInstruction(image, sections, x.rva + 8, w2);
        const bool have3 = x.rva <= UINT32_MAX - 12 &&
                           getInstruction(image, sections, x.rva + 12, w3);

        if (have0 && isMflrR0(w0) && have1 && isStwR0ToStack(w1))
            add(x.rva, 4, "prologo-mflr-stw-lr");
        if (have0 && isStwuR1(w0))
            add(x.rva, 4, "prologo-stwu-r1");
        if (have0 && isMflrR0(w0) && have1 && isStwR0ToStack(w1) &&
            have2 && isStwuR1(w2))
            add(x.rva, 2, "prologo-completo-mflr-stw-stwu");
        (void)w3;
    }
    return candidates;
}

static std::string functionRecoveryReport(const std::vector<Candidate>& candidates,
                                          uint64_t imageBase,
                                          uint32_t entryPoint) {
    std::ostringstream o;
    o << "FIFA 15 - RECUPERACAO HEURISTICA DE FUNCOES POWERPC\n\n";
    o << "Candidatos encontrados: " << candidates.size() << "\n";
    o << "Pontuacao e evidencias sao heuristicas, nao prova de funcao.\n\n";
    for (size_t i = 0; i < candidates.size(); ++i) {
        const Candidate& c = candidates[i];
        o << "Candidato " << (i + 1) << ": RVA " << hexValue(c.rva)
          << " | VA " << formatPpcAddress(imageBase + c.rva)
          << " | score " << c.score;
        if (c.rva == entryPoint) o << " | ENTRY POINT";
        o << "\nEvidencias:";
        for (const std::string& e : c.evidence) o << " " << e;
        o << "\n\n";
    }
    o << "LIMITACAO: nao ha analise completa de fluxo de dados, simbolos, "
      << "jump tables ou convencao de chamadas.\n";
    return o.str();
}

static std::string prologueReport(const std::vector<uint8_t>& image,
                                  const std::vector<SectionView>& sections) {
    std::ostringstream o;
    uint64_t stwu = 0, mflr = 0, saveLr = 0, combined = 0;
    o << "FIFA 15 - PADROES DE PROLOGO POWERPC\n\n";
    for (const SectionView& s : sections) {
        const uint32_t count = s.pe.rawSize / 4;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t rva = s.pe.virtualAddress + i * 4;
            const uint32_t w = readPpcInstruction(image.data() + s.pe.rawOffset + i * 4);
            if (isStwuR1(w)) {
                ++stwu;
                o << "stwu r1,r1 em " << hexValue(rva) << " instrucao "
                  << hexValue(w) << "\n";
            }
            if (isMflrR0(w)) {
                ++mflr;
                uint32_t next = 0;
                if (rva <= UINT32_MAX - 4 &&
                    getInstruction(image, sections, rva + 4, next) &&
                    isStwR0ToStack(next)) {
                    ++combined;
                    ++saveLr;
                    o << "mflr r0 + stw r0,stack em " << hexValue(rva)
                      << " / " << hexValue(rva + 4) << "\n";
                } else {
                    o << "mflr r0 em " << hexValue(rva) << "\n";
                }
            }
        }
    }
    o << "\nResumo:\nstwu r1: " << stwu << "\nmflr r0: " << mflr
      << "\nsalvamento LR detectado: " << saveLr
      << "\npadroes mflr+stw: " << combined << "\n";
    return o.str();
}

static std::string epilogueReport(const std::vector<uint8_t>& image,
                                  const std::vector<SectionView>& sections) {
    std::ostringstream o;
    uint64_t restore = 0, mtlr = 0, addi = 0, blr = 0, sequences = 0;
    o << "FIFA 15 - PADROES DE EPILOGO POWERPC\n\n";
    for (const SectionView& s : sections) {
        const uint32_t count = s.pe.rawSize / 4;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t rva = s.pe.virtualAddress + i * 4;
            const uint32_t w = readPpcInstruction(image.data() + s.pe.rawOffset + i * 4);
            if (isLwzR0FromStack(w)) {
                ++restore;
                uint32_t a = 0, b = 0;
                const bool haveA = rva <= UINT32_MAX - 4 &&
                    getInstruction(image, sections, rva + 4, a);
                const bool haveB = rva <= UINT32_MAX - 8 &&
                    getInstruction(image, sections, rva + 8, b);
                if (haveA && isMtlrR0(a) && haveB && isAddiR1R1(b)) {
                    ++sequences;
                    o << "lwz r0,stack; mtlr r0; addi r1,r1 em "
                      << hexValue(rva) << " - " << hexValue(rva + 8) << "\n";
                } else {
                    o << "restauracao potencial de LR em " << hexValue(rva) << "\n";
                }
            }
            if (isMtlrR0(w)) ++mtlr;
            if (isAddiR1R1(w)) ++addi;
            if (isPpcBlr(w)) {
                ++blr;
                o << "blr em " << hexValue(rva) << "\n";
            }
        }
    }
    o << "\nResumo:\nlwz r0,stack: " << restore << "\nmtlr r0: " << mtlr
      << "\naddi r1,r1: " << addi << "\nblr: " << blr
      << "\nsequencias de epilogo reconhecidas: " << sequences << "\n";
    return o.str();
}

static std::string callGraphReport(const std::vector<Instruction>& instructions,
                                   uint64_t imageBase,
                                   const std::vector<SectionView>& sections) {
    std::ostringstream o;
    uint64_t direct = 0, conditional = 0, outside = 0;
    o << "FIFA 15 - GRAFO DE CHAMADAS DIRETAS POWERPC\n\n";
    for (const Instruction& x : instructions) {
        if (!isDirectBranch(x.word) || !x.link) continue;
        const uint32_t target = branchTargetRva(
            x.word, x.rva, imageBase, x.op == 16);
        if (x.op == 18) ++direct; else ++conditional;
        const bool valid = target != UINT32_MAX && inExecutable(sections, target);
        if (!valid) ++outside;
        o << hexValue(x.rva) << (x.op == 18 ? " --BL--> " : " --BCL--> ");
        if (valid) o << hexValue(target);
        else o << "ALVO NAO MAPEADO (" << hexValue(target) << ")";
        o << "\n";
    }
    o << "\nChamadas BL: " << direct << "\nChamadas BCL: " << conditional
      << "\nAlvos fora de secoes executaveis/alinhadas: " << outside << "\n";
    o << "Chamadas indiretas nao sao ligadas a nos sem resolver CTR.\n";
    return o.str();
}

static bool isAnyControlTransfer(uint32_t w) {
    const uint32_t op = w >> 26;
    if (op == 16 || op == 18) return true;
    return isPpcBctr(w) || isPpcBctrl(w) ||
           isPpcBclr(w) || isPpcBclrl(w) || isPpcBlr(w);
}

static std::string ctrReport(const std::vector<Instruction>& instructions) {
    std::ostringstream o;
    uint64_t mtctr = 0, bctr = 0, bctrl = 0, pairs = 0;
    o << "FIFA 15 - ANALISE LOCAL DE CTR POWERPC\n\n";
    for (size_t i = 0; i < instructions.size(); ++i) {
        const uint32_t w = instructions[i].word;
        const bool isMt = isPpcMtctr(w);
        if (isMt) ++mtctr;
        if (!isPpcBctr(w) && !isPpcBctrl(w)) continue;
        if (isPpcBctr(w)) ++bctr;
        if (isPpcBctrl(w)) ++bctrl;
        const uint32_t branchRva = instructions[i].rva;
        bool found = false;
        uint32_t sourceReg = 0;
        uint32_t mtRva = 0;
        // MTCTR XO form: RS is bits 21..25. BCTR/BCTRL nao codifica
        // o GPR de origem, portanto nao existe "wanted" a comparar no branch.
        // Procuramos apenas o MTCTR mais proximo na janela, sem atravessar
        // outra transferencia de controle. Isso e uma associacao local,
        // nao uma prova de que o valor ainda esteja intacto no CTR.
        const size_t begin = i > 8 ? i - 8 : 0;
        for (size_t j = i; j-- > begin;) {
            if (instructions[j + 1].rva - instructions[j].rva != 4) break;
            const uint32_t prev = instructions[j].word;
            if (isAnyControlTransfer(prev)) break;
            if (isPpcMtctr(prev)) {
                sourceReg = (prev >> 21) & 31u;
                mtRva = instructions[j].rva;
                found = true;
                break;
            }
        }
        if (found) ++pairs;
        o << (isPpcBctrl(w) ? "BCTRL" : "BCTR") << " em "
          << hexValue(branchRva) << " | CTR origem: ";
        if (found)
            o << "registrador r" << sourceReg << " carregado por MTCTR em "
              << hexValue(mtRva) << " (destino ainda nao resolvido)";
        else
            o << "nao identificado na janela local";
        o << "\n";
    }
    o << "\nMTCTR: " << mtctr << "\nBCTR: " << bctr
      << "\nBCTRL: " << bctrl
      << "\nPares locais MTCTR/CTR: " << pairs << "\n";
    o << "IMPORTANTE: a proximidade nao prova o valor do CTR. Este relatorio "
      << "nao resolve completamente a origem do registrador nem tabelas de saltos.\n";
    return o.str();
}

static std::string unresolvedBranchesReport(
        const std::vector<Instruction>& instructions,
        uint64_t imageBase,
        const std::vector<SectionView>& sections) {
    std::ostringstream o;
    uint64_t directUnmapped = 0, indirect = 0, lr = 0;
    o << "FIFA 15 - DESVIOS E DESTINOS NAO RESOLVIDOS\n\n";
    for (const Instruction& x : instructions) {
        if (isDirectBranch(x.word)) {
            const uint32_t target = branchTargetRva(
                x.word, x.rva, imageBase, x.op == 16);
            if (target == UINT32_MAX || !inExecutable(sections, target)) {
                ++directUnmapped;
                o << hexValue(x.rva) << " instrucao " << hexValue(x.word)
                  << " destino direto nao mapeado: " << hexValue(target) << "\n";
            }
        } else if (isPpcBctr(x.word) || isPpcBctrl(x.word)) {
            ++indirect;
            o << hexValue(x.rva) << " instrucao " << hexValue(x.word)
              << " destino via CTR nao resolvido\n";
        } else if (isPpcBclr(x.word) || isPpcBclrl(x.word) || isPpcBlr(x.word)) {
            ++lr;
            o << hexValue(x.rva) << " instrucao " << hexValue(x.word)
              << " destino via LR nao resolvido estaticamente\n";
        }
    }
    o << "\nDestinos diretos nao mapeados: " << directUnmapped
      << "\nTransferencias via CTR: " << indirect
      << "\nTransferencias via LR: " << lr << "\n";
    return o.str();
}

struct Reports {
    std::string recovery;
    std::string prologues;
    std::string epilogues;
    std::string callGraph;
    std::string ctr;
    std::string unresolved;
};

static bool generate(const std::vector<uint8_t>& image, Reports& reports,
                     std::string& error) {
    uint64_t imageBase = 0;
    uint32_t entryPoint = 0;
    uint16_t machine = 0;
    const std::vector<SectionView> sections =
        loadSections(image, imageBase, entryPoint, machine, error);
    if (sections.empty()) {
        if (error.empty()) error = "Nenhuma secao executavel valida.";
        return false;
    }
    const std::vector<Instruction> instructions = scan(image, sections);
    const std::map<uint32_t, Candidate> recovered =
        recoverCandidates(image, sections, instructions, imageBase, entryPoint);
    std::vector<Candidate> candidates;
    candidates.reserve(recovered.size());
    for (const auto& item : recovered) candidates.push_back(item.second);

    reports.recovery = functionRecoveryReport(candidates, imageBase, entryPoint);
    reports.prologues = prologueReport(image, sections);
    reports.epilogues = epilogueReport(image, sections);
    reports.callGraph = callGraphReport(instructions, imageBase, sections);
    reports.ctr = ctrReport(instructions);
    reports.unresolved = unresolvedBranchesReport(instructions, imageBase, sections);
    return true;
}

} // namespace fifa15_ppc_advanced
