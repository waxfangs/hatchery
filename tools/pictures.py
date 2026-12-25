# HATCHERY - draws the preview pictures and the icon. python3 tools/pictures.py
import math, numpy as np, cv2
W, H = 640, 480
S = 2
yy, xx = np.mgrid[0:H*S, 0:W*S].astype(np.float32) / S
def lerp(a, b, t): return a + (b - a) * t[..., None]
def col(h): return np.array([int(h[i:i+2], 16) for i in (4, 2, 0)], np.float32)
def save(name, im): cv2.imwrite(name, np.clip(cv2.resize(im, (W, H), interpolation=cv2.INTER_AREA), 0, 255).astype(np.uint8))
rng = np.random.default_rng(777)
def noise(n):
    a = rng.random((H//n+3, W//n+3)).astype(np.float32)
    return cv2.resize(a, (W*S, H*S), interpolation=cv2.INTER_CUBIC)

# UNDERGLOW: a warm mask, sand, and underneath it something cold trying to get out
floor = 268 + 10*np.sin(xx/83) + 6*np.sin(xx/31+2)
sun = np.exp(-(((xx-320)/250)**2 + ((yy-floor)/150)**2))
im = lerp(np.broadcast_to(col('1c0f0c'), xx.shape+(3,)), col('ffa23e'), np.clip(sun*1.05, 0, 1))
im = lerp(im, col('ffe9b8'), np.clip(np.exp(-(((xx-320)/110)**2 + ((yy-floor)/52)**2)), 0, 1)*.85)
below = np.clip((yy-floor)/3, 0, 1)
d = np.clip((yy-floor)/210, 0, 1)
sand = lerp(np.broadcast_to(col('a8602c'), xx.shape+(3,)), col('0b1a24'), np.clip(d*1.9, 0, 1)**.7)
grain = rng.normal(0, 1, xx.shape).astype(np.float32)
sand += (cv2.GaussianBlur(grain, (0, 0), 1.1)*60*np.clip(1-d*1.5, .06, 1))[..., None]
sand *= (.75+.5*noise(26))[..., None]
im = im*(1-below[..., None]) + sand*below[..., None]
lay = np.zeros_like(im)
def crack(x, y, a, n, w):
    for _ in range(n):
        x2, y2 = x+math.cos(a)*13, y+math.sin(a)*13
        cv2.line(lay, (int(x*S), int(y*S)), (int(x2*S), int(y2*S)), (190, 235, 120), max(1, int(w*S)), cv2.LINE_AA)
        x, y = x2, y2; a += rng.normal(0, .5); a = max(-2.7, min(-.45, a)); w *= .93
        if rng.random() < .16 and n > 6: crack(x, y, a+rng.choice([-1, 1])*.9, n//2, w*.7)
        if y < 262: break
for x in (120, 262, 338, 505): crack(x, 470, -1.57+rng.normal(0, .3), 17, 3.2)
glow = cv2.GaussianBlur(lay, (0, 0), 16)*2.2 + cv2.GaussianBlur(lay, (0, 0), 4)*.8 + lay
im += glow*np.clip(d*2.2, 0, 1)[..., None]
dots = np.zeros_like(im)
for _ in range(80):                                  # bits of data getting out
    x = rng.choice([150, 262, 345, 480]) + rng.normal(0, 26); y = 262 - abs(rng.normal(0, 62)); s = rng.choice([2, 3, 3, 5])
    cv2.rectangle(dots, (int(x*S), int(y*S)), (int((x+s)*S), int((y+s)*S)), (200, 240, 150), -1)
im += dots*.75 + cv2.GaussianBlur(dots, (0, 0), 7)
save('firmwares/UNDERGLOW/picture.png', im)

# DRONE: sixteen partials of one note, stacked
im = lerp(np.broadcast_to(col('0c1020'), xx.shape+(3,)), col('1d2f5c'), yy/H)
lay = np.zeros_like(im)
for k in range(1, 17):
    y = 448 - (k-1)*25.5; amp = 15/(1+k*.09); c = [float(v) for v in col('8fd0ff')*(1-k/20) + col('ff9ad0')*(k/20)]
    pts = np.array([[int(x*S), int((y - amp*math.sin(2*math.pi*k*x/W)*math.sin(math.pi*x/W)**.6)*S)] for x in range(0, W+2, 2)], np.int32)
    cv2.polylines(lay, [pts], False, c, 5 if k in (1, 2, 3, 5, 8) else 2, cv2.LINE_AA)
im += lay*.95 + cv2.GaussianBlur(lay, (0, 0), 12)*1.1
save('firmwares/DRONE/picture.png', im)

# STOCK: the way home. A small house with its light on
im = lerp(np.broadcast_to(col('2b4a5e'), xx.shape+(3,)), col('f0b892'), np.clip(yy/330, 0, 1)**1.6)
for h, a, c, p in ((330, 24, '4d6a70', 0), (372, 18, '33505a', 2), (408, 12, '1e3540', 4)):
    m = np.clip((yy-(h+a*np.sin(xx/90+p)))/1.2, 0, 1); im = lerp(im, col(c), m)
def poly(p, c): cv2.fillPoly(im, [np.array([[int(x*S), int(y*S)] for x, y in p], np.int32)], [float(v) for v in col(c)], cv2.LINE_AA)
im = np.ascontiguousarray(im)
poly([(256, 420), (384, 420), (384, 318), (256, 318)], '16262f'); poly([(238, 322), (402, 322), (320, 246)], '0f1b22'); poly([(356, 292), (372, 306), (372, 262), (356, 262)], '0f1b22')
light = np.zeros_like(im)
for p in ([(276, 378), (310, 378), (310, 342), (276, 342)], [(332, 420), (362, 420), (362, 350), (332, 350)]):
    cv2.fillPoly(light, [np.array([[x*S, y*S] for x, y in p], np.int32)], [120., 205., 255.], cv2.LINE_AA)
path = np.zeros_like(im); cv2.fillPoly(path, [np.array([[332*S, 420*S], [362*S, 420*S], [420*S, 480*S], [270*S, 480*S]], np.int32)], [60., 110., 150.], cv2.LINE_AA)
im = np.where(light > 0, light, im) + cv2.GaussianBlur(light, (0, 0), 28)*.8 + cv2.GaussianBlur(path, (0, 0), 8)*.8
save('firmwares/STOCK/picture.png', im)

def sky(a, b, p=1.): return np.ascontiguousarray(lerp(np.broadcast_to(col(a), xx.shape+(3,)), col(b), np.clip(yy/H, 0, 1)**p))
def rgb(h, k=1.): return [float(v)*k for v in col(h)]
def P(x, y): return (int(x*S), int(y*S))
def line(l, pts, c, w): cv2.polylines(l, [np.array([P(x, y) for x, y in pts], np.int32)], False, c, max(1, int(w*S)), cv2.LINE_AA)
def lit(im, l, r=12, k=1.1): return im + l*.95 + cv2.GaussianBlur(l, (0, 0), r)*k
def folder(n):
    import os; os.makedirs('firmwares/'+n, exist_ok=True); return 'firmwares/'+n+'/picture.png'

# CHOIR: four mouths, held open on one vowel
im = sky('1a0d1e', '4a1f3a'); l = np.zeros_like(im)
for k, (x, r) in enumerate(((92, 40), (236, 62), (400, 74), (556, 48))):
    for j in range(9): cv2.ellipse(l, P(x, 262), (int((r*.62+j*13)*S), int((r+j*19)*S)), 0, 0, 360, rgb(('ffb27a', 'ff8f8a', 'e58fd0', 'ffd08a')[k], .75*(1-j/9)**1.6), 2*S, cv2.LINE_AA)
    cv2.ellipse(l, P(x, 262), (int(r*.62*S), int(r*S)), 0, 0, 360, rgb('fff0d8'), 4*S, cv2.LINE_AA)
save(folder('CHOIR'), lit(im, l, 14, .9))

# SOUNDBOX: a small box in the rain, making rings by itself
im = sky('0b1c22', '1f4a4c', .8); l = np.zeros_like(im)
for x, y, n in ((320, 372, 9), (130, 420, 4), (520, 432, 5)):
    for j in range(1, n): cv2.ellipse(l, P(x, y), (int(j*36*S), int(j*10*S)), 0, 0, 360, rgb('9fe8d8', .85*(1-j/n)), 2*S, cv2.LINE_AA)
for _ in range(16):
    x, y = rng.uniform(30, 610), rng.uniform(20, 300); cv2.circle(l, P(x, y), int(rng.uniform(3, 8)*S), rgb('ffe2a0', rng.uniform(.35, 1)), -1, cv2.LINE_AA)
cv2.rectangle(im, P(262, 282), P(378, 372), rgb('0a1518'), -1); cv2.rectangle(l, P(262, 282), P(378, 372), rgb('ffd487'), 3*S, cv2.LINE_AA)
cv2.circle(l, P(320, 327), 26*S, rgb('ffd487'), 3*S, cv2.LINE_AA); cv2.circle(l, P(320, 327), 8*S, rgb('ffe9b8'), -1, cv2.LINE_AA)
save(folder('SOUNDBOX'), lit(im, l))

# BIOSWARM: eyes in a night forest
im = sky('0c1a12', '16321c')
for d, c in ((0, '12281a'), (1, '0b1a10'), (2, '050d08')):
    for _ in range(9): x = rng.uniform(-20, 660); w = rng.uniform(8, 16)*(d+1); cv2.fillPoly(im, [np.array([P(x, -5), P(x+w, -5), P(x+w*1.5, 485), P(x-w*.5, 485)], np.int32)], rgb(c), cv2.LINE_AA)
l = np.zeros_like(im)
for _ in range(15):
    x, y, r = rng.uniform(40, 600), rng.uniform(70, 440), rng.uniform(5, 15); c = ('d8ff7a', 'ffd05a', '8affc0')[rng.integers(3)]
    for q in (-1, 1): cv2.ellipse(l, P(x+q*r*1.5, y), (int(r*S), int(r*.8*S)), 0, 0, 360, rgb(c), -1, cv2.LINE_AA)
    eyes = [(x+q*r*1.5, y, r) for q in (-1, 1)]
    for ex, ey, er in eyes: cv2.ellipse(l, P(ex, ey), (int(er*.22*S), int(er*.7*S)), 0, 0, 360, (0, 0, 0), -1, cv2.LINE_AA)
for _ in range(110): cv2.circle(l, P(rng.uniform(0, 640), rng.uniform(0, 480)), int(rng.uniform(.6, 1.8)*S), rgb('c8ff9a', rng.uniform(.2, .9)), -1, cv2.LINE_AA)
save(folder('BIOSWARM'), lit(im, l, 14, .9))

# RUNGLER: two clocks chasing each other, never landing twice in the same place
im = sky('0a0a14', '1c1030'); l = np.zeros_like(im); pts = []
for i in range(5200): t = i*.012; pts.append((320+(210+50*math.sin(t*.113))*math.sin(t*1.017+.7*math.sin(t*.61)), 205+(150+28*math.sin(t*.171))*math.sin(t*1.489+.5*math.sin(t*.37))))
for i in range(0, 5190, 10): line(l, pts[i:i+11], rgb('ff5fa8', .22+.5*i/5200) if (i//400) % 2 else rgb('6fd6ff', .22+.5*i/5200), 1.6)
for k in range(8): cv2.rectangle(l, P(136+k*48, 418), P(168+k*48, 450), rgb('ffe07a' if (0b10110100 >> k) & 1 else '3a3350'), -1)
save(folder('RUNGLER'), lit(im, l, 10, .8))

# SPORE: one seed, sixteen possible children
im = sky('140f22', '10281f'); l = np.zeros_like(im)
for k in range(16):
    a = -math.pi/2+(k-7.5)*math.pi*1.72/16; x, y = 320., 268.; p = [(x, y)]; b = a; bend = rng.normal(0, .045)
    for j in range(26): x += math.cos(b)*rng.uniform(5, 9); y += math.sin(b)*rng.uniform(5, 9)*.92; b += bend+rng.normal(0, .06); p.append((x, y))
    c = [float(v) for v in col('7df0a0')*(1-k/15)+col('c98aff')*(k/15)]
    line(l, p, c, 2.6); cv2.circle(l, P(x, y), int(rng.uniform(7, 14)*S), c, -1, cv2.LINE_AA); cv2.circle(l, P(x, y), 3*S, rgb('ffffff'), -1, cv2.LINE_AA)
cv2.circle(l, P(320, 268), 22*S, rgb('fff2b0'), -1, cv2.LINE_AA)
save(folder('SPORE'), lit(im, l, 13, 1.))

# STRUM: sixteen strings, a hand just gone across them
im = sky('2a1410', '7a3a1c', 1.3); l = np.zeros_like(im)
for k in range(16):
    x = 65+k*34; amp = 11*math.exp(-((k-10)/3.6)**2)
    for q in (-1, 1): line(l, [(x+q*amp*math.sin(math.pi*y/480)*math.cos(y/480*math.pi*2*(1+k % 3)), y) for y in range(0, 482, 4)], rgb('ffd9a0', .5+.5*(amp > 2)), 1.2+(15-k)*.13)
save(folder('STRUM'), lit(im, l, 9, .9))

# TIDEPOOL: a pool, and in it a pool, and in it a pool
im = np.ascontiguousarray(np.broadcast_to(col('3a3c46'), xx.shape+(3,))*(.72+.5*noise(9)*noise(40))[..., None]).astype(np.float32)
r2 = np.random.default_rng(12); th = np.arctan2((yy-240)*1.22, xx-320); rad = np.hypot(xx-320, (yy-240)*1.22)
def edge(R, p): return R*(1+.055*np.sin(3*th+p)+.04*np.sin(5*th-2*p)+.02*np.sin(11*th+p*3))
l = np.zeros_like(im)
for i, (R, a, b) in enumerate(((292, 'a9f0dc', '4fc3b4'), (222, '35a79c', '1c7f7c'), (160, '1a6a7c', '144a68'), (106, '25306e', '1a1d4a'), (62, '120e26', '0a0818'), (27, 'c8fff0', '6fdcc8'))):
    q = edge(R, i*1.7+.6); d = rad-q
    im *= (1-.5*np.exp(-np.clip(d, 0, None)/9)*(d > 0))[..., None]
    im = lerp(im, lerp(np.broadcast_to(col(a), xx.shape+(3,)), col(b), np.clip(1-rad/R, 0, 1)**.7), np.clip(-d/1.2+.5, 0, 1))
    im = lerp(im, col('f2fff8'), .55*np.exp(-(((d+3)/1.8)**2))*np.clip(.45-.8*np.sin(th+.8), 0, 1))
im = np.ascontiguousarray(im)
for i, (R, n, c) in enumerate(((255, 22, 'f4fff6'), (190, 26, 'c8fff0'), (133, 34, '9fe6ff'), (84, 60, 'b9b4ff'))):
    for _ in range(n):
        a, k = r2.uniform(0, 6.283), R+r2.uniform(-16, 16)-i*2; x, y = 320+k*math.cos(a), 240+k*math.sin(a)/1.22; s = (6, 4.4, 2.8, 1.4)[i]*r2.uniform(.5, 1.2)
        if r2.random() < .35 and i < 3: cv2.ellipse(l, P(x, y), (int(s*1.7*S), int(s*S)), r2.uniform(0, 180), 30, 330, rgb(c, .8), max(1, int((1.8-.4*i)*S)), cv2.LINE_AA)
        else: cv2.circle(l, P(x, y), int(s*.7*S), rgb(c, .75), -1 if i > 1 else 2*S, cv2.LINE_AA)
def star(x, y, r, a, c, c2):
    o = [(x+(r if j % 2 == 0 else r*.42)*math.cos(a+j*math.pi/5), y+(r if j % 2 == 0 else r*.42)*math.sin(a+j*math.pi/5)) for j in range(10)]
    for pts, cc in ((o, c), *[([o[j], o[(j+1) % 10], (x, y)], c2) for j in range(0, 10, 2)]): cv2.fillPoly(im, [np.array([P(*q) for q in pts], np.int32)], rgb(cc), cv2.LINE_AA)
star(566, 92, 52, .3, 'ff7a5c', 'd9573d'); star(168, 330, 17, 1., 'ff9a6c', 'e0654a'); star(402, 172, 7, .5, 'ff9a6c', 'e0654a')
save(folder('TIDEPOOL'), lit(im, l, 5, .5))

# the icon: an egg, lit from inside, with a crack
def icon(n, out):
    k = 8; N = n*k; y, x = np.mgrid[0:N, 0:N].astype(np.float32)/N
    Y = (y-.53)/.40; X = (x-.5)/(.30*(1+.20*Y)); r = np.sqrt(X*X+Y*Y)
    a = np.clip((1-r)*N*.3, 0, 1); g = np.clip(1-np.hypot(X*.8, (Y-.25)), 0, 1)
    im = lerp(np.broadcast_to(col('8a4f22'), x.shape+(3,)), col('ffc66b'), g**.8)
    lay = np.zeros((N, N), np.float32); p = [(.24, .50), (.34, .42), (.41, .52), (.50, .40), (.58, .51), (.66, .41), (.77, .50)]
    cv2.polylines(lay, [np.array([[int(u*N), int(v*N)] for u, v in p], np.int32)], False, 1., max(1, N//34), cv2.LINE_AA)
    im = lerp(im, col('fff6d8'), np.clip(lay + cv2.GaussianBlur(lay, (0, 0), N/40)*1.2, 0, 1))
    o = np.dstack([im, a*255]); cv2.imwrite(out, np.clip(cv2.resize(o, (n, n), interpolation=cv2.INTER_AREA), 0, 255).astype(np.uint8))
old = cv2.imread('../waxfangs/roll/trimui/icon.png', cv2.IMREAD_UNCHANGED); print('ROLL icon', None if old is None else old.shape)
icon(old.shape[0] if old is not None else 256, 'trimui/icon.png')

# FIRMSHOP: four different stones, joined into one
im = np.zeros(xx.shape+(3,), np.float32); r4 = np.random.default_rng(4)
q = (xx + 14*np.sin(yy/37) > 320).astype(int) + 2*(yy + 14*np.sin(xx/41) > 240).astype(int)
for k, c in enumerate(('ffb347', 'b9d65c', '6fd3c0', 'c9b4ff')):
    v = 0*xx
    for _ in range(3): v = v + np.sin(np.hypot(xx - r4.uniform(0, W), (yy - r4.uniform(0, H))*1.2)*r4.uniform(.02, .06) + 1.7*np.sin(v*2))
    im = np.where((q == k)[..., None], lerp(np.broadcast_to(col('17120e'), xx.shape+(3,)), col(c), np.floor((v/6+.5)*11)/12), im)
seam = np.zeros(xx.shape, np.float32)
seam[(np.abs(xx + 14*np.sin(yy/37) - 320) < 3) | (np.abs(yy + 14*np.sin(xx/41) - 240) < 3)] = 1
im = im + seam[..., None]*col('ffe9b8') + cv2.GaussianBlur(seam, (0, 0), 14)[..., None]*col('ffa23e')*1.6
save(folder('FIRMSHOP'), im)
