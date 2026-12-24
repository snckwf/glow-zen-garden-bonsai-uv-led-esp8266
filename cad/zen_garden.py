"""Giardino zen con bonsai e porta della luna - Massi / eMGi
Parti geometriche: CadQuery (STL+STEP). Parti organiche: mesh (manifold3d + scikit-image).
Uso: python giardino_zen.py     -> ../stl, ../step, assieme.json
Dipendenze: cadquery trimesh manifold3d scikit-image scipy numpy. Unita': mm."""
import json, math, os
import numpy as np, trimesh, cadquery as cq
import manifold3d as m3
from skimage import measure
from scipy.ndimage import distance_transform_edt, gaussian_filter
QUI = os.path.dirname(os.path.abspath(__file__))
STL, STEP = os.path.join(QUI, '../stl'), os.path.join(QUI, '../step')
os.makedirs(STL, exist_ok=True); os.makedirs(STEP, exist_ok=True)

# ---------------- PARAMETRI ----------------
VASO_BASSO = (176, 106); VASO_ALTO = (196, 126); BORDO = (200, 130)
H_VASO = 50; FONDO = 3; H_BORDO = 8
SEDE = (184, 114); Z_APPOGGIO = 41; SP_SABBIA = 5      # piano sabbia
GIOCO_PIANO = 0.4                                      # per lato
D_JACK = 8.2                                           # jack 12 V da pannello
SLITTA = (9.2, 4.2); ASOLA = (5.4, 2.4)                # SS12D00G5: corpo 8,7x3,7, levetta 5 mm
X_SERV = 36; PIASTRA = (72, 22, 2.5); SMUSSO_P = 3.5; TASTO = 6.4; D_STELO = 4.2   # tattile 6x6x8
MF = (70, 30); MF_FORI = (66, 26); MF_POS = (-38, -21)  # basetta millefori 70x30
BUCK = (43, 21); BUCK_POS = (42, -21)                  # modulo LM2596
LDR = (-12, -50); PASSO_LDR = 3.4                      # fotoresistenza GL5528; SMUSSO_P = 3.5
D_SPINA = 3.2; PIATTO_SPINA = 1.0; L_SPINA = 9.0; GIOCO_SPINA = 0.2; P_FORO = 4.9
R_EST, R_INT = 88, 76                                  # porta della luna
PROF_ANELLO = 16; SP_LABBRO = 2.4; SP_PARETE = 3.0     # canale 11.2 mm: striscia 8 o 10 mm
Y_ANELLO = 30; AFFONDO = 12
GIOCO_ANELLO = 0.3
D_PERNO = 4.0; D_FORO_PERNO = 4.4                      # rami -> chiome
D_LED = 5.3
H_PIEDE = 14
SEDE_PEZZI = 1.6; GIOCO_SEDE = 0.3
Z_SUOLO = Z_APPOGGIO + SP_SABBIA
UV_MIN = 0.32                                          # luce minima per piantare
rng = np.random.default_rng(8)
ASS = []        # assieme: file, colore, posizione, rotazione

def metti(nome, colore, pos=(0, 0, 0), rot=(0, 0, 0)):
    ASS.append(dict(file=nome + '.stl', colore=colore, pos=list(map(float, pos)), rot=list(map(float, rot))))
def salva_cq(o, nome):
    cq.exporters.export(o, f'{STEP}/{nome}.step')
    cq.exporters.export(o, f'{STL}/{nome}.stl', tolerance=0.03, angularTolerance=0.12)
def salva_m(man, nome):
    d = [p for p in man.decompose() if p.volume() > 1.0]
    man = d[0] if len(d) == 1 else m3.Manifold.batch_boolean(d, m3.OpType.Add)
    g = man.to_mesh()
    t = trimesh.Trimesh(np.asarray(g.vert_properties)[:, :3], np.asarray(g.tri_verts))
    gusci = [q for q in t.split(only_watertight=False) if q.volume > 0]      # via le bolle interne
    trimesh.util.concatenate(gusci).export(f'{STL}/{nome}.stl'); return man
def da_tri(t):
    return m3.Manifold(m3.Mesh(np.asarray(t.vertices, np.float32), np.asarray(t.faces, np.uint32)))
def rr(w, wh, r, z): return cq.Workplane('XY', origin=(0, 0, z)).sketch().rect(w, wh).vertices().fillet(r).finalize()

# ---------------- 1. VASO ----------------
def loft(a, b, za, zb, ra, rb):
    s1 = cq.Sketch().rect(*a).vertices().fillet(ra); s2 = cq.Sketch().rect(*b).vertices().fillet(rb)
    return cq.Workplane('XY', origin=(0, 0, za)).placeSketch(s1, s2.moved(cq.Location(cq.Vector(0, 0, zb - za)))).loft()

def greca(n, u, s):
    """rettangoli (x,y,w,h) di n spirali quadrate (motivo leiwen) alte u, tratto s"""
    out = []; p = s; L = 5 * p * 2 - p          # modulo 9 tratti
    def seg(x0, y0, x1, y1): out.append((min(x0, x1), min(y0, y1), abs(x1 - x0) + s, abs(y1 - y0) + s))
    k = u / 9.0
    for i in range(n):
        x = i * 10 * k; q = lambda a, b, c, d: seg(x + a * k, b * k, x + c * k, d * k)
        q(0, 0, 0, 8); q(0, 8, 8, 8); q(8, 8, 8, 2); q(8, 2, 3, 2); q(3, 2, 3, 5); q(3, 5, 5.5, 5)
        q(0, 0, 10, 0)
    return out, n * 10 * k
def fregio(W, n):
    Hf = 27; u = 13.5; s = 1.5
    rett, lung = greca(n, u, s)
    f = cq.Workplane('XY').rect(W, Hf).extrude(2).edges('|Z').fillet(4).cut(
        cq.Workplane('XY').rect(W - 3.6, Hf - 3.6).extrude(2).edges('|Z').fillet(2.4))
    for x, y, w, h in rett:
        f = f.union(cq.Workplane('XY').box(w, h, 2, centered=False).translate((x - lung / 2, y - u / 2 + .5, 0)))
    return f

def foro_spina_cq(p=P_FORO):
    rr_ = D_SPINA / 2 + GIOCO_SPINA
    return cq.Workplane('XY').circle(rr_).extrude(p).intersect(cq.Workplane('XY').box(10, 10, 30).translate((PIATTO_SPINA + GIOCO_SPINA - 5, 0, 0)))
