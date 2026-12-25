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
