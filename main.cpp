#include <SFML/Graphics.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "dica.hpp"
#include "estruturas.hpp"

namespace {

// ----------------------------------------------------------------------------
//  Constantes
// ----------------------------------------------------------------------------
constexpr float SCREEN_W = 640.f;          // resolução lógica (a do mapa)
constexpr float SCREEN_H = 480.f;
constexpr unsigned WINDOW_W = 960;         // janela 1.5x
constexpr unsigned WINDOW_H = 720;
constexpr float FIXED_DT = 1.f / 120.f;    // passo fixo da simulação
constexpr float PI = 3.14159265358979f;

// Bolas (folha balls.png: 6 colunas de cor x até 51 quadros de rotação)
constexpr int BALL_FRAME = 32;
constexpr float BALL_D = 32.f;
constexpr float BALL_R = BALL_D / 2.f;
constexpr int COLOR_COUNT = 6;
constexpr std::array<int, COLOR_COUNT> BALL_FRAMES = {47, 50, 51, 50, 50, 50};
constexpr int NUM_COLORS = 4;              // cores em jogo nesta versão

// Corrente
constexpr int TOTAL_BALLS = 60;            // bolas que a fase inteira despeja
constexpr float CHAIN_SPEED = 25.f;        // velocidade normal (px/s)
constexpr float RUSH_SPEED = 240.f;        // entrada rápida no começo da fase
constexpr float RUSH_FRACTION = 0.28f;     // até onde a corrente entra rápido
constexpr float CONNECT_EPS = 1.f;         // folga para considerar bolas encostadas
constexpr float INSERT_TIME = 0.14f;       // animação da bola entrando na corrente
constexpr float HIT_DIST = BALL_D * 0.9f;  // distância de colisão tiro x corrente

// Tiro
constexpr float SHOT_SPEED = 650.f;
constexpr float RELOAD_TIME = 0.16f;
constexpr size_t AMMO_SIZE = 3;            // bolas na fila de munição do sapo
constexpr float MOUTH_DIST = 30.f;         // distância do centro do sapo até a bola na boca

// Posições no mapa
const sf::Vector2f FROG_POS(320.f, 245.f);

// Recortes da folha sapo.png (coordenadas medidas no arquivo)
const sf::IntRect FROG_RECT({1, 1}, {108, 108});
const sf::IntRect TONGUE_RECT({111, 58}, {29, 38});
const sf::Color TONGUE_BG(66, 55, 66);     // fundo do recorte da língua (vira transparente)

// Posições dentro do sapo (em pixels do recorte FROG_RECT, sapo olhando para baixo)
const sf::Vector2f FROG_CENTER_LOCAL(54.f, 54.f);
const sf::Vector2f TONGUE_LOCAL(40.f, 72.f);
const sf::Vector2f NEXT_BALL_LOCAL(55.f, 28.f);

// ----------------------------------------------------------------------------
//  Utilidades
// ----------------------------------------------------------------------------
float length(sf::Vector2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }

sf::Vector2f normalized(sf::Vector2f v) {
    float len = length(v);
    return len > 0.0001f ? v / len : sf::Vector2f(1.f, 0.f);
}

float dot(sf::Vector2f a, sf::Vector2f b) { return a.x * b.x + a.y * b.y; }

float angleDeg(sf::Vector2f v) { return std::atan2(v.y, v.x) * 180.f / PI; }

sf::Vector2f lerp(sf::Vector2f a, sf::Vector2f b, float t) { return a + (b - a) * t; }

int posMod(int a, int m) { return ((a % m) + m) % m; }

sf::String utf8(const std::string& s) { return sf::String::fromUtf8(s.begin(), s.end()); }

// ----------------------------------------------------------------------------
//  Trilho: polilinha com comprimento de arco acumulado
// ----------------------------------------------------------------------------
class Path {
public:
    bool load(const std::string& file) {
        std::ifstream in(file);
        if (!in) return false;

        std::vector<sf::Vector2f> pts;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            float x, y;
            if (!(ss >> x >> y)) continue;
            if (!pts.empty() && length(sf::Vector2f(x, y) - pts.back()) < 0.01f) continue;
            pts.push_back({x, y});
        }
        if (pts.size() < 2) return false;

        points = pts;
        acc.assign(points.size(), 0.f);
        for (size_t i = 1; i < points.size(); ++i)
            acc[i] = acc[i - 1] + length(points[i] - points[i - 1]);
        startDir = normalized(points[1] - points[0]);
        endDir = normalized(points.back() - points[points.size() - 2]);
        return true;
    }

    float total() const { return acc.back(); }