def spina():
    """spina a D, stampata sdraiata sul piatto"""
    d = cq.Workplane('XY').circle(D_SPINA / 2).extrude(L_SPINA).faces('<Z or >Z').edges().chamfer(.4)
    d = d.intersect(cq.Workplane('XY').box(10, 10, 60).translate((PIATTO_SPINA - 5, 0, 0)))
    return d.rotate((0, 0, 0), (0, 1, 0), 90).translate((0, 0, PIATTO_SPINA))
def profilo_piastra(g=0):
    L, H, sp = PIASTRA; h = H / 2 + g
    return (cq.Workplane('YZ').polyline([(-h, -sp - g), (h - SMUSSO_P, -sp - g), (h, 0), (h, 0 if not g else 6), (-h, 0 if not g else 6)][:5 if g else 3] + ([] if g else [(-h, 0)])).close()
            .extrude(L / 2 + g, both=True).translate((X_SERV, 0, 0)))
def piastrina():
    p = profilo_piastra(); xt, xs, xj, y = X_SERV - 24, X_SERV, X_SERV + 24, -1; sp = PIASTRA[2]
    p = p.union(cq.Workplane('XY').box(SLITTA[0] + 3.2, SLITTA[1] + 3.2, 3.2).translate((xs, y, -sp - 1.5)))
    p = p.cut(cq.Workplane('XY').box(*SLITTA, 20).translate((xs, y, -1.2 - 10)))
    p = p.cut(cq.Workplane('XY').box(*ASOLA, 20).translate((xs, y, 0)))
    p = p.cut(cq.Workplane('XY').circle(D_JACK / 2).extrude(20, both=True).translate((xj, y, 0)))
    p = p.union(cq.Workplane('XY').box(TASTO + 3.2, TASTO + 3.2, 3).translate((xt, y, -sp - 1.4)))
    p = p.cut(cq.Workplane('XY').box(TASTO, TASTO, 20).translate((xt, y, -1.2 - 10)))
    p = p.cut(cq.Workplane('XY').circle(D_STELO / 2).extrude(20, both=True).translate((xt, y, 0)))
    for t, x, yy in (('12V', xj, 6.6), ('0', xs - 6.5, y), ('I', xs + 6.5, y), ('ON', xs, 6.6), ('LED', xt, 6.6)):
        p = p.cut(cq.Workplane('XY').text(t, 4.6, 1).translate((x, yy, -.4)))
    return p

def vaso():
    zc = H_VASO - H_BORDO
    v = loft(VASO_BASSO, VASO_ALTO, 0, H_VASO, 12, 14)
    raccordo = loft((VASO_ALTO[0] - 4, VASO_ALTO[1] - 4), BORDO, zc - 3.5, zc, 13, 15)
    bordo = rr(*BORDO, 15, zc).extrude(H_BORDO).edges('>Z').fillet(2)
    v = v.union(raccordo).union(bordo)
    v = v.cut(loft((169, 99), (178, 108), FONDO, Z_APPOGGIO + .01, 8, 9))
    v = v.cut(rr(*SEDE, 9, Z_APPOGGIO).extrude(30))
    ang = math.degrees(math.atan((VASO_ALTO[1] - VASO_BASSO[1]) / 2 / H_VASO))
    zf = 21.0
    for corto, half0 in ((False, VASO_BASSO[1] / 2), (True, VASO_BASSO[0] / 2)):
        off = half0 + math.tan(math.radians(ang)) * zf
        su = lambda o: o.rotate((0, 0, 0), (1, 0, 0), 90 + ang).translate((0, -off, zf))
        if corto:
            f = su(fregio(78, 4).translate((0, 0, -1)))
            for a in (90, 270): v = v.union(f.rotate((0, 0, 0), (0, 0, 1), a))
        else:
            v = v.union(su(fregio(146, 9).translate((0, 0, -1))))
            retro = lambda o: su(o).rotate((0, 0, 0), (0, 0, 1), 180)
            v = v.union(retro(fregio(68, 4).translate((-39, 0, -1))))
            v = v.cut(retro(profilo_piastra(.2)))                         # sede piastrina comandi
            for dx, l, h in ((-24, 13, 12), (0, 16, 12), (24, 17, 14)):
                v = v.cut(retro(cq.Workplane('XY').box(l, h, 14).translate((X_SERV + dx, -1, -8))))
    # sella che regge la porta della luna (passaggio cavi al centro)
    z0 = Z_SUOLO + R_EST - AFFONDO
    sella = (cq.Workplane('XY').box(56, PROF_ANELLO, 40, centered=(True, True, False)).edges('|Z').fillet(3)
             .translate((0, Y_ANELLO, 1))
             .cut(cq.Workplane('XY').box(14, 60, 60, centered=(True, True, False)).translate((0, Y_ANELLO, FONDO)))
             .cut(cq.Workplane('XZ').circle(R_EST + .2).extrude(60, both=True).translate((0, Y_ANELLO, z0))))
    v = v.union(sella)
    for sx in (1, -1):                                # distanziali millefori (vite M2 autofilettante) e sede LM2596
        for sy in (1, -1):
            c = cq.Workplane('XY', origin=(MF_POS[0] + sx * MF_FORI[0] / 2, MF_POS[1] + sy * MF_FORI[1] / 2, FONDO - 1))
            v = v.union(c.circle(2.8).extrude(6)); v = v.cut(c.workplane(offset=1.2).circle(.9).extrude(6))
            q = cq.Workplane('XY').box(8, 8, 7, centered=False).cut(cq.Workplane('XY').box(8, 8, 9, centered=False).translate((1.8, 1.8, 3.5)))
            q = q.translate((-BUCK[0] / 2 - 2.2, -BUCK[1] / 2 - 2.2, FONDO - 1))
            q = q.mirror('YZ') if sx > 0 else q
            v = v.union((q.mirror('XZ') if sy > 0 else q).translate((BUCK_POS[0], BUCK_POS[1], 0)))
    for sx in (1, -1):                                # 4 spine vaso-piedistallo
        for sy in (1, -1):
            v = v.union(cq.Workplane('XY', origin=(sx * 80, sy * 38, 1)).circle(4.2).extrude(6.5))
            v = v.cut(foro_spina_cq().translate((sx * 80, sy * 38, 0)))
    return v

# ---------------- 2. PIEDISTALLO ----------------
def piedistallo():
    a, b = 182, 112
    p = rr(a, b, 14, 0).extrude(H_PIEDE).cut(rr(a - 26, b - 26, 6, -1).extrude(40))
    def taglio(L):   # profilo a nuvola (ruyi)
        t = cq.Workplane('XZ').rect(L, 2 * (H_PIEDE - 9)).extrude(100, both=True)
        t = t.union(cq.Workplane('XZ').rect(L - 22, 2 * (H_PIEDE - 5)).extrude(100, both=True))
        return t.edges('|Y').fillet(1.9)
    p = p.cut(taglio(a - 48)).cut(taglio(b - 46).rotate((0, 0, 0), (0, 0, 1), 90))
    for sx in (1, -1):
        for sy in (1, -1): p = p.cut(foro_spina_cq().rotate((0, 0, 0), (1, 0, 0), 180).translate((sx * 80, sy * 38, H_PIEDE)))
    return p

