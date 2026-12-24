"""Small-signal response of the plugin against an independent AC analysis of the schematic."""
import numpy as np, subprocess, os
B = os.path.join(os.path.dirname(__file__), '..', 'build') + '/'
def schematic(f, sus, tone):
    s = 2j * np.pi * f
    stage1 = -330e3 / (56e3 + 1 / (s * 0.15e-6))
    R4, R5, C2, C3 = 10e3, 47e3, 10e-9, 4.7e-9
    K = 1 + 560e3 / (62e3 + 1 / (s * 10e-6))
    # nodes n1, p, out with out = K p
    A = np.array([[1/R4 + 1/R5 + s*C3, -1/R5, -s*C3], [-1/R5, 1/R5 + s*C2, 0], [0, -K, 1]])
    stage2 = np.linalg.solve(A, [1/R4, 0, 0])[2]
    rb, rt = sus * 10e3 + 47, (1 - sus) * 10e3
    vth, rth = rb / 10047, rt * rb / 10047
    i = vth / (rth + 8.2e3 + 1 / (s * 4.7e-6))
    zf = 1 / (1/470e3 + s * 15e-12 + 2 * 2.52e-9 / (3 * 1.752 * 0.02585))
    stage3 = -i * zf
    G = lambda r: 1 / r
    y7, y8, y9 = s * 1e-6, s * 0.1e-6, s * 0.1e-6
    yh, yl = G((1 - tone) * 10e3 + 50), G(tone * 10e3 + 50)
    M = np.array([[y7 + G(5.6e3), 0, -G(5.6e3), 0], [0, y8 + G(1.2e3) + yh, 0, -yh],
                  [-G(5.6e3), 0, G(5.6e3) + y9 + yl, -yl], [0, -yh, -yl, yh + yl + G(100e3)]])
    stack = np.linalg.solve(M, [y7, y8, 0, 0])[3]
    return stage1 * stage2 * stage3 * stack
def plugin(f, sus, tone):
    n = 44100; t = np.arange(n) / 44100
    (1e-4 * np.sin(2 * np.pi * f * t)).astype(np.float32).tofile(B + 'in.f32')
    # volume 0.5, blend 1 (fuzz only), tone, sustain, gate 0, hpf, lpf, crossover off, input 0 dB
    subprocess.check_output([B + 'proc', B + 'native/perry.so', B + 'in.f32', B + 'out.f32', '0.5', '1', str(tone), str(sus), '0', '0', '0', '0', '0.5', '0', '0'])
    y = np.fromfile(B + 'out.f32', np.float32)[n // 2:]; t = t[n // 2:]
    a = 2 * np.abs(np.mean(y * np.hanning(len(y)) * np.exp(-2j * np.pi * f * t))) / np.mean(np.hanning(len(y)))
    return a / 1e-4 / 0.36
worst = 0
for sus, tone in ((0.0, 0.5), (0.5, 0.0), (0.5, 0.5), (0.5, 1.0)):
    row = []
    for f in (41, 62, 110, 220, 440, 880, 1100, 2000, 4000, 8000):
        d = 20 * np.log10(plugin(f, sus, tone) / abs(schematic(f, sus, tone))); row.append('%d:%+.1f' % (f, d))
        if f < 6000: worst = max(worst, abs(d))
    print('sustain %.1f tone %.1f |' % (sus, tone), ' '.join(row), '| wzm. 110 Hz %.1f dB' % (20*np.log10(abs(schematic(110, sus, tone)))))
print('najwieksza roznica ponizej 6 kHz: %.2f dB' % worst)
