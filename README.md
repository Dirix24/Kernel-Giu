# Kernel-Giu

Kernel-Giu is an open-source, multi-architecture Linux kernel project focused on robotics, artificial intelligence, electronics, embedded systems, real-time computing, adaptive resource management, security and advanced hardware integration.

## Español

Kernel-Giu es un laboratorio de código abierto para aprender a integrar el núcleo Linux, sensores y control en sistemas embebidos. Conserva el árbol y el historial de Linux **6.18.67 LTS**, con su etiqueta firmada, autorías, avisos y licencias por archivo. El objetivo a largo plazo es reproducir cada integración en simulación antes de medirla en hardware identificado.

El núcleo administra CPU, memoria y dispositivos. La inferencia, el controlador robótico y un futuro middleware ROS 2 son programas de usuario. Arduino, ESP32 y STM32 requieren firmware propio. El software de un futuro robot físico debe conservar una parada crítica independiente, aplicada por hardware y firmware.

```mermaid
flowchart LR
    HW["Hardware o dispositivos QEMU"] --> K["Kernel-Giu · Linux"]
    K --> SENSOR["Electrónica · UART / sensor IIO"]
    SENSOR --> CONTROL["Controlador robótico"]
    CONTROL --> MODEL["IA de usuario · propuesta"]
    MODEL --> CONTROL
    CONTROL --> VALIDATE["Validación de la orden"]
    VALIDATE --> ACT["Actuador virtual"]
    CONTROL --> LOG["Aplicaciones y registros"]
    MCU["Firmware de microcontrolador · futuro"] -.-> SENSOR
```

| Tecnología | Estado |
| --- | --- |
| Core y Universal | Implementado y probado en AMD64, i386, ARM64 y RISC-V 64. |
| Electronics | Experimental. UART emulada y controlador IIO de distancia con caducidad de muestras. |
| AI y Robotics | Experimental. Regresión lineal reproducible y control de un actuador virtual con límites, parada y recuperación. |
| RealTime | Experimental. Perfiles normal y PREEMPT_RT para AMD64 y medición de despertares bajo carga en QEMU. |
| Secure, Recovery y Diagnostics | Experimental. Proceso de inferencia con UID sin privilegios, límites de recursos, validación de entradas y registros de fallos. |
| Vision | Experimental. Reconocimiento de un marcador sintético en imágenes PGM en el anfitrión. |
| Distributed | Experimental. Dos invitados QEMU intercambian lecturas mediante un relé UART en el anfitrión. |
| Adaptive | Experimental. Política de cuota de CPU basada en PSI dentro del huésped. |
| Voice, Lite, Energy, Resilient, Compute e Interactive | Planificados. Consulta los criterios de aceptación y el alcance en la guía. |
| Hardware físico | Pendiente de validación física. |

## English

Kernel-Giu provides an open lab for learning how to integrate Linux, sensors and control in embedded systems. It preserves the complete Linux **6.18.67 LTS** tree and history, including its signed tag, attribution, notices and per-file licenses. The long-term goal is to reproduce each integration in simulation and then measure it on identified hardware.

Linux manages CPU, memory and devices. Inference, robot control and future ROS 2 middleware run as userspace programs. Arduino, ESP32 and STM32 require separate firmware. A future physical robot requires independent hardware and firmware for critical stops.

| Area | Status |
| --- | --- |
| Core and Universal | Implemented and tested on AMD64, i386, ARM64 and 64-bit RISC-V. |
| Electronics | Experimental. Emulated UART and an IIO range driver with sample expiry. |
| AI and Robotics | Experimental. Reproducible linear regression and a bounded virtual actuator with stop and recovery behavior. |
| RealTime | Experimental. AMD64 normal and PREEMPT_RT profiles and QEMU wake-up measurements under load. |
| Secure, Recovery and Diagnostics | Experimental. Unprivileged inference, resource limits, input validation and fault logs. |
| Vision | Experimental. Host-side synthetic marker recognition in PGM images. |
| Distributed | Experimental. Two QEMU guests exchange observations through a host UART relay. |
| Adaptive | Experimental. Guest CPU quota policy based on PSI. |
| Voice, Lite, Energy, Resilient, Compute and Interactive | Planned. See the guide for scope and acceptance criteria. |
| Physical hardware | Pending physical validation. |

## Compilar y ejecutar / Build and run

En una VM o contenedor Linux AMD64 / On an AMD64 Linux VM or container:

```sh
sudo apt-get install build-essential bc bison flex cpio gzip libelf-dev libssl-dev qemu-system-x86 python3
tools/kernel-giu/smoke.sh amd64 ../giu-base
GIU_PROFILE=stage2 tools/kernel-giu/smoke.sh amd64 ../giu-robot
GIU_PROFILE=realtime tools/kernel-giu/smoke.sh amd64 ../giu-rt
python3 tools/kernel-giu/uart-demo.py ../giu-robot/bzImage ../giu-uart
python3 tools/kernel-giu/uart-demo.py ../giu-robot/bzImage ../giu-pair --pair
python3 tools/kernel-giu/robot/vision.py
```

- [Segunda etapa y guía para Dirix24](Documentation/kernel-giu/stage2-es.md) · [Stage two and contributor guide](Documentation/kernel-giu/stage2-en.md)
- [Guía de la base](Documentation/kernel-giu/es.md) · [Baseline guide](Documentation/kernel-giu/en.md)
- [Pruebas en GitHub Actions](https://github.com/Dirix24/Kernel-Giu/actions) · [Versiones experimentales](https://github.com/Dirix24/Kernel-Giu/releases)
- [Avisos de Linux](COPYING) · [Licencias SPDX](LICENSES/) · [README upstream](README)
