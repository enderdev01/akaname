#!/bin/sh
# Compila y guarda una captura de cada pantalla: ./shots.sh CARPETA_DE_PRUEBA SALIDA
set -e
blood build akaname.main -o "$2/akaname" --dev
mkdir -p "$2/minima"
"$2/akaname" --probar "$1" --capturas "$2"
"$2/akaname" --probar "$1" --capturas "$2/minima" --minima
