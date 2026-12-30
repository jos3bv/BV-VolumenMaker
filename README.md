# BV VolumenMaker

Prototipo de simulación y render volumétrico para Cinema 4D 2025.1.1 en Windows x64. Incluye un contenedor, una etiqueta de emisión, un material volumétrico y caché de densidad y temperatura.

## Compilación

GitHub Actions descarga el SDK C++ de Maxon 2025.1, genera la muestra 3D y compila el plugin con Visual Studio. Una ejecución correcta publica el paquete BV-VolumenMaker en la sección Actions. La compilación por sí sola no verifica el render dentro de Cinema 4D.

## Prueba en Cinema 4D

Extrae el paquete y copia la carpeta BVVolume con su archivo .xdl64 y res dentro de plugins. Reinicia Cinema 4D. Usa Mayús+C para buscar **BV | Prueba Estandar** y Mayús+R para renderizar. El comando usa una nueva escena. El comando **BV | Simular** calcula una secuencia desde cero en un archivo .bvf nuevo.

## Alcance

Grilla de 64 × 112 × 64, CPU, un contenedor por escena. Los controles de emisión admiten ejes, vértices y partículas clásicas. El editor muestra muestras de la grilla. La integración del volumen en el motor Estándar requiere validación en el programa. Los identificadores de desarrollo son provisionales. Consulta LEEME.txt para más detalles.

El SDK y las herramientas pertenecen a Maxon y se obtienen desde su [portal de desarrollo](https://developers.maxon.net/downloads/).
