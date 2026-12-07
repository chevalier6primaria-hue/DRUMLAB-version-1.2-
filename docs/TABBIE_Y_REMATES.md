# TABBIE (IA) y REMATES - notas tecnicas y estado real

## Que hace TABBIE
Analiza cualquier cancion (WAV / MP3 / FLAC / AIFF / OGG, hasta 10 min) y entiende como suena su bateria:

| Mide | Como |
|---|---|
| Golpes por parte | detector de transitorios en 4 bandas (grave, cuerpo 150-400 Hz, ruido de caja 1.5-5 kHz, platillos >7 kHz) con envolventes de 1 ms; se clasifican en kick / snare / clap / hat / open hat / tom / cymbal / perc (una caja con hat a la vez cuenta como dos golpes) |
| Tempo y rejilla | peine de resonancia sobre los golpes + ajuste fino sobre semicorcheas; el compas se ubica donde cae el bombo |
| Velocidad de ataque | tiempo de subida 10%-90% de cada golpe |
| Duracion | tiempo en caer 20 dB |
| EQ | espectro promedio de cada parte (FFT de 2048) comparado con un perfil "neutro" de esa parte |
| Compresion | cuanto varia el nivel entre golpes de la misma parte |
| Saturacion, tono, brillo, ruido | del espectro de cada parte |
| Efectos | reverb (cola de caja/toms), delay (ecos a la rejilla), ancho estereo, nivel |
| Patron | el compas de 2 que mas se repite (consenso entre ventanas) + humanizacion medida |
| Remates | ventanas que, al final de la frase, tienen golpes de caja/toms/clap que el groove no tiene (hasta 3 distintos) |

Despues ofrece: **RECREAR** (el ritmo y los remates de la cancion), **INSPIRARME** (ritmo nuevo con el mismo tempo, densidad y feeling),
y para el sonido: **MI KIT** (tus samples con ataque, duracion, EQ, compresion y efectos de la cancion) o **SONIDO IA** (kit sintetizado parecido).
Se puede exportar WAV (mezcla con el remate al final) y MIDI estandar.

## Prueba con audio conocido (batería sintética con respuesta correcta)
BPM 100.00 (real 100) - evidencia 0.93 - kick en pasos 0, 6, 8, 10 (real: 0, 6, 8, 10) - caja en 4 y 12 (real) - 3 remates con toms detectados -
desfase humano medido 4.9 ms (real: 4 ms) - 120 bombos detectados de 128 reales.

## Los 7 audios que enviaste (analizados con ese mismo codigo)
| Cancion | BPM | Evidencia de bateria | Que tan distintas suenan kick/caja/hat |
|---|---|---|---|
| SAHUARO | 98.96 | 0.39 (posible) | 0.31 |
| TODA LA CIUDAD | 120.00 | 0.37 (posible) | 0.33 |
| EL SOL SE CAE | 180.00 | 0.35 (posible) | 0.24 |
| MARGOT | 150.00 | 0.25 (no clara) | 0.12 |
| Ghost in the shell | 144.98 | 0.18 (no clara) | 0.02 |
| REGRESION | 119.06 | 0.14 (no clara) | 0.01 |
| VINISTE | 113.49 | 0.09 (no clara) | 0.12 |

Ninguna llega a "bateria clara" (0.6). En una bateria real, bombo, caja y hat suenan muy distinto; en estas canciones las tres partes tienen
casi el mismo espectro (guitarra/bajo/voz dominan >95% de la energia bajo 500 Hz), asi que el detector esta oyendo la mezcla y no tambores aislados.
SAHUARO, TODA LA CIUDAD y EL SOL SE CAE tienen un pulso rítmico repetido (en SAHUARO: bombo 0-3-5-8-11 y caja/hat a corcheas), pero no se puede
afirmar que sea una bateria. **Por eso los remates NO se entrenaron con esos audios**: aprenderian la guitarra rasgueada, no remates de bateria.
Para entrenar remates de verdad hacen falta grabaciones con bateria (stems de bateria, o canciones con bateria clara). Con TABBIE se pueden probar
directamente: si la evidencia sale >= 0.6, el analisis por parte es fiable.

## Remates: que aprende y de donde sale
- Base: reglas de baterista por genero (densidad, uso de toms, crescendo, contratiempos, redobles, platillo final), adaptadas al BPM
  (tempo alto = menos golpes y zona mas corta) y a las partes que tienes cargadas.
- Aprendizaje real: cada USAR / NO mueve un desplazamiento de gusto (6 rasgos medidos del remate) que se suma al punto de partida del genero;
  se guarda en %APPDATA%\TapeLab\DRUMLAB\fills_taste.bin y persiste entre sesiones. Al pulsar NO, esa opcion se reemplaza por otra ya con tu gusto actualizado.
- La fuerza de cada golpe mueve el tono y el brillo en el motor: un redoble que sube de fuerza sube de tono, uno que baja se vuelve mas grave y oscuro.

## Limites conocidos
- No es un modelo de lenguaje ni "razona" como una persona: es analisis de senal + reglas + un ajuste de gusto. La pantalla "Razonando..." muestra las etapas reales
  del analisis (leer, golpes, tempo, patron, sonido); el analisis es rapido (~1 s de calculo por cancion), por eso la pantalla se mantiene al menos 3 s para poder leerla.
- Con mezclas completas sin bateria clara, TABBIE usa solo tempo, pulso y sensacion, y NO cambia los ajustes de sonido por parte (lo avisa en pantalla).
- "SONIDO IA" es sintesis aproximada (tono, duracion, ataque, brillo y ruido medidos), no una copia del audio.
- Sin compilar: la interfaz nueva no se pudo probar en JUCE; el nucleo (analizador, remates, humanizar, sintetizador) si se compilo y probo aparte.