    // Fora do intervalo [0, total] o trilho é estendido em linha reta.
    sf::Vector2f pointAt(float s) const {
        if (s <= 0.f) return points.front() + startDir * s;
        if (s >= total()) return points.back() + endDir * (s - total());
        size_t i = static_cast<size_t>(std::upper_bound(acc.begin(), acc.end(), s) - acc.begin()) - 1;
        float t = (s - acc[i]) / (acc[i + 1] - acc[i]);
        return lerp(points[i], points[i + 1], t);
    }

    sf::Vector2f tangentAt(float s) const { return normalized(pointAt(s + 3.f) - pointAt(s - 3.f)); }

private:
    std::vector<sf::Vector2f> points;
    std::vector<float> acc;
    sf::Vector2f startDir, endDir;
};

// ----------------------------------------------------------------------------
//  Entidades
// ----------------------------------------------------------------------------
struct ChainBall {
    int color = 0;
    float s = 0.f;              // posição ao longo do trilho
    float size = 1.f;           // 0..1, cresce enquanto a bola é inserida
    bool inserting = false;
    float insertT = 0.f;
    sf::Vector2f insertFrom;
    bool settled = false;       // acabou de ser inserida: verificar combinação
    bool wasLinked = false;     // (auxiliar) estava encostada na bola da frente no início do passo
};

struct Shot {
    sf::Vector2f pos;
    sf::Vector2f vel;
    int color = 0;
};

enum class State { Playing, Won, Lost };

// Resultado da dica (tecla H) já traduzido para a tela.
struct Hint {
    bool valid = false;
    sf::Vector2f dir;       // direção de mira que realmente acerta o ponto sugerido
    sf::Vector2f hitPos;    // onde o tiro para ao encostar na corrente
    sf::Vector2f ring;      // ponto da corrente onde a bola deve entrar
    int swaps = 0;          // trocas (Espaço) necessárias antes de atirar
    int color = 0;
    int removed = 0;        // bolas destruídas pela primeira jogada
};

// ----------------------------------------------------------------------------
//  Jogo
// ----------------------------------------------------------------------------
class Game {
public:
    // A corrente é uma lista duplamente encadeada: `primeiro()` é a bola mais atrás
    // (começo do trilho) e `ultimo()` a mais à frente (perto do buraco).
    using BallNode = Lista<ChainBall>::No;

    bool init();
    void run();

private:
    // --- fluxo ---
    void newGame();
    void update(float dt);
    void onMousePressed(sf::Mouse::Button button);
    void onKeyPressed(sf::Keyboard::Key key);
    void updateViewport(sf::Vector2u size);

    // --- corrente ---
    static float spacing(const ChainBall& a, const ChainBall& b) { return BALL_D * (a.size + b.size) * 0.5f; }
    // `a` está encostada na bola da frente (a->proximo precisa existir)?
    static bool connected(const BallNode* a) {
        return a->proximo->valor.s - a->valor.s <= spacing(a->valor, a->proximo->valor) + CONNECT_EPS;
    }
    sf::Vector2f ballPos(const ChainBall& b) const;
    float headFraction() const { return balls.vazia() ? 0.f : balls.ultimo()->valor.s / path.total(); }
    void updateChain(float dt);
    void growInserts(float dt);
    void settleInserts();
    void spawnBalls();
    int pickSpawnColor();
    bool tryMatch(BallNode* node, BallNode*& before);

    // --- sapo / tiros ---
    sf::Vector2f aimDir() const { return normalized(mouse - FROG_POS); }
    void fire();
    void swapBalls();
    void updateShots(float dt);
    void insertShot(const Shot& shot, BallNode* hit);
    int randomChainColor();
    void refreshAmmo();

    // --- dica (tecla H) ---
    void recomputeHint();
    bool traceShot(sf::Vector2f dir, const std::vector<BallNode*>& vis, const std::vector<sf::Vector2f>& pos,
                   int& hit, bool& after, sf::Vector2f& hitPos) const;
    void drawHint();

    // --- desenho ---
    void render();
    void drawBall(int color, sf::Vector2f pos, float dirDeg, int frame, float scale = 1.f);
    void drawChain();
    void drawFrog();
    void drawQueue();
    void drawOverlay();
    void drawText(const std::string& str, sf::Vector2f pos, unsigned size, sf::Color color, float alignX = 0.5f);

