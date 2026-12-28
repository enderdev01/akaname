#!/bin/sh
# `blood check` a secas rechaza código sin usar del paquete `objc`: se revisa archivo por archivo.
cd "$(dirname "$0")" && blood check $(ls *.blood | grep -v '^package.blood$') && blood test "$@"
