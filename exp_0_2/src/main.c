#include <coreinit/cache.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/systeminfo.h>
#include <coreinit/title.h>
#include <gx2/clear.h>
#include <gx2/context.h>
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/shaders.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <whb/gfx.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "tri_gsh.h"

#define EXP_ID        "GHI-EXP-0.2"
#define EXP_BUILD_ID  "exp_0_2-" __DATE__ "-" __TIME__
#define EXP_WIDTH     256u
#define EXP_HEIGHT    256u
#define CLEAR_R       0.125f
#define CLEAR_G       0.250f
#define CLEAR_B       0.500f
#define CLEAR_A       1.000f
#define SENTINEL_BYTE 0x55u

typedef struct {
   float pos[4];
   float col[4];
} Vertex;

static const Vertex kVertices[3] = {
   { {  0.0f,  0.6f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
   { { -0.6f, -0.6f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
   { {  0.6f, -0.6f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } },
};

typedef struct {
   char *buf;
   size_t cap;
   size_t len;
   uint32_t msgCount;
} MemLog;

static void log_init(MemLog *l, size_t cap)
{
   l->buf = (char *)malloc(cap);
   l->cap = l->buf ? cap : 0;
   l->len = 0;
   l->msgCount = 0;
   if (l->buf) l->buf[0] = '\0';
}

static void log_line(MemLog *l, const char *fmt, ...)
{
   if (!l->buf || l->len + 2 >= l->cap) return;
   va_list ap;
   va_start(ap, fmt);
   int n = vsnprintf(l->buf + l->len, l->cap - l->len, fmt, ap);
   va_end(ap);
   if (n > 0) {
      size_t add = (size_t)n;
      if (l->len + add >= l->cap) add = l->cap - l->len - 1;
      l->len += add;
   }
   if (l->len + 1 < l->cap) {
      l->buf[l->len++] = '\n';
      l->buf[l->len] = '\0';
   }
   l->msgCount++;
}

static uint32_t fnv1a_32_update(uint32_t h, const uint8_t *data, size_t len)
{
   for (size_t i = 0; i < len; i++) {
      h ^= (uint32_t)data[i];
      h *= 0x01000193u;
   }
   return h;
}

static uint64_t fnv1a_64_update(uint64_t h, const uint8_t *data, size_t len)
{
   for (size_t i = 0; i < len; i++) {
      h ^= (uint64_t)data[i];
      h *= 0x00000100000001B3ULL;
   }
   return h;
}

static uint32_t count_distinct_rgba(const uint32_t *pixels, uint32_t pitch,
                                    uint32_t w, uint32_t h,
                                    uint32_t *outSentinelCount,
                                    uint32_t *outNonClearCount,
                                    uint32_t clearSample)
{
   const uint32_t tableSize = 131072u;
   uint32_t *keys = (uint32_t *)calloc(tableSize, sizeof(uint32_t));
   uint8_t *used = (uint8_t *)calloc(tableSize, sizeof(uint8_t));
   uint32_t distinct = 0;
   uint32_t sentinels = 0;
   uint32_t nonClear = 0;

   for (uint32_t y = 0; y < h; y++) {
      const uint32_t *row = pixels + (size_t)y * pitch;
      for (uint32_t x = 0; x < w; x++) {
         uint32_t px = row[x];
         if (px == 0x55555555u) sentinels++;
         if (px != clearSample) nonClear++;
         if (keys && used) {
            uint32_t idx = (px * 2654435761u) & (tableSize - 1u);
            while (used[idx]) {
               if (keys[idx] == px) break;
               idx = (idx + 1u) & (tableSize - 1u);
            }
            if (!used[idx]) {
               used[idx] = 1;
               keys[idx] = px;
               distinct++;
            }
         }
      }
   }

   free(keys);
   free(used);
   *outSentinelCount = sentinels;
   *outNonClearCount = nonClear;
   return distinct;
}

static void draw_triangle_state(const WHBGfxShaderGroup *group, const Vertex *vbo)
{
   GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
   GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
   GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA,
                            (GX2ChannelMask)0, (GX2ChannelMask)0, (GX2ChannelMask)0,
                            (GX2ChannelMask)0, (GX2ChannelMask)0, (GX2ChannelMask)0,
                            (GX2ChannelMask)0);
   GX2SetPolygonControl(GX2_FRONT_FACE_CCW, FALSE, FALSE, FALSE,
                        GX2_POLYGON_MODE_TRIANGLE, GX2_POLYGON_MODE_TRIANGLE,
                        FALSE, FALSE, FALSE);
   GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
   GX2SetFetchShader(&group->fetchShader);
   GX2SetVertexShader(group->vertexShader);
   GX2SetPixelShader(group->pixelShader);
   GX2SetAttribBuffer(0, sizeof(kVertices), sizeof(Vertex), vbo);
   GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 3, 0, 1);
}

static void flush_log_to_sd(MemLog *l, const uint8_t *rawActive, size_t rawActiveBytes)
{
   BOOL mounted = WHBMountSdCard();
   const char *base = mounted ? WHBGetSdCardMountPath() : "/vol/external01";
   if (!base || !base[0]) base = "/vol/external01";

   char dirPath[256];
   char logPath[256];
   char binPath[256];
   snprintf(dirPath, sizeof(dirPath), "%s/ghi", base);
   snprintf(logPath, sizeof(logPath), "%s/ghi/exp_0_2.log", base);
   snprintf(binPath, sizeof(binPath), "%s/ghi/exp_0_2_pixels.rgba", base);

   int mkrc = mkdir(dirPath, 0777);
   int mkerr = (mkrc == 0) ? 0 : errno;

   log_line(l, "sd_mount_call=%d sd_base=%s mkdir_rc=%d mkdir_errno=%d",
            mounted ? 1 : 0, base, mkrc, mkerr);

   int binOk = 0;
   if (rawActive && rawActiveBytes > 0) {
      FILE *bf = fopen(binPath, "wb");
      if (bf) {
         size_t wr = fwrite(rawActive, 1, rawActiveBytes, bf);
         int fl = fflush(bf);
         int cl = fclose(bf);
         binOk = (wr == rawActiveBytes && fl == 0 && cl == 0);
         log_line(l, "raw_pixels_file=%s bytes_written=%zu expected=%zu ok=%d",
                  binPath, wr, rawActiveBytes, binOk);
      } else {
         log_line(l, "raw_pixels_file=%s open_failed errno=%d (%s)",
                  binPath, errno, strerror(errno));
      }
   }

   FILE *f = fopen(logPath, "wb");
   if (f) {
      size_t wr = fwrite(l->buf, 1, l->len, f);
      char footer[256];
      int fn = snprintf(footer, sizeof(footer),
                        "logger_init=1 sd_open=1 bytes_written=%zu messages_logged=%" PRIu32 " footer_appended=1\n",
                        wr, l->msgCount + 1u);
      if (fn > 0) fwrite(footer, 1, (size_t)fn, f);
      fflush(f);
      fclose(f);
   }

   if (mounted) WHBUnmountSdCard();
}

int main(void)
{
   WHBProcInit();

   MemLog log;
   log_init(&log, 65536);

   uint32_t endianTest = 0x11223344u;
   const uint8_t *eb = (const uint8_t *)&endianTest;
   uint64_t titleId = OSGetTitleID();
   int likelyCemu = ((titleId >> 32) == 0xffffffffULL);
   OSSystemInfo *sysInfo = OSGetSystemInfo();

   log_line(&log, "experiment_id=%s", EXP_ID);
   log_line(&log, "build_id=%s", EXP_BUILD_ID);
   log_line(&log, "runtime_env=%s", likelyCemu ? "CEMU_DETECTED_TITLEID" : "CAFE_OS_REAL_OR_AROMA");
   if (likelyCemu) {
      log_line(&log, "classification=[CEMU-TESTED]");
      log_line(&log, "classification_note=[CEMU-UNTESTED: physical hardware behaviour not established]");
   } else {
      log_line(&log, "classification=[PENDING_HW_INSPECTION]");
   }
   log_line(&log, "title_id=0x%016" PRIx64 " sdk_version=0x%08" PRIx32, titleId, __OSGetProcessSDKVersion());
   if (sysInfo) {
      log_line(&log, "cpu_core_clock_hz=%" PRIu32 " bus_clock_hz=%" PRIu32,
               sysInfo->coreClockSpeed, sysInfo->busClockSpeed);
   }
   log_line(&log, "endian_word=0x%08" PRIx32 " bytes=%02x %02x %02x %02x (%s)",
            endianTest, eb[0], eb[1], eb[2], eb[3],
            (eb[0] == 0x11u) ? "BIG_ENDIAN" : "LITTLE_ENDIAN");
   log_line(&log, "shader_source=latte-assembler_gsh shader_bytes=%" PRIu32, tri_gsh_size);

   BOOL gfxOk = WHBGfxInit();
   log_line(&log, "gx2_init=%d", gfxOk ? 1 : 0);
   if (!gfxOk) {
      log_line(&log, "final_result=FAIL_GX2_INIT");
      flush_log_to_sd(&log, NULL, 0);
      free(log.buf);
      WHBProcShutdown();
      return 1;
   }

   WHBGfxShaderGroup group;
   memset(&group, 0, sizeof(group));
   BOOL shOk = WHBGfxLoadGFDShaderGroup(&group, 0, tri_gsh_data);
   BOOL attr0Ok = shOk && WHBGfxInitShaderAttribute(&group, "aPos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   BOOL attr1Ok = attr0Ok && WHBGfxInitShaderAttribute(&group, "aCol", 0, 16, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   BOOL fetchOk = attr1Ok && WHBGfxInitFetchShader(&group);
   log_line(&log, "shader_load=%d attr_pos=%d attr_col=%d fetch_shader=%d",
            shOk ? 1 : 0, attr0Ok ? 1 : 0, attr1Ok ? 1 : 0, fetchOk ? 1 : 0);

   Vertex *vbo = (Vertex *)MEMAllocFromDefaultHeapEx(sizeof(kVertices), 0x40);
   if (vbo) {
      memcpy(vbo, kVertices, sizeof(kVertices));
      GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vbo, sizeof(kVertices));
   }

   GX2ContextState *offCtx = (GX2ContextState *)MEMAllocFromDefaultHeapEx(sizeof(GX2ContextState), 0x100);
   GX2ColorBuffer rtBuffer;
   GX2Surface readbackSurface;
   memset(&rtBuffer, 0, sizeof(rtBuffer));
   memset(&readbackSurface, 0, sizeof(readbackSurface));

   rtBuffer.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
   rtBuffer.surface.width = EXP_WIDTH;
   rtBuffer.surface.height = EXP_HEIGHT;
   rtBuffer.surface.depth = 1;
   rtBuffer.surface.mipLevels = 1;
   rtBuffer.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
   rtBuffer.surface.aa = GX2_AA_MODE1X;
   rtBuffer.surface.use = GX2_SURFACE_USE_COLOR_BUFFER | GX2_SURFACE_USE_TEXTURE;
   rtBuffer.surface.tileMode = GX2_TILE_MODE_DEFAULT;
   rtBuffer.surface.swizzle = 0;
   GX2CalcSurfaceSizeAndAlignment(&rtBuffer.surface);
   rtBuffer.surface.image = MEMAllocFromDefaultHeapEx(rtBuffer.surface.imageSize, rtBuffer.surface.alignment);
   rtBuffer.viewMip = 0;
   rtBuffer.viewFirstSlice = 0;
   rtBuffer.viewNumSlices = 1;
   if (rtBuffer.surface.image) {
      memset(rtBuffer.surface.image, 0, rtBuffer.surface.imageSize);
      DCFlushRange(rtBuffer.surface.image, rtBuffer.surface.imageSize);
      GX2InitColorBufferRegs(&rtBuffer);
   }

   readbackSurface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
   readbackSurface.width = EXP_WIDTH;
   readbackSurface.height = EXP_HEIGHT;
   readbackSurface.depth = 1;
   readbackSurface.mipLevels = 1;
   readbackSurface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
   readbackSurface.aa = GX2_AA_MODE1X;
   readbackSurface.use = GX2_SURFACE_USE_TEXTURE;
   readbackSurface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
   readbackSurface.swizzle = 0;
   GX2CalcSurfaceSizeAndAlignment(&readbackSurface);
   readbackSurface.image = MEMAllocFromDefaultHeapEx(readbackSurface.imageSize, readbackSurface.alignment);
   if (readbackSurface.image) {
      memset(readbackSurface.image, SENTINEL_BYTE, readbackSurface.imageSize);
      DCFlushRange(readbackSurface.image, readbackSurface.imageSize);
   }

   log_line(&log, "rt_config=UNORM_R8_G8_B8_A8 w=%" PRIu32 " h=%" PRIu32 " pitch=%" PRIu32
            " tileMode=%d alignment=0x%" PRIx32 " imageSize=%" PRIu32 " swizzle=0x%" PRIx32,
            rtBuffer.surface.width, rtBuffer.surface.height, rtBuffer.surface.pitch,
            (int)rtBuffer.surface.tileMode, rtBuffer.surface.alignment,
            rtBuffer.surface.imageSize, rtBuffer.surface.swizzle);
   log_line(&log, "readback_config=UNORM_R8_G8_B8_A8 w=%" PRIu32 " h=%" PRIu32 " pitch=%" PRIu32
            " tileMode=%d alignment=0x%" PRIx32 " imageSize=%" PRIu32 " method=GX2CopySurface_LINEAR_ALIGNED",
            readbackSurface.width, readbackSurface.height, readbackSurface.pitch,
            (int)readbackSurface.tileMode, readbackSurface.alignment, readbackSurface.imageSize);

   int experimentDone = 0;

   while (WHBProcIsRunning()) {
      WHBGfxBeginRender();

      if (!experimentDone) {
         experimentDone = 1;
         if (fetchOk && vbo && offCtx && rtBuffer.surface.image && readbackSurface.image) {
            memset(offCtx, 0, sizeof(*offCtx));
            GX2SetupContextStateEx(offCtx, TRUE);
            GX2SetContextState(offCtx);
            GX2SetColorBuffer(&rtBuffer, GX2_RENDER_TARGET_0);

            GX2ClearColor(&rtBuffer, CLEAR_R, CLEAR_G, CLEAR_B, CLEAR_A);
            log_line(&log, "clear_status=SUBMITTED color_f=(%.3f,%.3f,%.3f,%.3f)",
                     CLEAR_R, CLEAR_G, CLEAR_B, CLEAR_A);

            /* Restore context state after GX2ClearColor (required on real GX2 hardware) */
            GX2SetContextState(offCtx);
            GX2SetColorBuffer(&rtBuffer, GX2_RENDER_TARGET_0);
            GX2SetViewport(0.0f, 0.0f, (float)EXP_WIDTH, (float)EXP_HEIGHT, 0.0f, 1.0f);
            GX2SetScissor(0, 0, EXP_WIDTH, EXP_HEIGHT);
            draw_triangle_state(&group, vbo);
            log_line(&log, "triangle_status=SUBMITTED prim=TRIANGLES verts=3");

            GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER,
                          rtBuffer.surface.image, rtBuffer.surface.imageSize);
            GX2CopySurface(&rtBuffer.surface, 0, 0, &readbackSurface, 0, 0);
            GX2DrawDone();
            DCInvalidateRange(readbackSurface.image, readbackSurface.imageSize);
            log_line(&log, "gpu_sync=GX2DrawDone cache_ops=GX2Invalidate(COLOR_BUFFER)+DCInvalidateRange");

            const uint8_t *baseBytes = (const uint8_t *)readbackSurface.image;
            const uint32_t pitch = readbackSurface.pitch;
            const size_t activeBytes = (size_t)EXP_WIDTH * EXP_HEIGHT * 4u;
            uint8_t *packed = (uint8_t *)malloc(activeBytes);

            uint32_t fnv32Active = 0x811c9dc5u;
            uint64_t fnv64Active = 0xcbf29ce484222325ULL;
            for (uint32_t y = 0; y < EXP_HEIGHT; y++) {
               const uint8_t *row = baseBytes + (size_t)y * pitch * 4u;
               fnv32Active = fnv1a_32_update(fnv32Active, row, EXP_WIDTH * 4u);
               fnv64Active = fnv1a_64_update(fnv64Active, row, EXP_WIDTH * 4u);
               if (packed) memcpy(packed + (size_t)y * EXP_WIDTH * 4u, row, EXP_WIDTH * 4u);
            }

            const size_t fullPitchBytes = (size_t)pitch * EXP_HEIGHT * 4u;
            uint32_t fnv32Full = fnv1a_32_update(0x811c9dc5u, baseBytes, fullPitchBytes);

            const uint32_t *px32 = (const uint32_t *)readbackSurface.image;
            uint32_t pxCorner = px32[0];
            uint32_t pxCenter = px32[(size_t)(EXP_HEIGHT / 2u) * pitch + (EXP_WIDTH / 2u)];
            uint32_t pxTop = px32[(size_t)64u * pitch + 128u];
            uint32_t pxBotL = px32[(size_t)192u * pitch + 64u];
            uint32_t pxBotR = px32[(size_t)192u * pitch + 192u];

            uint32_t sentinelCount = 0, nonClearCount = 0;
            uint32_t distinctColors = count_distinct_rgba(px32, pitch, EXP_WIDTH, EXP_HEIGHT,
                                                          &sentinelCount, &nonClearCount, pxCorner);

            log_line(&log, "hash_algorithm=FNV-1a-32(offset=0x811c9dc5,prime=0x01000193)+FNV-1a-64(offset=0xcbf29ce484222325,prime=0x100000001b3)");
            log_line(&log, "hash_active_input_bytes=%zu padding_excluded=1", activeBytes);
            log_line(&log, "fnv1a_32_active=0x%08" PRIx32, fnv32Active);
            log_line(&log, "fnv1a_64_active=0x%016" PRIx64, fnv64Active);
            log_line(&log, "hash_full_pitch_bytes=%zu fnv1a_32_full=0x%08" PRIx32, fullPitchBytes, fnv32Full);

            const uint8_t *c0 = baseBytes;
            const uint8_t *cc = baseBytes + ((size_t)(EXP_HEIGHT / 2u) * pitch + (EXP_WIDTH / 2u)) * 4u;
            log_line(&log, "px_0_0_bytes=%02x %02x %02x %02x u32=0x%08" PRIx32,
                     c0[0], c0[1], c0[2], c0[3], pxCorner);
            log_line(&log, "px_center_128_128_bytes=%02x %02x %02x %02x u32=0x%08" PRIx32,
                     cc[0], cc[1], cc[2], cc[3], pxCenter);
            log_line(&log, "px_samples top(128,64)=0x%08" PRIx32 " botL(64,192)=0x%08" PRIx32 " botR(192,192)=0x%08" PRIx32,
                     pxTop, pxBotL, pxBotR);
            log_line(&log, "distinct_colors=%" PRIu32 " non_clear_pixels=%" PRIu32 " sentinel_0x55_pixels=%" PRIu32,
                     distinctColors, nonClearCount, sentinelCount);

            int pass = (sentinelCount == 0u && distinctColors > 1u && pxCenter != pxCorner);
            log_line(&log, "readback_result=%s", pass ? "PASS_VERIFIED_PIXELS" : "CHECK_REQUIRED");
            log_line(&log, "final_result=%s", pass ? "SUCCESS" : "INCOMPLETE_OR_MISMATCH");

            flush_log_to_sd(&log, packed, packed ? activeBytes : 0);
            free(packed);
         } else {
            log_line(&log, "final_result=FAIL_RESOURCE_ALLOC_OR_SHADER");
            flush_log_to_sd(&log, NULL, 0);
         }
      }

      /* Live visual output on TV and GamePad so hardware execution is observable */
      WHBGfxBeginRenderTV();
      WHBGfxClearColor(CLEAR_R, CLEAR_G, CLEAR_B, CLEAR_A);
      if (fetchOk && vbo) draw_triangle_state(&group, vbo);
      WHBGfxFinishRenderTV();

      WHBGfxBeginRenderDRC();
      WHBGfxClearColor(CLEAR_R, CLEAR_G, CLEAR_B, CLEAR_A);
      if (fetchOk && vbo) draw_triangle_state(&group, vbo);
      WHBGfxFinishRenderDRC();

      WHBGfxFinishRender();
   }

   if (rtBuffer.surface.image) MEMFreeToDefaultHeap(rtBuffer.surface.image);
   if (readbackSurface.image) MEMFreeToDefaultHeap(readbackSurface.image);
   if (offCtx) MEMFreeToDefaultHeap(offCtx);
   if (vbo) MEMFreeToDefaultHeap(vbo);
   if (shOk) WHBGfxFreeShaderGroup(&group);
   free(log.buf);

   WHBGfxShutdown();
   WHBProcShutdown();
   return 0;
}