    int randInt(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }
    float randF(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

    // --- recursos ---
    sf::RenderWindow window;
    sf::View view;
    sf::Texture texMap, texBalls, texFrog;
    sf::Font font;
    Path path;
    std::mt19937 rng{std::random_device{}()};

    // --- estado ---
    State state = State::Playing;
    float clockTime = 0.f;
    int spawned = 0;           // bolas já despejadas na corrente
    bool rushing = true;

    Lista<ChainBall> balls;
    std::vector<Shot> shots;

    // sapo
    sf::Vector2f mouse{FROG_POS.x, FROG_POS.y + 100.f};
    Fila<int> ammo;           // cores das próximas bolas; a da frente está na boca
    float reload = 0.f;       // >0: bola nova ainda subindo para a boca

    // dica
    bool hintOn = false;
    float hintTimer = 0.f;
    Hint hint;
};

// ============================================================================
//  Inicialização e laço principal
// ============================================================================
bool Game::init() {
    bool ok = true;
    ok &= texMap.loadFromFile("sprites/mapa.png");
    ok &= texBalls.loadFromFile("sprites/balls.png");

    // A língua vem sobre um fundo roxo sólido; deixamos esse fundo transparente.
    sf::Image frogImg;
    if (frogImg.loadFromFile("sprites/sapo.png")) {
        for (int y = TONGUE_RECT.position.y; y < TONGUE_RECT.position.y + TONGUE_RECT.size.y; ++y)
            for (int x = TONGUE_RECT.position.x; x < TONGUE_RECT.position.x + TONGUE_RECT.size.x; ++x) {
                sf::Vector2u p(static_cast<unsigned>(x), static_cast<unsigned>(y));
                sf::Color c = frogImg.getPixel(p);
                if (c.r == TONGUE_BG.r && c.g == TONGUE_BG.g && c.b == TONGUE_BG.b)
                    frogImg.setPixel(p, sf::Color::Transparent);
            }
        ok &= texFrog.loadFromImage(frogImg);
    } else {
        ok = false;
    }
    ok &= font.openFromFile("fontes/DejaVuSans-Bold.ttf");
    if (!path.load("sprites/caminho.txt")) {
        std::cerr << "Nao foi possivel ler sprites/caminho.txt\n";
        ok = false;
    }
    if (!ok) {
        std::cerr << "Erro ao carregar recursos. Rode o jogo a partir da pasta do projeto.\n";
        return false;
    }
    texBalls.setSmooth(true);
    texFrog.setSmooth(true);
    texMap.setSmooth(true);

    window.create(sf::VideoMode({WINDOW_W, WINDOW_H}), "Zuma");
    window.setVerticalSyncEnabled(true);
    view = sf::View(sf::FloatRect({0.f, 0.f}, {SCREEN_W, SCREEN_H}));
    updateViewport(window.getSize());
    newGame();
    return true;
}

void Game::updateViewport(sf::Vector2u size) {
    // Mantém a proporção 4:3 com faixas pretas (letterbox).
    float wr = static_cast<float>(size.x) / SCREEN_W;
    float hr = static_cast<float>(size.y) / SCREEN_H;
    sf::FloatRect vp({0.f, 0.f}, {1.f, 1.f});
    if (wr > hr) {
        vp.size.x = hr / wr;
        vp.position.x = (1.f - vp.size.x) / 2.f;
    } else {
        vp.size.y = wr / hr;
        vp.position.y = (1.f - vp.size.y) / 2.f;
    }
    view.setViewport(vp);
}

void Game::run() {
    sf::Clock clock;
    float accumulator = 0.f;

    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                window.close();
            } else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
                updateViewport(resized->size);
            } else if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>()) {
                mouse = window.mapPixelToCoords(mb->position, view);
                onMousePressed(mb->button);
            } else if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
                onKeyPressed(key->code);
            }
        }
        if (!window.isOpen()) break;

        mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window), view);

        accumulator += std::min(clock.restart().asSeconds(), 0.25f);
        while (accumulator >= FIXED_DT) {
            update(FIXED_DT);
            accumulator -= FIXED_DT;
        }
        render();
    }
}

void Game::onMousePressed(sf::Mouse::Button button) {
    switch (state) {
    case State::Playing:
        if (button == sf::Mouse::Button::Left) fire();
        else if (button == sf::Mouse::Button::Right) swapBalls();
        hintTimer = 0.f;
        break;
    case State::Won:
    case State::Lost:
        if (button == sf::Mouse::Button::Left) newGame();
        break;
    }
}

void Game::onKeyPressed(sf::Keyboard::Key key) {
    if (state != State::Playing) return;
    if (key == sf::Keyboard::Key::Space) {
        swapBalls();
        hintTimer = 0.f;
    } else if (key == sf::Keyboard::Key::H) {
        hintOn = !hintOn;
        hintTimer = 0.f;
        hint.valid = false;
    }
}

