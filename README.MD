# JOGO AED1 — Zuma (Versão 1)

Recriação simplificada do Zuma (PopCap) em C++17 com SFML 3. Esta é a versão da entrega parcial (Fase 1); a versão completa está no histórico do git.

## Compilar e jogar

```sh
make run
```

Rode sempre a partir da pasta do projeto, porque os recursos (`sprites/`, `fontes/`) são carregados por caminho relativo.

## Controles

| Ação | Tecla |
|------|-------|
| Mirar | Mouse |
| Atirar | Clique esquerdo |
| Trocar a bola da boca pela próxima | Clique direito ou Espaço |
| Ligar/desligar a dica de jogada | H |

## Regras

- Junte 3 ou mais bolas da mesma cor para destruí-las.
- Destrua toda a corrente (60 bolas) para vencer.
- Se uma bola chegar ao buraco, você perde.

## Arquivos

- `main.cpp`: o jogo
- `estruturas.hpp`: estruturas de dados implementadas à mão (sem `std::list`/`queue`/`stack`)
- `dica.hpp`: busca em árvore da dica de jogada (tecla `H`)
- `sprites/caminho.txt`: pontos do trilho, extraídos do `mapa.png`
- `fontes/DejaVuSans-Bold.ttf`: fonte do placar

## Estruturas de dados

| Estrutura | Onde é usada no jogo |
|-----------|----------------------|
| `Lista<T>` (duplamente encadeada) | A **corrente de bolas** no trilho (`Game::balls`). Atirar insere um nó no meio (`inserirAntes`/`inserirDepois`), combinar 3+ remove um trecho (`remover`) e novas bolas entram no começo (`inserirInicio`). `anterior`/`proximo` dão os vizinhos usados para achar combinações. |
| `Fila<T>` | A **munição do sapo** (`Game::ammo`, 3 bolas, mostrada no canto inferior esquerdo). Atirar = `desenfileirar` e a bola nova entra com `enfileirar`. Trocar bola = desenfileirar e enfileirar a mesma (vai para o fim). |
| `Arvore<T>` (n-ária) | A **dica de jogada** (`dica.hpp`, tecla `H`). A raiz é a situação atual (corrente como lista de cores + munição como fila); cada filho é o resultado de atirar uma bola da munição em uma posição da corrente, até profundidade 3. Um percurso em pós-ordem propaga a melhor nota para cima e a dica é o filho da raiz com a melhor nota. Podas: descarta jogadas que não removem nem formam par e mantém só os 8 melhores filhos por nó. Cada nó guarda os filhos numa `Lista`. |
| `Pilha<T>` | Destruição iterativa (DFS) da `Arvore`, sem recursão. |

### Dica (H)

Mostra um anel pulsante no ponto da corrente onde a bola deve entrar e uma linha tracejada do sapo até lá (fica verde quando a mira já está certa). Se for preciso outra cor, avisa para trocar a bola. A primeira jogada é validada pela geometria real da mira; o restante da busca usa o modelo simplificado (sem bombas, sem munição futura, sem buracos na corrente).