# ---------------- 3. PORTA DELLA LUNA (stampa in piano, asse Z) ----------------
def anello():
    h = PROF_ANELLO - SP_LABBRO
    c = cq.Workplane('XY').circle(R_EST).circle(R_INT).extrude(h)
    c = c.cut(cq.Workplane('XY', origin=(0, 0, SP_LABBRO)).circle(R_EST - SP_PARETE).extrude(40))
    # gradino di centraggio per il coperchio
    c = c.faces('<Z').edges().chamfer(.8)
    # uscita fili in basso (-Y)
    c = c.cut(cq.Workplane('XY').box(9, 12, 7).translate((0, -R_EST, SP_LABBRO + 5.6)))
    k = cq.Workplane('XY').circle(R_EST).circle(R_INT).extrude(SP_LABBRO)
    k = k.union(cq.Workplane('XY', origin=(0, 0, SP_LABBRO)).circle(R_EST - SP_PARETE - .2).circle(R_EST - SP_PARETE - 1.6).extrude(1.0))
    k = k.faces('<Z').edges().chamfer(.8)
    return c, k

# ---------------- 4. LANTERNA ----------------
def lanterna():
    def q(w, z, h, w2=None):
        s = cq.Workplane('XY', origin=(0, 0, z)).rect(w, w)
        return s.workplane(offset=h).rect(w2, w2).loft() if w2 else s.extrude(h)
    b = q(19, 0, 3).edges('|Z').fillet(3).union(q(15, 3, 3, 10.5))
    b = b.union(cq.Workplane('XY', origin=(0, 0, 5.5)).circle(5).extrude(14.5))
    b = b.union(q(8, 17, 4.5, 17)).union(q(17, 21.5, 12.5).edges('|Z').fillet(1.2))
    b = b.cut(q(12.6, 23.5, 20))
    fin = cq.Workplane('XY').box(7.5, 60, 8.0, centered=(True, True, False)).edges('|Y').fillet(1.5).translate((0, 0, 24.5))
    b = b.cut(fin).cut(fin.rotate((0, 0, 0), (0, 0, 1), 90))
    b = b.cut(cq.Workplane('XY', origin=(0, 0, -1)).circle(D_LED / 2).extrude(60))
    # tetto: falde concave, angoli che salgono
    t = q(27, 0, 1.6).edges('|Z').fillet(1)
    for w1, w2, z, h in ((25.4, 19, 1.6, 2.2), (19, 12, 3.8, 3.2), (12, 6, 7.0, 4.4)):
        t = t.union(q(w1, z, h, w2))
    for sx in (1, -1):
        for sy in (1, -1):
            t = t.union(cq.Workplane('XY', origin=(sx * 11.2, sy * 11.2, 0)).circle(1.6).workplane(offset=5.2).circle(.8).loft())
    pomo = cq.Workplane('XZ').moveTo(0, 10.5).lineTo(1.8, 10.5).lineTo(1.8, 12).lineTo(2.9, 13.6).lineTo(2.9, 14.6).lineTo(1.7, 16.6).lineTo(.8, 17.2).lineTo(0, 17.2).close().revolve(360, (0, 0, 0), (0, 1, 0))
    t = t.union(pomo)
    t = t.cut(q(17.7, -1, 2.2)).clean()
    f = cq.Workplane('XY').circle(4.6).extrude(6).union(cq.Workplane('XY', origin=(0, 0, 6)).circle(4.6).workplane(offset=4.2).circle(1.6).loft()).cut(cq.Workplane('XY').circle(D_LED / 2 + .15).extrude(6.5)
        .union(cq.Workplane('XY', origin=(0, 0, 6.5)).circle(D_LED / 2).workplane(offset=2.4).circle(.4).loft()))
    f = f.cut(cq.Workplane('XY').circle(3.1).extrude(1.2))   # sede flangia LED
    return b, t, f

# ---------------- 5. PONTICELLO (corpo stampato di lato + 2 parapetti piatti) ----------------
def ponte():
    L, f = 50, 11
    R = (L * L / 4 + f * f) / (2 * f)
    def arco(r0, r1, sp):
        return (cq.Workplane('XY').circle(r1).circle(r0).extrude(sp).translate((0, f - R, 0))
                .intersect(cq.Workplane('XY').box(L, 60, sp, centered=(True, False, False))))
    c = arco(R - 3, R, 12)
    for i in range(-9, 10):
        a = math.radians(i * 4.6); x, y = R * math.sin(a), R * math.cos(a) + f - R
        c = c.cut(cq.Workplane('XY').box(.8, 1.4, 20, centered=(True, True, False)).rotate((0, 0, 0), (0, 0, 1), -math.degrees(a)).translate((x, y, 0)))
    p = arco(R - 3, R, 2).union(arco(R + 5, R + 7, 2))
    for i in (-2, -1, 0, 1, 2):
        a = math.radians(i * 17.5); x, y = (R + 3) * math.sin(a), (R + 3) * math.cos(a) + f - R
        p = p.union(cq.Workplane('XY').box(2.4, 13 if i in (-2, 2) else 8, 2, centered=(True, True, False)).translate((x, y + (1.5 if i in (-2, 2) else 0), 0)))
    p = p.union(arco(R - 4.9, R - 1, 2)).union(arco(R - 4.9, R - 3.15, 5))           # mensola: il corpo ci appoggia sopra
    p = p.intersect(cq.Workplane('XY').box(80, 60, 10, centered=(True, False, False)))
    return c, p

# ---------------- ORGANICI ----------------
def base_da(u, rif=(1, 0, 0)):
    u = np.array(u, float) / np.linalg.norm(u); x = np.array(rif, float) - np.dot(rif, u) * u
    if np.linalg.norm(x) < .2: x = np.array([0, 1., 0]) - u[1] * u
    x /= np.linalg.norm(x); return np.c_[x, np.cross(u, x), u]
def foro_spina(p, u):
    """foro a D da p verso u; il piatto e' sempre orientato verso +X del giardino"""
    a = D_SPINA / 2 + GIOCO_SPINA
    d = m3.CrossSection.circle(a, 32) ^ m3.CrossSection.square([10, 10], True).translate([PIATTO_SPINA + GIOCO_SPINA - 5, 0])
    return d.extrude(P_FORO + 1).translate([0, 0, -1]).transform(np.c_[base_da(u), np.array(p, float)])