void Game::newGame() {
    spawned = 0;
    rushing = true;
    balls.limpar();
    shots.clear();
    reload = 0.f;
    ammo.limpar();
    for (size_t i = 0; i < AMMO_SIZE; ++i) ammo.enfileirar(randInt(0, NUM_COLORS - 1));
    state = State::Playing;
}

// ============================================================================
//  Atualização
// ============================================================================
void Game::update(float dt) {
    clockTime += dt;
    if (state != State::Playing) return;

    reload = std::max(0.f, reload - dt);

    updateShots(dt);
    growInserts(dt);
    updateChain(dt);
    settleInserts();
    spawnBalls();
    refreshAmmo();

    if (hintOn) {
        hintTimer -= dt;
        if (hintTimer <= 0.f) {
            recomputeHint();
            hintTimer = 0.25f;
        }
    }

    // Derrota: a primeira bola chegou ao buraco.
    if (!balls.vazia() && balls.ultimo()->valor.s >= path.total()) {
        state = State::Lost;
        shots.clear();
    } else if (spawned >= TOTAL_BALLS && balls.vazia()) {
        // Vitória: todas as bolas foram despejadas e destruídas.
        state = State::Won;
        shots.clear();
    }
}

// ----------------------------------------------------------------------------
//  Corrente
// ----------------------------------------------------------------------------
sf::Vector2f Game::ballPos(const ChainBall& b) const {
    sf::Vector2f p = path.pointAt(b.s);
    if (!b.inserting) return p;
    float t = std::clamp(b.insertT, 0.f, 1.f);
    t = t * t * (3.f - 2.f * t);
    return lerp(b.insertFrom, p, t);
}

void Game::updateChain(float dt) {
    if (balls.vazia()) return;

    if (rushing && headFraction() >= RUSH_FRACTION) rushing = false;
    float speed = rushing ? RUSH_SPEED : CHAIN_SPEED;

    // Guarda a situação no início do passo (quem estava encostado em quem).
    for (BallNode* n = balls.primeiro(); n; n = n->proximo)
        n->valor.wasLinked = n->proximo && connected(n);

    // 1) Só o segmento de trás é empurrado pela "máquina" no início do trilho;
    //    os segmentos da frente (depois de um buraco) ficam parados.
    BallNode* end = balls.primeiro();
    for (;;) {
        end->valor.s += speed * dt;
        if (!end->valor.wasLinked) break;
        end = end->proximo;
    }

    // 2) Bolas não se sobrepõem: quem encosta empurra a da frente.
    for (BallNode* n = balls.primeiro(); n->proximo; n = n->proximo) {
        float need = n->valor.s + spacing(n->valor, n->proximo->valor);
        if (n->proximo->valor.s < need) n->proximo->valor.s = need;
    }

    // 3) Segmentos que acabaram de se encostar podem formar combinações.
    //    Percorre da frente para trás; uma remoção só afeta nós à frente de `before`,
    //    por onde o percurso já passou.
    BallNode* cur = balls.ultimo();
    while (cur && cur->anterior) {
        BallNode* prev = cur->anterior;
        if (prev->valor.wasLinked || !connected(prev)) {
            cur = prev;
            continue;
        }
        if (prev->valor.color == cur->valor.color && !prev->valor.inserting && !cur->valor.inserting) {
            BallNode* before = nullptr;
            if (tryMatch(prev, before)) {
                cur = before;
                continue;
            }
        }
        cur = prev;
    }
}

void Game::growInserts(float dt) {
    // Roda antes de updateChain, para que o espaço aberto já seja respeitado neste passo.
    for (ChainBall& b : balls) {
        if (!b.inserting) continue;
        b.insertT += dt / INSERT_TIME;
        b.size = std::min(1.f, b.insertT);
        if (b.insertT >= 1.f) {
            b.inserting = false;
            b.size = 1.f;
            b.settled = true;
        }
    }
}

void Game::settleInserts() {
    // Verifica combinações das bolas recém-encaixadas, uma de cada vez
    // (cada remoção apaga nós da lista).
    for (;;) {
        BallNode* node = balls.primeiro();
        while (node && !node->valor.settled) node = node->proximo;
        if (!node) break;
        node->valor.settled = false;

        BallNode* before = nullptr;
        tryMatch(node, before);
    }
}

