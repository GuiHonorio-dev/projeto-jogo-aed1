#pragma once

// Dica de jogada (tecla H).
//
// Monta uma árvore n-ária de "futuros possíveis" a partir de um modelo simplificado
// do jogo: a corrente vira uma Lista de cores e a munição uma Fila de cores.
//   raiz   = situação atual
//   filho  = resultado de atirar uma bola da munição em uma posição da corrente
//   nível  = quantas jogadas à frente estamos olhando (PROFUNDIDADE)
// Depois da construção, um percurso em pós-ordem propaga para cada nó a melhor nota
// existente abaixo dele; a dica é o filho da raiz com a melhor nota.

#include <algorithm>
#include <cstddef>
#include <vector>

#include "estruturas.hpp"

namespace dica {

constexpr int PROFUNDIDADE = 3;          // jogadas à frente
constexpr std::size_t MAX_FILHOS = 8;    // poda: só os melhores filhos de cada nó
constexpr double BONUS_PAR = 0.5;        // jogada que não remove, mas forma um par
constexpr double PENALIDADE_JOGADA = 0.3;  // custo de gastar mais uma jogada
constexpr double DESCONTO_NIVEL = 0.9;   // o futuro é incerto: prefere ganhar agora
constexpr int COR_DESCONHECIDA = -1;     // munição futura (ainda não sorteada)
constexpr int BARREIRA = -2;             // buraco na corrente: separa segmentos que não se combinam
constexpr double PESO_PERIGO = 0.8;      // jogadas perto do buraco valem mais (evita a derrota)

struct Situacao {
    Lista<int> corrente;  // primeiro() = mais atrás no trilho, ultimo() = perto do buraco
    Fila<int> municao;    // frente() = bola na boca do sapo
};

struct Jogada {
    int rotacoes = 0;     // quantas trocas (Espaço) antes de atirar
    int cor = -1;
    int posicao = 0;      // insere antes da posicao-ésima bola (0..n); n = depois da última
    int removidas = 0;
    bool formouPar = false;
};

struct NoJogo {
    Situacao situacao;
    Jogada jogada;        // jogada que levou até aqui (vazia na raiz)
    double nota = 0.0;    // nota acumulada do caminho raiz -> este nó
    double melhor = 0.0;  // melhor nota na subárvore (calculada em pós-ordem)
};

using ArvoreJogo = Arvore<NoJogo>;

struct Dica {
    bool valida = false;
    Jogada jogada;
    double nota = 0.0;
    std::size_t nos = 0;  // tamanho da árvore construída
};

namespace detalhe {

struct Resultado {
    int removidas = 0;
    int pontos = 0;
    bool par = false;
};

// Insere `cor` antes da `pos`-ésima bola, remove grupos de 3+ e as combinações em
// cadeia (quando as pontas se reencontram com a mesma cor).
inline Resultado simular(Lista<int>& corrente, int cor, int pos) {
    using No = Lista<int>::No;
    No* ref = corrente.primeiro();
    for (int i = 0; i < pos; ++i) ref = ref->proximo;
    No* novo = ref ? corrente.inserirAntes(ref, cor) : corrente.inserirFim(cor);

    Resultado r;
    r.par = (novo->anterior && novo->anterior->valor == cor) ||
            (novo->proximo && novo->proximo->valor == cor);

    No* centro = novo;
    int combo = 0;
    while (centro) {
        const int c = centro->valor;
        if (c < 0) break;
        No* a = centro;
        No* b = centro;
        int n = 1;
        while (a->anterior && a->anterior->valor == c) { a = a->anterior; ++n; }
        while (b->proximo && b->proximo->valor == c) { b = b->proximo; ++n; }
        if (n < 3) break;

        No* antes = a->anterior;
        No* depois = b->proximo;
        for (No* x = a; x != depois;) {
            No* prox = x->proximo;
            corrente.remover(x);
            x = prox;
        }
        r.removidas += n;
        r.pontos += n * (1 + combo);
        ++combo;
        centro = (antes && depois && antes->valor == depois->valor) ? antes : nullptr;
    }
    return r;
}

struct Candidato {
    Jogada jogada;
    double nota;
};

// Munição depois de `rotacoes` trocas e do tiro: a bola nova é desconhecida.
inline Fila<int> municaoApos(const Fila<int>& municao, int rotacoes) {
    Fila<int> m(municao);
    for (int i = 0; i < rotacoes; ++i) m.enfileirar(m.desenfileirar());
    m.desenfileirar();
    m.enfileirar(COR_DESCONHECIDA);
    return m;
}

// Gera os filhos de `no` (DFS recursiva) com poda, e desce até PROFUNDIDADE.
// No nível 0 só valem as posições `permitidas` (alcançáveis pela mira real).
inline void expandir(ArvoreJogo& arv, ArvoreJogo::No* no, int nivel, const std::vector<int>* permitidas) {
    if (nivel >= PROFUNDIDADE) return;

    Situacao& sit = no->valor.situacao;
    std::vector<int> cores;
    for (int c : sit.corrente) cores.push_back(c);
    const int n = static_cast<int>(cores.size());
    const bool ultimoNivel = (nivel == PROFUNDIDADE - 1);

    std::vector<int> todas;
    if (!permitidas) {
        for (int g = 0; g <= n; ++g) todas.push_back(g);
        permitidas = &todas;
    }

    std::vector<Candidato> cands;
    auto gerar = [&](bool podar) {
        for (std::size_t i = 0; i < sit.municao.tamanho(); ++i) {
            const int cor = sit.municao.em(i);
            if (cor == COR_DESCONHECIDA) continue;
            bool repetida = false;
            for (std::size_t j = 0; j < i; ++j) repetida |= sit.municao.em(j) == cor;
            if (repetida) continue;  // mesma cor: a menor rotação já cobre

            for (int g : *permitidas) {
                if (podar) {
                    // Descarta quem não remove nada e não forma par (não encosta em cor igual).
                    int esq = 0, dir = 0;
                    for (int k = g - 1; k >= 0 && cores[static_cast<std::size_t>(k)] == cor; --k) ++esq;
                    for (int k = g; k < n && cores[static_cast<std::size_t>(k)] == cor; ++k) ++dir;
                    if (esq + dir == 0) continue;
                    // No último nível a folha só vale pelos pontos: exige remoção direta.
                    if (ultimoNivel && esq + dir + 1 < 3) continue;
                }
                Lista<int> copia(sit.corrente);
                Resultado r = simular(copia, cor, g);
                double nota = r.pontos + (r.removidas == 0 && r.par ? BONUS_PAR : 0.0) - PENALIDADE_JOGADA;
                if (n > 0) nota += PESO_PERIGO * g / n;  // perto do buraco = mais urgente
                cands.push_back({Jogada{static_cast<int>(i), cor, g, r.removidas, r.par}, nota});
            }
        }
    };
    gerar(true);
    if (cands.empty() && nivel == 0) gerar(false);  // sem jogada boa: ainda assim sugere algo

    // Mantém só os melhores (empate: mais perto do buraco, ou seja, posição maior).
    std::stable_sort(cands.begin(), cands.end(), [](const Candidato& a, const Candidato& b) {
        if (a.nota != b.nota) return a.nota > b.nota;
        return a.jogada.posicao > b.jogada.posicao;
    });
    if (cands.size() > MAX_FILHOS) cands.resize(MAX_FILHOS);

    for (const Candidato& c : cands) {
        Situacao nova{Lista<int>(sit.corrente), municaoApos(sit.municao, c.jogada.rotacoes)};
        simular(nova.corrente, c.jogada.cor, c.jogada.posicao);
        double peso = 1.0;
        for (int k = 0; k < nivel; ++k) peso *= DESCONTO_NIVEL;
        NoJogo filho{nova, c.jogada, no->valor.nota + c.nota * peso, 0.0};
        ArvoreJogo::No* f = arv.adicionarFilho(no, filho);
        expandir(arv, f, nivel + 1, nullptr);
    }
}

}  // namespace detalhe

// `gaps`: posições de inserção (0..n) que a mira real consegue atingir.
inline Dica calcular(const Lista<int>& corrente, const Fila<int>& municao, const std::vector<int>& gaps) {
    Dica dica;
    if (corrente.vazia() || municao.vazia() || gaps.empty()) return dica;

    ArvoreJogo arv(NoJogo{Situacao{corrente, municao}, Jogada{}, 0.0, 0.0});
    detalhe::expandir(arv, arv.raiz(), 0, &gaps);

    // Pós-ordem: cada nó fica com a melhor nota que existe abaixo dele.
    arv.posOrdem([](ArvoreJogo::No* no) {
        no->valor.melhor = no->valor.nota;
        for (ArvoreJogo::No* f : no->filhos) no->valor.melhor = std::max(no->valor.melhor, f->valor.melhor);
    });

    ArvoreJogo::No* melhor = nullptr;
    for (ArvoreJogo::No* f : arv.raiz()->filhos) {
        if (!melhor || f->valor.melhor > melhor->valor.melhor ||
            (f->valor.melhor == melhor->valor.melhor && f->valor.jogada.posicao > melhor->valor.jogada.posicao))
            melhor = f;
    }
    dica.nos = arv.tamanho();
    if (melhor) {
        dica.valida = true;
        dica.jogada = melhor->valor.jogada;
        dica.nota = melhor->valor.melhor;
    }
    return dica;
}

}  // namespace dica