def chioma(rx, ry, h, bolla, foro=True, n=None, piatto=.30):
    """cuscino di foglie: base piatta su Z=0, stampa senza supporti"""
    c0 = -h * piatto
    corpo = m3.Manifold.sphere(1, 48).scale([rx - bolla * .55, ry - bolla * .55, h - bolla * .5 - c0]).translate([0, 0, c0])
    n = n or int(5.2 * (rx * ry + h * (rx + ry)) / bolla ** 2 * .62)
    ga = math.pi * (3 - math.sqrt(5)); el = [corpo]
    for i in range(n):
        z = 1 - (i + .5) / n * 1.05; r = math.sqrt(max(0, 1 - z * z)); a = i * ga
        p = np.array([r * math.cos(a) * (rx - bolla * .8), r * math.sin(a) * (ry - bolla * .8), c0 + z * (h - bolla * .8 - c0)])
        if p[2] < -bolla: continue
        p += rng.normal(0, bolla * .16, 3); s = bolla * rng.uniform(.78, 1.12)
        # foglia sfaccettata
        el.append(m3.Manifold.sphere(s, 8).rotate(list(rng.uniform(0, 360, 3))).translate(list(p)))
    m = m3.Manifold.batch_boolean(el, m3.OpType.Add)
    m = m.trim_by_plane([0, 0, 1], 0)
    if foro is not True and foro is not False: m = m - foro_spina([0, 0, 0], foro)      # inclinato come il ramo
    elif foro: m = m - m3.Manifold.cylinder(6.5, D_FORO_PERNO / 2, D_FORO_PERNO / 2, 32).translate([0, 0, -.5])
    return m

def corpo_legno(segmenti, base=(0, 0, 0), passo=.45, k=2.2, corteccia=.55, seme=1, taglio=True):
    """tronco: unione morbida di coni arrotondati + corteccia; base=(rx,ry,h) zolla; perni=[(x,y,z)]"""
    P = np.array([s[0] for s in segmenti] + [s[1] for s in segmenti]); rmax = max(max(s[2], s[3]) for s in segmenti) + 3
    lo = P.min(0) - rmax; hi = P.max(0) + rmax
    if taglio: lo[2] = 0 - 2 * passo
    lo[:2] = np.minimum(lo[:2], [-base[0] - 2, -base[1] - 2]); hi[:2] = np.maximum(hi[:2], [base[0] + 2, base[1] + 2])
    ax = [np.arange(l, h, passo, dtype=np.float32) for l, h in zip(lo, hi)]
    D = np.full([len(a) for a in ax], 6.0, np.float32)
    for a, b, ra, rb in segmenti:
        a, b = np.array(a, float), np.array(b, float); m = max(ra, rb) + 6
        sl = [slice(max(0, int((min(a[i], b[i]) - m - lo[i]) / passo)), int((max(a[i], b[i]) + m - lo[i]) / passo) + 2) for i in range(3)]
        X, Y, Z = np.meshgrid(*[ax[i][sl[i]] for i in range(3)], indexing='ij', sparse=True)
        ab = b - a; t = np.clip(((X - a[0]) * ab[0] + (Y - a[1]) * ab[1] + (Z - a[2]) * ab[2]) / (ab @ ab), 0, 1)
        d = np.sqrt((X - a[0] - t * ab[0]) ** 2 + (Y - a[1] - t * ab[1]) ** 2 + (Z - a[2] - t * ab[2]) ** 2) - (ra + (rb - ra) * t)
        o = D[tuple(sl)]; h = np.clip(.5 + .5 * (o - d) / k, 0, 1)
        D[tuple(sl)] = o + (d - o) * h - k * h * (1 - h)
    r = np.random.default_rng(seme).normal(size=D.shape).astype(np.float32)
    r = gaussian_filter(r, (1.6, 1.6, 7)); r /= r.std()
    D += corteccia * .5 * np.clip(r, -2, 2)
    X, Y, Z = np.meshgrid(*ax, indexing='ij', sparse=True)
    if taglio: D = np.maximum(D, -Z)                                  # taglio piatto a Z=0
    D = np.pad(D, 1, constant_values=5)
    v, f, _, _ = measure.marching_cubes(D, 0, spacing=(passo,) * 3)
    v = v + lo - passo
    m = da_tri(trimesh.Trimesh(v, f[:, ::-1]))
    if m.volume() < 0: m = da_tri(trimesh.Trimesh(v, f))
    return max(m.simplify(.04).decompose(), key=lambda q: q.volume())
def legno(segmenti, zmax, base, perni, **kw):
    m = corpo_legno(segmenti, base, **kw)
    z = m3.Manifold.cylinder(base[2], 1, .93, 64).scale([base[0], base[1], 1])
    el = [m, z] + [m3.Manifold.cylinder(7.5, D_PERNO / 2, D_PERNO / 2 - .15, 24).translate([x, y, zz - 2.0]) for x, y, zz in perni]
    return m3.Manifold.batch_boolean(el, m3.OpType.Add)

def spezzata(pti, raggi, n=8):
    from scipy.interpolate import PchipInterpolator, CubicSpline
    t = np.linspace(0, 1, len(pti)); tt = np.linspace(0, 1, n * (len(pti) - 1) + 1)
    C = CubicSpline(t, np.array(pti, float))(tt); R = PchipInterpolator(t, raggi)(tt)
    return [(C[i], C[i + 1], R[i], R[i + 1]) for i in range(len(tt) - 1)]

BONSAI_XY = (-12, 3)
TRONCO = [(-12, 3, 0), (-20, 5, 20), (-10, 9, 42), (4, 14, 62), (8, 19, 84), (2, 23, 104), (0, 25, 119)]
R_TRONCO = [10.5, 8.4, 7.6, 6.8, 5.8, 4.8, 3.8]
# rami: quota di attacco sul tronco, punta (x,y,z = base chioma), chioma (rx, ry, h)
RAMI = [(20, (-47, 14, 52), (21, 17, 15)), (55, (43, 16, 82), (21, 17, 15)), (62, (-34, 22, 93), (19, 16, 14)),
        (82, (36, 27, 109), (17, 15, 13)), (21, (34, -5, 53), (14, 12, 11)), (44, (-29, -9, 76), (15, 13, 11)), (80, (-17, 48, 106), (15, 13, 12))]
