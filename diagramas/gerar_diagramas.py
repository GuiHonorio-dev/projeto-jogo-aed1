"""Gera os desenhos (PNG) das estruturas de dados do jogo, em estilo minimalista.

Uso:  python3 diagramas/gerar_diagramas.py      (requer Pillow)
Saída: diagramas/lista.png, fila.png, arvore.png, pilha.png
"""
import math
import os

from PIL import Image, ImageDraw, ImageFont

AQUI = os.path.dirname(os.path.abspath(__file__))
S = 2  # fator de escala (desenha em alta resolução)

INK = (40, 44, 52)
MUTED = (130, 136, 146)
LINE = (70, 74, 82)
ACCENT = (31, 58, 147)
FILL = (246, 247, 250)
CORES = {
    "azul": (66, 120, 220),
    "verde": (70, 170, 90),
    "verm": (220, 70, 60),
    "amar": (235, 190, 50),
}

FONT_DIR = "/usr/share/fonts/truetype/dejavu/"


def fonte(tam, bold=False, mono=False):
    nome = "DejaVuSansMono.ttf" if mono else ("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf")
    return ImageFont.truetype(FONT_DIR + nome, tam * S)


class Tela:
    def __init__(self, w, h):
        self.img = Image.new("RGB", (w * S, h * S), "white")
        self.d = ImageDraw.Draw(self.img)

    def ret(self, x, y, w, h, fill=FILL, outline=LINE, larg=2, raio=6):
        self.d.rounded_rectangle([x * S, y * S, (x + w) * S, (y + h) * S], radius=raio * S,
                                 fill=fill, outline=outline, width=larg * S // 1)

    def linha(self, x1, y1, x2, y2, cor=LINE, larg=2):
        self.d.line([x1 * S, y1 * S, x2 * S, y2 * S], fill=cor, width=larg * S)

    def seta(self, x1, y1, x2, y2, cor=LINE, larg=2, ponta=8):
        self.linha(x1, y1, x2, y2, cor, larg)
        ang = math.atan2(y2 - y1, x2 - x1)
        a = (x2 - ponta * math.cos(ang - 0.45), y2 - ponta * math.sin(ang - 0.45))
        b = (x2 - ponta * math.cos(ang + 0.45), y2 - ponta * math.sin(ang + 0.45))
        self.d.polygon([(x2 * S, y2 * S), (a[0] * S, a[1] * S), (b[0] * S, b[1] * S)], fill=cor)

    def texto(self, x, y, s, tam=13, cor=INK, bold=False, mono=False, ancora="mm"):
        self.d.text((x * S, y * S), s, fill=cor, font=fonte(tam, bold, mono), anchor=ancora)

    def bola(self, x, y, r, cor, rotulo=None):
        self.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=cor)
        if rotulo:
            self.texto(x, y, rotulo, 12, "white", bold=True)

    def nulo(self, x, y):
        self.texto(x, y, "null", 11, MUTED, mono=True)

    def salvar(self, nome):
        caminho = os.path.join(AQUI, nome)
        self.img.save(caminho)
        print("gerado", caminho)


