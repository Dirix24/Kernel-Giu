# Segunda etapa de Kernel-Giu

## Sensor IIO de laboratorio

La aplicación debe poder distinguir una distancia fresca, la ausencia inicial de lecturas y la pérdida de un sensor. El dispositivo IIO dummy de upstream enseña canales, buffers y eventos. El requisito experimental aquí es inyectar una distancia en milímetros y dejar de entregarla al vencer su plazo, para ensayar el mismo cliente con fallos controlados. El cambio usa el núcleo de IIO y deja intactas las rutas genéricas de Linux. [API de IIO](https://docs.kernel.org/driver-api/iio/core.html)

Habilita `CONFIG_IIO_GIU_RANGE_SIM` en la VM. El dispositivo se identifica por el nombre `giu-range-sim`. El perfil de la demo contiene un solo dispositivo IIO. `in_distance_inject_mm` permite inyectar de 20 a 4000 mm con permisos de propietario. `in_distance_raw` lee la muestra y `in_distance_scale` da 0,001 m por unidad. La primera lectura devuelve `ENODATA`. Una muestra caducada devuelve `ETIMEDOUT` tras un segundo en el reloj de arranque. Una escritura inválida conserva el valor y su fecha de expiración. El mutex serializa lecturas y escrituras. El perfil normal de arranque conserva el controlador desactivado.

La aceptación exige confirmar límites, sintaxis y NUL incrustado, verificar que una escritura rechazada no cambia la muestra, probar caducidad y recuperación, y mantener en verde el arranque de control con el controlador desactivado en las demás arquitecturas.

## Prototipo y medición

`GIU_PROFILE=stage2 tools/kernel-giu/smoke.sh amd64 ../giu-robot` arranca el prototipo en Kernel-Giu. La aplicación carga el modelo `range-linear.txt`, ajustado por mínimos cuadrados a cuatro pares sintéticos publicados en `models/train.py`. El modelo y su generador son GPL-2.0-only. Sus predicciones son propuestas sobre datos sintéticos. El proceso de inferencia usa UID/GID 65534, 16 MiB de espacio de direcciones, un segundo de CPU y un plazo de IPC de 500 ms. El controlador prueba que ese proceso no puede inyectar datos en el sensor. Pasa una propuesta a un actuador virtual solo si la lectura es válida, la distancia es de al menos 300 mm y la orden está entre 0 y 80. La prueba incluye un modelo malformado, un obstáculo, pérdida de muestras y recuperación. La latencia registrada mide la operación del modelo. RSS incluye el proceso.

Con `python3 tools/kernel-giu/uart-demo.py ../giu-robot/bzImage ../giu-pair --pair` se ejecutan dos invitados. Cada uno se identifica por su nombre y envía datos por su UART. El relé del anfitrión interrumpe el tráfico durante la prueba, comprueba la parada de ambos, solicita lecturas nuevas y envía a cada invitado una orden derivada de la lectura del otro. El enlace de laboratorio usa tramas ASCII delimitadas por línea. La identidad se valida en el relé por puerto y nombre esperado. La prueba simula una pérdida de comunicación al retener tramas.

La demostración UART amplía la validación con una pérdida de comunicación de un segundo, orden de parada y posterior recuperación. El simulador visual procesa PGM binarios de 16×16, reconoce un marcador sintético y rechaza tramas truncadas. Se ejecuta en el anfitrión y entrega una observación `clear` u `obstacle`; su conexión con el controlador y el reconocimiento de voz quedan planificados. El control de rango, la inferencia, el actuador y el ensayo de latencia se ejecutan dentro de la VM.

`GIU_PROFILE=realtime` añade PREEMPT_RT. Ambos perfiles miden 256 despertares de 1 ms en CPU 0 con `SCHED_OTHER` y `SCHED_FIFO`, en reposo y junto a una carga que recorre 16 MiB. `serial.log` registra mínimo, p50, p99 y máximo. Las cifras dependen de QEMU y del anfitrión. Para comparar, ejecuta los dos perfiles consecutivamente en la misma máquina y repite varias veces antes de extraer conclusiones. No se asigna un umbral de latencia física a esas cifras. [PREEMPT_RT en Linux](https://docs.kernel.org/core-api/real-time/index.html)

El ensayo Adaptive monta cgroups v2 dentro del huésped y observa el total acumulado de PSI de CPU de dos cargas fijadas a una vCPU. Primero mide 400 ms con cuota fija sin límite. Si detecta al menos 10 ms de espera, activa una cuota de 20 ms por periodo de 100 ms y vuelve a medir. Registra presión y tiempo de CPU. La comprobación exige que se aplique la cuota y que disminuya el tiempo de CPU del grupo. No es una afirmación de mejora de latencia, memoria, E/S o consumo energético.

## Arquitecturas y hoja de ruta

Las fuentes conservadas son Alpha, ARC, ARM, ARM64, C-SKY, Hexagon, LoongArch, m68k, MicroBlaze, MIPS, Nios II, OpenRISC, PA-RISC, PowerPC, RISC-V, s390, SuperH, SPARC, UML, x86 y Xtensa. AMD64, ARM64 y RISC-V 64 tienen pruebas funcionales de referencia. CI comprueba también el perfil i386 con compilación cruzada. ARM32, RISC-V 32 y las demás familias quedan pendientes de compilación y arranque en Kernel-Giu. La validación física queda pendiente para todas.

| Línea | Próxima prueba de aceptación |
| --- | --- |
| Electronics | Conectar un sensor documentado y comprobar GPIO, I²C o SPI con inyección de desconexión. Extender después a CAN, USB, PWM e interrupciones. |
| Adaptive | Ampliar la comparación a memoria y E/S con cargas reproducibles. Registrar latencia y consumo por separado. |
| Distributed | Ampliar el ensayo del relé UART a un protocolo de red autenticado. Medir retransmisiones, reinicios y reconexiones de sesiones. |
| Secure y Recovery | Probar firma de módulos y arranque verificado con claves efímeras en QEMU. Ensayar rollback con una publicación anterior. |
| Voice y Vision | Definir un conjunto de audio e imágenes etiquetado, medir errores y entregar observaciones al controlador sin acceso al actuador. |
| Lite, Energy, Resilient, Compute e Interactive | Medir tamaño y RAM, energía por tarea, recuperación, rendimiento y latencia interactiva en bancos separados. |

## Aprender y contribuir

1. Reproduce el arranque y revisa `serial.log`. Aprende C con las pruebas de usuario y Python con el generador del modelo. Usa `git switch -c work/mi-prueba develop`, compromisos pequeños y PR con evidencia.
2. Lee `Documentation/kbuild/` para Kconfig, Makefiles y compilación cruzada. Practica GDB y ftrace en QEMU y estudia `Documentation/driver-api/` y las convenciones del subsistema. Usa Rust cuando el objetivo, el compilador y las abstracciones de `Documentation/rust/` lo permitan.
3. Aprende a leer hojas de datos, medir niveles lógicos y reconocer masa común, pull-ups y aislamiento. Raspberry Pi puede ejecutar Linux según el modelo y su arranque. Arduino, ESP32 y STM32 ejecutan firmware independiente. Empieza por una lectura con `libgpiod` o un enlace UART acotado y luego prueba desconexiones.
4. Simula FPGA antes de conectarla. Para cámaras usa V4L2 en la aplicación. Para motores y servos, define límites y separa potencia y control. Los aceleradores GPU/NPU entrarán por un proveedor de inferencia de usuario con la misma interfaz de propuesta. Evalúa ROS 2 o Gazebo cuando haya una prueba que justifique el middleware.
5. Conserva imágenes y hashes. Mantén las claves privadas fuera de Git. Antes de probar hardware prepara recuperación y parada crítica independiente del modelo. Las mediciones virtuales quedan circunscritas al banco de pruebas.