CIMA = ((0, 25, 119), (20, 17, 17))
def bonsai():
    """tronco e rami separati, stampabili in piedi senza supporti; giunti piani con spina a D"""
    b0 = np.array([*BONSAI_XY, 0.]); T = spezzata([np.array(p) - b0 for p in TRONCO], R_TRONCO)
    S = list(T); tagli = []; rami = []; taus = []
    for i, (z, punta, _) in enumerate(RAMI):
        a, b, ra, rb = min(T, key=lambda q: abs((q[0][2] + q[1][2]) / 2 - z)); p0 = (a + b) / 2; rt = (ra + rb) / 2
        t = np.array(punta, float) - b0; d = t - p0
        c = p0 + d * [.6, .6, .42]; u = (c - p0) / np.linalg.norm(c - p0); tau = (t - c) / np.linalg.norm(t - c); taus.append(tau)
        pg = p0 + u * (rt + 3.0)                                  # piano di giunzione
        S.append((p0, pg + u * 3, 5.0, 4.7)); tagli.append((pg, u))
        q = np.linspace(0, 1, 13)[:, None]; C = (1 - q) ** 2 * pg + 2 * q * (1 - q) * (c if np.linalg.norm(c - p0) > rt + 6 else pg + u * 5) + q ** 2 * t
        K = np.interp(q[:, 0], [0, .5, 1], [4.7, 3.7, 3.0])
        seg = [(pg - u * 4, C[0], 4.8, 4.7)] + [(C[n], C[n + 1], K[n], K[n + 1]) for n in range(12)] + [(t, t + tau * 4, 3.0, 3.0)]
        R = corpo_legno(seg, corteccia=.4, k=1.6, seme=20 + i, taglio=False)
        R = R.trim_by_plane(list(u), float(u @ pg)).trim_by_plane([0, 0, -1], -float(t[2]))
        R = max((R - foro_spina(pg, u) - foro_spina(t, -tau)).decompose(), key=lambda w: w.volume())
        B = base_da(u)                                            # orientamento di stampa: giunto sul piatto
        rami.append((R.translate(list(-pg)).transform(np.c_[B.T, np.zeros(3)]), B, pg + b0))
    for a in np.radians([10, 62, 118, 165, 215, 262, 318]):     # nebari
        l = rng.uniform(13, 17.5); c = np.array([math.cos(a), math.sin(a) * .8, 0])
        S.extend(spezzata([(0, 0, 9), tuple(c * 9 + [0, 0, 4.2]), tuple(c * l + [0, 0, 1])], [5, 3.4, 1.7], 4))
    m = corpo_legno(S + [(T[-1][1], T[-1][1] + [0, 0, 4], 3.8, 3.8)], (20, 16, 0), corteccia=.75)
    for pg, u in tagli:
        m = m - m3.Manifold.cylinder(9, 8, 8, 48).transform(np.c_[base_da(u), pg]) - foro_spina(pg, -u)
    m = m.trim_by_plane([0, 0, -1], -CIMA[0][2])
    m = m - foro_spina(np.array(CIMA[0]) - b0, [0, 0, -1])
    z = m3.Manifold.cylinder(2.6, 1, .93, 64).scale([20, 16, 1]) + m3.Manifold.cylinder(2.6, 3, 3, 32).translate([0, -16, 0])   # tacca di orientamento
    return m + z, rami, taus + [np.array([0, 0, 1.])]

# alberelli: x, y, altezza tronco, raggio chioma, inclinazione
ALB = [(-70, -8, 33, 14.5, 3), (-52, 48, 40, 8.8, -2), (52, 48, 46, 8.8, 2), (72, 3, 30, 15, -4), (-54, -34, 20, 10.5, 2), (2, 48.5, 25, 8.6, 1), (-31, -44, 15, 8.5, -1)]
def alberello(h, r, lean, seme):
    S = spezzata([(0, 0, 0), (lean, 0, h * .4), (-lean * .4, lean * .5, h * .75), (0, 0, h)], [3.6, 2.5, 2.2, 2.4])
    for j, a in enumerate(rng.uniform(0, 6.28) + np.arange(3) * 2.09):
        S.extend(spezzata([(lean * .4, 0, h * .55), (math.cos(a) * r * .3, math.sin(a) * r * .3, h * .8), (math.cos(a) * r * .45, math.sin(a) * r * .45, h + .6)], [1.8, 1.4, 1.2], 4))
        S.extend(spezzata([(0, 0, 4), (math.cos(a + 1) * 6, math.sin(a + 1) * 6, .8)], [2.6, 1.3], 3))
    m = legno(S, h, (8, 8, 2.4), [(0, 0, h)], passo=.35, k=1.4, corteccia=.35, seme=seme)
    # rami tagliati a filo della base chioma, resta solo il perno
    top = m.trim_by_plane([0, 0, -1], -h)
    return top + m3.Manifold.cylinder(6, D_PERNO / 2, D_PERNO / 2 - .15, 24).translate([0, 0, h - 1])

def roccia(rx, ry, h, seme):
    r = np.random.default_rng(seme); p = r.normal(size=(46, 3)); p /= np.linalg.norm(p, axis=1)[:, None]
    p *= r.uniform(.86, 1.08, (46, 1))
    p = p * [rx, ry, h * .78] + [0, 0, h * .22]
    return m3.Manifold.hull_points(p).trim_by_plane([0, 0, 1], 0)

def cipresso(r, h):
    ga = math.pi * (3 - math.sqrt(5)); n = int(h * r * 1.5); el = [m3.Manifold.cylinder(h - 1, r - 1.2, .8, 32)]
    for i in range(n):
        z = h * (i + .5) / n * .97; q = (r - 1.1) * (1 - z / h) ** .8
        el.append(m3.Manifold.sphere(rng.uniform(1.4, 1.9), 8).rotate(list(rng.uniform(0, 360, 3))).translate([q * math.cos(i * ga), q * math.sin(i * ga), z]))
    return m3.Manifold.batch_boolean(el, m3.OpType.Add).trim_by_plane([0, 0, 1], 0)
FUNGHI = {'grande': (6.2, 14, 1.8), 'medio': (4.8, 10.5, 1.5), 'piccolo': (3.8, 8, 1.3)}    # raggio cappello, altezza gambo, raggio gambo
def fungo(rc, hs, rs):
    """gambo e cappello separati: niente supporti, il gambo si innesta nel cappello"""
    ins = rc * .42; b = rs + 1.2
    g = cq.Workplane('XZ').moveTo(0, 0).lineTo(b, 0).lineTo(b, 1).threePointArc((rs + .35, 2.4), (rs, 4.2)).lineTo(rs, hs).lineTo(rs - .3, hs + ins - .3).lineTo(0, hs + ins - .3).close().revolve(360, (0, 0, 0), (0, 1, 0))
    c = cq.Workplane('XZ').moveTo(0, 0).lineTo(rc - .3, 0).lineTo(rc, .5).threePointArc((rc * .70, rc * .62), (.4, rc * .88)).lineTo(0, rc * .88).close().revolve(360, (0, 0, 0), (0, 1, 0))
    return g, c.cut(cq.Workplane('XY').circle(rs + .2).extrude(ins))
