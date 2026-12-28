# GHI EXP 0.2 — Reporte Técnico y Guía de Pruebas

## 1. APIs de GX2 / WUT utilizadas
- Inicialización y ciclo de vida: WHBProcInit, WHBGfxInit, WHBGfxBeginRender, WHBGfxFinishRender, WHBGfxShutdown.
- Contexto offscreen: GX2SetupContextStateEx, GX2SetContextState.
- Shaders: latte-assembler (tri.vsh + tri.psh -> tri.gsh), WHBGfxLoadGFDShaderGroup, WHBGfxInitShaderAttribute, WHBGfxInitFetchShader, GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER), GX2SetFetchShader, GX2SetVertexShader, GX2SetPixelShader.
- Superficies y limpieza: GX2CalcSurfaceSizeAndAlignment, GX2InitColorBufferRegs, GX2SetColorBuffer, GX2ClearColor.
- Dibujo, lectura y sincronización: GX2SetAttribBuffer, GX2DrawEx, GX2Invalidate, GX2CopySurface, GX2DrawDone, DCInvalidateRange.

## 2. Framebuffer, Readback y Hash
- Render target: 256x256, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_TILE_MODE_DEFAULT, GX2_AA_MODE1X.
- Readback: copia con detile por hardware mediante GX2CopySurface hacia una superficie 256x256 GX2_TILE_MODE_LINEAR_ALIGNED prellenada con el byte centinela 0x55, seguido de GX2DrawDone() y DCInvalidateRange().
- Hash: FNV-1a de 32 bits (offset=0x811c9dc5, prime=0x01000193) y de 64 bits (offset=0xcbf29ce484222325, prime=0x100000001b3) sobre los 262,144 bytes activos (excluyendo padding de fila), más un FNV-1a de 32 bits del buffer completo con pitch.

## 3. Instrucciones de prueba
### Cemu (validación secundaria)
1. Abrir exp_0_2/ghi_exp_0_2.wuhb en Cemu.
2. Confirmar que aparece un fondo azul oscuro con un triángulo RGB interpolado.
3. Cerrar Cemu y revisar <sd>/ghi/exp_0_2.log y <sd>/ghi/exp_0_2_pixels.rgba.
4. Etiquetar cualquier reporte de Cemu como [CEMU-TESTED] y [CEMU-UNTESTED: physical hardware behaviour not established].

### Wii U física (validación principal — Aroma)
1. Copiar ghi_exp_0_2.wuhb a sd:/wiiu/apps/ghi_exp_0_2/ghi_exp_0_2.wuhb.
2. Abrir GHI EXP 0.2 desde el Menú de Wii U (Aroma).
3. Verificar el fondo azul oscuro con el triángulo RGB en TV y GamePad.
4. Pulsar HOME para volver al menú de Wii U.
5. Recuperar sd:/ghi/exp_0_2.log y sd:/ghi/exp_0_2_pixels.rgba por FTP o SD.

### Plan de recuperación
- Si la consola se congela o queda en pantalla negra más de 15 segundos, mantener pulsado el botón Power por más de 4 segundos para apagar, no volver a ejecutar el mismo binario y revisar si se alcanzó a escribir sd:/ghi/exp_0_2.log antes de depurar.
