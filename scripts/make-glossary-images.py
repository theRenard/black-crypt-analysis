"""Genera le illustrazioni SVG del glossario in docs/img/.

Uso: python3 scripts/make-glossary-images.py
Nessuna dipendenza esterna. Le immagini sono schematiche e non usano grafica del gioco.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / 'docs' / 'img'
FONT = "font-family='Helvetica, Arial, sans-serif'"
INK, MUTED, BG = '#1f2933', '#616e7c', '#ffffff'

def svg(w, h, body, title):
    return (f"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 {w} {h}' width='{w}' height='{h}' "
            f"role='img' aria-label='{title}'><title>{title}</title>"
            f"<rect width='{w}' height='{h}' fill='{BG}' rx='12'/>{body}</svg>\n")

def text(x, y, s, size=14, anchor='middle', color=INK, weight='normal'):
    return (f"<text x='{x}' y='{y}' {FONT} font-size='{size}' text-anchor='{anchor}' "
            f"fill='{color}' font-weight='{weight}'>{s}</text>")

def arrow(x1, y1, x2, y2):
    return (f"<line x1='{x1}' y1='{y1}' x2='{x2}' y2='{y2}' stroke='{MUTED}' stroke-width='2' "
            f"marker-end='url(#a)'/>")

DEFS = (f"<defs><marker id='a' viewBox='0 0 10 10' refX='9' refY='5' markerWidth='8' markerHeight='8' "
        f"orient='auto'><path d='M0,0 L10,5 L0,10 z' fill='{MUTED}'/></marker></defs>")

# --- Bitplane: 3 piani di bit formano l'indice di colore di ogni pixel -------------
def bitplane():
    idx = [0, 1, 2, 3, 4, 5, 6, 7]
    pal = ['#0b0d17', '#3a4a7a', '#4f8a3c', '#8fd16a', '#a03a2a', '#d9773a', '#c9b458', '#f2ead3']
    c, x0, body = 34, 30, [DEFS]
    for p in range(3):
        y = 50 + p * 62
        body.append(text(x0 + 50, y + 22, f'piano {p}', 13, 'end', MUTED))
        for i, v in enumerate(idx):
            bit = (v >> p) & 1
            body.append(f"<rect x='{x0 + 60 + i*c}' y='{y}' width='{c-2}' height='{c-2}' "
                        f"fill='{'#1f2933' if bit else '#e4e7eb'}' rx='3'/>")
            body.append(text(x0 + 60 + i*c + (c-2)/2, y + 22, bit, 14, color='#fff' if bit else INK))
    body.append(arrow(400, 112, 460, 112))
    for i, v in enumerate(idx):
        body.append(f"<rect x='{480 + i*c}' y='{95}' width='{c-2}' height='{c-2}' fill='{pal[v]}' rx='3'/>")
        body.append(text(480 + i*c + (c-2)/2, 150, v, 13, color=MUTED))
    body.append(text(480 + 4*c, 80, 'pixel sullo schermo', 14, weight='bold'))
    body.append(text(480 + 4*c, 172, 'indice di colore = bit2·4 + bit1·2 + bit0', 12, color=MUTED))
    body.append(text(x0 + 60 + 4*c, 34, 'un bit per pixel in ogni piano', 14, weight='bold'))
    body.append(text(380, 248, '3 bitplane → 8 colori.  Black Crypt usa 6 bitplane → 64 colori (EHB).', 14))
    return svg(780, 270, ''.join(body), 'Come i bitplane formano i colori')

# --- Blitter, cookie-cut: D = (A AND B) OR (NOT A AND C) ----------------------------
def cookie():
    n, c = 8, 16
    mask = ["00111100", "01111110", "11111111", "11111111", "11111111", "01111110", "00111100", "00011000"]
    def shape(x, y):
        return '#c0392b' if (x + y) % 3 else '#e67e22'
    def back(x, y):
        return '#5d6d7e' if (x // 2 + y // 2) % 2 else '#85929e'
    grids = [
        ('A · maschera', lambda x, y: '#1f2933' if mask[y][x] == '1' else '#e4e7eb'),
        ('B · forma', shape),
        ('C · sfondo', back),
        ('D · risultato', lambda x, y: shape(x, y) if mask[y][x] == '1' else back(x, y)),
    ]
    body = [DEFS]
    for g, (label, f) in enumerate(grids):
        gx = 30 + g * 185
        body.append(text(gx + n*c/2, 36, label, 14, weight='bold'))
        for y in range(n):
            for x in range(n):
                body.append(f"<rect x='{gx + x*c}' y='{50 + y*c}' width='{c-1}' height='{c-1}' fill='{f(x, y)}'/>")
        if g < 3:
            body.append(text(gx + n*c + 28, 120, '→' if g == 2 else '+', 26, color=MUTED))
    body.append(text(380, 212, 'Il blitter combina fino a tre sorgenti (A, B, C) e scrive in D.', 14))
    body.append(text(380, 234, 'Con il minterm $CA: dove la maschera è piena prende la forma, altrove lascia lo sfondo.', 13, color=MUTED))
    return svg(760, 256, ''.join(body), 'Disegno mascherato col blitter (cookie-cut)')

# --- EHB: 32 colori + 32 a metà luminosità -----------------------------------------
def ehb():
    import colorsys
    base = []
    for i in range(32):
        h = (i * 0.61803) % 1
        s = 0.35 + 0.5 * ((i * 7) % 5) / 4
        v = 0.45 + 0.55 * ((i * 3) % 4) / 3
        r, g, b = colorsys.hsv_to_rgb(h, s, v)
        base.append((int(r * 15), int(g * 15), int(b * 15)))   # palette Amiga: 4 bit per canale
    def hexc(rgb): return '#' + ''.join(f'{v*17:02x}' for v in rgb)
    c, body = 21, [DEFS]
    for i, rgb in enumerate(base):
        x = 30 + i * c
        body.append(f"<rect x='{x}' y='60' width='{c-2}' height='40' fill='{hexc(rgb)}' rx='2'/>")
        half = tuple(v >> 1 for v in rgb)
        body.append(f"<rect x='{x}' y='130' width='{c-2}' height='40' fill='{hexc(half)}' rx='2'/>")
    body.append(text(30, 50, 'colori 0–31: scelti liberamente nella palette', 14, 'start', weight='bold'))
    body.append(text(30, 122, 'colori 32–63: gli stessi, a metà luminosità (sesto bitplane acceso)', 14, 'start', weight='bold'))
    body.append(text(370, 200, 'Extra Half-Brite: 64 colori sullo schermo con solo 32 registri di palette.', 13, color=MUTED))
    return svg(740, 220, ''.join(body), 'Palette Extra Half-Brite')

# --- Architettura: originale contro port -------------------------------------------
def architettura():
    def box(x, y, w, h, fill, lines):
        s = f"<rect x='{x}' y='{y}' width='{w}' height='{h}' rx='10' fill='{fill}' stroke='{MUTED}'/>"
        for k, (t, sz, wt) in enumerate(lines):
            s += text(x + w/2, y + 26 + k*19, t, sz, weight=wt)
        return s
    b = [DEFS]
    b.append(text(200, 34, 'Amiga, 1992', 16, weight='bold'))
    b.append(text(580, 34, 'Il port su macOS', 16, weight='bold'))
    rows = [
        (('Logica di gioco', 15, 'bold'), ('C compilato · 106 KB', 13, 'normal')),
        (('Strato hardware', 15, 'bold'), ('assembly · 45 KB, 39 routine sui chip', 13, 'normal')),
    ]
    for k, r in enumerate(rows):
        y = 55 + k * 95
        b.append(box(50, y, 300, 62, '#eef2f7', r))
        b.append(box(430, y, 300, 62, '#e8f5e9', (r[0], ('tradotto in C in automatico', 13, 'normal'))))
        b.append(arrow(200, y + 62, 200, y + 92))
        b.append(arrow(580, y + 62, 580, y + 92))
        b.append(arrow(352, y + 31, 426, y + 31))
    b.append(box(50, 245, 300, 80, '#fdf2e9', (('Chip Amiga', 15, 'bold'), ('blitter · copper · Paula · CIA', 13, 'normal'), ('68000 a 7 MHz', 13, 'normal'))))
    b.append(box(430, 245, 300, 80, '#fdf2e9', (('Runtime per macOS', 15, 'bold'), ('blitter software · conversione schermo', 13, 'normal'), ('audio e input macOS · CPU arm64', 13, 'normal'))))
    b.append(text(390, 78, 'traduzione', 12, color=MUTED))
    b.append(text(390, 173, 'traduzione', 12, color=MUTED))
    b.append(text(390, 354, 'Si riscrive a mano solo il fondo della pila: il resto del gioco resta quello originale.', 13, color=MUTED))
    return svg(780, 372, ''.join(b), 'Architettura del gioco originale e del port')

# --- Frame: vertical blank e compiti per frame ---------------------------------------
def frame():
    b = [DEFS]
    W, x0 = 600, 60
    b.append(text(390, 32, 'Un frame PAL dura 1/50 di secondo', 15, weight='bold'))
    for f in range(2):
        x = x0 + f * (W/2)
        b.append(f"<rect x='{x}' y='60' width='{W/2 - 50}' height='46' fill='#eef2f7' stroke='{MUTED}' rx='6'/>")
        b.append(text(x + (W/2-50)/2, 88, 'il pennello disegna le righe', 13))
        b.append(f"<rect x='{x + W/2 - 50}' y='60' width='50' height='46' fill='#fdebd0' stroke='{MUTED}' rx='6'/>")
        b.append(text(x + W/2 - 25, 88, 'VBL', 13, weight='bold'))
        b.append(arrow(x + W/2 - 25, 140, x + W/2 - 25, 110))
    for f in range(2):
        b.append(text(x0 + (f+1)*W/2 - 25, 160, 'interrupt di vertical blank', 12, color=MUTED))
    b.append(text(390, 200, 'A ogni VBL Black Crypt esegue 11 compiti: schermo, palette, input, timer, audio.', 13))
    b.append(text(390, 222, 'Nel port basta chiamarli 50 volte al secondo da un timer di macOS.', 13, color=MUTED))
    return svg(780, 242, ''.join(b), 'Frame e vertical blank')

for name, fn in [('bitplane', bitplane), ('blitter-cookie-cut', cookie), ('ehb', ehb),
                 ('architettura-port', architettura), ('frame-vbl', frame)]:
    (OUT / f'{name}.svg').write_text(fn())
    print('scritto', OUT / f'{name}.svg')
