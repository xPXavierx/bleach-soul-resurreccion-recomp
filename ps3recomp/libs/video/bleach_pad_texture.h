/* Included by rsx_live_draw.c after the image-transfer helpers. Guest UVs and
 * cache keys stay in the original atlas coordinate system. Only the host
 * texture changes size. The game can batch text, buttons and other sprites
 * from the same sheet in a single draw. */
static ID3D12Resource* ld_prompt_target(ID3D12Resource* original, unsigned width, unsigned height)
{
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    D3D12_HEAP_PROPERTIES heap = {0};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc = {0};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width; desc.Height = height;
    desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    ID3D12Resource* hd = NULL;
    if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &heap, D3D12_HEAP_FLAG_NONE,
        &desc, D3D12_RESOURCE_STATE_RENDER_TARGET, NULL, &IID_ID3D12Resource, (void**)&hd)))
        return NULL;

    /* Copy non-button artwork once, using the normal linear GPU transfer. */
    srv_write(SRV_PROMPT_SOURCE, original);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtv_handle(RTV_PROMPT_ATLAS);
    rsx_rec_drain();
    g.frame->bindings.valid &= ~8u;
    g.dev->lpVtbl->CreateRenderTargetView(g.dev, hd, NULL, rtv);
    const float uv[4] = {0,0,1,1};
    if (!ld_transfer_image(original, SRV_PROMPT_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            hd, rtv, D3D12_RESOURCE_STATE_RENDER_TARGET, format, uv, 0, 0, width, height)) {
        retire_texture(hd); return NULL;
    }
    return hd;
}

#include "bleach_pad_original.h"

static ID3D12Resource* ld_prompt_texture(ID3D12Resource* original, const rsx_dsp_texture* t,
                                        int atlas, int family, u32 remap)
{
    const prompt_sheet* sheet = &prompt_sheets[atlas];
    const int raw = atlas == PROMPT_COMMON;
    if (t->dimension != 2 || t->cubemap || t->mipmaps > 1 ||
        t->width != (u32)sheet->width ||
        (size_t)t->width * t->height * (raw ? 4u : 1u) != sheet->bytes)
        return NULL;

    if (family == PROMPT_PS || family == PROMPT_KEYBOARD) {
        unsigned k = (t->format & TEX_FMT_UNNORM) ? 1 : (unsigned)fmax(2, ceil(g.resolution.scale));
        ID3D12Resource* hd = ld_original_prompts(original, t, atlas, family, k);
        return hd || k == 1 ? hd : ld_original_prompts(original, t, atlas, family, 1);
    }
    if (t->format & TEX_FMT_UNNORM) return NULL;
    const unsigned scale = (unsigned)fmax(2, ceil(g.resolution.scale));
    const unsigned width = t->width * scale, height = t->height * scale;
    const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    /* Each glyph gets a placed footprint in the current frame's upload ring.
     * Reserve the complete set before referencing any of it on the GPU. */
    struct { unsigned offset, pitch; } tiles[sizeof(prompt_common_cells)/sizeof(*prompt_common_cells)];
    if (sheet->count > sizeof(tiles)/sizeof(*tiles)) return NULL;
    unsigned cursor = g.frame->upload_used;
    size_t max_pixels = 0;
    for (size_t i = 0; i < sheet->count; ++i) {
        const prompt_cell* c = &sheet->cells[i];
        int glyph_h, crop_y;
        prompt_crop(atlas, i, c, &glyph_h, &crop_y);
        size_t pixels = (size_t)c->w * glyph_h * scale * scale;
        if (pixels > max_pixels) max_pixels = pixels;
        tiles[i].offset = (cursor + 511u) & ~511u;
        tiles[i].pitch = (c->w * scale * 4u + 255u) & ~255u;
        cursor = tiles[i].offset + tiles[i].pitch * c->h * scale;
    }
    if (cursor > UPLOAD_SIZE) return NULL;

    uint8_t map[16], inverse[16];
    pad_parse_map(getenv("PAD_BUTTON_MAP"), map);
    for (int i = 0; i < 16; ++i) inverse[map[i]] = (uint8_t)i;
    uint8_t* rgba = malloc(4 * max_pixels);
    if (!rgba) return NULL;
    for (size_t i = 0; i < sheet->count; ++i) {
        const prompt_cell* c = &sheet->cells[i];
        int glyph_h, crop_y;
        prompt_crop(atlas, i, c, &glyph_h, &crop_y);
        unsigned w = c->w * scale;
        if (!prompt_cell_glyph(family, c, inverse, w, glyph_h * scale, scale, rgba)) {
            free(rgba); return NULL;
        }
        for (unsigned y = 0; y < c->h * scale; ++y) {
            uint8_t* row = g.frame->upload_mapped + tiles[i].offset + y * tiles[i].pitch;
            unsigned offset = (crop_y * scale + y) * w;
            const uint8_t* pixels = rgba + 4 * offset;
            if (!raw || remap == 0xAAE4) {
                memcpy(row,pixels,4*w);
            } else for (unsigned x=0;x<w;++x) {
                const uint8_t* p=pixels+4*x;
                const uint8_t argb[4]={p[3],p[0],p[1],p[2]};
                for (unsigned k=0;k<4;++k) row[4*x+k]=remap_comp(argb,remap,(k+1)&3);
            }
        }
    }
    free(rgba);

    ID3D12Resource* hd = ld_prompt_target(original, width, height);
    if (!hd) return NULL;
    D3D12_RESOURCE_BARRIER barrier = {0};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = hd;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    rsx_rec_ResourceBarrier(g.frame, 1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst = {0}, src = {0};
    dst.pResource = hd; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.pResource = g.frame->upload; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint.Footprint.Format = format;
    src.PlacedFootprint.Footprint.Depth = 1;
    for (size_t i = 0; i < sheet->count; ++i) {
        const prompt_cell* c = &sheet->cells[i];
        src.PlacedFootprint.Offset = tiles[i].offset;
        src.PlacedFootprint.Footprint.RowPitch = tiles[i].pitch;
        src.PlacedFootprint.Footprint.Width = c->w * scale;
        src.PlacedFootprint.Footprint.Height = c->h * scale;
        rsx_rec_CopyTextureRegion(g.frame, &dst, c->x*scale, c->y*scale, 0, &src, NULL);
    }
    g.frame->upload_used = cursor;
    ld_profile_note_ring_highwater();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    rsx_rec_ResourceBarrier(g.frame, 1, &barrier);
    if (getenv("BLEACH_PAD_ICON_TRACE"))
        fprintf(stderr,"[pad-icons] atlas=%d layout=%d %ux%u -> %ux%u RGBA\n",
                atlas,family,t->width,t->height,width,height);
    return hd;
}
