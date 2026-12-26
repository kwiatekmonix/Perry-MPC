# Perry 1.3.0 — instrukcja obsługi

Perry to fuzz do basu z domieszką czystego sygnału, crossoverem i bramką. Sam fuzz jest policzony ze schematu układu na dwóch wzmacniaczach operacyjnych z końca lat 70.

## Instalacja

1. Rozpakuj `release/Perry_1.3.0_MPC.zip` i skopiuj folder `Ml Dean - VST - Perry` do `VST2 Plugins` na dysku MPC.
2. W Preferences → Enhancements włącz **Enable Enhancements** i **External Plugin Support**.
3. Zrestartuj MPC.
4. Dodaj Perry w slocie **Insert**, z grupy **External Plugins**.

Przed testowaniem zapisz projekt.

## Droga sygnału

```
Bas → Input → ┬─ czysty (przy Crossover: LPF) ──────────┬─ Blend → Gate i Volume
              └─ (przy Crossover: HPF) → fuzz → Mids ───┘
```

## Kontrolki

| Kontrolka | Zakres | Domyślnie | Co robi |
| --- | --- | --- | --- |
| Volume | 0 do 10 | 5,5 | Głośność wyjściowa; 5 to poziom czystego basu |
| Blend | 0 do 10 | 2 | 0 to czysty bas, 10 to sam fuzz |
| Tone | 0 do 10 | 2 | Od głębokiego do jasnego (tylko fuzz) |
| Sustain | 0 do 10 | 1 | Ilość fuzza |
| Gate | 0 do 10 | 3 | 0 wyłącza; wyżej mocniej wycisza szum |
| HPF | 115 Hz do 1 kHz | 250 Hz | Przy Crossover: obcina dół przed fuzzem |
| LPF | 60 Hz do 10 kHz | 250 Hz | Przy Crossover: obcina górę czystego basu |
| Crossover | Off / On | Off | Włącza HPF i LPF |
| Input | -24 do +24 dB | -2 dB | Dopasowanie poziomu; dla basu aktywnego około -10 |
| Voice | Original / Bass | Bass | Original to układ jak na schemacie (gitarowy); Bass ma więcej dołu i mniej bzyczenia |
| Mids | 0 do 10 | 3 | Więcej środka, mniej subbasu i góry (tylko fuzz) |
| Auto Focus | Off / On | Off | Przenosi fuzz w dół pasma, mniej „szumu” w środku i górze. Im mniejszy Blend, tym niżej siedzi przester |

**Q-Linki:** Sustain, Tone, Blend. Z Shift: Volume, HPF, LPF.

## Ustawienia na start

- **Ustawienia domyślne:** Blend 2, Tone 2, Sustain 1, Mids 3.
- **Sam fuzz:** Blend 10, Sustain 5, Tone 5.
- **Środek do przodu:** Mids 7 do 10. Najlepiej to słychać przy wysokim Blend.
- **Czysty dół, fuzz na górze:** Crossover On, HPF i LPF na 250 Hz.

## Gdy coś nie gra

- **Bas ginie w miksie:** podnieś Mids albo Blend.
- **Brakuje dołu:** zmniejsz Blend lub Mids.
- **Bramka ucina wybrzmienia:** zmniejsz Gate.
- **Fuzz za słaby:** podnieś Input albo Sustain.
