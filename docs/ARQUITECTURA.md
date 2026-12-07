# DRUMLAB v1.0 - Arquitectura

## Estructura
```
CMakeLists.txt                 JUCE 8.0.4 via FetchContent, solo VST3 (Release por defecto)
.github/workflows/build.yml    windows-latest -> DRUMLAB_VST3 -> artifact
Source/
  Common.h          constantes, Pattern, Sample, MasterSettings
  SampleBank.*      banco de samples seguro para audio + decodificacion + deteccion de parte por nombre
  KitSynth.*        samples por defecto sintetizados por codigo (4 estilos x 8 partes)
  DrumEngine.*      32 voces pre-asignadas, secuenciador con precision de muestra, render
  MasterChain.*     EQ 3 bandas > compresor > saturacion > ancho > delay > reverb > limitador
  DrumBrain.*       red neuronal (MLP) generadora de ritmos + aprendizaje con feedback
  ChatEngine.*      interprete local de peticiones de masterizacion (ES/EN)
  PluginProcessor.* parametros (APVTS), hilo de audio, export offline, master automatico
  PluginEditor.*    interfaz "liquid glass" en tonos tierra
```

## Hilos y reglas de tiempo real
| Hilo | Hace | Nunca hace |
|---|---|---|
| Audio (`processBlock`) | MIDI + secuenciador -> `DrumEngine` -> `MasterChain`; lee punteros atomicos del `SampleBank`; `try-lock` del patron | malloc/new, E/S, mutex bloqueantes, decodificar |
| Interfaz | dibuja, edita patron, chat, menus | DSP pesado |
| Trabajo (`ThreadPool`) | decodificar .wav/.mp3, sintetizar kits, exportar WAV, analisis de AUTO MASTER | tocar el hilo de audio |
| Cerebro (`ThreadPool` propio) | entrenar la red la 1a vez, reentrenar con tus votos | -- |

- Los samples reemplazados se guardan 10 s en una lista de "basura" y se liberan desde la interfaz (el audio nunca libera memoria).
- El patron se copia al hilo de audio con `SpinLock::TryLock` (516 bytes por patron), sin bloquear.
- Eventos del bloque en arreglo fijo (512), voces fijas (32), buffers de delay y reverb creados en `prepareToPlay`.
- EQ del master con biquads propios (formulas RBJ): no usa `Coefficients::make*` (que reservaria memoria).

## Memoria
Cada sample se limita a 6 s estereo (~2.3 MB a 48 kHz). 8 partes = max ~18 MB. Master (delay 2.6 s + reverb) ~2 MB.
Red neuronal: 17 -> 48 -> 512, ~25 mil pesos (~100 KB). Total tipico: decenas de MB.

## IA de ritmos (DrumBrain)
- Entrada: genero (10, one-hot) + estilo A/B/C + 4 valores de ruido. Salida: 256 probabilidades de golpe y 256 velocities (8 partes x 32 pasos).
- Entrenamiento inicial (1a vez, segundo plano): patrones semilla escritos a mano para 10 generos (Trap, Indie Rock, Pop, Electronic, R&B, Folk, Hip-Hop, Reggaeton, DNB, Lo-fi) + variaciones por estilo (A recto, B groove con fantasmas/sincopa, C cargado con rellenos).
- Generacion: muestreo estocastico con "temperatura" (slider CREATIVITY). Solo genera las partes que tienen sample.
- Aprendizaje: USE = ejemplo positivo, NOPE = baja la probabilidad de esos golpes. Reentrena en segundo plano y guarda en `%APPDATA%\TapeLab\DRUMLAB\model_v1.bin`.
- Limite honesto: es un modelo pequeno entrenado con semillas, no con miles de MIDIs reales.

## Chat de masterizacion (ChatEngine)
Interprete por reglas: ~200 raices de palabras en espanol/ingles + intensidad (muy, poco) + direccion (mas, menos, sin, quita).
Cambia 11 parametros del master con una animacion de ~2 s. No usa internet ni un LLM.

## Exportacion
Render offline (mas rapido que tiempo real) a WAV 24 bits: track completo (con master) o stems por parte (sin master, con volumen/pan).
FL Studio no permite que un plugin inserte clips en el playlist: se guarda en `Documentos\DRUMLAB Exports` y se arrastra con "DRAG TO FL".

## Interfaz
Fondo con burbujas liquidas animadas (terracota, musgo, ocre, arcilla, arena) y paneles de cristal (degradado translucido, borde y brillo superior).
La bateria dibuja solo las partes con sample (aparecen con rebote) y late/ondula al golpear. Fichas bajo la bateria para asignar/reemplazar.

## Novedades v1.1
- **Ventana escalable**: `DrumlabContent` (1120x700 fijo) se escala con `setTransform` y el editor hace `setSize(base * escala)`; asi el host ve
  siempre el tamano real en pixeles. Rango 50%-400%, menu al hacer clic en el logo. El tamano vive en `Profile` (archivo global).
- **Profile** (`Profile.*`): nombre, genero favorito, idioma, tamano y bandera "primera vez" en `%APPDATA%\TapeLab\DRUMLAB\profile.xml`.
- **IntroOverlay**: pantalla de inicio (arranque tipo terminal, rejilla en perspectiva, anillos, particulas, glitch) con salida en "iris" circular.
- **Strings.h**: tabla EN/ES con X-macro (una sola lista -> enum + textos). CMake compila con `/utf-8`.
- **DrumBrain**: modelo `model_v2.bin`; mezcla `LearnedGrooves.h` (Folk / Indie / Lo-Fi) y usa la humanizacion medida.
