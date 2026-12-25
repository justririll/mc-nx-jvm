// Experimental standalone deko3d rendering demo: deterministic Minecraft-like chunk mesh with a synthetic
// texture atlas, indexed geometry, camera MVP, depth testing and alpha cutout. This is NOT Minecraft on
// deko3d and does not modify the default Mesa/NVC0 game backend.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <deko3d.h>
#include "chunk_scene.h"

#define FB_NUM 2
#define CMD_MEM_SIZE 0x20000
#define CODE_MEM_SIZE 0x10000
#define ALIGN_UP(v, a) (((v) + ((a) - 1)) & ~((a) - 1))

static SceneData scene;
static DkDevice device;
static DkQueue queue;
static DkCmdBuf cmdbuf;
static DkMemBlock cmdbuf_mem, code_mem, data_mem, tex_mem, depth_mem, fb_mem;
static DkSwapchain swapchain;
static DkImage fbs[FB_NUM], depth_img, tex_img;
static DkImageLayout fb_layout, depth_layout, tex_layout;
static DkShader vsh, fsh;
static DkCmdList bind_cmds[FB_NUM], draw_cmds;

static uint32_t load_file(const char *path, void *dst, uint32_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    if (len <= 0 || (uint32_t)len > cap || fread(dst, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return (uint32_t)len;
}

static int init_graphics(void) {
    scene_build(&scene);

    DkDeviceMaker dm;
    dkDeviceMakerDefaults(&dm);
    device = dkDeviceCreate(&dm);
    if (!device) return -1;

    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, device);
    qm.flags = DkQueueFlags_Graphics;
    queue = dkQueueCreate(&qm);
    if (!queue) return -1;

    DkMemBlockMaker mb;
    dkMemBlockMakerDefaults(&mb, device, CMD_MEM_SIZE);
    mb.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    cmdbuf_mem = dkMemBlockCreate(&mb);
    DkCmdBufMaker cbm;
    dkCmdBufMakerDefaults(&cbm, device);
    cmdbuf = dkCmdBufCreate(&cbm);
    dkCmdBufAddMemory(cmdbuf, cmdbuf_mem, 0, CMD_MEM_SIZE);

    // Command code block for UAM-compiled shaders.
    dkMemBlockMakerDefaults(&mb, device, CODE_MEM_SIZE);
    mb.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    code_mem = dkMemBlockCreate(&mb);
    if (!code_mem) return -1;
    uint8_t code_buf[CODE_MEM_SIZE];
    uint32_t vlen = load_file("romfs:/shaders/chunk_vsh.dksh", code_buf, sizeof code_buf);
    if (!vlen) { puts("deko3d-demo: missing chunk_vsh.dksh"); return -1; }
    uint32_t voff = 0;
    memcpy(dkMemBlockGetCpuAddr(code_mem), code_buf, vlen);
    uint32_t flen = load_file("romfs:/shaders/chunk_fsh.dksh", code_buf, sizeof code_buf);
    if (!flen) { puts("deko3d-demo: missing chunk_fsh.dksh"); return -1; }
    uint32_t foff = ALIGN_UP(vlen, DK_SHADER_CODE_ALIGNMENT);
    if (foff + flen > CODE_MEM_SIZE) return -1;
    memcpy((uint8_t *)dkMemBlockGetCpuAddr(code_mem) + foff, code_buf, flen);
    DkShaderMaker sm;
    dkShaderMakerDefaults(&sm, code_mem, voff);
    dkShaderInitialize(&vsh, &sm);
    dkShaderMakerDefaults(&sm, code_mem, foff);
    dkShaderInitialize(&fsh, &sm);

    // Data block: vertices, indices, CPU atlas source, uniform buffer, descriptors.
    uint32_t vbytes = (uint32_t)(scene.vertex_count * sizeof(SceneVertex));
    uint32_t ibytes = (uint32_t)(scene.index_count * sizeof(uint16_t));
    uint32_t abytes = sizeof scene.atlas;
    uint32_t voff_d = 0;
    uint32_t ioff_d = ALIGN_UP(vbytes, 256);
    uint32_t aoff_d = ALIGN_UP(ioff_d + ibytes, 256);
    uint32_t uoff_d = ALIGN_UP(aoff_d + abytes, 256);
    uint32_t doff_d = ALIGN_UP(uoff_d + sizeof(scene.mvp), 256);
    uint32_t desc_size = sizeof(DkImageDescriptor) > sizeof(DkSamplerDescriptor) ? sizeof(DkImageDescriptor) : sizeof(DkSamplerDescriptor);
    uint32_t data_size = ALIGN_UP(doff_d + desc_size * 2, 256);
    dkMemBlockMakerDefaults(&mb, device, data_size);
    mb.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    data_mem = dkMemBlockCreate(&mb);
    if (!data_mem) return -1;
    uint8_t *data = (uint8_t *)dkMemBlockGetCpuAddr(data_mem);
    memcpy(data + voff_d, scene.verts, vbytes);
    memcpy(data + ioff_d, scene.indices, ibytes);
    memcpy(data + aoff_d, scene.atlas, abytes);
    memcpy(data + uoff_d, scene.mvp, sizeof(scene.mvp));

    // Texture image (RGBA8, 256x256 synthetic atlas).
    DkImageLayoutMaker ilm;
    dkImageLayoutMakerDefaults(&ilm, device);
    ilm.flags = DkImageFlags_Usage2DEngine;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0] = SCENE_ATLAS_SIZE;
    ilm.dimensions[1] = SCENE_ATLAS_SIZE;
    dkImageLayoutInitialize(&tex_layout, &ilm);
    uint32_t tex_size = (uint32_t)ALIGN_UP(dkImageLayoutGetSize(&tex_layout), (uint32_t)dkImageLayoutGetAlignment(&tex_layout));
    dkMemBlockMakerDefaults(&mb, device, tex_size);
    mb.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    tex_mem = dkMemBlockCreate(&mb);
    if (!tex_mem) return -1;
    dkImageInitialize(&tex_img, &tex_layout, tex_mem, 0);
    DkImageView tex_view;
    dkImageViewDefaults(&tex_view, &tex_img);

    // Depth + swapchain framebuffers.
    dkImageLayoutMakerDefaults(&ilm, device);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_Z24S8;
    ilm.dimensions[0] = SCENE_W;
    ilm.dimensions[1] = SCENE_H;
    dkImageLayoutInitialize(&depth_layout, &ilm);
    uint32_t depth_size = (uint32_t)ALIGN_UP(dkImageLayoutGetSize(&depth_layout), (uint32_t)dkImageLayoutGetAlignment(&depth_layout));
    dkMemBlockMakerDefaults(&mb, device, depth_size);
    mb.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    depth_mem = dkMemBlockCreate(&mb);
    if (!depth_mem) return -1;
    dkImageInitialize(&depth_img, &depth_layout, depth_mem, 0);
    DkImageView depth_view;
    dkImageViewDefaults(&depth_view, &depth_img);

    dkImageLayoutMakerDefaults(&ilm, device);
    ilm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    ilm.format = DkImageFormat_RGBA8_Unorm;
    ilm.dimensions[0] = SCENE_W;
    ilm.dimensions[1] = SCENE_H;
    dkImageLayoutInitialize(&fb_layout, &ilm);
    uint64_t fb_size = dkImageLayoutGetSize(&fb_layout);
    uint32_t fb_align = dkImageLayoutGetAlignment(&fb_layout);
    fb_size = ALIGN_UP(fb_size, fb_align);
    dkMemBlockMakerDefaults(&mb, device, (uint32_t)(fb_size * FB_NUM));
    mb.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    fb_mem = dkMemBlockCreate(&mb);
    if (!fb_mem) return -1;
    DkImage const *fb_ptrs[FB_NUM];
    for (int i = 0; i < FB_NUM; i++) {
        dkImageInitialize(&fbs[i], &fb_layout, fb_mem, (uint32_t)(i * fb_size));
        fb_ptrs[i] = &fbs[i];
    }
    DkSwapchainMaker scm;
    dkSwapchainMakerDefaults(&scm, device, nwindowGetDefault(), fb_ptrs, FB_NUM);
    swapchain = dkSwapchainCreate(&scm);
    if (!swapchain) return -1;
    dkSwapchainSetSwapInterval(swapchain, 1);

    DkSampler sampler;
    dkSamplerDefaults(&sampler);
    sampler.minFilter = DkFilter_Nearest;
    sampler.magFilter = DkFilter_Nearest;
    sampler.mipFilter = DkMipFilter_None;
    sampler.wrapMode[0] = DkWrapMode_ClampToEdge;
    sampler.wrapMode[1] = DkWrapMode_ClampToEdge;
    DkImageDescriptor idesc;
    DkSamplerDescriptor sdesc;
    dkImageDescriptorInitialize(&idesc, &tex_view, false, false);
    dkSamplerDescriptorInitialize(&sdesc, &sampler);
    memcpy(data + doff_d, &idesc, sizeof idesc);
    memcpy(data + doff_d + desc_size, &sdesc, sizeof sdesc);

    DkCopyBuf copy = { dkMemBlockGetGpuAddr(data_mem) + aoff_d, 0, 0 };
    DkImageRect rect = { 0, 0, 0, SCENE_ATLAS_SIZE, SCENE_ATLAS_SIZE, 1 };
    dkCmdBufCopyBufferToImage(cmdbuf, &copy, &tex_view, &rect, 0);
    dkCmdBufBarrier(cmdbuf, DkBarrier_Full, 0);
    dkCmdBufPushData(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d, &idesc, sizeof idesc);
    dkCmdBufPushData(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d + desc_size, &sdesc, sizeof sdesc);
    dkCmdBufBindImageDescriptorSet(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d, 1);
    dkCmdBufBindSamplerDescriptorSet(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d + desc_size, 1);
    DkCmdList setup = dkCmdBufFinishList(cmdbuf);
    dkQueueSubmitCommands(queue, setup);
    dkQueueWaitIdle(queue);
    dkCmdBufClear(cmdbuf);

    // Bind lists for each framebuffer.
    for (int i = 0; i < FB_NUM; i++) {
        DkImageView cv;
        dkImageViewDefaults(&cv, &fbs[i]);
        dkCmdBufBindRenderTarget(cmdbuf, &cv, &depth_view);
        bind_cmds[i] = dkCmdBufFinishList(cmdbuf);
        dkCmdBufClear(cmdbuf);
    }

    // Main draw list (re-bind descriptor sets in every frame list so no persistent-state assumption is needed).
    dkCmdBufBindImageDescriptorSet(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d, 1);
    dkCmdBufBindSamplerDescriptorSet(cmdbuf, dkMemBlockGetGpuAddr(data_mem) + doff_d + desc_size, 1);
    DkViewport vp = { 0.0f, 0.0f, (float)SCENE_W, (float)SCENE_H, 0.0f, 1.0f };
    DkScissor sc = { 0, 0, SCENE_W, SCENE_H };
    dkCmdBufSetViewports(cmdbuf, 0, &vp, 1);
    dkCmdBufSetScissors(cmdbuf, 0, &sc, 1);
    dkCmdBufClearColorFloat(cmdbuf, 0, DkColorMask_RGBA, 0.42f, 0.62f, 0.86f, 1.0f);
    dkCmdBufClearDepthStencil(cmdbuf, true, 1.0f, 0, 0);

    DkShader const *shaders[2] = { &vsh, &fsh };
    dkCmdBufBindShaders(cmdbuf, DkStageFlag_GraphicsMask, shaders, 2);
    dkCmdBufBindUniformBuffer(cmdbuf, DkStage_Vertex, 0,
                              dkMemBlockGetGpuAddr(data_mem) + uoff_d, sizeof(scene.mvp));
    dkCmdBufBindTexture(cmdbuf, DkStage_Fragment, 0, dkMakeTextureHandle(0, 0));

    DkRasterizerState rs;
    dkRasterizerStateDefaults(&rs);
    rs.cullMode = DkFace_Back;
    rs.frontFace = DkFrontFace_CCW;
    DkColorState cs;
    dkColorStateDefaults(&cs);
    DkColorWriteState cws;
    dkColorWriteStateDefaults(&cws);
    DkDepthStencilState dss;
    dkDepthStencilStateDefaults(&dss);
    dss.depthTestEnable = true;
    dss.depthWriteEnable = true;
    dss.depthCompareOp = DkCompareOp_Less;
    dkCmdBufBindRasterizerState(cmdbuf, &rs);
    dkCmdBufBindColorState(cmdbuf, &cs);
    dkCmdBufBindColorWriteState(cmdbuf, &cws);
    dkCmdBufBindDepthStencilState(cmdbuf, &dss);

    DkVtxAttribState attribs[3];
    memset(attribs, 0, sizeof attribs);
    attribs[0].bufferId = 0; attribs[0].offset = (uint32_t)offsetof(SceneVertex, pos);
    attribs[0].size = DkVtxAttribSize_3x32; attribs[0].type = DkVtxAttribType_Float;
    attribs[1].bufferId = 0; attribs[1].offset = (uint32_t)offsetof(SceneVertex, uv);
    attribs[1].size = DkVtxAttribSize_2x32; attribs[1].type = DkVtxAttribType_Float;
    attribs[2].bufferId = 0; attribs[2].offset = (uint32_t)offsetof(SceneVertex, shade);
    attribs[2].size = DkVtxAttribSize_1x32; attribs[2].type = DkVtxAttribType_Float;
    DkVtxBufferState vbs = { sizeof(SceneVertex), 0 };
    dkCmdBufBindVtxAttribState(cmdbuf, attribs, 3);
    dkCmdBufBindVtxBufferState(cmdbuf, &vbs, 1);
    dkCmdBufBindVtxBuffer(cmdbuf, 0, dkMemBlockGetGpuAddr(data_mem) + voff_d, vbytes);
    dkCmdBufBindIdxBuffer(cmdbuf, DkIdxFormat_Uint16, dkMemBlockGetGpuAddr(data_mem) + ioff_d);
    dkCmdBufDrawIndexed(cmdbuf, DkPrimitive_Triangles, (uint32_t)scene.index_count, 1, 0, 0, 0);
    dkCmdBufBarrier(cmdbuf, DkBarrier_Fragments, 0);
    draw_cmds = dkCmdBufFinishList(cmdbuf);
    return 0;
}