int Game::pickSpawnColor() {
    if (balls.vazia()) return randInt(0, NUM_COLORS - 1);
    BallNode* tail = balls.primeiro();
    int c0 = tail->valor.color;
    bool pairAlready = tail->proximo && tail->proximo->valor.color == c0 && connected(tail);
    // Nunca nascem 3 iguais seguidas (senão ficariam "presas" sem estourar).
    if (!pairAlready && randF(0.f, 1.f) < 0.4f) return c0;
    int c = randInt(0, NUM_COLORS - 2);
    return c >= c0 ? c + 1 : c;
}

void Game::spawnBalls() {
    // Bolas novas saem do começo do trilho (fora da tela) enquanto houver espaço.
    while (spawned < TOTAL_BALLS && (balls.vazia() || balls.primeiro()->valor.s > 0.f)) {
        ChainBall b;
        b.color = pickSpawnColor();
        if (!balls.vazia()) {
            const ChainBall& tail = balls.primeiro()->valor;
            b.s = std::min(tail.s - BALL_D * (1.f + tail.size) * 0.5f, 0.f);
        }
        balls.inserirInicio(b);
        ++spawned;
    }
}

// Remove o trecho de 3+ bolas da mesma cor que contém `node`. `before` recebe o nó
// que ficou logo antes do trecho removido (nullptr se não havia).
bool Game::tryMatch(BallNode* node, BallNode*& before) {
    const int c = node->valor.color;
    BallNode* a = node;
    BallNode* b = node;
    int count = 1;
    while (a->anterior && a->anterior->valor.color == c && !a->anterior->valor.inserting && connected(a->anterior)) {
        a = a->anterior;
        ++count;
    }
    while (b->proximo && b->proximo->valor.color == c && !b->proximo->valor.inserting && connected(b)) {
        b = b->proximo;
        ++count;
    }
    if (count < 3) return false;

    before = a->anterior;
    BallNode* stop = b->proximo;
    for (BallNode* n = a; n != stop;) {
        BallNode* next = n->proximo;
        balls.remover(n);
        n = next;
    }
    return true;
}

// ----------------------------------------------------------------------------
//  Sapo e tiros
// ----------------------------------------------------------------------------
int Game::randomChainColor() {
    std::array<bool, COLOR_COUNT> present{};
    int count = 0;
    for (const ChainBall& b : balls)
        if (!present[static_cast<size_t>(b.color)]) {
            present[static_cast<size_t>(b.color)] = true;
            ++count;
        }
    if (count == 0) return randInt(0, NUM_COLORS - 1);
    int pick = randInt(0, count - 1);
    for (int c = 0; c < COLOR_COUNT; ++c)
        if (present[static_cast<size_t>(c)] && pick-- == 0) return c;
    return 0;
}

void Game::refreshAmmo() {
    // Como no original: o sapo só carrega cores que ainda existem na corrente.
    if (balls.vazia()) return;
    std::array<bool, COLOR_COUNT> present{};
    for (const ChainBall& b : balls) present[static_cast<size_t>(b.color)] = true;
    for (size_t i = 0; i < ammo.tamanho(); ++i) {
        int& color = ammo.em(i);
        if (!present[static_cast<size_t>(color)]) color = randomChainColor();
    }
}

void Game::fire() {
    if (reload > 0.f) return;
    sf::Vector2f dir = aimDir();
    // Atirar = sair da frente da fila; a bola nova entra no fim.
    shots.push_back({FROG_POS + dir * MOUTH_DIST, dir * SHOT_SPEED, ammo.desenfileirar()});
    ammo.enfileirar(randomChainColor());
    reload = RELOAD_TIME;
}

void Game::swapBalls() {
    // Trocar = a bola da boca vai para o fim da fila e a próxima sobe.
    bool allEqual = true;
    for (size_t i = 1; i < ammo.tamanho(); ++i) allEqual &= ammo.em(i) == ammo.frente();
    if (allEqual) return;
    ammo.enfileirar(ammo.desenfileirar());
}

void Game::updateShots(float dt) {
    for (size_t i = 0; i < shots.size();) {
        Shot& shot = shots[i];
        shot.pos += shot.vel * dt;

        bool gone = shot.pos.x < -BALL_D || shot.pos.x > SCREEN_W + BALL_D ||
                    shot.pos.y < -BALL_D || shot.pos.y > SCREEN_H + BALL_D;
        if (gone) {
            shots.erase(shots.begin() + static_cast<long>(i));
            continue;
        }

        BallNode* hit = nullptr;
        float best = HIT_DIST;
        for (BallNode* n = balls.primeiro(); n; n = n->proximo) {
            if (n->valor.s < 0.f) continue;  // ainda escondida no começo do trilho
            float d = length(ballPos(n->valor) - shot.pos);
            if (d < best) {
                best = d;
                hit = n;
            }
        }
        if (hit) {
            Shot s = shot;
            shots.erase(shots.begin() + static_cast<long>(i));
            insertShot(s, hit);
            continue;
        }
        ++i;
    }
}