def ciuffo(r, h, n, seme):
    """erba/bambu' nano: lame rastremate, inclinazione max 28 gradi"""
    g = np.random.default_rng(seme); el = [m3.Manifold.cylinder(1.8, r, r * .9, 40)]
    for i in range(n):
        a = i * 2.39996; q = math.sqrt((i + .5) / n); p = np.array([math.cos(a), math.sin(a), 0]) * q * (r - 1.6); inc = 28 * q
        H = h * g.uniform(.75, 1.08) * (1 - .25 * q)
        el.append(m3.Manifold.cylinder(H, 1.25, .5, 8).rotate([0, inc, math.degrees(a)]).translate(list(p + [0, 0, .8])))
    return m3.Manifold.batch_boolean(el, m3.OpType.Add).trim_by_plane([0, 0, 1], 0)
def ninfea(r):
    c = m3.CrossSection.circle(r, 48) - m3.CrossSection([[(0, 0), (2 * r, -.55 * r), (2 * r, .55 * r)]])
    return c.extrude(1.2) + m3.Manifold.cylinder(1.6, 1.2, 1.2, 24)
def fiore(r):
    el = [m3.Manifold.cylinder(3.2, 1.5, .9, 24)]
    for giro, n, inc in ((0, 6, 42), (30, 6, 22)):
        for i in range(n):
            el.append(m3.Manifold.sphere(1, 16).scale([.65, r * .30, r * .62]).translate([0, 0, r * .5]).rotate([0, inc, 0]).translate([.9, 0, .3]).rotate([0, 0, giro + i * 60]))
    return m3.Manifold.batch_boolean(el, m3.OpType.Add).trim_by_plane([0, 0, 1], .25).translate([0, 0, -.25])

def mappa_uv(zq):
    """luce UV relativa al suolo (quota zq): striscia nell'anello, ombre di anello, tronchi e chiome"""
    from trimesh.ray.ray_pyembree import RayMeshIntersector
    W = []
    for a in ASS:
        t = trimesh.load(f"{STL}/{a['file']}"); M = trimesh.transformations.euler_matrix(*np.radians(a['rot']), 'sxyz'); M[:3, 3] = a['pos']; W.append(t.apply_transform(M))
    I = RayMeshIntersector(trimesh.util.concatenate(W)); zc = H_PIEDE + Z_SUOLO + R_EST - AFFONDO
    x, y = np.arange(-90, 91, 2.), np.arange(-56, 57, 2.); P = np.stack(np.meshgrid(x, y, indexing='ij'), -1).reshape(-1, 2); P = np.c_[P, np.full(len(P), zq)]; E = np.zeros(len(P))
    for th in np.radians(np.arange(-63, 244, 6)):
        n = -np.array([math.cos(th), 0, math.sin(th)]); l = np.array([0, Y_ANELLO, zc]) - n * (R_EST - SP_PARETE - 1.8)
        d = l - P; q = np.linalg.norm(d, axis=1); u = d / q[:, None]
        loc, ri, _ = I.intersects_location(P, u, multiple_hits=False); dd = np.full(len(P), 1e9); dd[ri] = np.linalg.norm(loc - P[ri], axis=1)
        E += (dd > q - .5) * np.clip(-(u @ n), 0, 1) * (.35 + .65 * np.clip(u[:, 2], 0, 1)) / q ** 2 * 1e4
    return lambda a, b: E.reshape(len(x), len(y))[int(np.clip(round((a + 90) / 2), 0, len(x) - 1)), int(np.clip(round((b + 56) / 2), 0, len(y) - 1))]

def impronta(man, gioco=GIOCO_SEDE, z=.3):
    return man.slice(z).offset(gioco, m3.JoinType.Round, quality=32)

# ---------------- LAGHETTO ----------------
LAGO = (18, -30)
def lago_forma(off=0):
    c = lambda r, x, y, sx=1: m3.CrossSection.circle(r, 96).scale([sx, 1]).translate([x, y])
    s = c(17, -15, 0, 1.15) + c(14.5, 13, 4, 1.3) + c(12, 0, 1, 1.5)
    s = s.offset(4, m3.JoinType.Round, quality=48).offset(-8, m3.JoinType.Round, quality=48).offset(4 + off, m3.JoinType.Round, quality=48)
    return s
def campo_z(nx0, nx1, ny0, ny1, passo, zfun, zb):
    """solido da mappa di altezza"""
    x = np.linspace(nx0, nx1, int(round((nx1 - nx0) / passo)) + 1); y = np.linspace(ny0, ny1, int(round((ny1 - ny0) / passo)) + 1)
    X, Y = np.meshgrid(x, y, indexing='ij'); Z = zfun(X, Y); n, m = X.shape
    v = np.concatenate([np.c_[X.ravel(), Y.ravel(), Z.ravel()], np.c_[X.ravel(), Y.ravel(), np.full(X.size, zb)]])
    i = np.arange(n * m).reshape(n, m); N = n * m
    a, b, c, d = i[:-1, :-1].ravel(), i[1:, :-1].ravel(), i[1:, 1:].ravel(), i[:-1, 1:].ravel()
    F = [np.c_[a, b, c], np.c_[a, c, d], np.c_[c, b, a] + N, np.c_[d, c, a] + N]
    for e in (i[:, 0], i[-1, :], i[::-1, -1], i[0, ::-1]):
        p, q = e[:-1], e[1:]; F += [np.c_[p, p + N, q + N], np.c_[p, q + N, q]]
    return da_tri(trimesh.Trimesh(v, np.concatenate(F), process=False))
def laghetto():
    def z(X, Y):
        d1 = np.hypot(X + 16, Y + 1); d2 = np.hypot(X - 17, Y - 5)
        return 2.0 + .4 * np.cos(2 * np.pi * d1 / 4.6) * np.exp(-d1 / 14) + .4 * np.cos(2 * np.pi * d2 / 4.6) * np.exp(-d2 / 11)
    return campo_z(-42, 42, -26, 26, .5, z, 0) ^ lago_forma().extrude(10)