# ---------------------------------------------------------------------------
#  Lista duplamente encadeada: a corrente de bolas
# ---------------------------------------------------------------------------
def lista():
    cores = ["azul", "azul", "verde", "verm", "verm"]
    W, H = 900, 300
    t = Tela(W, H)
    t.texto(30, 30, "Lista<ChainBall>  —  corrente de bolas (duplamente encadeada)", 15, INK, True, ancora="lm")

    nw, nh, cell = 120, 54, 30   # nó = [anterior | valor | proximo]
    gapx = 46
    x0, y0 = 70, 130
    xs = [x0 + i * (nw + gapx) for i in range(len(cores))]
    for i, (x, c) in enumerate(zip(xs, cores)):
        t.ret(x, y0, nw, nh)
        t.linha(x + cell, y0, x + cell, y0 + nh)
        t.linha(x + nw - cell, y0, x + nw - cell, y0 + nh)
        t.bola(x + nw / 2, y0 + nh / 2, 15, CORES[c])
        # rótulos do primeiro nó
        if i == 0:
            t.texto(x + cell / 2, y0 + nh + 16, "ant", 10, MUTED)
            t.texto(x + nw / 2, y0 + nh + 16, "valor", 10, MUTED)
            t.texto(x + nw - cell / 2, y0 + nh + 16, "prox", 10, MUTED)
    # ligações
    for i in range(len(xs) - 1):
        a, b = xs[i], xs[i + 1]
        t.seta(a + nw - cell / 2, y0 + 17, b, y0 + 17)               # proximo
        t.seta(b + cell / 2, y0 + nh - 17, a + nw, y0 + nh - 17)     # anterior
    t.nulo(xs[0] - 30, y0 + nh / 2)
    t.nulo(xs[-1] + nw + 30, y0 + nh / 2)
    # ponteiros inicio / fim
    for x, nome in ((xs[0], "inicio"), (xs[-1], "fim")):
        t.texto(x + nw / 2, 72, nome, 13, ACCENT, True)
        t.seta(x + nw / 2, 84, x + nw / 2, y0 - 4, ACCENT)
    t.texto(xs[0] + nw / 2, y0 + nh + 44, "começo do trilho", 11, MUTED)
    t.texto(xs[-1] + nw / 2, y0 + nh + 44, "perto do buraco", 11, MUTED)

    yy = 262
    t.texto(70, yy, "tiro → inserirAntes/inserirDepois    3+ iguais → remover(nó)    bola nova → inserirInicio    (todas O(1))",
            11, INK, mono=True, ancora="lm")
    t.salvar("lista.png")


# ---------------------------------------------------------------------------
#  Fila: munição do sapo
# ---------------------------------------------------------------------------
def fila():
    cores = ["verde", "azul", "verm"]
    W, H = 820, 300
    t = Tela(W, H)
    t.texto(30, 30, "Fila<int>  —  munição do sapo (FIFO)", 15, INK, True, ancora="lm")

    nw, nh, cell = 96, 54, 30   # nó = [valor | proximo]
    gapx = 60
    x0, y0 = 190, 130
    xs = [x0 + i * (nw + gapx) for i in range(3)]
    for i, (x, c) in enumerate(zip(xs, cores)):
        t.ret(x, y0, nw, nh)
        t.linha(x + nw - cell, y0, x + nw - cell, y0 + nh)
        t.bola(x + (nw - cell) / 2, y0 + nh / 2, 16, CORES[c], str(i + 1))
        if i < 2:
            t.seta(x + nw - cell / 2, y0 + nh / 2, xs[i + 1], y0 + nh / 2)
    t.nulo(xs[-1] + nw + 28, y0 + nh / 2)
    t.texto(xs[0] + (nw - cell) / 2, y0 + nh + 16, "valor", 10, MUTED)
    t.texto(xs[0] + nw - cell / 2, y0 + nh + 16, "prox", 10, MUTED)

    for x, nome in ((xs[0], "frente (boca do sapo)"), (xs[-1], "fim")):
        t.texto(x + nw / 2, 72, nome, 13, ACCENT, True)
        t.seta(x + nw / 2, 84, x + nw / 2, y0 - 4, ACCENT)

    # saída e entrada
    t.seta(xs[0], y0 + nh / 2, 70, y0 + nh / 2, CORES["verm"], 3, 10)
    t.texto(80, y0 + nh / 2 - 18, "desenfileirar()", 11, INK, mono=True, ancora="lm")
    t.texto(80, y0 + nh / 2 + 18, "= tiro", 11, MUTED, ancora="lm")
    ex = xs[-1] + nw / 2
    t.seta(ex + 80, y0 + nh + 50, ex + 8, y0 + nh + 4, CORES["verde"], 3, 10)
    t.texto(ex + 86, y0 + nh + 52, "enfileirar(cor nova)", 11, INK, mono=True, ancora="lm")

    t.texto(70, 268, "trocar bola (Espaço):  enfileirar(desenfileirar())  →  a 1ª vai para o fim", 11, INK,
            mono=True, ancora="lm")
    t.salvar("fila.png")


