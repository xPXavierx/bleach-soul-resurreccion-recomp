/* Reconstruct just the PlayStation cells at display density. The rest of the
 * atlas keeps the same transfer as the Xbox and Nintendo paths. */
static const prompt_cell* prompt_original_cell(int atlas, int action)
{
    const prompt_sheet* s = &prompt_sheets[atlas];
    for (size_t i = 0; i < s->count; ++i)
        if (s->cells[i].action == action) return &s->cells[i];
    return NULL;
}

/* Menus such as the shoulder-button tabs do not contain every possible donor.
 * Read the common sheet from the player's mounted BLUS30769 dump in that case.
 * BOOTTEX.SPK has seven resources; the seventh contains this one GTF image. */
static ID3D12Resource* ld_common_prompt_source(void)
{
    const char* root = getenv("PS3_VFS_ROOT");
    char path[2048];
    if (!root || (unsigned)snprintf(path, sizeof(path), "%s/PS3_GAME/USRDIR/SPK/BOOTTEX.SPK", root) >= sizeof(path))
        return NULL;
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    u8 header[32], image[24];
    const size_t size = 256u * 256u * 4u;
    u8* pixels = NULL;
    u8* rgba = NULL;
    ID3D12Resource* texture = NULL;
    if (fread(header, 1, sizeof(header), f) != sizeof(header)) goto done;
    u32 resource = ((u32)header[24]<<24) | ((u32)header[25]<<16) | ((u32)header[26]<<8) | header[27];
    if (resource > 32u*1024u*1024u) goto done;
    long payload = 32L + (long)resource + 32L;
    if (fseek(f, payload, SEEK_SET) || fread(image, 1, sizeof(image), f) != sizeof(image)) goto done;
    u32 offset = ((u32)image[16]<<24) | ((u32)image[17]<<16) | ((u32)image[18]<<8) | image[19];
    if (offset > 65536 || fseek(f, payload + (long)offset, SEEK_SET)) goto done;
    pixels = malloc(size);
    if (!pixels || fread(pixels, 1, size, f) != size) goto done;
    u64 hash = 1469598103934665603ull;
    for (size_t i=0; i<size; i+=8) {
        u64 word; memcpy(&word,pixels+i,8);
        hash=(hash^word)*1099511628211ull;
    }
    if (prompt_atlas_id(hash)!=PROMPT_COMMON) goto done;
    rgba = malloc(size);
    if (!rgba) goto done;
    for (u32 y=0; y<256; ++y) for (u32 x=0; x<256; ++x)
        decode_texel(TEX_FMT_A8R8G8B8, pixels+4*morton_index(x,y,8,8), 0xAAE4, rgba+4*(256*y+x));
    texture = create_texture_rgba(rgba,256,256);
done:
    free(rgba); free(pixels); fclose(f);
    return texture;
}

static ID3D12Resource* ld_original_prompts(ID3D12Resource* original, const rsx_dsp_texture* t,
                                           int atlas, int family, unsigned scale)
{
    u8 map[16], inverse[16];
    int custom = pad_parse_map(family == PROMPT_KEYBOARD ? NULL : getenv("PAD_BUTTON_MAP"),map);
    for (int i=0;i<16;++i) inverse[map[i]]=(u8)i;
    const prompt_sheet* sheet=&prompt_sheets[atlas];
    ID3D12Resource* target=ld_prompt_target(original,t->width*scale,t->height*scale);
    if (!target) return NULL;
    ID3D12Resource* common=NULL;
    int changed=0;
    for (size_t i=0; i<sheet->count; ++i) {
        const prompt_cell* dst=&sheet->cells[i];
        int action=dst->action, pair[2]={action,0}, n=1;
        int swap=0;
        if (custom && (action==18 || action==19)) {
            int first=action==18 ? 7 : 4, second=action==18 ? 5 : 6;
            swap=inverse[first]!=first || inverse[second]!=second;
            if (swap) { pair[0]=inverse[first]; pair[1]=inverse[second]; n=2; }
        } else if (custom && action<16) {
            pair[0]=inverse[action];
            swap=pair[0]!=action;
        }
        int logical_h=dst->h, crop_y=0;
        if (swap) prompt_crop(atlas,i,dst,&logical_h,&crop_y);
        for (int part=0; part<n; ++part) {
            // Preserve each authored variation unless this action was rebound.
            const prompt_cell* src=dst;
            if (swap) src=atlas==PROMPT_MOVES ? NULL : prompt_original_cell(atlas,pair[part]);
            ID3D12Resource* tex=original;
            u32 slot=SRV_PROMPT_SOURCE;
            float sw=(float)t->width, sh=(float)t->height;
            if (!src) {
                src=prompt_original_cell(PROMPT_COMMON,pair[part]);
                if (!src) goto fail;
                if (!common) {
                    common=ld_common_prompt_source();
                    if (!common) goto fail;
                    srv_write(SRV_PROMPT_COMMON,common);
                }
                tex=common; slot=SRV_PROMPT_COMMON; sw=sh=256;
            }
            int left=dst->w*part/n, right=dst->w*(part+1)/n;
            float dw=(float)(right-left);
            float fit=fminf(dw/src->w,(float)logical_h/src->h);
            float x=src->x+(src->w-dw/fit)*.5f;
            float y=src->y+(src->h-logical_h/fit)*.5f+crop_y/fit;
            const float uv[]={x/sw,y/sh,(x+dw/fit)/sw,(y+dst->h/fit)/sh};
            const float bounds[]={src->x/sw,src->y/sh,(src->x+src->w)/sw,(src->y+src->h)/sh};
            if (!ld_transfer_image_filtered(tex,slot,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                target,rtv_handle(RTV_PROMPT_ATLAS),D3D12_RESOURCE_STATE_RENDER_TARGET,
                DXGI_FORMAT_R8G8B8A8_UNORM,uv,(dst->x+left)*scale,dst->y*scale,
                (right-left)*scale,dst->h*scale,bounds)) goto fail;
        }
        changed+=swap;
    }
    if (common) retire_texture(common);
    D3D12_RESOURCE_BARRIER b={0};
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource=target;
    b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore=D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    rsx_rec_ResourceBarrier(g.frame,1,&b);
    if (getenv("BLEACH_PAD_ICON_TRACE"))
        fprintf(stderr,"[pad-icons] original atlas=%d scale=%u remapped=%d %ux%u\n",
            atlas,scale,changed,t->width*scale,t->height*scale);
    return target;
fail:
    if (common) retire_texture(common);
    retire_texture(target);
    return NULL;
}
