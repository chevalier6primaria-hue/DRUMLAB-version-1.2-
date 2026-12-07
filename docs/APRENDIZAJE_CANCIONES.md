# Aprendizaje a partir de canciones (v1.1) - Folk, Indie Rock y Lo-Fi

## Que se analizo
4 canciones de Ed Maverick (3 FLAC + 1 M4A). Solo se extrajeron **estadisticas**; el plugin no contiene audio de las canciones.

## Hallazgo principal: no tienen bateria
- Los golpes graves **no decaen como un bombo**: caida mediana ~0 dB entre 23 y 116 ms (un bombo real cae >12 dB). Solo 0-10% de los
  transitorios graves se parecen a un bombo y menos del 4% llevan "click" de ataque.
- Son notas sostenidas de guitarra/bajo y voz. Por eso **no se copio un patron de bateria** (no existe en el audio).

## Lo que si se midio (y se uso)
| Cancion | BPM | Pulso agudo: tiempos / corcheas / semicorcheas | Desfase medio | Humanizacion (std) |
|---|---|---|---|---|
| Ed Maverick ft. ... (m4a) | 110 | 0.94 / 0.53 / 0.22 | corcheas -5 ms, semicorcheas +8 ms | 26 ms |
| Hola, ¿como estas? | 97 | 0.91 / 0.53 / 0.26 | +14 / -11 ms | 32 ms |
| NO TODO ES PARTE DE LA VIDA | 92 | 0.91 / 0.84 / 0.40 | -7 / +9 ms | 31 ms |
| lagunas | 116 | 0.40 / 0.62 / 0.34 (rejilla poco fiable: tempo libre) | -2 / +2 ms | 32 ms |

Conclusiones musicales: **pulso de corcheas con tiempos muy marcados**, semicorcheas fantasma suaves, **tiempo recto** (sin swing medible)
y **muy humano** (~30 ms de desviacion, es decir ~0.2 de una semicorchea). Tempos tipicos del estilo: 92-116 BPM.

## Como entra en la IA
`Source/LearnedGrooves.h` guarda, para Indie Rock, Folk y Lo-Fi: probabilidad de hi-hat/shaker y de bombo suave por semicorchea, contorno de
velocity, humanizacion (4-5 ticks) y swing (0.03 / 0.05 / 0.25). `DrumBrain::buildTarget` mezcla esos grooves (60% de las muestras de esos
generos) con las semillas manuales y la red se reentrena sola (el archivo del modelo paso a `model_v2.bin`).
Asignacion cancion -> genero (por tempo y energia medidos, no por etiquetas): Folk = Hola + NO TODO; Indie = niño viejo (+ las demas con menos peso);
Lo-Fi = las cuatro, con "lagunas" casi sin peso por su rejilla dudosa.

## Limites honestos
- 4 canciones de un mismo artista son una muestra minuscula: ajusta el pulso, no hace a la IA "experta" en el genero.
- El bombo suave sale de donde caen las notas graves de la guitarra: es una *interpretacion* de como podria acompanar un baterista.
- Para reentrenar con canciones que SI tengan bateria, usa `tools/learn_from_songs.py` (avisa si no detecta bombo).
