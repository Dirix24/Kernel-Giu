# Desarrollo de Kernel-Giu

## Base y procedencia

Se eligió Linux 6.18.67, publicado el 6 de diciembre de 2026. La rama 6.18 es la LTS de publicación más reciente entre las mantenidas en esa fecha. Su fin de mantenimiento proyectado es diciembre de 2028. Permite partir de una generación reciente de controladores, interfaces y PREEMPT_RT para las arquitecturas que lo admiten. [Versiones activas](https://www.kernel.org/category/releases.html)

- Remoto `upstream` oficial: `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git`.
- Etiqueta anotada y firmada `v6.18.67`: `3d3634ad614a2264fa413e9b361fc997164a3a19`.
- Commit upstream: `18432203ad73e7a43af5a25973d8c8f0746a8121`.
- Árbol upstream: `e54dfec17cac3f50213b82f6fffecdaa90c75cc6`.
- Clave de Greg Kroah-Hartman: `647F28654894E3BD457199BE38DBBDC86092693E`, obtenida mediante WKD y cotejada con la huella oficial. `git verify-tag --raw v6.18.67` devolvió `VALIDSIG` con esa huella. `git fsck --full --strict` completó la validación de los objetos descargados.
- La descarga inicial tuvo profundidad 1. Conserva el commit auténtico y su árbol completo, la etiqueta original y la autoría. El historial anterior se recupera con `git fetch --unshallow upstream`. Con una copia ya completa, usa `git fetch upstream`. [Firmas oficiales](https://www.kernel.org/signature.html)

Se conservan los encabezados SPDX y los avisos originales. Consulta `COPYING` y `LICENSES/` para el alcance de las licencias.

## Compilación y primera prueba

En una máquina Linux de desarrollo o en un contenedor Linux AMD64, prepara GCC, binutils, Make, BC, Flex, Bison, CPIO, gzip, libc de desarrollo estática, libelf y OpenSSL de desarrollo. En Debian o Ubuntu puedes instalarlos con el gestor de paquetes de tu máquina de desarrollo.

```bash
sudo apt-get install build-essential bc bison flex cpio gzip libelf-dev libssl-dev qemu-system-x86
tools/kernel-giu/smoke.sh amd64 ../test-amd64
(cd ../test-amd64 && sha256sum -c SHA256SUMS)
```

Para ARM64 añade `gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-system-arm` y ejecuta `tools/kernel-giu/smoke.sh arm64 ../test-arm64`. Para RISC-V de 64 bits añade `gcc-riscv64-linux-gnu libc6-dev-riscv64-cross` y el paquete que proporcione `qemu-system-riscv64` para tu versión de la distribución. Ejecuta `tools/kernel-giu/smoke.sh riscv64 ../test-riscv64`.

El script pide un directorio de salida nuevo. Ajusta `JOBS` a la capacidad de la máquina. Usa QEMU TCG y un disco generado de prueba de 1 MiB que el huésped abre en lectura. Registra las versiones del compilador, binutils, QEMU, Make, Bison y Flex, el SHA de la fuente, la configuración, un registro de ejecución y la consola serie. Compara los SHA256 en ejecuciones con las mismas versiones, configuración y fuentes. La evidencia de cada ejecución distingue compilación, ejecución de `/init`, comprobación del disco virtual, UDP de loopback, carga y descarga de módulo y apagado. El huésped usa dos vCPU y 256 MiB nominales.

Para una comparación, apunta el tercer argumento del script a otro checkout de Linux con la etiqueta `v6.18.67`. Usa un directorio de salida diferente. Compara `kernel.config`, la imagen y la salida `GIU SYSTEM` de ambos arranques. La configuración de prueba se aplica por igual a los dos árboles.

La matriz comprueba AMD64, ARM64 y RISC-V en [GitHub Actions](https://github.com/Dirix24/Kernel-Giu/actions). Consulta el informe de entrega para los resultados efectivos. Las demás arquitecturas presentes en `arch/` están pendientes de compilación y arranque. Las arquitecturas de la matriz tienen pendiente la validación física.

## Validación local

| Arquitectura | Compilación | QEMU TCG y pruebas funcionales |
| --- | --- | --- |
| AMD64 | GCC 14.2.0 | Superadas, incluida la demostración UART |
| ARM64 | GCC cruzado 14.2.0 | Superadas |
| RISC-V 64 | GCC cruzado 14.2.0 | Superadas tras corregir el perfil |

QEMU 10.0.13 ejecutó `/init`, detectó dos vCPU y memoria, verificó la lectura VirtIO y UDP en loopback, cargó y descargó el módulo y se apagó en las tres arquitecturas. En AMD64 se recompiló el árbol upstream en otro directorio. La imagen, el initramfs y la configuración coincidieron byte por byte y ambos invitados superaron la prueba.

**Incidencias resueltas.** La primera configuración AMD64 omitía la dependencia `BLK_DEV` de VirtIO. RISC-V necesitó `SERIAL_OF_PLATFORM` para la consola de QEMU y `FPU` para el ABI LP64D de la libc estática. QEMU 8.2 usa la propiedad Device Tree antigua `riscv,isa` y requiere el parámetro `riscv_isa_fallback` en la prueba. Se conservan registros de los intentos fallidos y de las correcciones. El perfil mínimo se diseñó para máquinas virtuales de prueba e incluye opciones de diagnóstico y una política de módulos de laboratorio. Usa un perfil de seguridad adecuado para cualquier despliegue.

## Demostración UART en AMD64

```bash
python3 tools/kernel-giu/uart-demo.py ../test-amd64/bzImage ../test-uart
```

QEMU emula un segundo puerto 16550 expuesto en el huésped como `/dev/ttyS1`. El programa de usuario envía la lectura simulada `SENSOR 42` sobre UART y un comprobador del anfitrión actúa como controlador. El actuador virtual empieza en 0. Una orden fuera del intervalo 0–100 y otra demasiado larga deben recibir `REJECT 0`. La orden válida debe recibir `APPLIED 65`. Revisa `uart.log` y `serial.log`. Las tramas son ASCII con fin de línea. La aplicación conserva el estado anterior si rechaza una orden. El protocolo es para un invitado aislado y el tiempo de ejecución está limitado por el comprobador del anfitrión. La seguridad física, la autenticación y las paradas críticas quedan fuera de esta prueba.

## Contribuir y aprender

1. Empieza por C de usuario, Git y shell. Aprende punteros, representación binaria, errores de syscalls y concurrencia. Repite el arranque en QEMU y conserva la consola desde el primer intento.
2. Lee `Documentation/kbuild/` para Kconfig, Makefiles y compilación cruzada. Cambia una opción en una rama temporal desde `develop`. Explica la dependencia y adjunta los registros antes y después. Reserva `main` para integración comprobada.
3. Estudia `Documentation/driver-api/`, el modelo de dispositivos y los bindings de `Documentation/devicetree/bindings/`. Usa las interfaces del subsistema, identifica contextos atómicos y analiza vida útil, exclusión, validación de entradas y rutas de error. Estudia también GDB con QEMU, ftrace y los autorregistros de Linux. Para Rust, comprueba los requisitos de `Documentation/rust/` y la disponibilidad de abstracciones y de la toolchain para el objetivo.
4. Aprende tensión, corriente, tierra común, niveles lógicos, resistencias pull-up, protección y hojas de datos. Empieza con una entrada documentada de bajo voltaje en una placa de pruebas. Valida pinout, alimentación y niveles para tu modelo antes de conectar módulos.
5. Con Raspberry Pi, identifica el modelo, su árbol de dispositivos y un método de arranque externo de laboratorio. Haz una primera lectura mediante `libgpiod` o I²C. Usa Arduino o ESP32 como microcontroladores de sensores con su propio firmware y un protocolo explícito, por ejemplo UART con límites de longitud y timeout. Con FPGA, empieza por simulación del HDL. Verifica reloj, reset y un espacio de registros de prueba antes de diseñar un controlador.
6. Sigue `Documentation/process/submitting-patches.rst` para separar cambios y escribir el motivo, evidencia y regresiones. Usa ramas temporales y PR hacia `develop`. Integra en `main` tras una revisión y controles completos. Si tocas código compartido, evalúa primero si corresponde enviarlo upstream. Usa `git format-patch` y el archivo `MAINTAINERS` para contribuciones upstream.

## Seguridad y recuperación

Comunica los problemas de seguridad por un canal privado acordado con el mantenedor. Usa la guía `Documentation/process/security-bugs.rst` para defectos de Linux upstream. Registra versión, configuración, impacto y evidencia mínima. En QEMU conserva el kernel anterior y el inicio de la consola. Para dispositivos reales se requiere un método de recuperación específico de la placa y probado por separado. Mantén las claves y los datos de hardware privado fuera del repositorio. Antes de activar bloqueo de módulos o arranque verificado, ensaya la actualización y recuperación en un entorno desechable.

## Hoja de ruta y criterios de aceptación

| Línea | Próxima prueba verificable |
| --- | --- |
| Giu Core | Reconstruir en un entorno registrado, comparar con upstream y conservar registros y hashes por arquitectura. |
| Giu Electronics | Verificar intercambio en un bus virtual mediante una UAPI existente. Para GPIO, I²C, SPI, UART, CAN y USB físicos, usar dispositivo identificado y registrar conexiones y errores. |
| Giu Robotics | Publicar lecturas y órdenes con ROS 2 en espacio de usuario. Probar pérdida de enlace y rechazo de órdenes fuera del rango. |
| Giu RealTime | Comparar PREEMPT_RT con el perfil normal bajo la misma carga. Medir percentiles y máximo de latencia en hardware identificado con `cyclictest`. |
| Giu AI | Ejecutar inferencia en espacio de usuario y medir tiempo, memoria y fallos del acelerador si está disponible. Hacer que la capa de control valide sus salidas. |
| Giu Adaptive | Medir PSI y cgroups v2 frente a una política fija bajo carga reproducible. Buscar límites de latencia y regresiones en memoria, CPU y E/S. |
| Giu Secure | Probar una política de módulos, aislamiento y actualización con rollback en un invitado desechable. |
| Giu Recovery | Inyectar un fallo controlado en QEMU, conservar trazas y confirmar la vuelta a la versión anterior. |
| Giu Distributed | Coordinar dos invitados con timeout, reintentos y desconexión reproducible. |
| Giu Lite / Energy | Medir tamaño y memoria con carga fija. Medir energía por tarea solo con instrumentación validada. |
| Giu Resilient / Compute / Interactive | Medir recuperación, rendimiento de una carga de cómputo y latencia de respuesta con cargas y presupuestos definidos. |

Los controladores del núcleo, el middleware y firmware evolucionan en capas distintas. El firmware y hardware de un robot físico deben aplicar las paradas críticas con independencia de la inferencia. Cualquier parche original se valida después de comparar la base y comprobar que la interfaz Linux existente resulta insuficiente.