# ---------------------------------------------------------------------------
#  Árvore n-ária: dica de jogada
# ---------------------------------------------------------------------------
def arvore():
    W, H = 900, 440
    t = Tela(W, H)
    t.texto(30, 30, "Arvore<NoJogo>  —  dica de jogada (até 3 jogadas à frente)", 15, INK, True, ancora="lm")

    bw, bh = 96, 38

    def no(cx, cy, rotulo, destaque=False):
        t.ret(cx - bw / 2, cy - bh / 2, bw, bh, fill=(232, 238, 252) if destaque else FILL,
              outline=ACCENT if destaque else LINE)
        t.texto(cx, cy, rotulo, 12, ACCENT if destaque else INK, bold=destaque)

    def liga(p, f):
        t.linha(p[0], p[1] + bh / 2, f[0], f[1] - bh / 2, MUTED, 2)

    ys = [95, 185, 265, 345]
    raiz = (400, ys[0])
    n1 = [(160, ys[1]), (330, ys[1]), (640, ys[1])]
    n2 = [(100, ys[2]), (220, ys[2]), (330, ys[2])]
    n3 = [(100, ys[3]), (220, ys[3]), (330, ys[3])]

    for f in n1:
        liga(raiz, f)
    liga(n1[0], n2[0]); liga(n1[0], n2[1]); liga(n1[1], n2[2])
    for a, b in zip(n2, n3):
        liga(a, b)

    no(*raiz, "RAIZ")
    t.texto(raiz[0] + bw / 2 + 12, raiz[1], "situação atual (corrente + munição)", 11, MUTED, ancora="lm")
    no(*n1[0], "jogada A", True)
    no(*n1[1], "jogada B")
    t.texto(485, ys[1], "· · ·", 16, MUTED)
    no(*n1[2], "jogada H")
    for (x, y), r in zip(n2, ["A1", "A2", "B1"]):
        no(x, y, r)
    for (x, y), r in zip(n3, ["A1a", "A2a", "B1a"]):
        no(x, y, r)
    t.texto(485, ys[2], "· · ·", 16, MUTED)
    t.texto(485, ys[3], "· · ·", 16, MUTED)

    for y, s in zip(ys[1:], ["nível 1  (até 8 filhos)", "nível 2", "nível 3  (folhas)"]):
        t.texto(740, y, s, 11, MUTED, ancora="lm")

    t.texto(30, 395, "cada nó:  pai | Lista<No*> filhos | situação | jogada | nota | melhor", 11, INK,
            mono=True, ancora="lm")
    t.texto(30, 418, "pós-ordem: melhor(nó) = max(nota(nó), melhor(filhos))   →   dica = filho da raiz com maior nota",
            11, INK, mono=True, ancora="lm")
    t.salvar("arvore.png")


# ---------------------------------------------------------------------------
#  Pilha: destruição da árvore sem recursão
# ---------------------------------------------------------------------------
def pilha():
    W, H = 760, 320
    t = Tela(W, H)
    t.texto(30, 30, "Pilha<No*>  —  destruição da árvore sem recursão (LIFO)", 15, INK, True, ancora="lm")

    x, w, h = 110, 120, 44
    itens = ["B1", "A2", "A1"]
    y0 = 120
    for i, s in enumerate(itens):
        y = y0 + i * (h + 6)
        t.ret(x, y, w, h, fill=(232, 238, 252) if i == 0 else FILL, outline=ACCENT if i == 0 else LINE)
        t.texto(x + w / 2, y + h / 2, s, 13, ACCENT if i == 0 else INK, bold=i == 0)
    base = y0 + 3 * (h + 6)
    t.linha(x - 16, base + 4, x + w + 16, base + 4, LINE, 3)

    t.texto(x + w + 70, y0 + h / 2, "topo", 13, ACCENT, True, ancora="lm")
    t.seta(x + w + 64, y0 + h / 2, x + w + 6, y0 + h / 2, ACCENT)

    t.seta(x + 25, 72, x + 25, y0 - 8, CORES["verde"], 3, 10)
    t.texto(x + 16, 80, "empilhar", 11, INK, mono=True, ancora="rm")
    t.seta(x + w - 25, y0 - 8, x + w - 25, 72, CORES["verm"], 3, 10)
    t.texto(x + w - 16, 80, "desempilhar", 11, INK, mono=True, ancora="lm")

    cx = 380
    linhas = [
        "empilha a raiz",
        "enquanto a pilha não estiver vazia:",
        "    nó = desempilhar()",
        "    empilha os filhos de nó",
        "    delete nó",
    ]
    for i, s in enumerate(linhas):
        t.texto(cx, 150 + i * 26, s, 12, INK, mono=True, ancora="lm")
    t.salvar("pilha.png")


if __name__ == "__main__":
    lista()
    fila()
    arvore()
    pilha()
