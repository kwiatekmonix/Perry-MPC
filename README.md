# Perry

**[Paczka do instalacji na MPC](release/Perry_1.3.0_MPC.zip)** · **[Paczka DAW (Windows, Linux)](release/Perry_1.3.0_DAW.zip)** · **[Instrukcja obsługi (PL)](INSTRUKCJA.md)** · MIT
Bass fuzz with clean blend, crossover and noise gate, for the Akai MPC (insert effect). By Ml Dean.

![screen](screen.png)

| Control | What it does |
|---|---|
| Volume | output level (5 = same level as the clean bass) |
| Blend | 0 = clean, 10 = fuzz only |
| Tone | 0 = deep, 10 = bright (fuzz only) |
| Sustain | amount of fuzz |
| Gate | 0 = off, higher mutes more noise between notes |
| HPF | with Crossover on: low cut in front of the fuzz (115 Hz - 1 kHz) |
| LPF | with Crossover on: high cut on the clean bass (60 Hz - 10 kHz) |
| Crossover | switches HPF and LPF in and out |
| Input | -24..+24 dB, to match your source (-10 = active bass pad) |
| Voice | Original = the circuit as drawn (made for guitar); Bass = more weight, lower resonance, less fizz |
| Mids | 0 = the circuit as it is; higher brings up the mids, takes away sub bass and fizz (fuzz only) |
| Auto Focus | Off (default) / On: moves the fuzz towards the low end, less fizz; the lower the Blend, the lower it sits |

The fuzz is computed from a published replica schematic of a late 1970s dual op-amp fuzz circuit.
`Mids` was fitted by measurement to a recording of a mid-forward digital take on the same fuzz.

Tried on an MPC One+: it works.

Build with the [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk): put this folder in its `plugins/` as `Perry`, then run `tools/build.py plugins/Perry`.
`test/circuit_check.py` and `test/voice.py` need `test/proc.cpp` compiled to `build/proc`.
