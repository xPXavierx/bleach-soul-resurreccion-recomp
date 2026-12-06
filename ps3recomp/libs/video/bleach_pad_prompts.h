/* Bleach BLUS30769. Hashes identify the original GTF level using the renderer's
 * existing content hash. Generate only button artwork, on a private upload copy.
 * No assets from the disc or changes to guest memory are required. */
#ifndef BLEACH_PAD_PROMPTS_H
#define BLEACH_PAD_PROMPTS_H
#include <wchar.h>
extern volatile LONG g_pad_hardware_port0;
#include <math.h>
#include "../input/pad_button_map.h"

enum prompt_family { PROMPT_PS, PROMPT_XBOX, PROMPT_NINTENDO, PROMPT_KEYBOARD };
enum prompt_atlas { PROMPT_NONE, PROMPT_COMMON, PROMPT_BATTLE, PROMPT_TABS, PROMPT_TITLE, PROMPT_MOVES,
                    PROMPT_IGNITION, PROMPT_STICK_HINT, PROMPT_RANKING, PROMPT_ATLAS_COUNT };
typedef struct { int x, y, w, h, action, pressed; } prompt_cell;

static int prompt_atlas_id(uint64_t hash)
{
    switch (hash) {
    case 0x62dce6620dd280ffULL: return PROMPT_COMMON;
    case 0x51a397e2ce36db40ULL: return PROMPT_BATTLE;
    case 0x58ebf4b195f8ee7cULL: return PROMPT_TABS;
    case 0xf9a096497eea0807ULL: return PROMPT_TITLE;
    case 0x113a6b9c61e0f25bULL: return PROMPT_MOVES;
    case 0x34c10e40cb70ed98ULL: return PROMPT_IGNITION;
    case 0xae40422c4e11ac22ULL: return PROMPT_STICK_HINT;
    case 0xdfc70e27d0319072ULL: return PROMPT_RANKING;
    default: return PROMPT_NONE;
    }
}