void Game::insertShot(const Shot& shot, BallNode* hit) {
    // Entra na frente ou atrás da bola atingida, dependendo do lado do impacto.
    const ChainBall& hitBall = hit->valor;
    sf::Vector2f tangent = path.tangentAt(hitBall.s);
    bool after = dot(shot.pos - ballPos(hitBall), tangent) > 0.f;

    ChainBall b;
    b.color = shot.color;
    b.size = 0.f;
    b.s = hitBall.s + (after ? 1.f : -1.f) * BALL_D * hitBall.size * 0.5f;
    b.inserting = true;
    b.insertFrom = shot.pos;

    if (after) balls.inserirDepois(hit, b);
    else balls.inserirAntes(hit, b);
}

// ----------------------------------------------------------------------------
//  Dica (tecla H)
// ----------------------------------------------------------------------------
// Simula um tiro em linha reta (como updateShots/insertShot) e diz qual bola de `vis`
// ele atinge (`hit`) e se entra depois dela (`after`) ou antes.
bool Game::traceShot(sf::Vector2f dir, const std::vector<BallNode*>& vis, const std::vector<sf::Vector2f>& pos,
                     int& hit, bool& after, sf::Vector2f& hitPos) const {
    sf::Vector2f p = FROG_POS + dir * MOUTH_DIST;
    for (int step = 0; step < 400; ++step) {
        p += dir * 5.f;
        if (p.x < -BALL_D || p.x > SCREEN_W + BALL_D || p.y < -BALL_D || p.y > SCREEN_H + BALL_D) return false;

        int best = -1;
        float bestD = HIT_DIST;
        for (size_t k = 0; k < pos.size(); ++k) {
            float d = length(pos[k] - p);
            if (d < bestD) {
                bestD = d;
                best = static_cast<int>(k);
            }
        }
        if (best < 0) continue;
        hit = best;
        after = dot(p - pos[static_cast<size_t>(best)], path.tangentAt(vis[static_cast<size_t>(best)]->valor.s)) > 0.f;
        hitPos = p;
        return true;
    }
    return false;
}

void Game::recomputeHint() {
    hint.valid = false;

    // Só as bolas já visíveis podem ser atingidas. O modelo marca os buracos da corrente
    // com uma barreira, porque bolas separadas por um buraco não formam combinação.
    std::vector<BallNode*> vis;
    std::vector<sf::Vector2f> pos;
    std::vector<int> modelIdx;  // posição de vis[k] dentro do modelo
    Lista<int> model;
    int count = 0;
    for (BallNode* n = balls.primeiro(); n; n = n->proximo) {
        if (n->valor.s < 0.f) continue;
        if (!vis.empty() && !connected(vis.back())) {
            model.inserirFim(dica::BARREIRA);
            ++count;
        }
        vis.push_back(n);
        pos.push_back(ballPos(n->valor));
        modelIdx.push_back(count++);
        model.inserirFim(n->valor.color);
    }
    if (vis.empty()) return;
    const size_t slots = static_cast<size_t>(count) + 1;

    // Posições de inserção que a mira realmente alcança (a bola da frente pode tampar as outras).
    std::vector<int> reachable;
    std::vector<bool> got(slots, false);
    std::vector<sf::Vector2f> dirs(slots), hits(slots), rings(slots);
    auto tryAim = [&](sf::Vector2f target) {
        sf::Vector2f dir = normalized(target - FROG_POS);
        int hit = 0;
        bool after = false;
        sf::Vector2f hp;
        if (!traceShot(dir, vis, pos, hit, after, hp)) return;
        size_t k = static_cast<size_t>(hit);
        size_t slot = static_cast<size_t>(modelIdx[k] + (after ? 1 : 0));
        if (got[slot]) return;
        sf::Vector2f tg = path.tangentAt(vis[k]->valor.s);
        got[slot] = true;
        dirs[slot] = dir;
        hits[slot] = hp;
        rings[slot] = pos[k] + tg * (after ? BALL_R : -BALL_R);
        reachable.push_back(static_cast<int>(slot));
    };
    for (size_t k = 0; k < vis.size(); ++k) {
        sf::Vector2f tg = path.tangentAt(vis[k]->valor.s);
        tryAim(pos[k]);
        tryAim(pos[k] + tg * BALL_R);
        tryAim(pos[k] - tg * BALL_R);
    }

    dica::Dica d = dica::calcular(model, ammo, reachable);
    if (!d.valida) return;

    size_t g = static_cast<size_t>(d.jogada.posicao);
    hint.valid = true;
    hint.dir = dirs[g];
    hint.hitPos = hits[g];
    hint.ring = rings[g];
    hint.swaps = d.jogada.rotacoes;
    hint.color = d.jogada.cor;
    hint.removed = d.jogada.removidas;
}

