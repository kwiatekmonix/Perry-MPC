"""Band levels of the fuzz alone on plucked bass notes, Original against Bass."""
import numpy as np, subprocess, os
B = os.path.join(os.path.dirname(__file__), '..', 'build') + '/'
SR = 44100
def note(f, dur=1.0):
    t = np.arange(int(SR * dur)) / SR
    return sum(np.sin(2*np.pi*f*k*t) / k * np.exp(-t * (1 + 0.5 * k)) for k in range(1, 15))
x = np.concatenate([note(f) for f in (41.2, 55, 73.4, 98)]); x = (0.2 * x / np.abs(x).max()).astype(np.float32)
x.tofile(B + 'in.f32')
def run(voice, blend=1.0, tone=0.5):
    subprocess.check_output([B+'proc', B+'native/perry.so', B+'in.f32', B+'out.f32', '0.5', str(blend), str(tone), '0.5', '0', '0', '0', '0', '0.5', str(voice), '0'])
    return np.fromfile(B+'out.f32', np.float32).astype(float)
def bands(y):
    P = np.abs(np.fft.rfft(y))**2; f = np.fft.rfftfreq(len(y), 1/SR)
    return [10*np.log10(P[(f >= a) & (f < b)].sum() / P.sum()) for a, b in ((25,60),(60,120),(120,250),(250,500),(500,1000),(1000,2000),(2000,4000),(4000,8000),(8000,20000))]
print('pasmo (Hz):        25    60   120   250   500    1k    2k    4k    8k')
for name, y in (('czysty bas', x), ('Original', run(0)), ('Bass', run(1))):
    print('%-12s' % name, ' '.join('%5.0f' % v for v in bands(y)), '| rms %.1f' % (20*np.log10(y.std())))
