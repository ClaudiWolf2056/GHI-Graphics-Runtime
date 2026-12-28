# GHI-Graphics-Runtime

Repositorio experimental de investigación del runtime gráfico para Wii U (AMD Latte / GX2), separado por completo de Gekko2.

## Hito actual: EXP 0.2 — Verificación real de píxeles en GX2

- Estado: [HW-VERIFIED] (verificado en Wii U física bajo Aroma; FNV-1a 32=0x504f0ec7, 64=0xc1a772f291608507).
- Shaders: microcódigo real de Latte ensamblado con latte-assembler (exp_0_2/shaders/tri.vsh y exp_0_2/shaders/tri.psh), sin placeholders.
- Salida en SD:
  - sd:/ghi/exp_0_2.log (datos del hardware, configuración de superficies, caché/sincronización, hashes FNV-1a de 32 y 64 bits, bytes de muestra y conteo de colores distintos).
  - sd:/ghi/exp_0_2_pixels.rgba (buffer empaquetado de 262,144 bytes en formato 256x256 UNORM_R8_G8_B8_A8 para verificar el hash de forma independiente).

## Compilación (MSYS2 + devkitPro / WUT)

    export PATH="$DEVKITPPC/bin:$DEVKITPRO/tools/bin:$PATH"
    make -C exp_0_2

Genera el archivo exp_0_2/ghi_exp_0_2.wuhb.