static void frame_render(void) {
    int slot = dkQueueAcquireImage(queue, swapchain);
    dkQueueSubmitCommands(queue, bind_cmds[slot]);
    dkQueueSubmitCommands(queue, draw_cmds);
    dkQueuePresentImage(queue, swapchain, slot);
}

static void shutdown_graphics(void) {
    if (queue) dkQueueWaitIdle(queue);
    if (swapchain) dkSwapchainDestroy(swapchain);
    if (queue) dkQueueDestroy(queue);
    if (cmdbuf) dkCmdBufDestroy(cmdbuf);
    if (cmdbuf_mem) dkMemBlockDestroy(cmdbuf_mem);
    if (code_mem) dkMemBlockDestroy(code_mem);
    if (data_mem) dkMemBlockDestroy(data_mem);
    if (tex_mem) dkMemBlockDestroy(tex_mem);
    if (depth_mem) dkMemBlockDestroy(depth_mem);
    if (fb_mem) dkMemBlockDestroy(fb_mem);
    if (device) dkDeviceDestroy(device);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    Result rc = romfsInit();
    if (R_FAILED(rc)) {
        puts("deko3d-demo: romfsInit failed");
        return 1;
    }
    nwindowSetDimensions(nwindowGetDefault(), SCENE_W, SCENE_H);
    if (init_graphics() != 0) {
        puts("deko3d-demo: graphics init failed");
        shutdown_graphics();
        romfsExit();
        return 1;
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        frame_render();
    }
    shutdown_graphics();
    romfsExit();
    return 0;
}
