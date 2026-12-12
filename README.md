# Chord Adicto

Acordes con una sola tecla, pensado para pop, urbano y electrónica. Elegís tonalidad y escala, y cada tecla blanca de una octava dispara un acorde que siempre suena bien. Los voicings se encadenan solos, cada acorde puede ir sostenido, en strum o arpegiado, y arrastrás cada acorde a la pista.

Formatos: **AU** (MIDI FX en Logic) y **VST3**, para macOS (Intel y Apple Silicon).

---

## Cómo se usa

1. Cargá Chord Adicto en el slot **MIDI FX** de una pista de instrumento.
2. Elegí **Tónica** y **Escala**.
3. Tocá las teclas blancas de **C3 a B3** (siempre esa octava, C3 = 60 como en Logic): C = I, D = ii, E = iii… hasta B = vii. El resto del teclado pasa tal cual, así tocás la melodía en la misma pista.
4. Las **teclas negras de esa octava** (C# D# F# G# A#) hacen lo que elijas en **Teclas negras**:
   - **Pentatónica** (por defecto): una nota de la pentatónica de la tonalidad por tecla, para tocar melodías sin salirte. En Mayor es la pentatónica mayor (1 2 3 5 6); en las demás escalas, la menor (1 b3 4 5 b7). Suena una octava arriba de la de acordes.
   - **Bajo del acorde**: Fund, 3ra, 5ta, 7ma y 8va del último acorde que tocaste, en la octava de acordes (ideal para el 808).
   - **Acordes prestados**: en Mayor, C# = bII, D# = bIII, F# = iv, G# = bVI, A# = bVII; en las escalas menores, C# = bII, D# = IV, F# = V, G# = I (mayor) y A# = II (mayor). Suenan sostenidos, en la inversión más cercana al i.
   - **Pasan tal cual** o **Apagadas**.
5. También podés hacer click en los pads para escuchar los acordes.
6. **Arrastrá un pad** a la pista para crear una región MIDI de 1 compás con ese acorde, con su voicing y su ritmo (sostenido, strum o arpegio). Al pasar el mouse aparece una flechita en la esquina del pad.

## Controles

Al abrir el plugin arranca en **C menor**, con **Voice leading, Abierto y Bajo apagados** en los 7 pads.

**Option + click** (Alt + click en Windows) en cualquier control lo vuelve a su valor por defecto: tónica, escala, colores, botones, strum, ajustes del arpegio, etc. En *Cambiar todos* lo hace en los 7 pads. En la grilla del arpegio vuelve ese paso a su valor por defecto (a la izquierda del renglón, en el espacio libre: todos los pasos), y en la grilla de Voicing la nota vuelve a ser automática.

| Sección | Control | Qué hace |
|---|---|---|
| Arriba | **Tónica / Escala** | Mayor, Menor, Dórica, Frigia o Menor armónica (V mayor, III aumentado y vii° disminuido: Am – F – E, Fm – Db – C). |
| | **V mayor** | En Menor o Dórica, el v pasa a ser mayor (Em → E, Em7 → E7) y el resto de los acordes no cambia. Sirve para Am – C – G – E, donde hace falta el G del VII y el E mayor a la vez. El arpegio sobre el V también usa la sensible (G#). |
| | **Solo escala** | Prendido: el teclado **deja de tocar acordes** (también en C3) y suenan solo **notas sueltas de la escala**; las demás no suenan (en A menor: C#, D#, F#, G# y A# quedan mudas). Con **V mayor** en menor, la sensible (G# en A menor) también suena. Los pads con el mouse siguen tocando acordes. En el teclado de Voicing, en vez del acorde se marcan las notas de la escala en celeste, con la tónica en azul oscuro. |
| | **Octava de acordes** | En qué octava **suenan** los acordes (C1 a C4). Se tocan siempre en las teclas de C3, así no tenés que moverte por el teclado: en C2 suena como está armado, en C3 todo una octava más arriba, en C1 una más abajo (acordes, arpegio, teclas negras y lo que arrastrás a la pista). |
| Pads | **Color** (combo de arriba) | Tríada, 7ma, add9, sus2, sus4, 9na, Power o add11, para ese acorde. El add11 usa la 11na de la escala: en el VI de menor y el IV de mayor sale #11 (Fadd#11). |
| | **Voice leading** (segundo renglón, botón) | Prendido: la inversión más cercana al i (siempre la misma). Apagado: posición fundamental, en orden del i al VII. Para mover notas de octava (o todo el acorde), usá el editor de Voicing. El arpegio de ese acorde también lo sigue (con *Voice leading*, el grave del arp queda cerca del i y las notas de arriba buscan notas comunes). |
| | **Ritmo** (cuarto renglón) | *Sostenido*, *Strum* o *Arpegio*, para cada acorde por separado. |
| | **Abierto / Bajo** (tercer renglón) | Dos botones por acorde. **Abierto**: voicing abierto (drop 2), la segunda nota desde arriba baja una octava y se ve en la grilla de Voicing (esa nota en −1); al apagarlo vuelve a su lugar. Si esa nota la fijaste vos, Abierto no la toca. **Bajo**: agrega la fundamental abajo de todo. En *Cambiar todos* hay el mismo par para prenderlos o apagarlos en los 7 pads. |
| Acordes (izquierda) | **Cambiar todos: color** | Cambia el color de los 7 pads a la vez. Después podés cambiar cada uno abajo de su pad; si quedan distintos, dice *Color: varios* (y lo mismo con *Ritmo*). Los botones *Voice leading*, *Abierto* y *Bajo* de esta columna los prenden o apagan en los 7 pads, y quedan prendidos cuando los 7 los tienen. |
| | **Cambiar todos: ritmo** | Lo mismo para el ritmo: Sostenido, Strum o Arpegio en los 7 pads de una vez. |
| Voicing | | Cada acorde suena con **su color entero**: tríada 3 notas, 7ma 4, 9na 5, power 2 (más el bajo si está prendido). |
| | **Editor de voicing** | Muestra el **último pad que tocaste** (o en el que hiciste click). Cada nota del acorde (Fund, 3ra, 5ta, 7ma, 9na…) tiene su octava, de −2 a +2, **respecto de la posición fundamental**. Cada nota es **automática** (gris: la acomodan Voice leading y Abierto, y se mueve sola si los prendés o apagás) o **tuya** (celeste: click en una casilla o la rueda y queda en esa octava; lo automático ya no la mueve). **Click derecho en una columna: la nota vuelve a ser automática.** Lo que ves en la grilla es lo que suena. Se guarda por pad, sigue al acorde si cambiás el color o la tonalidad, y el bajo queda siempre abajo de todo. El tecladito muestra en celeste el voicing del pad (el bajo en azul oscuro) y en **rosa todo lo que está sonando** en ese momento: acordes, arpegio, pentatónica, bajo y acordes prestados de las teclas negras, y las notas que pasan tal cual. El teclado se acomoda al acorde del pad y no se mueve mientras suena el arp; si algo suena fuera de lo visible, aparece una flechita rosa en ese borde. Un acorde editado lleva un * al lado del nombre. |
| Acordes (izquierda) | **Strum / Dirección** | Tiempo entre nota y nota del rasgueo, hacia arriba o hacia abajo. Con **Sync** prendido va con el tempo del proyecto y se elige en figuras (1/128, 1/64T, 1/64, 1/32T, 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4); apagado, en milisegundos (5 a 150 ms). |

### Arpegio (por renglones, tipo Spire / Electrax)

Cualquier pad puede ir en **Arpegio**. El arpegiador tiene **hasta 16 pasos** (columnas) y cuatro renglones:

| Renglón | Qué es | Cómo se edita |
|---|---|---|
| *(Paso)* | Ya no hay renglón aparte: un paso apagado (silencio) es una celda vacía en **Nota**. Un puntito en la Nota marca el comienzo de cada negra. | **Click izquierdo** en la Nota prende o apaga el paso; arrastrando, prendés o apagás varios. Prender un paso fuera del patrón lo alarga hasta ahí. |
| **Nota** | Qué nota del acorde toca, como número: **1** (fundamental), **3**, **5**, **7**, **9** (o **2** en sus2), **11** (o **4** en sus4). | **Click derecho**: la lista con **todas las notas** (1, 9, 3, 11, 5, 7; las que el color del acorde no tiene aparecen en gris y no suenan en ese acorde), más *Apagar el paso* y *Terminar el patrón acá*. La rueda también las recorre. |
| **Octava** | De −2 a +2 octavas respecto de la fundamental. | Click a la altura que quieras, o dibujá arrastrando sobre varios pasos. |

**El arp sigue el voicing del pad.** Si en el editor de Voicing subiste la 3ra de un acorde una octava, cada paso del arp que toque la 3ra en ese acorde suena una octava arriba (se suma a la Octava del paso). Las notas que no tocaste en el voicing quedan igual.

**Solo suena lo que el acorde tiene.** Si un paso tiene una nota que el color del acorde no tiene (por ejemplo una 7ma con el pad en Tríada), se ve en gris y no suena. A la izquierda dice de qué acorde se muestra el color (el último que tocaste).

El arpegio arranca con 16 pasos en la fundamental (también *Funciones → Reiniciar*). Mientras suena, se marca el paso que está tocando. Sin acentos: todas las notas salen con la velocity con la que tocaste la tecla.

| Control | Qué hace |
|---|---|
| **Pasos** | Largo del patrón: 1 a 32. |
| **Velocidad** | 1/32, 1/16T, 1/16, 1/8T, 1/8 o 1/4. |
| **Octavas** | 1 a 4: en cada vuelta el patrón sube una octava y después vuelve. |
| **Latch** | El arp sigue sonando al soltar la tecla, hasta que tocás otro acorde o apagás el Latch. |
| **Colores** | Cada nota del acorde tiene su azul en la grilla, del más claro al más oscuro, según lo grave o agudo que suena dentro de la octava: **1, 9, 3, 11, 5, 7** (el 9 suena como un 2 y el 11 como un 4). Así se ve qué suena en cada paso sin leer el número. Las notas que el color del acorde no tiene se ven en gris (no suenan). |
| **Deshacer / Rehacer** | Las dos flechitas al lado de *Funciones* (o ⌘Z / ⇧⌘Z con la ventana del plugin enfocada; en Logic puede que el atajo lo tome Logic, las flechitas andan siempre). Deshacen cualquier cambio en la grilla y en el largo: clicks, arrastres (un arrastre entero es un solo paso), la rueda, funciones, pegar y cargar presets. El historial dura mientras el plugin está abierto en la sesión. |
| **Funciones** | *Deshacer*, *Rehacer*. *Copiar patrón* y *Pegar patrón*: copia los pasos y el largo, sirve para pasar un arp a otra pista con Chord Adicto. Duplicar, Duplicar en espejo, Rotar a la izquierda / derecha, Invertir el orden, Mezclar, Todo una octava arriba / abajo. **Subir / Bajar las notas**: cada nota pasa a la siguiente (o anterior) del acorde que estás viendo (1 → 3 → 5 → 1 una octava arriba; en 7ma, 5 → 7). **Notas al azar** (solo notas del color), **Octavas al azar** (casi todas en 0, algunas ±1), **Mitad** (el patrón queda con la mitad de los pasos). Reiniciar (16 pasos en la fundamental), Borrar todo (apaga todos los pasos). |
| **Presets** | *Guardar como…* guarda el patrón (los cuatro renglones, cantidad de pasos, velocidad, octavas y **el color del acorde** que muestra el piano roll) con un nombre; en la lista aparece con su color, por ejemplo *Trance 1 (7ma)*. **Al cargarlo, los 7 pads pasan a ese color**, para que suene tal cual lo armaste. *Guardar* pisa el preset actual, *Borrar* lo manda a la papelera. Se guardan en `~/Library/Application Support/ChordAdicto/Presets Arp` (*Abrir la carpeta de presets*), así que sirven en cualquier proyecto. Los presets y proyectos hechos con el piano roll o con la grilla original se convierten solos (si un paso del piano roll tenía varias notas, queda la más aguda). |


El arpegio sigue el tempo del proyecto, en la grilla de la velocidad elegida. **Cada vez que tocás un acorde, el patrón arranca desde el paso 1** (en el próximo paso de la grilla, o en el que acaba de pasar si tocaste apenas tarde), con el transporte andando o parado.

Suena **un solo arpegio a la vez**: si apretás otro acorde mientras uno sigue sonando, el nuevo lo reemplaza y el ritmo sigue sin cortarse. Al soltar la tecla el arp **se corta en el momento**, con el transporte andando o parado (salvo con *Latch*).

Colores de los pads: verde = sostenido, naranja = strum, violeta = arpegio.

## Llevar los acordes a la pista

- **Arrastrá un pad** a la pista: crea una región MIDI de un compás con ese acorde, con su color, voicing y ritmo (también el arpegio).
- Para grabar lo que sale del plugin mientras tocás, en Logic usá **Record MIDI to Track Here** en el slot del plugin (y después desactivá Chord Adicto en esa pista, para que las notas grabadas no vuelvan a disparar acordes).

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

## Teclado de Voicing

La escala siempre se ve en el teclado. Tocando acordes: las notas de la escala en gris (la tónica en un gris más oscuro) y lo que suena en azul (el bajo en azul más oscuro). Con *Solo escala*: la escala en celeste y la tónica en azul oscuro.

## Estilo

La interfaz usa el mismo estilo que **Node**: monocromo (negro, grises y blanco), líneas finas, esquinas rectas y letra **JetBrains Mono** (licencia SIL OFL, en `Resources/Fonts/OFL.txt`). Lo prendido se ve en blanco lleno. Lo único con color son las notas de la grilla del arpegio, en un monocromo de azules para distinguirlas (del más claro al más oscuro, según lo grave o agudo que suena: 1, 9, 3, 11, 5, 7; el 9 suena como un 2 y el 11 como un 4).