# ================= COSTRUZIONE =================
if __name__ == '__main__':
    salva_cq(vaso(), 'vaso'); metti('vaso', 'marrone', (0, 0, H_PIEDE))
    salva_cq(piedistallo().rotate((0, 0, 0), (1, 0, 0), 180).translate((0, 0, H_PIEDE)), 'piedistallo')
    metti('piedistallo', 'marrone', (0, 0, H_PIEDE), (180, 0, 0))
    G = H_PIEDE + Z_SUOLO                                          # quota suolo assoluta
    c, k = anello(); salva_cq(c, 'porta_luna_corpo'); salva_cq(k, 'porta_luna_coperchio')
    zc = G + R_EST - AFFONDO; ys = Y_ANELLO + PROF_ANELLO / 2
    metti('porta_luna_corpo', 'marrone', (0, ys, zc), (90, 0, 0))            # fondo sul retro
    metti('porta_luna_coperchio', 'marrone', (0, ys - PROF_ANELLO, zc), (-90, 0, 0))

    sedi = []           # (sezione 2D gia' posizionata, profondita')
    fori = []; raggi = []       # centri per i cerchi nella sabbia
    b, rami, taus = bonsai(); b = salva_m(b, 'bonsai_tronco'); metti('bonsai_tronco', 'marrone', (*BONSAI_XY, G - SEDE_PEZZI))
    sedi.append((impronta(b).translate(list(BONSAI_XY)), SEDE_PEZZI))
    Zs = G - SEDE_PEZZI
    for i, ((R, B, pg), (_, p, d)) in enumerate(zip(rami, RAMI), 1):
        salva_m(R, f'bonsai_ramo_{i}'); metti(f'bonsai_ramo_{i}', 'marrone', (pg[0], pg[1], Zs + pg[2]), np.degrees(trimesh.transformations.euler_from_matrix(np.r_[np.c_[B, np.zeros(3)], [[0, 0, 0, 1]]], 'sxyz')))
    for i, (p, d) in enumerate([(p, d) for _, p, d in RAMI] + [CIMA], 1):
        salva_m(chioma(*d, 3.3, foro=taus[i - 1]), f'bonsai_chioma_{i}'); metti(f'bonsai_chioma_{i}', 'glow_verde', (p[0], p[1], Zs + p[2]))
    salva_cq(spina(), 'spina_allineamento'); salva_cq(piastrina().translate((-X_SERV, 0, 0)).rotate((0, 0, 0), (1, 0, 0), 180), 'piastrina_comandi')
    ang = math.degrees(math.atan(.2)); M = trimesh.transformations.euler_matrix(math.radians(90 + ang), 0, 0) @ trimesh.transformations.translation_matrix([X_SERV, 0, 0]) @ trimesh.transformations.euler_matrix(math.pi, 0, 0)
    M = trimesh.transformations.euler_matrix(0, 0, math.pi) @ trimesh.transformations.translation_matrix([0, -(VASO_BASSO[1] / 2 + .2 * 21), 21]) @ M
    metti('piastrina_comandi', 'marrone', M[:3, 3] + [0, 0, H_PIEDE], np.degrees(trimesh.transformations.euler_from_matrix(M, 'sxyz')))
    for i, (x, y, h, r, le) in enumerate(ALB, 1):
        t = salva_m(alberello(h, r, le, i), f'albero_{i}_tronco'); metti(f'albero_{i}_tronco', 'marrone', (x, y, G - SEDE_PEZZI))
        sedi.append((impronta(t).translate([x, y]), SEDE_PEZZI))
        salva_m(chioma(r, r, r * 1.35, 2.9, piatto=-.12), f'albero_{i}_chioma'); metti(f'albero_{i}_chioma', 'glow_rosso', (x, y, G - SEDE_PEZZI + h))
    ROCCE = [(-37, -17, 9, 7, 13, 3), (-22, -28, 6, 5, 7, 5), (51, 11, 10, 7, 15, 11), (61, -46, 8, 6, 9, 21), (-76, 45, 9, 6, 10, 33)]
    for i, (x, y, rx, ry, h, s) in enumerate(ROCCE, 1):
        t = salva_m(roccia(rx, ry, h, s), f'roccia_{i}'); metti(f'roccia_{i}', 'grigio', (x, y, G - 1))
        sedi.append((impronta(t).translate([x, y]), 1.0))
    XL = (76, -31)
    b, t, f = lanterna(); salva_cq(b, 'lanterna_corpo'); salva_cq(t, 'lanterna_tetto'); salva_cq(f, 'lanterna_fiamma')
    metti('lanterna_corpo', 'grigio', (*XL, G - 1)); metti('lanterna_tetto', 'grigio', (*XL, G - 1 + 34 - 1.2)); metti('lanterna_fiamma', 'glow_verde', (*XL, G - 1 + 23.5))
    sedi.append((m3.CrossSection.square([13, 13], True).offset(3.3, m3.JoinType.Round, quality=32).translate(list(XL)), 1.0)); fori.append((*XL, 3)); fori += [(LDR[0] - PASSO_LDR / 2, LDR[1], .75), (LDR[0] + PASSO_LDR / 2, LDR[1], .75)]
    sedi.append((m3.CrossSection.circle(2.9, 48).translate(list(LDR)), 1.0))
    salva_m(laghetto(), 'laghetto'); metti('laghetto', 'glow_celeste', (*LAGO, G - 2.4))
    sedi.append((lago_forma(GIOCO_SEDE).translate(list(LAGO)), 2.4))
    c, p = ponte(); salva_cq(c, 'ponte_corpo'); salva_cq(p, 'ponte_parapetto')
    PX, PY = LAGO[0] - 1, LAGO[1] + 1
    PONTE_ROT = 90
    metti('ponte_corpo', 'marrone', (PX - 6, PY, G), (90, 0, PONTE_ROT)); ASS[-1]['pos'] = [PX - 6, PY, G]
    metti('ponte_parapetto', 'marrone', (PX - 8, PY, G), (90, 0, 90)); metti('ponte_parapetto', 'marrone', (PX + 8, PY, G), (90, 0, -90))

    # ninfee e fiori di loto sul laghetto
    for i, (x, y, r) in enumerate([(-22, 4, 4.6), (-13, -9, 3.8), (20, 8, 4.4)], 1):
        salva_m(ninfea(r), f'ninfea_{i}'); metti(f'ninfea_{i}', 'glow_verde', (LAGO[0] + x, LAGO[1] + y, G + .15), (0, 0, 70 * i))
        if i in (1, 3): metti('fiore_loto', 'glow_rosso', (LAGO[0] + x, LAGO[1] + y, G + 1.7))
    salva_m(fiore(5), 'fiore_loto')
    # vegetazione bassa: posizioni libere cercate automaticamente
    W, H = SEDE[0] - 2 * GIOCO_PIANO, SEDE[1] - 2 * GIOCO_PIANO
    libero = m3.CrossSection.square([W - 21, H - 21], True).offset(7.5, m3.JoinType.Round, quality=48)
    corda = math.sqrt(R_EST ** 2 - (R_EST - AFFONDO) ** 2) + .6
    for sz, _ in sedi: libero = libero - sz.offset(1.4, m3.JoinType.Round, quality=24)
    libero = libero - m3.CrossSection.square([2 * corda + 4, PROF_ANELLO + 4.6], True).translate([0, Y_ANELLO]) - m3.CrossSection.square([22, 60], True).translate([PX, PY])
    libero = libero - m3.CrossSection.circle(6.5, 32).translate(list(LDR))
    alti = [(*LDR, 9)] + [(x, y, r + 1) for x, y, h, r, _ in ALB if h < 34] + [(p[0], p[1], d[0]) for _, p, d in RAMI if p[2] < 60] + [(*XL, 19)]
    g = np.random.default_rng(5); cont = {}; uv = mappa_uv(G + 4)
    LISTA = [('funghi', '', 9.5, 0), ('funghi', '', 9.5, 1), ('funghi', '', 8, 2), ('cipresso', 'glow_verde', 5.6, 19),
             ('ciuffo', 'glow_verde', 5, 15), ('ciuffo', 'glow_celeste', 4.5, 13), ('muschio', 'glow_verde', 7, 3.6), ('muschio', 'glow_verde', 5, 2.8)]
    centri = []; POS_FUNGHI = [(-79.5, -35), (56, -7.5), (-27, 47)]      # gruppi: davanti sinistra, davanti destra, dietro
    GRUPPI = [[('grande', -3, 1, 'bianco'), ('medio', 6, -3.4, 'glow_viola'), ('piccolo', 5, 5.6, 'bianco')],
              [('grande', 3, 2, 'glow_viola'), ('medio', -6, -2.5, 'bianco'), ('piccolo', 1.5, -7.2, 'glow_viola')],
              [('medio', -2.5, 1, 'bianco'), ('piccolo', 5, -1.8, 'bianco')]]
    for nome, (rc, hs, rs) in FUNGHI.items():
        a, b = fungo(rc, hs, rs); salva_cq(a, f'fungo_{nome}_gambo'); salva_cq(b, f'fungo_{nome}_cappello')
    for tipo, col, r, h in LISTA:
        cont[tipo] = cont.get(tipo, 0) + 1; n = cont[tipo]; ok = False
        for _ in range(4000):
            x, y = g.uniform(-W / 2, W / 2), g.uniform(-H / 2, H / 2)
            if tipo == 'funghi': (x, y), ok = POS_FUNGHI[h], True; break
            alto = tipo in ('cipresso', 'ciuffo', 'funghi')
            if alto and tipo != 'funghi' and any(math.hypot(x - a, y - b) < c + r * (.9 if tipo == 'cipresso' else 1.5) for a, b, c in alti): continue
            if alto and abs(y - Y_ANELLO) < PROF_ANELLO / 2 + r * 1.5 and abs(x) > 30: continue
            if min(uv(x + r * a, y + r * b) for a, b in ((0, 0), (0, .5), (0, -.5), (.5, 0), (-.5, 0))) < UV_MIN: continue
            c = m3.CrossSection.circle(r * 1.05 + .4, 32).translate([x, y])
            if (c - libero).area() < .05: ok = True; break
        if not ok: print('senza posto:', tipo, r); continue
        if tipo == 'funghi': r = 10
        libero = libero - m3.CrossSection.circle(r * 1.05 + 1.6, 32).translate([x, y])
        if tipo == 'funghi':
            centri.append((x, y))
            for nome, dx, dy, cg in GRUPPI[h]:
                rc, hs, rs = FUNGHI[nome]
                metti(f'fungo_{nome}_gambo', cg, (x + dx, y + dy, G - 1)); metti(f'fungo_{nome}_cappello', 'glow_viola', (x + dx, y + dy, G - 1 + hs))
                sedi.append((m3.CrossSection.circle(rs + 1.2 + GIOCO_SEDE, 32).translate([x + dx, y + dy]), 1.0)); alti.append((x + dx, y + dy, rc + 1))
            continue
        m = {'cipresso': lambda: cipresso(r, h), 'cespuglio': lambda: chioma(r, r * .93, h, 1.9, foro=False), 'muschio': lambda: chioma(r, r * .85, h, 1.6, foro=False),
             'ciuffo': lambda: ciuffo(r, h, int(r * 4), n)}[tipo]()
        nome = f"{tipo}_{n}_{col[5:]}"; m = salva_m(m, nome); metti(nome, col, (x, y, G - 1)); sedi.append((impronta(m).translate([x, y]), 1.0))

    # ---------------- PIANO SABBIA RASTRELLATA ----------------
    W, H = SEDE[0] - 2 * GIOCO_PIANO, SEDE[1] - 2 * GIOCO_PIANO; ps = .4
    tutte = sedi[0][0]
    for s, _ in sedi[1:]: tutte = tutte + s
    from matplotlib.path import Path
    def sabbia(X, Y):
        M = np.zeros(X.shape, bool)
        for poly in tutte.to_polygons(): M ^= Path(poly).contains_points(np.c_[X.ravel(), Y.ravel()]).reshape(X.shape)
        d = distance_transform_edt(~M) * (X[1, 0] - X[0, 0])
        on = lambda q: .4 * (np.cos(2 * np.pi * q / 4.0) - 1)      # solchi 0.8 mm, passo 4
        z = np.where(d < 10, on(d - 2), on(Y - 2 * np.sin(X / 26)))
        z[d < 1.2] = 0
        b = np.minimum(W / 2 - abs(X), H / 2 - abs(Y)); z[b < 3] = 0
        return SP_SABBIA + z
    piano = campo_z(-W / 2, W / 2, -H / 2, H / 2, ps, sabbia, 0)
    piano = piano ^ m3.CrossSection.square([W - 17, H - 17], True).offset(8.5, m3.JoinType.Round, quality=64).extrude(20)
    corda = math.sqrt(R_EST ** 2 - (R_EST - AFFONDO) ** 2) + .6
    via = [s.extrude(10).translate([0, 0, SP_SABBIA - pr]) for s, pr in sedi]
    via.append(m3.Manifold.cube([2 * corda, PROF_ANELLO + 2 * GIOCO_ANELLO, 30], True).translate([0, Y_ANELLO, 0]))
    via += [m3.Manifold.cylinder(30, r, r, 32, True).translate([x, y, 0]) for x, y, r in fori]
    piano = piano - m3.Manifold.batch_boolean(via, m3.OpType.Add)
    piano = piano.simplify(.01)
    salva_m(piano, 'piano_sabbia'); metti('piano_sabbia', 'bianco', (0, 0, H_PIEDE + Z_APPOGGIO))
    json.dump(ASS, open(os.path.join(QUI, 'assieme.json'), 'w'), indent=1)
    print(len(ASS), 'parti')
