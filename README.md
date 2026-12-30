# BV VolumenMaker 0.4.0

Plugin experimental para Cinema 4D 2025.1.1, Windows x64, motor Estándar. Simulación de humo y fuego en vóxeles. Incluye código propio, caché BVF y material de entorno. No necesita otros plugins.

## Instalar y comprobar

1. Descarga el artefacto de la ejecución de Windows en Actions. Extrae BVVolume completa dentro de plugins. Retira antes las versiones anteriores de BVVolume. Conserva tus cachés y escenas originales.
2. Reinicia Cinema 4D y busca **BV | Verificar render Estandar** con Mayús+C. El comando crea una escena nueva, renderiza dos imágenes de 160 × 208 en memoria y compara la imagen sin caché con la que usa la muestra incluida. Informa cuántos píxeles cambiaron. El resultado detecta si la muestra modifica la imagen. No evalúa su calidad.
3. Renderiza la misma escena con Mayús+R para verla en grande. Si quieres abrirla sin ejecutar la comparación usa **BV | Prueba Estandar**.

## Ventana de simulación

Busca **BV | Simulation Window** o usa el menú BV Volume. En la escena de prueba ya hay una fuente en la base. En una escena nueva pulsa **Create Container**, selecciona una esfera de radio 15 en Y 40 y pulsa **Add Emitter**. Prueba con un cubo de 90 × 12 × 90 en Y 110 y **Add Collider** para dividir la columna. El cubo debe quedar dentro del contenedor. Para ver solo el volumen puedes usar un nulo como emisor o desactivar la visibilidad de la fuente en render.

- **Start Interactive Simulation** calcula sobre el tiempo actual del editor. Mueve una fuente o ajusta la etiqueta entre pasos. **Pause** y **Continue** mantienen la simulación en memoria. **Save Snapshot** guarda el estado visible como un solo cuadro BVF, lo vincula al render y termina la sesión. **Stop** descarta la vista interactiva y recupera la caché previa. Para renderizar la animación usa el modo de caché.
- **Start Cached Simulation** pide un nombre nuevo, evalúa la escena desde Start frame y produce una secuencia de Frames cuadros. Pre-roll calienta la simulación con la escena en su posición inicial. Stop vincula los cuadros completos si hubo emisión. Fuera del rango se mantiene el primer o el último volumen. Mantén la caché accesible al trasladar tu proyecto. La versión 0.4 lee los archivos de la 0.3 y escribe un nuevo encabezado con dimensiones y cuadro inicial.
- **Select Container / Grid Info** muestra el tamaño calculado y el espacio por cuadro. Ajusta Voxel size antes de comenzar. Reducirlo a la mitad puede multiplicar el uso de memoria y disco por ocho. Se admiten de 8 a 384 celdas por eje y hasta 3 145 728 vóxeles. La grilla inicial de 64 × 112 × 64 ocupa 3,5 MiB por cuadro. El límite completo requiere unos 350 MiB de memoria de simulación, más el visor, la caché y la GPU.
- **Adaptive container** limita las operaciones del solver a la región activa y el margen. No modifica la resolución ni comprime el archivo. Show active region dibuja los límites durante la simulación.
- **Pressure solver** usa CPU por defecto. La opción GPU ejecuta las iteraciones de presión mediante Direct3D 11 y recurre a CPU si no se puede inicializar o leer el dispositivo. El resto se calcula en CPU. La transferencia puede hacer que una simulación pequeña sea más lenta.
- **Rendering** controla fuego y humo por separado, iluminación direccional aproximada, color del núcleo caliente, temperatura y autosombra. Los multiplicadores del material de entorno también afectan al render final. La vista previa se superpone al visor sin oclusión de otras mallas.
- **BV Emitter** permite elegir Fluid Emitter o Collision Object, radio de emisión, grosor de la barrera y rango de actividad. El modo automático muestrea la primera superficie evaluada disponible, las partículas clásicas o el eje. Las mallas densas o los radios grandes incrementan el tiempo de cálculo.

## Límites de la versión

Un contenedor por escena. Los obstáculos se vuelven a muestrear en cada paso y bloquean las celdas de superficie. La colisión no modela el impulso del objeto ni detecta movimientos continuos entre cuadros. En fotogramas muy rápidos o paredes finas puede haber fugas. Para formas complejas usa geometría simplificada. La caché registra densidad y temperatura, sin estado de reinicio. No hay compatibilidad con archivos propietarios. Inicia una escena nueva al probar versiones experimentales.

El simulador y el código de presión tienen pruebas numéricas en tests/orbit.cpp. El flujo de Windows usa el adaptador de software WARP para probar el shader Direct3D. El resultado en hardware, la interfaz, la carga del plugin y el render final requieren verificación en Cinema 4D. Los identificadores son provisionales. Véase LEEME.txt para compilar localmente.
