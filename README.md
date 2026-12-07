# DRUMLAB v1.2

Instrumento VST3 para FL Studio (Windows 64 bits): bateria con IA, samples propios, masterizacion con chat y exportacion.

## Actualizacion (misma v1.2): nueva interfaz, remates y TABBIE
- **Pestanas arriba**: KIT (pantalla principal: solo arrastrar las partes de la bateria), EFECTOS, MASTER, AVANZADO, REMATES, TABBIE (IA).
- **MASTER**: un canal por parte (canal 1 = MASTER, 2-9 = kick, snare, clap, hat, open hat, tom, cymbal, perc) con fader, pan y medidor; el procesado del master y el chat siguen aqui;
  debajo, la **tabla de ritmos** con boton REPRODUCIR (suena con el reloj interno), zona de **VELOCIDAD** (arrastra las barras: mas bajo = golpe mas suave y un poco mas grave) y **HUMANIZAR**.
- **Boton IA flotante** ("AI"): se arrastra por todas las pestanas menos TABBIE; abre el menu de genero + GENERAR 3 ritmos (el de antes) en un panel flotante.
- **EFECTOS**: ahora tambien ATTACK y LENGTH por parte (velocidad de ataque y duracion del golpe).
- **REMATES**: 3 opciones segun tu patron, BPM y genero (1 pulso / 2 pulsos / 1 compas). USAR / NO aprenden tu gusto. Los remates suben o bajan de fuerza y de tono.
  Boton para aplicar al patron, exportar WAV con el remate al final y MIDI.
- **TABBIE (IA)**: carga o suelta una cancion; pantalla "Razonando..."; RECREAR o INSPIRARME; MI KIT o SONIDO IA; exporta WAV y MIDI. Ver docs/TABBIE_Y_REMATES.md.
- **AVANZADO** ahora muestra siempre el enlace a la pagina de TapeLab.
- Ventana: 50% - 200% (clic en el logo).

## Novedades v1.2
- **FX POR PARTE** (panel inferior derecho, pestana "FX POR PARTE"): cada parte (kick, snare, clap, hat, open hat, tom, cymbal, perc)
  tiene su propia cadena ANTES del master: filtro (izq = pasa-bajos, der = pasa-altos), EQ de 3 bandas, punch, saturacion,
  compresor y envios a un reverb y un delay compartidos. Las partes sin cambios se saltan (no gastan CPU). Todo lo anterior
  (master, MASTER AUTO, chat) sigue igual y va despues.
- **CADENA IA**: "CADENA IA: ESTA PARTE" / "TODAS" crea la cadena segun el genero elegido y la escucha del sample (reparto de
  energia grave / aguda). Cada pulsacion da una variacion distinta. Tambien se puede ajustar todo a mano o reiniciar.
- **Exportacion con efectos por parte**: el track completo y los stems llevan la misma cadena que escuchas.
- **AVANZADO**: detecta si tienes instalados xQUILER, TAPERMATE, FRAGATIME y XPACEVERB (carpetas VST3 estandar + las que anadas
  con ANADIR CARPETA). Cada uno se carga SOLO si pulsas CARGAR: sin cargar no usan CPU ni RAM. Una vez cargado: ABRIR (su ventana),
  BYPASS y QUITAR. Se ejecutan despues del master, en el orden xQUILER > TAPERMATE > FRAGATIME > XPACEVERB, y su estado se guarda
  con el proyecto. Si falta alguno aparece el enlace de descarga gratuita.
- **Tamano de ventana 50% - 200%** (antes 400%): clic en el logo "DRUMLAB". Si tu perfil tenia mas de 200% se ajusta solo.

## Novedades v1.1
- **Tamano de la ventana 50% - 400%** (desde v1.2: 50% - 200%): haz clic en el logo/titulo "DRUMLAB" -> "Tamano de ventana". Se recuerda para siempre.
- **Pantalla de inicio futurista** (solo la primera vez): nombre, genero favorito e idioma (English / Espanol). Se guarda en
  `%APPDATA%\TapeLab\DRUMLAB\profile.xml`. Para cambiarlo: clic en el logo -> "Perfil / idioma...".
- **Interfaz en ingles y espanol**; el chat de masterizacion usa tu idioma cuando no hay pistas en el texto.
- **IA entrenada con el pulso de 4 canciones** para Folk, Indie Rock y Lo-Fi (ver `docs/APRENDIZAJE_CANCIONES.md`).
  Ojo: esas canciones no tienen bateria; se aprendio el pulso y la humanizacion, no un patron de bateria.
- `tools/learn_from_songs.py`: reentrena con mas canciones.

## Compilar con GitHub (sin Visual Studio)
1. Repositorio nuevo en github.com -> sube el CONTENIDO de esta carpeta (`CMakeLists.txt`, `Source`, `docs`, `tools` y la carpeta oculta `.github`).
2. Pestana **Actions** -> "Build DRUMLAB v1.2" corre solo (10-15 min).
3. Descarga **DRUMLAB-v1.2-VST3-Windows** (Artifacts) y descomprime.
4. Copia `DRUMLAB.vst3` a `C:\Program Files\Common Files\VST3` (reemplaza la version anterior).
5. FL Studio: Options > Manage plugins > Find installed plugins.

## Uso rapido
- Arrastra samples (.wav/.mp3) o una CARPETA de kit: se asignan solos por nombre (kick, snare, hat, open hat, clap, tom, cymbal, perc).
  O pulsa **KIT DE GENERO** para un kit sintetizado.
- Elige genero -> **GENERAR 3** -> OIR / USAR / NO (la IA aprende de tus votos).
- Chat de masterizacion ("mas punch", "mas brillante", "suena a lofi"...) o MASTER AUTO.
- **EXPORTAR**: track completo o stems; o arrastra al playlist con DRAG TO FL.
- MIDI (GM): C1 kick, D1 snare, D#1 clap, F#1 hat, A#1 open hat, A1 tom, C#2 cymbal, F#2 perc.

Detalle tecnico: `docs/ARQUITECTURA.md`.
