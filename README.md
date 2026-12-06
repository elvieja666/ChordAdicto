# Chord Adicto

Acordes con una sola tecla, pensado para pop, urbano y electrónica. Elegís tonalidad y escala, y cada tecla blanca de una octava dispara un acorde que siempre suena bien. Los voicings se encadenan solos, cada acorde puede ir sostenido, en strum o en stabs, y armás la progresión para arrastrarla a la pista.

Formatos: **AU** (MIDI FX en Logic) y **VST3**, para macOS (Intel y Apple Silicon).

---

## Cómo se usa

1. Cargá Chord Adicto en el slot **MIDI FX** de una pista de instrumento.
2. Elegí **Tónica** y **Escala**.
3. Tocá las teclas blancas de la octava de acordes (por defecto **C2 a B2**). C = I, D = ii, E = iii… hasta B = vii. Las negras de esa octava no suenan.
4. Las demás notas pasan sin cambios (**Otras notas pasan**), así tocás la melodía en la misma pista.
5. También podés hacer click en los pads para escuchar los acordes.

## Controles

| Sección | Control | Qué hace |
|---|---|---|
| Arriba | **Tónica / Escala** | Mayor, Menor, Dórica o Frigia. |
| | **Teclas de acordes** | Qué octava dispara los acordes (C1 a C4, con C3 = 60 como en Logic). |
| Pads | **Color** (combo de arriba) | *Global* usa el color general; si no: Tríada, 7ma, add9, sus2, sus4, 9na o Power, solo para ese grado. |
| | **Ritmo** (combo de abajo) | *Sostenido*, *Strum* o *Stab*, para cada acorde por separado. |
| Acorde | **Color general** | El color de todos los pads que están en *Global*. |
| Voicing | **Voces** | 3, 4 o 5 voces (sin contar el bajo). |
| | **Registro** | Alrededor de qué nota se ubican los acordes. |
| | **Abierto** | Voicing abierto (drop 2): más aire entre las voces. |
| | **Bajo** | Agrega la fundamental abajo, siempre en la misma franja (una octava debajo del registro), sin saltos de octava. |
| | **Voice leading** | *Fijo* (por defecto): cada acorde tiene siempre el mismo voicing, elegido lo más cerca posible del acorde de tónica. Si vas a otro acorde y volvés, suena igual. *Libre*: cada acorde busca la inversión más cercana al anterior, así que el mismo acorde puede sonar distinto según de dónde venga. *Apagado*: posición fundamental. |
| Ritmo | **Strum / Dirección** | Tiempo entre nota y nota del rasgueo, hacia arriba o hacia abajo. |
| | **Patrón stab** | Negras, Corcheas, Semicorcheas, Contratiempo house, Dembow 3-3-2, Perreo, Piano house (2 compases), Síncopa. |
| | **Gate / Swing** | Largo de cada golpe y swing de las semicorcheas. |

Los stabs siguen el tempo del proyecto. Con el transporte parado, el patrón arranca cuando tocás.

Colores de los pads: verde = sostenido, naranja = strum, rosa = stab.

## Progresión

- Un casillero por compás (4 u 8).
- **Grabar**: cada acorde que tocás, con el teclado o en los pads, se escribe en el casillero marcado y pasa al siguiente.
- Click en un casillero para marcarlo; click derecho lo vacía. **Limpiar** borra todo.
- **Tocar con el proyecto**: con Logic en play, el plugin toca la progresión solo, un acorde por compás, con el ritmo de cada acorde.
- **Arrastrá la franja** a la pista para crear una región MIDI, o usá **Guardar .mid**.

El .mid no lleva tempo, así que toma el tempo del proyecto. El strum se calcula con el tempo actual.

## Compilar

Cada push a `main` corre los tests y compila la versión de macOS con GitHub Actions. El resultado queda como artifact `ChordAdicto-macOS`. Con un tag `v*` (por ejemplo `v0.1.0`) además se publica un release.

A mano en macOS (Command Line Tools + `brew install cmake`):

```bash
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target ChordAdicto_AU ChordAdicto_VST3
```

Tests: `cmake -B build -DCHORDADICTO_TESTS=ON` y después correr `EngineTest` y `ProcessorTest`.