static int prompt_detect_family(void)
{
    if (!InterlockedCompareExchange(&g_pad_hardware_port0,0,0)) return PROMPT_KEYBOARD;
    /* Steam Input and other bridges can expose a virtual Xbox pad. Only infer
     * a different layout when the attached gamepad HID vendors agree. */
    UINT count = 0;
    if (GetRawInputDeviceList(NULL, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || !count || count > 1024)
        return PROMPT_XBOX;
    RAWINPUTDEVICELIST* devices = malloc(count * sizeof(*devices));
    if (!devices) return PROMPT_XBOX;
    UINT n = GetRawInputDeviceList(devices, &count, sizeof(*devices));
    int sony = 0, nintendo = 0;
    for (UINT j = 0; n != (UINT)-1 && j < n; ++j) {
        if (devices[j].dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info = {0};
        UINT size = info.cbSize = sizeof(info);
        if (GetRawInputDeviceInfoW(devices[j].hDevice, RIDI_DEVICEINFO, &info, &size) == (UINT)-1 ||
            info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;
        sony |= info.hid.dwVendorId == 0x054c;
        nintendo |= info.hid.dwVendorId == 0x057e;
    }
    free(devices);
    if (sony != nintendo) return sony ? PROMPT_PS : PROMPT_NINTENDO;
    return PROMPT_XBOX;
}

static int prompt_family_now(unsigned frame)
{
    static int manual = -2, detected = PROMPT_PS;
    static unsigned checked_frame = ~0u;
    static ULONGLONG next_check;
    if (manual == -2) {
        const char* s = getenv("BLEACH_PAD_ICONS");
        manual = -1;
        if (s && !strcmp(s,"playstation")) manual = PROMPT_PS;
        else if (s && !strcmp(s,"xbox")) manual = PROMPT_XBOX;
        else if (s && !strcmp(s,"nintendo")) manual = PROMPT_NINTENDO;
    }
    if (manual >= 0) return manual;
    if (checked_frame != frame) {
        checked_frame = frame;
        ULONGLONG now = GetTickCount64();
        if (now >= next_check) { detected = prompt_detect_family(); next_check = now + 1000; }
    }
    return detected;
}

/* 16..19 are unremapped stick directions and multi-direction D-pad prompts. */
static const wchar_t* const prompt_names[3][20] = {
    { L"SEL",L"L3",L"R3",L"START",L"\u2191",L"\u2192",L"\u2193",L"\u2190",L"L2",L"R2",L"L1",L"R1",L"\u25b3",L"\u25cb",L"\u00d7",L"\u25a1",L"L",L"R",L"\u2194",L"\u2195" },
    { L"View",L"LS",L"RS",L"Menu",L"\u2191",L"\u2192",L"\u2193",L"\u2190",L"LT",L"RT",L"LB",L"RB",L"Y",L"B",L"A",L"X",L"LS",L"RS",L"\u2194",L"\u2195" },
    { L"\u2212",L"LS",L"RS",L"+",L"\u2191",L"\u2192",L"\u2193",L"\u2190",L"ZL",L"ZR",L"L",L"R",L"X",L"A",L"B",L"Y",L"LS",L"RS",L"\u2194",L"\u2195" }
};

/* Draw a button from its physical slot, independently of the atlas cell it
 * was assigned to. The dark cap and metal bevel stay neutral under colored ink. */
static float prompt_clamp(float x) { return fminf(1.f, fmaxf(0.f, x)); }

static uint32_t prompt_ink(int family, int button)
{
    static const uint32_t xbox[] = { 0xffcf44, 0xf45249, 0x81d453, 0x5e9aff };
    return family==PROMPT_XBOX && button>=12 && button<=15 ? xbox[button-12] : 0xf3f3f3;
}

/* Signed distances in units of cap radius, positive inside the mark. */
static float prompt_box(float x,float y,float hw,float hh)
{
    float u=fabsf(x)-hw, v=fabsf(y)-hh;
    return -hypotf(fmaxf(u,0),fmaxf(v,0))-fminf(fmaxf(u,v),0);
}

static float prompt_mark(int family,int button,float x,float y)
{
    if (family==PROMPT_NINTENDO) {
        float bar=prompt_box(x,y,.49f,.096f);
        return button==3 ? fmaxf(bar,prompt_box(x,y,.096f,.49f)) : bar;
    }
    if (button==3)
        return prompt_box(x,fminf(fabsf(y),fabsf(fabsf(y)-.315f)),.49f,.061f);
    /* View: the front window hides the lower-right part of the rear frame. */
    float front=prompt_box(x-.14f,y-.13f,.32f,.255f);
    float back=prompt_box(x+.14f,y+.13f,.32f,.255f);
    return fmaxf(.058f-fabsf(front),fminf(.058f-fabsf(back),-front-.09f));
}

static void prompt_direction(uint8_t* out,float x,float y,float radius,int family,int button)
{
    float u=fabsf(x), v=fabsf(y), along=fmaxf(u,v), across=fminf(u,v);
    int side=v>=u ? (y<0 ? 4 : 6) : (x<0 ? 7 : 5);
    int lit=side==button || (button==18 && (side==5 || side==7)) || (button==19 && (side==4 || side==6));
    /* The Series pad has a faceted dish. Switch Pro uses a continuous cross
     * with a directional notch on each arm. Gold follows the original HUD. */
    float edge=family==PROMPT_XBOX ? fminf(.96f-along,1.28f*.7071f-(u+v)*.7071f)
                                  : fminf(.96f-along,.34f-across);
    float arm=prompt_clamp((.36f-across)*radius+.5f);
    float light=lit ? arm*prompt_clamp((along-.29f)*radius+.5f) : 0;
    float facet=prompt_clamp((along-across)*2.3f);
    float face=26.f+21.f*facet-9.f*y+8.f*along;
    float rim=prompt_clamp(1.f-fabsf(edge-.07f)/.07f);
    face+=rim*(80.f-30.f*y-18.f*x);
    float notch=prompt_clamp((.055f-fabsf(along-(.76f-.7f*across)))*radius+.5f)
                *prompt_clamp((.17f-across)*radius+.5f);
    for (int k=0;k<3;k++) {
        float ink=k==0 ? 242.f : k==1 ? 193.f : 41.f;
        float tone=face+(ink-face)*light;
        out[k]=(uint8_t)(tone+((light>.5f ? .42f*tone : tone+49.f)-tone)*notch);
    }
    out[3]=(uint8_t)(255.f*prompt_clamp(edge*radius+.5f));
}

static float prompt_oval(float x,float y,float rx,float ry)
{
    return (1.f-hypotf(x/rx,y/ry))*fminf(rx,ry);
}

/* Draw a raised cap, its shaft and socket in side view, as in BOOTTEX.
 * In the second press frame the shaft retracts and three gold marks appear. */
static void prompt_stick(uint8_t* p,float x,float y,float r,int family,int id,float legend)
{
    int down=id>=20, click=id==1 || id==2;
    float cy=down ? .09f : click ? -.17f : -.28f;
    float socket=prompt_oval(x,y-.62f,.59f,.27f);
    float stem=prompt_box(x,y-.31f,.25f,.34f);
    float wall=prompt_oval(x,y-cy-.14f,.87f,.53f);
    float face=prompt_oval(x,y-cy,.87f,.55f);
    float edge=fmaxf(fmaxf(socket,stem),fmaxf(wall,face));
    float tone=38.f+51.f*prompt_clamp(socket*10.f)-31.f*prompt_clamp(socket*5.f);
    float shaft=54.f+55.f*prompt_clamp(1.f-fabsf(x+.09f)*5.f);
    tone+=(shaft-tone)*prompt_clamp(stem*r+.5f);
    float side=27.f+40.f*prompt_clamp(wall*12.f)-19.f*x;
    tone+=(side-tone)*prompt_clamp(wall*r+.5f);
    float ny=(y-cy)/.55f;
    float ridge=prompt_clamp(1.f-fabsf(face-.065f)/.052f);
    float upper=prompt_clamp((-.10f-.17f*x-ny)*5.f);
    float cap=18.f+19.f*upper+18.f*prompt_clamp(ny)+ridge*(97.f-36.f*ny-21.f*x);
    if (family==PROMPT_XBOX)
        cap+=18.f*prompt_clamp(1.f-fabsf(face-.16f)/.030f);
    tone+=(cap-tone)*prompt_clamp(face*r+.5f);
    tone+=(245.f-tone)*legend;
    float mark=-2.f;
    if (down || click) {
        float offset=down ? -.73f : -.89f;
        mark=prompt_box(x,y-offset,.048f,down ? .19f : .08f);
        if (down) {
            float u=fabsf(x)-.34f,v=y-offset-.044f;
            mark=fmaxf(mark,prompt_box(u*.90f+v*.43f,v*.90f-u*.43f,.048f,.16f));
        }
    }
    float gold=prompt_clamp(mark*r+.5f);
    p[0]=(uint8_t)(tone+(252.f-tone)*gold);
    p[1]=(uint8_t)(tone+(196.f-tone)*gold);
    p[2]=(uint8_t)(tone+(45.f-tone)*gold);
    p[3]=(uint8_t)(255.f*prompt_clamp(fmaxf(edge,mark)*r+.5f));
}

static int prompt_glyph(int family,int button,int w,int h,unsigned density,uint8_t* rgba)
{
    int dpad=(button>=4 && button<=7) || button==18 || button==19;
    int shoulder=button>=8 && button<=11;
    int system=button==0 || button==3;
    int stick=button==1 || button==2 || button==16 || button==17 || button==20 || button==21;
    const wchar_t* label=prompt_names[family][button>=20 ? button-19 : button];
    if (stick && family==PROMPT_NINTENDO)
        label=button==1 || button==16 || button==20 ? L"L" : L"R";
    float aspect=shoulder ? (button<10 ? 1.50f : 1.92f) : 1.f;
    float height=fminf((float)h,(float)w/aspect), width=height*aspect;
    float radius=fmaxf(.5f,(height-.5f*density)*.5f);
    float mx=(w-1)*.5f, my=(h-1)*.5f;
    if (dpad || system) {
        for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
            uint8_t* p=rgba+4*(y*w+x);
            float nx=(x-mx)/radius, ny=(y-my)/radius;
            if (dpad) { prompt_direction(p,nx,ny,radius,family,button); continue; }
            float edge=1.f-hypotf(nx,ny);
            float ridge=prompt_clamp(1.f-fabsf(edge-.084f)/.07f);
            float sheen=prompt_clamp((-.10f-.20f*nx-ny)*6.f);
            float cap=16.f+26.f*sheen+ridge*(112.f-30.f*ny-24.f*nx);
            float mark=prompt_clamp(prompt_mark(family,button,nx,ny)*radius+.5f);
            p[0]=p[1]=p[2]=(uint8_t)(cap+(247.f-cap)*mark);
            p[3]=(uint8_t)(255.f*prompt_clamp(edge*radius+.5f));
        }
        return 1;
    }
    /* Leave a margin around the line box and center the visible outline. */
    const int scale=density==1 ? 3 : 2, W=w*scale, H=h*scale;
    const int pad=H/2+2, stride=W+2*pad, rows=H+2*pad;
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=stride; info.bmiHeader.biHeight=-rows;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(NULL);
    if (!dc) return 0;
    uint32_t* bits=NULL;
    HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    if (!bmp) { DeleteDC(dc); return 0; }
    HGDIOBJ oldbmp=SelectObject(dc,bmp);
    memset(bits,0,(size_t)stride*rows*4);
    int em=(int)(height*scale*(stick ? .43f : .68f));
    HFONT font=NULL; HGDIOBJ oldfont=NULL;
    for (;;) {
        font=CreateFontW(-em,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,stick ? L"Georgia" : L"Segoe UI");
        if (!font) break;
        oldfont=SelectObject(dc,font);
        SIZE size={0}; GetTextExtentPoint32W(dc,label,(int)wcslen(label),&size);
        float room=width*scale*(stick ? .65f : shoulder ? .64f : .72f);
        if (size.cx<=room || em<=6) break;
        SelectObject(dc,oldfont); DeleteObject(font);
        em=(int)fmaxf(6.f,em*room/size.cx);
    }
    int drawn=0;
    if (font) {
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(255,255,255));
        RECT rect={pad,pad,pad+W,pad+H};
        DrawTextW(dc,label,-1,&rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_NOCLIP);
        GdiFlush();
        int left=stride,top=rows,right=-1,bottom=-1;
        for (int y=0;y<rows;++y) for (int x=0;x<stride;++x) {
            if ((bits[y*stride+x]&255)<128) continue;
            if (x<left) left=x;
            if (x>right) right=x;
            if (y<top) top=y;
            if (y>bottom) bottom=y;
        }
        int sx=left-(W-(right-left+1))/2, sy=top-(H-(bottom-top+1))/2;
        if (stick) {
            float center=button>=20 ? .09f : button==1 || button==2 ? -.17f : -.28f;
            sy-=(int)lroundf(center*radius*scale);
        }
        drawn=right>=left && bottom>=top && sx>=0 && sy>=0 && sx+W<=stride && sy+H<=rows;
        uint32_t ink=prompt_ink(family,button);
        /* A shoulder key has flatter corners than a face button. The upper
         * reflection crosses the cap diagonally, below a narrow metal lip. */
        float corner=shoulder ? .58f*radius : radius;
        float hw=radius+(width-height)*.5f;
        for (int y=0;drawn && y<h;++y) for (int x=0;x<w;++x) {
            unsigned sum=0;
            for (int yy=0;yy<scale;++yy) for (int xx=0;xx<scale;++xx)
                sum+=bits[(sy+scale*y+yy)*stride+sx+scale*x+xx]&255;
            float coverage=sum/(255.f*scale*scale);
            uint8_t* pixel=rgba+4*(y*w+x);
            if (stick) {
                prompt_stick(pixel,(x-mx)/radius,(y-my)/radius,radius,family,button,coverage);
                continue;
            }
            float nx=(x-mx)/hw, ny=(y-my)/radius;
            /* Taper the trigger towards its foot. Mirror the bumper slope
             * across left/right shoulders like the printed physical keys. */
            float flank=(button==8 || button==10) ? -nx : nx;
            float narrowing=shoulder && button<10 ? radius*.17f*(ny+1.f) : 0;
            float shiftedY=y-my+(shoulder ? .12f*radius*flank : 0);
            float dx=fabsf(x-mx)-(hw-corner-narrowing), dy=fabsf(shiftedY)-(radius*(shoulder ? .89f : 1.f)-corner);
            float edge=corner-(hypotf(fmaxf(dx,0),fmaxf(dy,0))+fminf(fmaxf(dx,dy),0));
            float depth=edge/radius;
            float reflect=prompt_clamp((.02f-.16f*nx-ny)*12.f);
            float lower=prompt_clamp((ny-.28f)*1.85f);
            float cap=13.f+reflect*(26.f-13.f*ny)+26.f*lower*(1.f-.65f*fabsf(nx));
            float metal=84.f-38.f*ny-21.f*nx;
            float bevel=prompt_clamp(1.f-fabsf(depth-.081f)/.065f);
            float seam=prompt_clamp((depth-.12f)/.06f);
            float bg=7.f+metal*bevel+(cap-7.f)*seam;
            for (int k=0;k<3;++k) {
                float channel=(float)((ink>>(16-8*k))&255);
                pixel[k]=(uint8_t)(bg+(channel-bg)*coverage+.5f);
            }
            pixel[3]=(uint8_t)(255.f*prompt_clamp(edge+.5f)+.5f);
        }
        SelectObject(dc,oldfont); DeleteObject(font);
    }
    SelectObject(dc,oldbmp); DeleteObject(bmp); DeleteDC(dc);
    return drawn;
}

/* For remapped direction pairs draw both physical symbols, including
 * system buttons. The second authored stick cell is the compressed frame. */
static int prompt_cell_glyph(int family,const prompt_cell* c,const uint8_t inverse[16],
                             int w,int h,unsigned density,uint8_t* rgba)
{
    int action=c->action, button=action<16 ? inverse[action] : action;
    if (action==18 || action==19) {
        int a=action==18 ? 7 : 4, b=action==18 ? 5 : 6;
        if (inverse[a]!=a || inverse[b]!=b) {
            int left=w/2, right=w-left;
            uint8_t* half=malloc((size_t)right*h*4);
            if (!half) return 0;
            for (int part=0;part<2;part++) {
                int width=part ? right : left;
                if (!prompt_glyph(family,inverse[part ? b : a],width,h,density,half)) {
                    free(half); return 0;
                }
                for (int y=0;y<h;y++)
                    memcpy(rgba+4*(y*w+(part ? left : 0)),half+4*y*width,4*width);
            }
            free(half); return 1;
        }
    }
    if (c->pressed && (button==1 || button==2))
        button+=19;
    return prompt_glyph(family,button,w,h,density,rgba);
}

/* Four-color BC3 fallback. Choose endpoints per block so the neutral bevel
 * and the colored legend can coexist on the ordinary RSX-sized texture. */
static unsigned prompt_565(const uint8_t* p)
{
    return ((p[0]>>3)<<11)|((p[1]>>2)<<5)|(p[2]>>3);
}
static void prompt_bc3(uint8_t* block, const uint8_t* rgba, int stride)
{
    uint8_t pixels[16][4];
    for (int i=0;i<16;++i) memcpy(pixels[i],rgba+4*((i/4)*stride+i%4),4);
    int a=0,b=0,farthest=-1;
    for (int i=0;i<16;++i) for (int j=i+1;j<16;++j) {
        int dist=0;
        for (int k=0;k<3;++k) { int d=pixels[i][k]-pixels[j][k]; dist+=d*d; }
        if (dist>farthest) { a=i; b=j; farthest=dist; }
    }
    uint16_t endpoints[2]={(uint16_t)prompt_565(pixels[a]),(uint16_t)prompt_565(pixels[b])};
    uint8_t palette[4][3];
    for (int i=0;i<2;++i) {
        unsigned v=endpoints[i];
        palette[i][0]=(v>>11)*255/31; palette[i][1]=(v>>5&63)*255/63; palette[i][2]=(v&31)*255/31;
    }
    for (int k=0;k<3;++k) {
        palette[2][k]=(2*palette[0][k]+palette[1][k])/3;
        palette[3][k]=(palette[0][k]+2*palette[1][k])/3;
    }
    const uint8_t aidx[8]={1,7,6,5,4,3,2,0};
    uint64_t abits=0; uint32_t cbits=0;
    for (int i=0;i<16;++i) {
        unsigned best=0,err=~0u;
        for (int j=0;j<4;++j) {
            unsigned dist=0;
            for (int k=0;k<3;++k) { int d=pixels[i][k]-palette[j][k]; dist+=d*d; }
            if (dist<err) { err=dist; best=j; }
        }
        cbits|=best<<(2*i);
        abits|=(uint64_t)aidx[(pixels[i][3]*7+127)/255]<<(3*i);
    }
    block[0]=255; block[1]=0;
    memcpy(block+2,&abits,6); memcpy(block+8,endpoints,4); memcpy(block+12,&cbits,4);
}

static int prompt_paint(uint8_t* dst,int width,int raw,const prompt_cell* c,const uint8_t inverse[16],
                        int glyph_h,int crop_y,int family)
{
    uint8_t rgba[112*52*4];
    if (c->w*glyph_h>(int)sizeof(rgba)/4 || !prompt_cell_glyph(family,c,inverse,c->w,glyph_h,1,rgba)) return 0;
    if (!raw) {
        for (int y=0;y<c->h;y+=4) for (int x=0;x<c->w;x+=4)
            prompt_bc3(dst+16*(((c->y+y)/4)*(width/4)+(c->x+x)/4),
                       rgba+4*((y+crop_y)*c->w+x),c->w);
    } else {
        for (int y=0;y<c->h;++y) for (int x=0;x<c->w;++x) {
            unsigned pos=0,sx=c->x+x,sy=c->y+y;
            for (int b=0;b<8;++b) pos|=((sx>>b&1)<<(2*b))|((sy>>b&1)<<(2*b+1));
            uint8_t* px=dst+4*pos;
            const uint8_t* color=rgba+4*((y+crop_y)*c->w+x);
            px[0]=color[3]; memcpy(px+1,color,3);
        }
    }
    return 1;
}

static const prompt_cell prompt_common_cells[] = {
    {0,0,28,28,13,0},{28,0,28,28,12,0},{56,0,28,28,15,0},{84,0,28,28,14,0},
    {112,0,28,28,16,0},{140,0,28,28,17,0},{168,0,28,28,1,0},{196,0,28,28,1,1},
    {224,0,28,28,2,0},{0,28,28,28,2,1},{28,28,28,28,7,0},{56,28,28,28,5,0},
    {84,28,28,28,18,0},{112,28,28,28,4,0},{140,28,28,28,6,0},{168,28,28,28,19,0},
    {0,60,42,22,10,0},{56,60,42,22,11,0},{112,60,42,22,8,0},{168,60,42,22,9,0},
    {0,84,50,28,0,0},{56,84,50,28,3,0}
};
static const prompt_cell prompt_battle_cells[] = {{0,556,52,52,12,0},{52,556,52,52,15,0},{104,556,52,52,14,0},{156,556,52,52,13,0}};
static const prompt_cell prompt_tabs_cells[] = {{140,28,40,20,10,0},{192,28,40,20,11,0}};
static const prompt_cell prompt_title_cells[] = {{804,8,108,36,3,0},{804,60,108,36,3,0}};
static const prompt_cell prompt_moves_cells[] = {{392,0,32,20,13,0},{12,32,36,32,12,0},{12,68,36,32,13,0},{12,104,36,28,8,0},{12,140,36,28,8,0},{12,208,36,28,12,0},{12,244,36,12,13,0}};
/* BTLCOMMONIMG 8.17 and 8.33 contain their own L2 artwork, separate from
 * the shared shoulder icons. The adjacent highlights are distinct sprites. */
static const prompt_cell prompt_ignition_cells[] = {{8,0,48,32,8,0}};
static const prompt_cell prompt_stick_hint_cells[] = {{72,92,64,32,8,0}};
static const prompt_cell prompt_ranking_cells[] = {
    {396,0,52,28,10,0},{448,0,52,28,11,0},{396,28,52,32,8,0},{448,28,52,32,9,0}
};
typedef struct {
    const prompt_cell* cells;
    size_t count, bytes;
    int width;
} prompt_sheet;
static const prompt_sheet prompt_sheets[] = {
    {NULL,0,0,0},{prompt_common_cells,sizeof prompt_common_cells/sizeof *prompt_common_cells,256*256*4,256},
    {prompt_battle_cells,4,1024*1024,1024},{prompt_tabs_cells,2,512*64,512},{prompt_title_cells,2,1024*512,1024},
    {prompt_moves_cells,7,512*256,512},
    {prompt_ignition_cells,1,128*128,128},{prompt_stick_hint_cells,1,256*128*4,256},
    {prompt_ranking_cells,4,512*128,512}
};

static int prompt_is_argb(int atlas) { return atlas==PROMPT_COMMON || atlas==PROMPT_STICK_HINT; }

static void prompt_crop(int atlas, size_t i, const prompt_cell* c, int* height, int* top)
{
    int wrapped = atlas == PROMPT_MOVES && (i == 0 || i == 6);
    *height = wrapped ? 32 : c->h;
    *top = wrapped && i == 0 ? 12 : 0;
}

static uint8_t* prompt_source(int atlas, int family, const uint8_t* src, size_t span)
{
    if (family==PROMPT_PS || family==PROMPT_KEYBOARD || !src || atlas<=0 || atlas>=PROMPT_ATLAS_COUNT || span!=prompt_sheets[atlas].bytes) return NULL;
    uint8_t map[16], inverse[16];
    pad_parse_map(getenv("PAD_BUTTON_MAP"),map);
    for (int i=0;i<16;++i) inverse[map[i]]=(uint8_t)i;
    uint8_t* copy=NULL;
    for (size_t i=0;i<prompt_sheets[atlas].count;++i) {
        const prompt_cell* c=&prompt_sheets[atlas].cells[i];
        if (!copy) { copy=malloc(span); if (!copy) return NULL; memcpy(copy,src,span); }
        /* The last Circle on the move sheet wraps into its top row. */
        int glyph_h, crop_y;
        prompt_crop(atlas, i, c, &glyph_h, &crop_y);
        if (!prompt_paint(copy,prompt_sheets[atlas].width,prompt_is_argb(atlas),c,inverse,glyph_h,crop_y,family)) {
            free(copy); return NULL;
        }
    }
    return copy;
}
#endif
