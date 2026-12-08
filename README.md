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
6. **Arrastrá un pad** a la pista para crear una región MIDI de 1 compás con ese acorde, con su voicing y su ritmo (sostenido, strum, stab o arpegio). Al pasar el mouse aparece una flechita en la esquina del pad.

## Controles

| Sección | Control | Qué hace |
|---|---|---|
| Arriba | **Tónica / Escala** | Mayor, Menor, Dórica, Frigia o Menor armónica (V mayor, III aumentado y vii° disminuido: Am – F – E, Fm – Db – C). |
| | **V mayor** | En Menor o Dórica, el v pasa a ser mayor (Em → E, Em7 → E7) y el resto de los acordes no cambia. Sirve para Am – C – G – E, donde hace falta el G del VII y el E mayor a la vez. El arpegio sobre el V también usa la sensible (G#). |
| | **Teclas de acordes** | Qué octava dispara los acordes (C1 a C4, con C3 = 60 como en Logic). |
| Pads | **Color** (combo de arriba) | Tríada, 7ma, add9, sus2, sus4, 9na, Power o add11, para ese acorde. El add11 usa la 11na de la escala: en el VI de menor y el IV de mayor sale #11 (Fadd#11). |
| | **Registro** (segundo renglón) | *Normal*: posición fundamental, en orden del i al VII. *Normal ↑ / ↓*: lo mismo, una octava arriba o abajo. *Voice leading*: la inversión más cercana al i (siempre la misma); *Voice leading ↑ / ↓*: lo mismo, una octava arriba o abajo. El arpegio de ese acorde también lo sigue (con *Voice leading*, el grave del arp queda cerca del i y las notas de arriba buscan notas comunes). |
| | **Ritmo** (tercer renglón) | *Sostenido*, *Strum*, *Stab* o *Arpegio*, para cada acorde por separado. |
| Acordes (izquierda) | **Cambiar todos: color** | Cambia el color de los 7 pads a la vez. Después podés cambiar cada uno abajo de su pad; si quedan distintos, dice *Mezcla*. |
| | **Cambiar todos: ritmo** | Lo mismo para el ritmo: Sostenido, Strum, Stab o Arpegio en los 7 pads de una vez. |
| Voicing | **Voces** | 3, 4 o 5 voces (sin contar el bajo). |
| | **Registro** | Alrededor de qué nota se ubican los acordes. |
| | **Abierto** | Voicing abierto (drop 2): más aire entre las voces. |
| | **Bajo** | Agrega la fundamental abajo, siempre en la misma franja (una octava debajo del registro), sin saltos de octava. |
| Ritmo | **Strum / Dirección** | Tiempo entre nota y nota del rasgueo, hacia arriba o hacia abajo. |
| | **Patrón stab** | Negras, Corcheas, Semicorcheas, Contratiempo house, Dembow 3-3-2, Perreo, Piano house (2 compases), Síncopa. |
| | **Gate / Swing** | Largo de cada golpe y swing de las semicorcheas. |

### Arpegio (por pasos)

Cualquier pad puede ir en **Arpegio**. El arpegiador es una **grilla de hasta 32 pasos** (dos filas de 16): cada paso toca una nota del acorde, nombrada por su intervalo (*Fund*, *3ra*, *5ta*, *7ma*, *9na*…) y con una flecha si está **una octava arriba (↑)** o **una octava abajo (↓)** del grave: *Fund ↑*, *3ra ↑*, *5ta ↓*…

**Editar la grilla**
- **Click:** prende o apaga el paso. Prender un paso fuera del patrón lo alarga hasta ahí.
- **Arrastrar arriba/abajo** (o la rueda del mouse): cambia la nota del paso, pasando solo por las notas del acorde.
- **Click derecho:** una lista con **solo las notas que tiene el acorde** según su color (Tríada: Fund, 3ra y 5ta, y las mismas una octava arriba y una abajo; 7ma: además la 7ma; 9na: 7ma y 9na; add9: 9na; add11: 11na; Power: Fund, 5ta, 8va; sus2/sus4: la 2da o la 4ta en lugar de la 3ra). En *Más opciones*: largo (25% a ligado a 4 pasos), modificador y *Terminar el patrón acá*.

**Modificadores por paso:** +1 octava, +2 octavas, −1 octava, *Acorde* (el acorde entero en bloque), *Solo grave*, *Solo aguda*, *Dividir ×2 / ×3 / ×4* (repite el paso).

La grilla arranca con 16 pasos en la fundamental (también *Funciones → Reiniciar*), para armar el patrón desde ahí.

Los pasos prendidos se ven en violeta; los apagados, como un borde vacío.

| Control | Qué hace |
|---|---|
| **Pasos** | Largo del patrón: 1 a 32. |
| **Velocidad** | 1/32, 1/16T, 1/16, 1/8T, 1/8 o 1/4. |
| **Octavas** | 1 a 4: en cada vuelta el patrón sube una octava y después vuelve. |
| **Registro** | En qué octava cae la fundamental del i: Grave (octava 1), Medio (2) o Alto (3). Los otros grados suben desde ahí, en orden del i al VII (o se quedan cerca del i con *Ajustar al registro*). |
| **Latch** | El arp sigue sonando al soltar la tecla, hasta que tocás otro acorde o apagás el Latch. |
| **Funciones** | Duplicar, Duplicar en espejo, Rotar a la izquierda / derecha, Invertir el orden, Mezclar, Todos ligados, Todos cortos, Reiniciar (16 pasos en la fundamental). |
| **Presets** | *Guardar como…* guarda el patrón (grilla, pasos, velocidad y octavas) con un nombre; después aparece en la lista para cargarlo. *Guardar* pisa el preset actual, *Borrar* lo manda a la papelera. Se guardan en `~/Library/Application Support/ChordAdicto/Presets Arp` (*Abrir la carpeta de presets*), así que sirven en cualquier proyecto. |

El arpegio toca **solo notas del acorde**: si un paso tiene una nota que el acorde no tiene (por ejemplo una 6ta en una tríada, o una nota de un patrón de referencia), suena la nota del acorde más cercana, y la grilla la muestra así. El arpegio sigue el color del pad: con **sus2** la 3ra pasa a ser la 2da (o la 9na), con **sus4** la 4ta y con **Power** la 5ta. Sin acentos: todas las notas salen con la velocity con la que tocaste la tecla. Mientras suena, la grilla marca el paso que está tocando.

Los stabs siguen el tempo del proyecto. Con el transporte parado, el patrón arranca cuando tocás.

Colores de los pads: verde = sostenido, naranja = strum, rosa = stab, violeta = arpegio.

## Progresión

- Un casillero por compás (4 u 8).
- **Grabar**: cada acorde que tocás, con el teclado o en los pads, se escribe en el casillero marcado y pasa al siguiente.
- Click en un casillero para marcarlo; click derecho lo vacía. **Limpiar** borra todo.
- **Tocar con el proyecto**: con Logic en play, el plugin toca la progresión solo, un acorde por compás, con el ritmo de cada acorde.
- Cada casillero **guarda la info del acorde al grabarlo**: color, ritmo y registro (se ve abajo del nombre, por ejemplo *Tríada · Arpegio · VL ↓*). Si después cambiás el pad, la progresión sigue sonando igual, también al arrastrarla a la pista.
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
