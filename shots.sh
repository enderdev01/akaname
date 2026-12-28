#!/bin/sh
# Compila y guarda una captura de cada pantalla: ./shots.sh CARPETA_DE_PRUEBA SALIDA
set -e
blood build limpia_blood.main -o "$2/limpia" --dev
mkdir -p "$2/minima"
"$2/limpia" --probar "$1" --capturas "$2"
"$2/limpia" --probar "$1" --capturas "$2/minima" --minima
