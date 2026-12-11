# BOCHKA (nome provvisorio)

Plugin di INFEED per uso personale: trasforma un punch pulito in un kick bochka.

## Fase 1: motore (C++ puro, `Source/BochkaEngine.h`)

| Stadio | Cosa fa |
|---|---|
| Punch | Il kick in ingresso resta davanti e si chiude con una dissolvenza morbida |
| Rumble | Laser (FORGE KICK) → riverbero scuro a convoluzione → Fuzz → passa basso: la coda nasce dal kick stesso |
| Movimento | Il rumble si muove come un nastro: arco di pitch lungo il battito + ondeggiamento all'ottavo |
| Sub | Sub pulito accordato sulla Key, con lo stesso movimento (dentro il rumble e sotto, fisso) |
| Duck | Il rumble scende in modo morbido prima di ogni colpo (lookahead 20 ms) e risale piano: niente click |
| Shift | Dove partono punch, sub, movimento e duck rispetto al colpo (0 = sul colpo, 0.5 = sul levare, default 0.4935 come il prototipo approvato) |
| Room | La Room di RUST 0.4 (Metal, Tank, Pipe, Container, Warehouse) in parallelo, con Tune, Key Lock, filtro, distorsione e Width |

Latenza 20 ms (compensata dall'host). Punch, rumble e sub restano mono al centro.

Blocchi riusati dal bundle INFEED: `Dsp.h` (RUST), `FoldShaper.h` e `Oversampler.h` (BOUNCE / FORGE KICK).

## Test

```
g++ -std=c++17 -O2 -o /tmp/bt tests/engine_test.cpp && /tmp/bt /tmp/bochka
```