// ============================================================================
//  Desenho
// ============================================================================
void Game::render() {
    window.clear(sf::Color::Black);
    window.setView(view);

    window.draw(sf::Sprite(texMap));

    drawChain();
    for (const Shot& s : shots) drawBall(s.color, s.pos, angleDeg(s.vel), 0);
    drawFrog();
    drawQueue();
    drawHint();
    drawOverlay();
    window.display();
}

void Game::drawBall(int color, sf::Vector2f pos, float dirDeg, int frame, float scale) {
    sf::Sprite sprite(texBalls);
    sprite.setTextureRect(sf::IntRect({color * BALL_FRAME, frame * BALL_FRAME}, {BALL_FRAME, BALL_FRAME}));
    sprite.setOrigin({BALL_R, BALL_R});
    sprite.setPosition(pos);
    // Nos quadros da folha a bola rola "para baixo"; alinhamos isso à direção do movimento.
    sprite.setRotation(sf::degrees(dirDeg - 90.f));
    sprite.setScale({scale, scale});
    window.draw(sprite);
}

void Game::drawChain() {
    for (const ChainBall& b : balls) {
        if (b.s < -BALL_R) continue;
        int frames = BALL_FRAMES[static_cast<size_t>(b.color)];
        float pxPerFrame = PI * BALL_D / static_cast<float>(frames);
        int frame = posMod(static_cast<int>(std::floor(b.s / pxPerFrame)), frames);
        float scale = b.inserting ? 0.85f + 0.15f * b.size : 1.f;
        drawBall(b.color, ballPos(b), angleDeg(path.tangentAt(b.s)), frame, scale);
    }
}

void Game::drawFrog() {
    sf::Vector2f dir = aimDir();
    // O sprite olha para baixo (+y); giramos para a direção da mira.
    sf::Transform t;
    t.translate(FROG_POS);
    t.rotate(sf::degrees(angleDeg(dir) - 90.f));
    t.translate(-FROG_CENTER_LOCAL);
    sf::RenderStates states;
    states.transform = t;

    sf::Sprite frog(texFrog, FROG_RECT);
    window.draw(frog, states);

    // Próxima bola, nas costas do sapo.
    drawBall(ammo.em(1), t.transformPoint(NEXT_BALL_LOCAL), angleDeg(dir), 0, 0.45f);

    // Língua + bola na boca. Depois de atirar, a língua recolhe e a nova bola sobe.
    float k = 1.f - reload / RELOAD_TIME;  // 0 = acabou de atirar, 1 = pronta
    sf::Sprite tongue(texFrog, TONGUE_RECT);
    tongue.setPosition(TONGUE_LOCAL);
    tongue.setScale({1.f, 0.55f + 0.45f * k});
    window.draw(tongue, states);

    float dist = MOUTH_DIST * (0.55f + 0.45f * k);
    drawBall(ammo.frente(), FROG_POS + dir * dist, angleDeg(dir), 0, 0.6f + 0.4f * k);
}

void Game::drawQueue() {
    // Painel no canto inferior esquerdo com a fila de munição, na ordem em que
    // as bolas serão cuspidas (a primeira é a que está na boca do sapo).
    if (state != State::Playing) return;
    const sf::Color gold(255, 205, 70);
    const sf::Color light(240, 230, 200);
    const float spacing = 30.f;
    const sf::Vector2f panelPos(6.f, 418.f);
    const sf::Vector2f panelSize(18.f + spacing * static_cast<float>(ammo.tamanho()), 56.f);

    sf::RectangleShape panel(panelSize);
    panel.setPosition(panelPos);
    panel.setFillColor(sf::Color(0, 0, 0, 140));
    panel.setOutlineThickness(2.f);
    panel.setOutlineColor(sf::Color(255, 205, 70, 160));
    window.draw(panel);

    drawText("FILA", {panelPos.x + 8.f, panelPos.y + 10.f}, 12, gold, 0.f);

    const float ballY = panelPos.y + 36.f;
    for (size_t i = 0; i < ammo.tamanho(); ++i) {
        sf::Vector2f p(panelPos.x + 9.f + spacing * 0.5f + spacing * static_cast<float>(i), ballY);
        if (i == 0) {
            // Destaque para a próxima bola a sair.
            sf::CircleShape ring(13.f);
            ring.setOrigin({13.f, 13.f});
            ring.setPosition(p);
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineThickness(2.f);
            ring.setOutlineColor(gold);
            window.draw(ring);
        }
        drawBall(ammo.em(i), p, 90.f, 0, 0.75f);
        drawText(std::to_string(i + 1), {p.x + 9.f, p.y + 9.f}, 9, light);
    }
}

