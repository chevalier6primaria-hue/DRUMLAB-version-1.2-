Pruebas del nucleo de TABBIE y de los remates (no necesitan JUCE ni Visual Studio; solo g++ y Python con numpy/scipy).

  python3 make_synth_drums.py                       # crea synth_drums.wav (bateria de prueba con remates)
  g++ -std=c++17 -O2 -Ishim -I../../Source test_analyzer.cpp ../../Source/SongAnalyzer.cpp ../../Source/FillEngine.cpp -o test_an
  ./test_an synth_drums.wav show                    # tempo, evidencia de bateria, patron, remates y rasgos por parte
  ./test_an MI_CANCION.wav                          # una linea de resumen (WAV 16/24/32 bits)
  g++ -std=c++17 -O2 -Ishim -I../../Source t_fills.cpp ../../Source/FillEngine.cpp -o t_fills && ./t_fills

Resultado esperado con synth_drums.wav: BPM 100.00, evidencia ~0.93, kick en 0-6-8-10, caja en 4 y 12, 3 remates con toms.
