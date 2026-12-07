#pragma once
#include "Common.h"

// ---------------------------------------------------------------------------------------------
// Grooves "aprendidos" analizando 4 canciones (solo estadisticas: no se incluye nada de su audio).
//
// IMPORTANTE (analisis honesto): esas canciones son voz + guitarra acustica, SIN bateria. Los golpes graves
// no decaen como un bombo (caida mediana ~0 dB en 100 ms; un bombo real cae >12 dB). Lo que si se midio:
//   - el pulso de transitorios agudos por semicorchea (16 pasos): fuerte en los tiempos (~0.9), corcheas
//     intermedias (~0.5-0.8) y semicorcheas debiles (~0.2-0.4);
//   - tiempo RECTO (sin swing medible: desfase medio < 14 ms) y muy HUMANO (desviacion ~26-32 ms);
//   - el contorno de intensidad (velocity) entre tiempos fuertes y debiles.
// Se usa como "como acompanaria un baterista este pulso": hi-hat / shaker (hat) y un bombo suave en los
// apoyos de bajo (kick). Probabilidades 0..100 por paso de semicorchea (compas de 16 pasos).
// Para reentrenar con mas canciones: tools/learn_from_songs.py
// ---------------------------------------------------------------------------------------------
namespace dl
{
struct LearnedGroove
{
    int genre;
    uint8_t hat[16], kick[16], vel[16];
    int humanize;        // desviacion de tiempo en ticks (1/24 de semicorchea)
    float swing;
};

inline const LearnedGroove kLearned[3] = {
    // Indie Rock
    { 1, { 84, 21, 43, 27, 82, 25, 59, 40, 88, 15, 69, 29, 88, 32, 73, 38 },
         { 60, 10, 13, 15, 42, 18, 29, 20, 54, 15, 30, 27, 49, 17, 39, 29 },
         { 101, 86, 95, 92, 104, 86, 95, 87, 105, 85, 95, 93, 106, 89, 89, 86 },
         4, 0.03f },
    // Folk
    { 5, { 96, 27, 50, 25, 91, 23, 76, 40, 82, 19, 60, 34, 88, 35, 78, 50 },
         { 60, 14, 23, 22, 43, 29, 45, 28, 56, 12, 34, 31, 54, 26, 35, 40 },
         { 101, 88, 99, 86, 104, 84, 95, 90, 101, 90, 93, 90, 107, 84, 88, 86 },
         5, 0.05f },
    // Lo-Fi
    { 9, { 89, 25, 48, 26, 84, 25, 70, 40, 82, 18, 64, 33, 85, 33, 75, 45 },
         { 60, 13, 20, 20, 42, 25, 39, 25, 56, 14, 34, 31, 52, 23, 38, 36 },
         { 101, 88, 98, 89, 104, 85, 96, 89, 103, 89, 94, 92, 106, 86, 90, 87 },
         5, 0.25f },
};

inline const LearnedGroove* learnedFor (int genre)
{
    for (const auto& l : kLearned) if (l.genre == genre) return &l;
    return nullptr;
}
}