void Game::drawHint() {
    if (!hintOn || state != State::Playing) return;
    const sf::Color gold(255, 205, 70);
    const sf::Color light(240, 230, 200);
    const float textY = SCREEN_H - 22.f;

    if (!hint.valid) {
        drawText("DICA: nenhuma jogada disponível", {SCREEN_W / 2.f, textY}, 14, light);
        return;
    }

    // Verde quando a mira atual já coincide com a sugerida.
    bool aimed = dot(aimDir(), hint.dir) > 0.9995f;
    sf::Color col = aimed ? sf::Color(90, 230, 110) : gold;

    // Linha tracejada do sapo até o ponto de impacto.
    sf::Vector2f a = FROG_POS + hint.dir * MOUTH_DIST;
    float len = length(hint.hitPos - a);
    for (float d = 0.f; d < len; d += 14.f) {
        sf::RectangleShape dash({std::min(8.f, len - d), 2.f});
        dash.setOrigin({0.f, 1.f});
        dash.setPosition(a + hint.dir * d);
        dash.setRotation(sf::degrees(angleDeg(hint.dir)));
        dash.setFillColor(col);
        window.draw(dash);
    }

    // Anel pulsante no ponto da corrente onde a bola deve entrar.
    float pulse = 0.5f + 0.5f * std::sin(clockTime * 6.f);
    float radius = BALL_R + 4.f + 3.f * pulse;
    sf::CircleShape ring(radius);
    ring.setOrigin({radius, radius});
    ring.setPosition(hint.ring);
    ring.setFillColor(sf::Color::Transparent);
    ring.setOutlineThickness(3.f);
    ring.setOutlineColor(sf::Color(col.r, col.g, col.b, static_cast<std::uint8_t>(140 + 115 * pulse)));
    window.draw(ring);

    // Qual bola usar.
    drawBall(hint.color, {SCREEN_W / 2.f, textY - 26.f}, 90.f, 0, 0.7f);
    std::string msg = hint.swaps > 0 ? "DICA: troque a bola (Espaço) até esta cor" : "DICA: atire a bola da boca";
    if (hint.removed > 0) msg += " (destrói " + std::to_string(hint.removed) + ")";
    drawText(msg, {SCREEN_W / 2.f, textY}, 14, light);
}

void Game::drawText(const std::string& str, sf::Vector2f pos, unsigned size, sf::Color color, float alignX) {
    // Renderiza no dobro do tamanho e reduz: fica nítido com a janela ampliada.
    sf::Text text(font, utf8(str), size * 2);
    text.setFillColor(color);
    text.setOutlineThickness(3.f);
    text.setOutlineColor(sf::Color(20, 12, 5));
    sf::FloatRect bounds = text.getLocalBounds();
    text.setOrigin({bounds.position.x + bounds.size.x * alignX, bounds.position.y + bounds.size.y * 0.5f});
    text.setScale({0.5f, 0.5f});
    text.setPosition(pos);
    window.draw(text);
}

void Game::drawOverlay() {
    const sf::Color gold(255, 205, 70);
    const sf::Color light(240, 230, 200);
    bool blink = std::fmod(clockTime, 1.f) < 0.65f;

    auto darken = [&](std::uint8_t alpha) {
        sf::RectangleShape r({SCREEN_W, SCREEN_H});
        r.setFillColor(sf::Color(0, 0, 0, alpha));
        window.draw(r);
    };

    switch (state) {
    case State::Playing:
        break;
    case State::Won:
        darken(120);
        drawText("VOCÊ VENCEU!", {SCREEN_W / 2.f, 190.f}, 30, gold);
        if (blink) drawText("Clique para jogar de novo", {SCREEN_W / 2.f, 290.f}, 16, light);
        break;
    case State::Lost:
        darken(160);
        drawText("FIM DE JOGO", {SCREEN_W / 2.f, 190.f}, 36, sf::Color(230, 70, 50));
        if (blink) drawText("Clique para jogar de novo", {SCREEN_W / 2.f, 290.f}, 16, light);
        break;
    }
}

}  // namespace

int main() {
    Game game;
    if (!game.init()) return 1;
    game.run();
    return 0;
}
