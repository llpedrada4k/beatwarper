# BeatWarp: efeito rítmico de tempo para DaVinci Resolve

Plugin OpenFX (OFX) que picota, repete, desacelera e inverte o vídeo **no ritmo da música (BPM)**, na linha do que o Gross Beat faz com o áudio. Funciona no DaVinci Resolve **gratuito** e no Studio, no Windows, no Mac (Intel e Apple Silicon) e no Linux.

## Os 8 presets

| # | Preset | O que faz |
|---|--------|-----------|
| 1 | **Stutter Chop** | Repete pedaços curtos (1/8) e faz repetições rápidas de 1/16 no último tempo. |
| 2 | **Slowed 0.5x** | Toca metade de cada ciclo em câmera lenta e depois pula pra frente. |
| 3 | **Tape Stop** | Normal na primeira metade, depois desacelera até parar e escurece, como uma fita parando. |
| 4 | **Reverse Rewind** | Vai pra frente na metade do ciclo e depois volta de ré até o início. |
| 5 | **Glitch Shuffle** | Pedaços de 1/16 embaralhados, com congelamentos, ré, trechos acelerados e cortes. |
| 6 | **Trance Gate** | Vídeo normal piscando pra preto no ritmo, como um trance gate. |
| 7 | **DJ Scratch** | Vai e volta em cada tempo, como um DJ arranhando o disco. |
| 8 | **Boomerang 2x** | Toca o ciclo em 2x e depois volta de ré em 2x. |

## Controles

- **Preset**: escolhe um dos 8 padrões. Dá pra animar com keyframes e trocar de preset no meio do clipe.
- **BPM**: o tempo da música.
- **Cycle Length**: quanto dura uma repetição do padrão (1 tempo, 2 tempos, 1 compasso ou 2 compassos). Quanto mais curto, mais agressivo.
- **Sync Offset (beats)**: desloca o padrão para alinhar com a primeira batida da música.
- **Mix**: 0 = vídeo original, 1 = efeito total.
- **Gate Amount / Gate Smooth**: força e suavidade das piscadas e fades (presets 3, 5 e 6).
- **Gate to Transparent**: em vez de preto, deixa transparente (aparece a trilha de baixo).
- **Frame Blend**: mistura frames vizinhos para a câmera lenta ficar suave. Desligado fica mais "picotado".

## Como compilar pelo GitHub (sem instalar nada)

1. Crie um repositório no GitHub e suba todos os arquivos desta pasta (incluindo a pasta oculta `.github`).
2. Vá na aba **Actions**. A compilação começa sozinha e leva uns 3 minutos.
3. Abra a execução concluída e, em **Artifacts**, baixe `BeatWarp-Windows`, `BeatWarp-macOS` ou `BeatWarp-Linux`.
4. O download é um zip que tem outro zip dentro. Extraia os dois até chegar na pasta `BeatWarp.ofx.bundle`.

Para gerar uma *Release* com os arquivos prontos, crie uma tag começando com `v` (por exemplo `v1.0`).

## Instalação

Feche o DaVinci Resolve e copie a pasta **`BeatWarp.ofx.bundle`** inteira para:

- **Windows:** `C:\Program Files\Common Files\OFX\Plugins\` (crie a pasta se não existir)
- **Mac:** `/Library/OFX/Plugins/` e depois, no Terminal:
  `sudo xattr -cr /Library/OFX/Plugins/BeatWarp.ofx.bundle`
  (o plugin não é assinado pela Apple, e esse comando libera ele)
- **Linux:** `/usr/OFX/Plugins/`

Abra o Resolve. O efeito aparece em **Effects → OpenFX → BeatWarp**. Arraste ele para o clipe na página Edit ou Color.

## Dicas

- Descubra o BPM da música (no FL Studio ou em sites como tunebat.com) e coloque o mesmo valor no plugin.
- Se o padrão não "cair" na batida, ajuste o **Sync Offset** em passos de 0.25.
- Os presets leem frames do próprio clipe. Deixe uma sobra (handles) no início e no fim do clipe para os presets de ré e scratch terem material.
- Para trocar de preset no drop da música, use keyframes no parâmetro **Preset**.

## Compilar localmente (opcional)

```bash
git clone --depth 1 --branch OFX_Release_1_4_TAG https://github.com/AcademySoftwareFoundation/openfx.git external/openfx
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# resultado: build/dist/BeatWarp.ofx.bundle
```

## Estrutura

- `src/BeatWarpPresets.h`: as curvas de tempo dos 8 presets (fácil de editar e criar novos)
- `src/BeatWarp.cpp`: o plugin OFX (parâmetros, leitura dos frames, renderização)
- `.github/workflows/build.yml`: compilação automática para Windows, Mac e Linux
