#pragma once

#include <cstddef>
template <typename T>

class Lista {
public:
    struct No {
        T valor;
        No* anterior;
        No* proximo;
    };

    Lista() = default;
    // Cópia profunda (usada pela simulação da dica).
    Lista(const Lista& outra) {
        for (No* n = outra.inicio; n; n = n->proximo) inserirFim(n->valor);
    }
    Lista& operator=(const Lista&) = delete;
    ~Lista() { limpar(); }

    bool vazia() const { 
        return tam == 0; 
    }

    std::size_t tamanho() const { 
        return tam; 
    }

    No* primeiro() const { return inicio; }
    No* ultimo() const { return fim; }

    No* inserirInicio(const T& valor) {
        No* no = new No{valor, nullptr, inicio};
        if (inicio) inicio->anterior = no;
        else fim = no;
        inicio = no;
        ++tam;
        return no;
    }

    No* inserirFim(const T& valor) {
        No* no = new No{valor, fim, nullptr};
        if (fim) fim->proximo = no;
        else inicio = no;
        fim = no;
        ++tam;
        return no;
    }

    No* inserirAntes(No* ref, const T& valor) {
        if (ref == inicio) return inserirInicio(valor);
        No* no = new No{valor, ref->anterior, ref};
        ref->anterior->proximo = no;
        ref->anterior = no;
        ++tam;
        return no;
    }

    No* inserirDepois(No* ref, const T& valor) {
        if (ref == fim) return inserirFim(valor);
        No* no = new No{valor, ref, ref->proximo};
        ref->proximo->anterior = no;
        ref->proximo = no;
        ++tam;
        return no;
    }

    // Desliga o nó dos vizinhos e libera a memória. Depois disso `no` é inválido.
    void remover(No* no) {
        if (no->anterior) no->anterior->proximo = no->proximo;
        else inicio = no->proximo;
        if (no->proximo) no->proximo->anterior = no->anterior;
        else fim = no->anterior;
        delete no;
        --tam;
    }

    void removerFim() { remover(fim); }

    void limpar() {
        while (inicio) remover(inicio);
    }

    // Permite `for (T& v : lista)`, percorrendo do início para o fim.
    
    class Iterador {
    public:
        explicit Iterador(No* no) : atual(no) {}
        T& operator*() const { return atual->valor; }
        Iterador& operator++() {
            atual = atual->proximo;
            return *this;
        }
        bool operator!=(const Iterador& o) const { return atual != o.atual; }

    private:
        No* atual;
    };
    Iterador begin() const { return Iterador(inicio); }
    Iterador end() const { return Iterador(nullptr); }

private:
    No* inicio = nullptr;
    No* fim = nullptr;
    std::size_t tam = 0;
};

template <typename T>
class Fila {
public:
    Fila() = default;
    // Cópia profunda (usada pela simulação da dica).
    Fila(const Fila& outra) {
        for (No* n = outra.inicio; n; n = n->proximo) enfileirar(n->valor);
    }
    Fila& operator=(const Fila&) = delete;
    ~Fila() { limpar(); }

    bool vazia() const { return tam == 0; }
    std::size_t tamanho() const { return tam; }

    void enfileirar(const T& valor) {
        No* no = new No{valor, nullptr};
        if (fim) fim->proximo = no;
        else inicio = no;
        fim = no;
        ++tam;
    }

    T desenfileirar() {
        No* no = inicio;
        T valor = no->valor;
        inicio = no->proximo;
        if (!inicio) fim = nullptr;
        delete no;
        --tam;
        return valor;
    }

    T& frente() { return inicio->valor; }

    // i-ésimo elemento a partir da frente (0 = o próximo a sair).
    T& em(std::size_t i) {
        No* no = inicio;
        while (i-- > 0) no = no->proximo;
        return no->valor;
    }

    void limpar() {
        while (!vazia()) desenfileirar();
    }

private:
    struct No {
        T valor;
        No* proximo;
    };
    No* inicio = nullptr;
    No* fim = nullptr;
    std::size_t tam = 0;
};


// ----------------------------------------------------------------------------
//  Pilha (LIFO) encadeada
// ----------------------------------------------------------------------------
template <typename T>
class Pilha {
public:
    Pilha() = default;
    Pilha(const Pilha&) = delete;
    Pilha& operator=(const Pilha&) = delete;
    ~Pilha() { limpar(); }

    bool vazia() const { return tam == 0; }
    std::size_t tamanho() const { return tam; }

    void empilhar(const T& valor) {
        cabeca = new No{valor, cabeca};
        ++tam;
    }

    T desempilhar() {
        No* no = cabeca;
        T valor = no->valor;
        cabeca = no->abaixo;
        delete no;
        --tam;
        return valor;
    }

    T& topo() { return cabeca->valor; }

    void limpar() {
        while (!vazia()) desempilhar();
    }

private:
    struct No {
        T valor;
        No* abaixo;
    };
    No* cabeca = nullptr;
    std::size_t tam = 0;
};

// ----------------------------------------------------------------------------
//  Árvore n-ária: cada nó guarda o valor, o pai e uma Lista de filhos.
//  A árvore é dona dos nós; o destrutor libera tudo sem recursão (usa Pilha).
// ----------------------------------------------------------------------------
template <typename T>
class Arvore {
public:
    struct No {
        T valor;
        No* pai;
        Lista<No*> filhos;
        No(const T& v, No* p) : valor(v), pai(p) {}
    };

    explicit Arvore(const T& valorRaiz) : inicio(new No(valorRaiz, nullptr)), tam(1) {}
    Arvore(const Arvore&) = delete;
    Arvore& operator=(const Arvore&) = delete;
    ~Arvore() { destruir(); }

    No* raiz() const { return inicio; }
    std::size_t tamanho() const { return tam; }

    No* adicionarFilho(No* pai, const T& valor) {
        No* no = new No(valor, pai);
        pai->filhos.inserirFim(no);
        ++tam;
        return no;
    }

    // Percurso em pós-ordem: os filhos são visitados antes do pai
    // (a informação "sobe" das folhas para a raiz).
    template <typename F>
    void posOrdem(F&& visitar) const { posOrdem(inicio, visitar); }

private:
    template <typename F>
    static void posOrdem(No* no, F& visitar) {
        for (No* filho : no->filhos) posOrdem(filho, visitar);
        visitar(no);
    }

    // DFS iterativa com pilha própria: sem estouro de recursão e sem vazamento.
    void destruir() {
        Pilha<No*> pendentes;
        pendentes.empilhar(inicio);
        while (!pendentes.vazia()) {
            No* no = pendentes.desempilhar();
            for (No* filho : no->filhos) pendentes.empilhar(filho);
            delete no;
        }
        inicio = nullptr;
        tam = 0;
    }

    No* inicio;
    std::size_t tam;
};
