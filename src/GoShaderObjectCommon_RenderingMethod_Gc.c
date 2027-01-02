// GoShaderObjectCommon_RenderingMethod_Gc.c: how the shader objects' dynamic meshes are sent to the GX:
// the vertex format they are drawn in, and the GX primitive for each kind of draw.

#include "shaderdata.h"

u32 gDynRenderGXPrimitives[4] = {GX_TRIANGLESTRIP, GX_TRIANGLEFAN, 0, GX_LINESTRIP};

// Vertex format 2: a position, a color and a texture coordinate.
void SD_InitVertexFormat(void) {
    GXSetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GXSetVtxAttrFmt(GX_VTXFMT2, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

void SD_ShutdownVertexFormat_Empty(void) {
}
