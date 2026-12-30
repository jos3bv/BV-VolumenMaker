# BV VolumenMaker 0.3.0

Prototipo nativo para Cinema 4D 2025.1.1, Windows x64, motor Estándar. La compilación de GitHub Actions genera un paquete con la carpeta BVVolume y una caché de prueba.

## Instalación y prueba

1. Cierra Cinema 4D. Si tienes una versión anterior, muévela fuera de las carpetas de plugins. Extrae el ZIP de Actions y copia BVVolume completa en plugins.
2. Abre Cinema 4D. Con Mayús+C busca **BV | Prueba Estandar**. El comando abre una escena nueva con una cámara y un volumen estático para probar con Mayús+R.
3. Para una animación abre **BV | Simulation Window**. Desde esa escena puedes usar Start Simulation con el nulo emisor de ejemplo. Guarda la caché con un nombre nuevo. Pause y Resume conservan el estado en memoria. Stop finaliza y vincula los cuadros completos disponibles.
4. Para partir de cero usa Create Container en una escena nueva y selecciona tu propia fuente antes de pulsar Add Emitter. Prueba una esfera de radio 15 en Y 40 dentro del contenedor. Si la malla tapa el humo, desactiva su visibilidad en render o usa un nulo como fuente. Selecciona Estándar antes del render final.

## Controles

- Container ajusta el tamaño físico X, Y y Z. La grilla usa 64 × 112 × 64 celdas. La base queda en el eje del objeto.
- Cache elige el archivo de reproducción, duración y pasos previos. Cada cuadro ocupa 3,5 MiB. Usa otro nombre al recalcular. No muevas ni elimines el contenedor durante el cálculo.
- Simulation controla flotabilidad, viento, turbulencia, vorticidad, enfriamiento, disipación, ignición y combustión simplificada.
- Viewport Preview ofrece Shaded, Density, Temperature y Voxel points. La vista se calcula desde la cámara del editor y se superpone al visor sin resolver la oclusión de otras mallas. Baja la resolución si el visor responde lento.
- Rendering permite ajustar opacidad, tinte, autosombra, intensidad del fuego y detalle sin recalcular la caché. Los controles del material de entorno se aplican adicionalmente al render final.
- La etiqueta BV Emitter usa superficies trianguladas, vértices, ejes o partículas clásicas. El modo automático utiliza la primera malla evaluada disponible o el eje. El radio es el grosor del pincel en celdas. Para un nulo prueba 6 a 8. Las mallas densas y los radios grandes aumentan el tiempo de cálculo.

## Límites

Un contenedor por escena. Cálculo por CPU, un paso por cuadro desde el cuadro 0. El panel se actualiza entre pasos. Sin colisiones, GPU ni resolución adaptativa. La caché BVF registra densidad y temperatura. El combustible solo interviene durante la simulación. Las cachés de terceros no son compatibles. Usa escenas nuevas para probar la actualización. Las pruebas automáticas cubren el núcleo C++ y el empaquetado. La interfaz y el render dentro de Cinema 4D requieren verificación manual.

Los identificadores de desarrollo son provisionales. Para compilar localmente consulta LEEME.txt.
