#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <cstring>
#include <shellapi.h>
#include <psapi.h>
#include <d2d1_1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <objbase.h>
#include <commctrl.h>
#include <algorithm>
#include <array>
#include <iterator>
#include <cstdint>
#include <cwchar>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>

struct Settings { uint32_t tray, autostart, modifiers, key, paste; };
extern "C" {
    void remoji_init();
    const uint8_t* remoji_font_data(uint32_t*);
    void remoji_query(uint32_t, const wchar_t*, uint32_t);
    uint32_t remoji_count();
    uint32_t remoji_catalog_count();
    uint32_t remoji_item(uint32_t,uint32_t,wchar_t*,uint32_t);
    uint32_t remoji_kind(uint32_t);
    bool remoji_pinned(uint32_t);
    bool remoji_record(uint32_t,bool);
    Settings remoji_get_settings();
    bool remoji_set_settings(Settings);
    uint32_t remoji_settings_path(wchar_t*,uint32_t);
}
namespace {
constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT WM_REOPEN = WM_APP + 2;
constexpr UINT_PTR EMOJI_FILL_TIMER=71;
constexpr UINT ATLAS_COLS=8, ATLAS_ROWS=16, ATLAS_CAPACITY=ATLAS_COLS*ATLAS_ROWS;
constexpr float TILE_WIDTH=56.f,TILE_HEIGHT=40.f;
constexpr double QUIET_MS=75., BATCH_BUDGET_MS=12.;
constexpr UINT MAX_BATCH=4;
constexpr int HK_CUSTOM=1, HK_WIN_DOT=2, HK_EMOJI_KEY=3;
constexpr UINT MOD_MASK=MOD_ALT|MOD_CONTROL|MOD_SHIFT|MOD_WIN;
constexpr float WIDTH=524, HEIGHT=407, GRID_TOP=88, GRID_BOTTOM=341;
constexpr float TAB_TOP=55, TAB_BOTTOM=85;
constexpr float GRID_LEFT=10, GRID_RIGHT=WIDTH-32;
constexpr float SCROLL_X=WIDTH-28, SCROLL_WIDTH=18, SCROLL_BUTTON=18;
constexpr wchar_t CLASS_NAME[]=L"REmoji.Native.1";
constexpr wchar_t RUN_NAME[]=L"REmoji";
constexpr wchar_t RUN_PATH[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
HWND window=nullptr, edit=nullptr, target=nullptr;
HINSTANCE instance=nullptr;
HICON app_icon=nullptr;
UINT taskbar_created=0;
Settings settings{};
bool shown=false, menu_active=false, capture=false, tray_added=false, changing=false;
bool custom_registered=false, dot_registered=false, emoji_registered=false;
UINT tab=0, selected=0, offset=0, dpi=96;
UINT result_count=0, edit_dpi=0;
bool scroll_dragging=false;
float scroll_grab=0;
int wheel_remainder=0;
UINT64 view_revision=0;
struct PageCell { wchar_t value[256]{}; UINT kind=0; bool pinned=false; };
std::array<PageCell,40> page_cells{};
UINT64 page_revision=UINT64(-1);
UINT page_offset=0, page_count=0;
UINT64 page_cache_hits=0, page_cache_misses=0;
enum class EmojiMode { Atlas, Monochrome, Direct };
EmojiMode emoji_mode=EmojiMode::Atlas;
bool atlas_failed=false, fill_timer_armed=false, wic_com_initialized=false, release_on_hide=false;
UINT64 view_ready_tick=0, last_view_change=0, open_ready_tick=0;
UINT64 atlas_clock=0, atlas_hits=0, atlas_misses=0, atlas_evictions=0, atlas_tiles=0;
UINT64 atlas_coloured=0, atlas_empty=0, atlas_failures=0, abandoned_views=0, mode_changes=0;
HRESULT atlas_last_error=S_OK;
struct AtlasSlot { wchar_t value[32]{}; UINT64 stamp=0; };
std::array<AtlasSlot,ATLAS_CAPACITY> atlas_slots{};
UINT tile_px_w=0,tile_px_h=0;
IWICImagingFactory* wic_factory=nullptr;
IWICBitmap* emoji_surface=nullptr;
ID2D1RenderTarget* emoji_raster=nullptr;
ID2D1SolidColorBrush* emoji_raster_brush=nullptr;
ID2D1Bitmap* emoji_atlas=nullptr;
UINT64 opens=0, searches=0, inserts=0, pastes=0, copies=0, failures=0, saves_failed=0;
UINT64 init_tick=0, first_draw_tick=0, hide_tick=0, idle_cpu_start=0, idle_sample_ticks=0, idle_cpu_ticks=0;
double init_ms=0;
LARGE_INTEGER frequency{};
HBRUSH edit_brush=nullptr;
HFONT edit_font=nullptr;
ID2D1Factory* d2d=nullptr;
IDWriteFactory* dw=nullptr;
ID2D1HwndRenderTarget* rt=nullptr;
ID2D1SolidColorBrush* brush=nullptr;
IDWriteTextFormat* small_font=nullptr;
IDWriteTextFormat* regular=nullptr;
IDWriteTextFormat* emoji_font=nullptr;
IDWriteTextFormat* kao_font=nullptr;
IDWriteTextFormat* symbol_font=nullptr;
IDWriteTextFormat* title_font=nullptr;
IDWriteFactory5* dw5=nullptr;
IDWriteInMemoryFontFileLoader* font_loader=nullptr;
IDWriteFontCollection1* ui_collection=nullptr;
HANDLE gdi_font=nullptr;
std::wstring ui_family=L"Consolas";
bool load_ui_font(){
    uint32_t size=0;const uint8_t* bytes=remoji_font_data(&size);
    if(!size||FAILED(dw->QueryInterface(__uuidof(IDWriteFactory5),reinterpret_cast<void**>(&dw5))))return false;
    if(FAILED(dw5->CreateInMemoryFontFileLoader(&font_loader)))return false;
    if(FAILED(dw5->RegisterFontFileLoader(font_loader))){font_loader->Release();font_loader=nullptr;return false;}
    IDWriteFontFile* file=nullptr;IDWriteFontSetBuilder1* builder=nullptr;IDWriteFontSet* set=nullptr;
    HRESULT hr=font_loader->CreateInMemoryFontFileReference(dw5,bytes,size,nullptr,&file);
    if(SUCCEEDED(hr))hr=dw5->CreateFontSetBuilder(&builder);
    if(SUCCEEDED(hr))hr=builder->AddFontFile(file);
    if(SUCCEEDED(hr))hr=builder->CreateFontSet(&set);
    if(SUCCEEDED(hr))hr=dw5->CreateFontCollectionFromFontSet(set,&ui_collection);
    if(set)set->Release();if(builder)builder->Release();if(file)file->Release();
    if(FAILED(hr)||!ui_collection||!ui_collection->GetFontFamilyCount())return false;
    IDWriteFontFamily* family=nullptr;IDWriteLocalizedStrings* names=nullptr;
    if(SUCCEEDED(static_cast<IDWriteFontCollection*>(ui_collection)->GetFontFamily(0,&family))&&SUCCEEDED(family->GetFamilyNames(&names))){
        UINT32 len=0;if(SUCCEEDED(names->GetStringLength(0,&len))){
            std::vector<wchar_t> b(len+1);
            if(SUCCEEDED(names->GetString(0,b.data(),len+1)))ui_family=b.data();
        }
    }
    if(names)names->Release();if(family)family->Release();
    DWORD n=0;gdi_font=AddFontMemResourceEx(const_cast<uint8_t*>(bytes),size,nullptr,&n);
    return ui_family!=L"Consolas";
}

template<typename T> void release(T*& p) { if(p){p->Release();p=nullptr;} }
UINT64 tick() { LARGE_INTEGER v{}; QueryPerformanceCounter(&v); return UINT64(v.QuadPart); }
double ms(UINT64 diff) { return 1000.0*double(diff)/double(frequency.QuadPart); }
UINT64 filetime_value(FILETIME f){return (UINT64(f.dwHighDateTime)<<32)|f.dwLowDateTime;}
UINT64 cpu_now() {
    FILETIME a{},b{},c{},d{};
    return GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d)?filetime_value(c)+filetime_value(d):0;
}
// Fixed bounded sample ring: no allocations on the measured path.
struct Samples {
    std::array<double,512> values{};
    size_t pos=0, used=0; UINT64 total=0; double sum=0,minimum=0,maximum=0;
    void add(double v) {
        values[pos]=v;pos=(pos+1)%values.size();used=std::min(used+1,values.size());
        if(!total || v<minimum)minimum=v;
        if(!total || v>maximum)maximum=v;
        ++total;sum+=v;
    }
    void report(std::wostringstream& out,const wchar_t* name) const {
        out<<name<<L": n="<<total;
        if(total) {
            auto sorted=values;
            std::sort(sorted.begin(),sorted.begin()+used);
            size_t p50=(used-1)/2, p95=(95*(used-1)+99)/100;
            out<<L" min="<<minimum<<L" avg="<<sum/double(total)<<L" p50="<<sorted[p50]
               <<L" p95="<<sorted[p95]<<L" max="<<maximum<<L" ms (recent percentiles, n="<<used<<L")";
        }
        out<<L"\r\n";
    }
};
Samples open_latency,paint_latency,search_latency,insert_latency,idle_gap,open_after_long_idle;
double last_idle_ms=0;
Samples paint_first,paint_followup,paint_commands,paint_enddraw,target_creation;
Samples raster_tile_time,raster_batch_time,atlas_creation_time,page_ready,open_ready;
std::array<Samples,5> paint_by_tab;
struct MemorySnapshot {
    bool valid=false;
    double working=0, private_commit=0;
};
MemorySnapshot memory_startup, memory_before_open, memory_after_hide;
MemorySnapshot sample_memory(){
    PROCESS_MEMORY_COUNTERS_EX pm{};pm.cb=sizeof(pm);
    if(!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm),sizeof(pm)))return {};
    constexpr double mib=1024.*1024.;
    return {true,pm.WorkingSetSize/mib,pm.PrivateUsage/mib};
}
void print_memory(std::wostringstream& out,const wchar_t* name,const MemorySnapshot& value){
    if(value.valid)out<<name<<L": WS "<<value.working<<L" MiB | private "<<value.private_commit<<L" MiB\r\n";
}
float scale(){return float(dpi)/96.f;}
int px(float x){return int(x*scale()+0.5f);}
D2D1_COLOR_F color(uint32_t hex) {return D2D1::ColorF(hex);}
void ink(uint32_t c){brush->SetColor(color(c));}
void rect(float x,float y,float w,float h,uint32_t c){
    ink(c);rt->FillRectangle(D2D1::RectF(x,y,x+w,y+h),brush);
}
void line(float x,float y,float x2,float y2,uint32_t c){
    ink(c);rt->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(x2,y2),brush,1.f);
}
void text(const wchar_t* s,IDWriteTextFormat* f,float x,float y,float w,float h,uint32_t c,bool coloured=false){
    if(!s||!f||w<=0||h<=0)return;
    ink(c);
    auto opts=D2D1_DRAW_TEXT_OPTIONS_CLIP;
    if(coloured) opts=static_cast<D2D1_DRAW_TEXT_OPTIONS>(opts|D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    rt->DrawText(s,UINT32(wcslen(s)),f,D2D1::RectF(x,y,x+w,y+h),brush,opts);
}
bool format(IDWriteTextFormat** out,const wchar_t* family,float size,bool centered=false,IDWriteFontCollection* collection=nullptr){
    if(FAILED(dw->CreateTextFormat(family,collection,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL,size,L"en-US",out)))return false;
    (*out)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    (*out)->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if(centered)(*out)->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    return true;
}
bool init_drawing(){
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&d2d)))return false;
    if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&dw))))return false;
    bool custom=load_ui_font();
    auto* coll=custom?ui_collection:nullptr;
    return format(&small_font,ui_family.c_str(),12,false,coll)&&format(&regular,ui_family.c_str(),15,false,coll)&&
      format(&title_font,ui_family.c_str(),17,false,coll)&&format(&emoji_font,L"Segoe UI Emoji",27,true)&&
      format(&kao_font,L"Consolas",15,true)&&format(&symbol_font,L"Segoe UI Symbol",23,true);
}
void cancel_fill(){
    if(fill_timer_armed){KillTimer(window,EMOJI_FILL_TIMER);fill_timer_armed=false;}
}
void atlas_error(HRESULT hr);
void arm_fill(UINT delay=10){
    if(shown&&!capture&&!scroll_dragging&&!menu_active&&!atlas_failed&&emoji_mode==EmojiMode::Atlas&&!fill_timer_armed){
        fill_timer_armed=SetTimer(window,EMOJI_FILL_TIMER,std::max<UINT>(10,delay),nullptr)!=0;
        if(!fill_timer_armed){atlas_error(E_FAIL);InvalidateRect(window,nullptr,FALSE);}
    }
}
void release_atlas(){
    cancel_fill();release(emoji_atlas);release(emoji_raster_brush);
    release(emoji_raster);release(emoji_surface);
    for(auto& slot:atlas_slots)slot.stamp=0;
    tile_px_w=tile_px_h=0;
}
void discard_target(){release_atlas();release(brush);release(rt);}
bool use_atlas(){return emoji_mode==EmojiMode::Atlas&&!atlas_failed;}
const wchar_t* mode_name(){
    if(emoji_mode==EmojiMode::Direct)return L"Direct color";
    if(emoji_mode==EmojiMode::Monochrome)return L"Monochrome";
    return atlas_failed?L"Monochrome (atlas failed)":L"Software raster + bounded color atlas";
}
void atlas_error(HRESULT hr){
    atlas_last_error=hr;++atlas_failures;atlas_failed=true;release_atlas();
}
bool ensure_atlas(){
    if(emoji_atlas)return true;
    if(!rt||!use_atlas())return false;
    UINT64 start=tick();HRESULT hr=S_OK;
    if(!wic_factory){
        if(!wic_com_initialized){
            hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            if(SUCCEEDED(hr))wic_com_initialized=true;
            else if(hr==RPC_E_CHANGED_MODE)hr=S_OK;
        }
        if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&wic_factory));
    }
    tile_px_w=UINT(std::max(1,px(TILE_WIDTH)));tile_px_h=UINT(std::max(1,px(TILE_HEIGHT)));
    if(SUCCEEDED(hr))hr=wic_factory->CreateBitmap(tile_px_w,tile_px_h,GUID_WICPixelFormat32bppPBGRA,
        WICBitmapCacheOnLoad,&emoji_surface);
    const auto pixel_format=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED);
    auto raster_props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,pixel_format,
        96.f*float(tile_px_w)/TILE_WIDTH,96.f*float(tile_px_h)/TILE_HEIGHT);
    if(SUCCEEDED(hr))hr=d2d->CreateWicBitmapRenderTarget(emoji_surface,raster_props,&emoji_raster);
    if(SUCCEEDED(hr)){
        emoji_raster->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        hr=emoji_raster->CreateSolidColorBrush(color(0xe9f0e9),&emoji_raster_brush);
    }
    const auto bitmap_props=D2D1::BitmapProperties(pixel_format,96.f,96.f);
    if(SUCCEEDED(hr))hr=rt->CreateBitmap(D2D1::SizeU(tile_px_w*ATLAS_COLS,tile_px_h*ATLAS_ROWS),
        nullptr,0,&bitmap_props,&emoji_atlas);
    if(FAILED(hr)){atlas_error(hr);return false;}
    atlas_creation_time.add(ms(tick()-start));return true;
}
int atlas_lookup(const wchar_t* value,bool touch=false){
    if(!emoji_atlas)return -1;
    for(UINT i=0;i<ATLAS_CAPACITY;i++){
        auto& slot=atlas_slots[i];
        if(slot.stamp&&wcscmp(slot.value,value)==0){if(touch)slot.stamp=++atlas_clock;return int(i);}
    }
    return -1;
}
UINT atlas_choose_slot(){
    UINT oldest=0;
    for(UINT i=0;i<ATLAS_CAPACITY;i++){
        if(!atlas_slots[i].stamp)return i;
        if(atlas_slots[i].stamp<atlas_slots[oldest].stamp)oldest=i;
    }
    return oldest;
}
bool rasterize_emoji(const wchar_t* value){
    if(!use_atlas()||!ensure_atlas())return false;
    if(atlas_lookup(value)>=0)return true;
    const size_t len=wcslen(value);
    if(!len||len>=std::size(atlas_slots[0].value)){atlas_error(E_INVALIDARG);return false;}
    UINT64 start=tick();
    const UINT slot=atlas_choose_slot();
    emoji_raster->BeginDraw();emoji_raster->Clear(D2D1::ColorF(0.f,0.f,0.f,0.f));
    emoji_raster->DrawText(value,UINT32(len),emoji_font,D2D1::RectF(0,0,TILE_WIDTH,TILE_HEIGHT),emoji_raster_brush,
        static_cast<D2D1_DRAW_TEXT_OPTIONS>(D2D1_DRAW_TEXT_OPTIONS_CLIP|D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT));
    HRESULT hr=emoji_raster->EndDraw();
    if(FAILED(hr)){atlas_error(hr);return false;}
    WICRect r{0,0,INT(tile_px_w),INT(tile_px_h)};IWICBitmapLock* lock=nullptr;
    hr=emoji_surface->Lock(&r,WICBitmapLockRead,&lock);
    UINT stride=0, size=0;BYTE* bytes=nullptr;bool nonempty=false,coloured=false;
    if(SUCCEEDED(hr))hr=lock->GetStride(&stride);
    if(SUCCEEDED(hr))hr=lock->GetDataPointer(&size,&bytes);
    if(SUCCEEDED(hr)&&(!bytes||stride<tile_px_w*4||UINT64(size)<UINT64(stride)*(tile_px_h-1)+tile_px_w*4))
        hr=E_FAIL;
    if(SUCCEEDED(hr)){
        // Keep this diagnostic tied to the small raster tile; no scan of the atlas.
        for(UINT y=0;y<tile_px_h;y++)for(UINT x=0;x<tile_px_w;x++){
            const BYTE* p=bytes+size_t(y)*stride+x*4;
            if(p[3]){nonempty=true;if(std::max({p[0],p[1],p[2]})-std::min({p[0],p[1],p[2]})>12)coloured=true;}
        }
        const UINT x=(slot%ATLAS_COLS)*tile_px_w,y=(slot/ATLAS_COLS)*tile_px_h;
        D2D1_RECT_U dst{x,y,x+tile_px_w,y+tile_px_h};
        hr=emoji_atlas->CopyFromMemory(&dst,bytes,stride);
    }
    release(lock);
    if(FAILED(hr)){atlas_error(hr);return false;}
    if(atlas_slots[slot].stamp)++atlas_evictions;
    wcscpy_s(atlas_slots[slot].value,value);atlas_slots[slot].stamp=++atlas_clock;
    ++atlas_tiles;if(coloured)++atlas_coloured;if(!nonempty)++atlas_empty;
    raster_tile_time.add(ms(tick()-start));return true;
}
void paint_atlas_tile(UINT slot,float x,float y,float width,float height){
    // Atlas DPI is 96, so source rectangles are expressed in exact pixel coordinates.
    float left=float((slot%ATLAS_COLS)*tile_px_w),top=float((slot/ATLAS_COLS)*tile_px_h);
    D2D1_RECT_F src=D2D1::RectF(left,top,left+tile_px_w,top+tile_px_h);
    float w=std::min(width,TILE_WIDTH),h=std::min(height,TILE_HEIGHT);
    D2D1_RECT_F dst=D2D1::RectF(x+(width-w)*.5f,y+(height-h)*.5f,x+(width+w)*.5f,y+(height+h)*.5f);
    rt->DrawBitmap(emoji_atlas,&dst,1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&src);
}
bool make_target(){
    if(rt)return true;
    RECT r{};GetClientRect(window,&r);
    auto props=D2D1::RenderTargetProperties();
    props.dpiX=float(dpi);props.dpiY=float(dpi);
    if(FAILED(d2d->CreateHwndRenderTarget(props,D2D1::HwndRenderTargetProperties(window,
       D2D1::SizeU(std::max<LONG>(1,r.right),std::max<LONG>(1,r.bottom))),&rt)))return false;
    if(FAILED(rt->CreateSolidColorBrush(color(0xffffff),&brush))){discard_target();return false;}
    return true;
}
void layout_edit(){
    if(!edit||(edit_font&&edit_dpi==dpi))return;
    MoveWindow(edit,px(14),px(30),px(WIDTH-28),px(24),TRUE);
    HFONT f=CreateFontW(-px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
     OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,gdi_font?ui_family.c_str():L"Consolas");
    if(f){SendMessageW(edit,WM_SETFONT,reinterpret_cast<WPARAM>(f),TRUE);
        if(edit_font)DeleteObject(edit_font);edit_font=f;edit_dpi=dpi;}
}
UINT columns(){return tab==1||tab==3?8:tab==2||tab==4?2:4;}
UINT rows(){return tab==1||tab==3?5:6;}
UINT page_size(){return columns()*rows();}
float cell_w(){return (GRID_RIGHT-GRID_LEFT)/columns();}
float cell_h(){return (GRID_BOTTOM-GRID_TOP)/rows();}
void ensure_visible(){
    if(!result_count){selected=offset=0;return;}
    selected=std::min(selected,result_count-1);
    const UINT cols=columns(), size=page_size();
    if(selected<offset)offset=(selected/cols)*cols;
    if(selected>=offset+size)offset=((selected/cols)-rows()+1)*cols;
    const UINT end_row=(result_count-1)/cols;
    UINT max_offset=end_row+1>rows()?(end_row+1-rows())*cols:0;
    offset=std::min(offset,max_offset);
}
void redraw(){if(shown)InvalidateRect(window,nullptr,FALSE);}
void view_changed(bool debounce=true){
    cancel_fill();if(view_ready_tick)++abandoned_views;
    view_ready_tick=tick();last_view_change=debounce?view_ready_tick:0;
}
UINT total_rows(){return result_count?1+(result_count-1)/columns():0;}
UINT max_scroll_row(){UINT total=total_rows();return total>rows()?total-rows():0;}
struct Scrollbar {
    float track_top, track_height, thumb_top, thumb_height;
    UINT max_row;
};
Scrollbar scrollbar(){
    constexpr float track_top=GRID_TOP+SCROLL_BUTTON, track_height=GRID_BOTTOM-GRID_TOP-2*SCROLL_BUTTON;
    UINT maximum=max_scroll_row(), total=total_rows();
    float thumb_height=maximum?std::clamp(track_height*float(rows())/float(total),20.f,track_height):track_height;
    float thumb_top=track_top+(maximum?(track_height-thumb_height)*float(offset/columns())/float(maximum):0.f);
    return {track_top,track_height,thumb_top,thumb_height,maximum};
}
void scroll_to_row(int64_t row){
    if(!result_count)return;
    const UINT next=UINT(std::clamp<int64_t>(row,0,max_scroll_row()))*columns();
    if(next==offset)return;
    offset=next;
    const UINT end=std::min(result_count-1,offset+page_size()-1);
    selected=std::clamp(selected,offset,end);
    view_changed();redraw();
}
void scroll_rows(int delta){scroll_to_row(int64_t(offset/columns())+delta);}
void stop_scroll_drag(){
    bool was=scroll_dragging;
    scroll_dragging=false;
    if(was&&GetCapture()==window)ReleaseCapture();
    if(was){last_view_change=0;redraw();}
}
void scroll_drag_to(float y){
    auto s=scrollbar();float span=s.track_height-s.thumb_height;
    if(!s.max_row||span<=0)return;
    float pos=std::clamp((y-scroll_grab-s.track_top)/span,0.f,1.f);
    scroll_to_row(int64_t(pos*float(s.max_row)+.5f));
}
void scroll_press(float y){
    auto s=scrollbar();
    if(!s.max_row)return;
    if(y<GRID_TOP+SCROLL_BUTTON)scroll_rows(-1);
    else if(y>=GRID_BOTTOM-SCROLL_BUTTON)scroll_rows(1);
    else if(y>=s.thumb_top&&y<s.thumb_top+s.thumb_height){
        scroll_dragging=true;cancel_fill();scroll_grab=y-s.thumb_top;SetCapture(window);redraw();
    }else if(y<s.thumb_top)scroll_rows(-int(rows()));
    else scroll_rows(int(rows()));
}
void paint_scrollbar(){
    auto s=scrollbar();
    rect(SCROLL_X,GRID_TOP,SCROLL_WIDTH,GRID_BOTTOM-GRID_TOP,0x1b2628);
    rect(SCROLL_X+1,s.track_top,SCROLL_WIDTH-2,s.track_height,0x182122);
    uint32_t accent=s.max_row?0x9fe0c0:0x43524f;
    float center=SCROLL_X+SCROLL_WIDTH/2;
    line(center-4,GRID_TOP+11,center,GRID_TOP+7,accent);
    line(center,GRID_TOP+7,center+4,GRID_TOP+11,accent);
    line(center-4,GRID_BOTTOM-11,center,GRID_BOTTOM-7,accent);
    line(center,GRID_BOTTOM-7,center+4,GRID_BOTTOM-11,accent);
    rect(SCROLL_X+2,s.thumb_top,SCROLL_WIDTH-4,s.thumb_height,scroll_dragging?0x9fe0c0:s.max_row?0x507e70:0x34433f);
}
void snapshot_page(){
    if(page_revision==view_revision&&page_offset==offset){++page_cache_hits;return;}
    ++page_cache_misses;page_revision=view_revision;page_offset=offset;
    page_count=std::min<UINT>(page_size(),result_count>offset?result_count-offset:0);
    for(UINT n=0;n<page_count;n++){
        auto& cell=page_cells[n];cell.value[0]=0;
        remoji_item(offset+n,0,cell.value,UINT(std::size(cell.value)));
        cell.kind=remoji_kind(offset+n);cell.pinned=remoji_pinned(offset+n);
    }
}
void query(bool reset=true,bool debounce=true){
    if(scroll_dragging)stop_scroll_drag();
    wchar_t q[256]{};GetWindowTextW(edit,q,256);
    UINT64 start=tick();remoji_query(tab,q,uint32_t(wcslen(q)));
    result_count=remoji_count();++view_revision;search_latency.add(ms(tick()-start));++searches;
    if(reset)selected=offset=0;ensure_visible();view_changed(debounce);redraw();
}
void set_tab(UINT value){stop_scroll_drag();tab=value%5;selected=offset=0;wheel_remainder=0;query(true,false);}
void move_selection(int delta){
    if(!result_count)return;
    int64_t n=int64_t(selected)+delta;
    selected=UINT(std::clamp<int64_t>(n,0,int64_t(result_count)-1));
    const UINT old_offset=offset;
    ensure_visible();if(old_offset!=offset)view_changed();redraw();
}
void fill_visible(){
    cancel_fill();
    if(!shown||capture||scroll_dragging||menu_active||!use_atlas()||!rt)return;
    const double quiet=last_view_change?ms(tick()-last_view_change):QUIET_MS;
    if(quiet<QUIET_MS){arm_fill(UINT(QUIET_MS-quiet)+1);return;}
    snapshot_page();
    const UINT64 start=tick();
    if(!ensure_atlas()){redraw();return;}
    UINT produced=0;
    // The selected cell has priority, then the remaining cells in viewport order.
    UINT priority=(selected>=offset&&selected-offset<page_count)?selected-offset:0;
    for(UINT n=0;n<page_count;n++){
        const UINT i=(n==0)?priority:(n<=priority?n-1:n);
        const auto& cell=page_cells[i];
        if(cell.kind!=1||atlas_lookup(cell.value)>=0)continue;
        if(!rasterize_emoji(cell.value)){redraw();return;}
        ++produced;
        if(produced>=MAX_BATCH||ms(tick()-start)>=BATCH_BUDGET_MS)break;
    }
    if(produced){raster_batch_time.add(ms(tick()-start));redraw();}
    // The next successful paint requests another bounded batch if necessary.
}
void paint(){
    const UINT64 paint_start=tick();
    const bool created=!rt;
    if(!make_target()){
        // Device/driver failure is visible, rather than a silently blank picker.
        PAINTSTRUCT p{};HDC dc=BeginPaint(window,&p);
        RECT r{};GetClientRect(window,&r);
        FillRect(dc,&r,reinterpret_cast<HBRUSH>(COLOR_WINDOW+1));
        DrawTextW(dc,L"Direct2D is unavailable. Reopen REmoji or update the display driver.",-1,&r,DT_CENTER|DT_WORDBREAK);
        EndPaint(window,&p);
        return;
    }
    if(created)target_creation.add(ms(tick()-paint_start));
    PAINTSTRUCT p{};BeginPaint(window,&p);
    UINT64 start=tick();
    UINT missing=0;
    rt->BeginDraw();rt->Clear(color(0x111418));
    text(L"REMOJI / 0.1.2",title_font,12,2,290,25,0x9fe0c0);
    text(L"[ MENU ]",regular,WIDTH-97,2,89,25,0x9fe0c0);
    if(capture)text(L"Pulsa un atajo con modificadores (ESC cancela)",small_font,12,GRID_TOP,WIDTH-24,36,0xdcdcaa);
    constexpr const wchar_t* tabs[]={L"USADOS",L"EMOJI",L"KAOMOJI",L"SÍMBOLOS",L"EXTRA"};
    for(UINT i=0;i<5;i++){
        float x=10+i*(WIDTH-20)/5;
        if(i==tab)rect(x,TAB_TOP,(WIDTH-20)/5-2,TAB_BOTTOM-TAB_TOP,0x245044);
        text(tabs[i],regular,x+7,TAB_TOP,(WIDTH-20)/5-9,TAB_BOTTOM-TAB_TOP,i==tab?0xffffff:0x9ba8b5);
    }
    line(10,TAB_BOTTOM,WIDTH-10,TAB_BOTTOM,0x456259);
    if(!capture){
        if(!result_count)text(L"No hay resultados.",regular,18,GRID_TOP+10,WIDTH-36,30,0x8c939a);
        snapshot_page();
        const UINT cols=columns();
        for(UINT n=0;n<page_count;n++){
            UINT i=offset+n;float x=GRID_LEFT+(n%cols)*cell_w(), y=GRID_TOP+(n/cols)*cell_h();
            if(i==selected){rect(x+1,y+1,cell_w()-2,cell_h()-2,0x24493d);line(x+1,y+cell_h()-2,x+cell_w()-1,y+cell_h()-2,0x9fe0c0);}
            const auto& cell=page_cells[n];
            if(cell.kind==1&&use_atlas()){
                int slot=atlas_lookup(cell.value,true);
                if(slot>=0){++atlas_hits;paint_atlas_tile(UINT(slot),x+3,y+1,cell_w()-6,cell_h()-2);}
                else{
                    ++atlas_misses;++missing;
                    // Do not invoke the expensive font renderer while scrolling.
                    rect(x+cell_w()*.5f-1.5f,y+cell_h()*.5f-1.5f,3,3,0x43524f);
                }
            }else{
                auto* font=cell.kind==1?emoji_font:cell.kind==3?symbol_font:kao_font;
                text(cell.value,font,x+3,y+1,cell_w()-6,cell_h()-2,0xe9f0e9,
                    cell.kind==1&&emoji_mode==EmojiMode::Direct);
            }
            if(cell.pinned)text(L"*",small_font,x+4,y,12,12,0xe9d783);
        }
        paint_scrollbar();
        if(missing)text(L"Cargando...",small_font,WIDTH-200,2,94,25,0x9ba8b5);
    }
    line(10,GRID_BOTTOM,WIDTH-10,GRID_BOTTOM,0x456259);
    wchar_t description[256]{}, count[64]{};
    if(result_count)remoji_item(selected,1,description,256);
    swprintf_s(count,L"%u / %u",result_count?selected+1:0,result_count);
    text(description,small_font,12,GRID_BOTTOM+3,WIDTH-110,20,0xaed0bc);
    text(count,small_font,WIDTH-93,GRID_BOTTOM+3,83,20,0xaed0bc);
    text(L"ENTER pegar  CTRL+ENTER copiar  TAB sección  F2 fijar",small_font,12,366,WIDTH-24,18,0xa0a8ad);
    text(L"ESC ocultar  F10 menú",small_font,12,384,WIDTH-24,18,0xa0a8ad);
    const UINT64 enddraw_start=tick();
    HRESULT hr=rt->EndDraw();const UINT64 enddraw_end=tick();EndPaint(window,&p);
    if(hr==D2DERR_RECREATE_TARGET){discard_target();redraw();return;}
    if(SUCCEEDED(hr)){
        UINT64 end=tick();double duration=ms(end-start);
        paint_latency.add(duration);
        paint_commands.add(ms(enddraw_start-start));
        paint_enddraw.add(ms(enddraw_end-enddraw_start));
        paint_by_tab[tab].add(duration);
        if(first_draw_tick){
            paint_first.add(duration);double opening=ms(end-first_draw_tick);
            open_latency.add(opening);if(last_idle_ms>=300000)open_after_long_idle.add(opening);first_draw_tick=0;
        }else paint_followup.add(duration);
        if(!capture){
            if(missing)arm_fill();
            else{
                cancel_fill();
                if(view_ready_tick){page_ready.add(ms(end-view_ready_tick));view_ready_tick=0;}
                if(open_ready_tick){open_ready.add(ms(end-open_ready_tick));open_ready_tick=0;}
            }
        }
    }
}
bool set_clipboard(const wchar_t* s){
    if(!s||!*s)return false;
    SIZE_T size=(wcslen(s)+1)*sizeof(wchar_t);
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,size);if(!h)return false;
    void* p=GlobalLock(h);if(!p){GlobalFree(h);return false;}
    memcpy(p,s,size);GlobalUnlock(h);
    if(!OpenClipboard(window)){GlobalFree(h);return false;}
    bool ok=EmptyClipboard()!=FALSE && SetClipboardData(CF_UNICODETEXT,h)!=nullptr;
    CloseClipboard();if(!ok)GlobalFree(h);
    return ok;
}
void hide_picker(bool restore){
    if(!shown)return;
    shown=false;capture=false;cancel_fill();stop_scroll_drag();
    if(view_ready_tick)++abandoned_views;view_ready_tick=open_ready_tick=0;ShowWindow(window,SW_HIDE);
    if(release_on_hide)discard_target();
    memory_after_hide=sample_memory();
    hide_tick=tick();idle_cpu_start=cpu_now();
    if(restore&&target&&IsWindow(target))SetForegroundWindow(target);
}
void select_item(bool copy_only){
    if(!result_count)return;
    UINT64 start=tick();
    wchar_t value[1024]{};remoji_item(selected,0,value,1024);
    if(!set_clipboard(value)){++failures;MessageBeep(MB_ICONWARNING);return;}
    ++copies;
    ++inserts;
    // Explicit user action only; do not deliver input to a different foreground window.
    HWND previous=target; hide_picker(true);
    if(!copy_only&&settings.paste&&previous&&previous==GetForegroundWindow()&&
       !IsIconic(previous)&&!(GetAsyncKeyState(VK_CONTROL)&0x8000)&&
       !(GetAsyncKeyState(VK_MENU)&0x8000)&&!(GetAsyncKeyState(VK_SHIFT)&0x8000)&&
       !(GetAsyncKeyState(VK_LWIN)&0x8000)&&!(GetAsyncKeyState(VK_RWIN)&0x8000)){
        INPUT keys[4]{};
        for(auto& k:keys)k.type=INPUT_KEYBOARD;
        keys[0].ki.wVk=VK_CONTROL;keys[1].ki.wVk='V';
        keys[2].ki.wVk='V';keys[2].ki.dwFlags=KEYEVENTF_KEYUP;
        keys[3].ki.wVk=VK_CONTROL;keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
        if(SendInput(4,keys,sizeof(INPUT))==4)++pastes;else ++failures;
    }
    insert_latency.add(ms(tick()-start));
    if(!remoji_record(selected,false))++saves_failed;
}
void place(){
    POINT p{};GetCursorPos(&p);
    if(target&&IsWindow(target)){
        GUITHREADINFO g{};g.cbSize=sizeof(g);
        DWORD thread=GetWindowThreadProcessId(target,nullptr);
        if(thread&&GetGUIThreadInfo(thread,&g)&&g.hwndCaret){
            POINT c{g.rcCaret.left,g.rcCaret.bottom+4};
            if(ClientToScreen(g.hwndCaret,&c))p=c;
        }
    }
    HMONITOR mon=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
    MONITORINFO m{};m.cbSize=sizeof(m);
    if(!GetMonitorInfoW(mon,&m)){m.rcWork={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};}
    // Move first to let per-monitor DPI notification update our pixel size.
    SetWindowPos(window,nullptr,p.x,p.y,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE);
    UINT current=GetDpiForWindow(window);if(current)dpi=current;
    int w=px(WIDTH),h=px(HEIGHT);
    int left=std::clamp<int>(p.x,m.rcWork.left,std::max<int>(m.rcWork.left,m.rcWork.right-w));
    int top=p.y+h>m.rcWork.bottom?p.y-h-8:p.y;
    top=std::clamp<int>(top,m.rcWork.top,std::max<int>(m.rcWork.top,m.rcWork.bottom-h));
    SetWindowPos(window,HWND_TOPMOST,left,top,w,h,SWP_NOACTIVATE);
    layout_edit();
}
void show_picker(bool from_hotkey=false){
    if(shown){hide_picker(true);return;}
    first_draw_tick=tick();open_ready_tick=first_draw_tick;memory_before_open=sample_memory();
    if(hide_tick){
        UINT64 dt=first_draw_tick-hide_tick;last_idle_ms=ms(dt);idle_gap.add(last_idle_ms);idle_sample_ticks+=dt;
        UINT64 cpu=cpu_now();if(cpu>=idle_cpu_start)idle_cpu_ticks+=cpu-idle_cpu_start;
    }
    target=from_hotkey?GetForegroundWindow():nullptr;if(target==window)target=nullptr;
    tab=0;selected=offset=0;capture=false;wheel_remainder=0;
    changing=true;SetWindowTextW(edit,L"");changing=false;
    place();shown=true;++opens;query(true,false);ShowWindow(window,SW_SHOWNORMAL);
    SetForegroundWindow(window);SetFocus(edit);InvalidateRect(window,nullptr,FALSE);
    UpdateWindow(window);
}
NOTIFYICONDATAW nid(){
    NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=window;n.uID=1;
    n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;n.uCallbackMessage=WM_TRAY;
    n.hIcon=app_icon;wcscpy_s(n.szTip,L"REmoji");return n;
}
void set_tray(bool enable){
    auto n=nid();
    if(enable&&!tray_added)tray_added=Shell_NotifyIconW(NIM_ADD,&n)!=FALSE;
    if(!enable&&tray_added){Shell_NotifyIconW(NIM_DELETE,&n);tray_added=false;}
}
bool set_startup(bool enable){
    HKEY key{};if(RegCreateKeyExW(HKEY_CURRENT_USER,RUN_PATH,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    LONG result;
    if(enable){
        wchar_t exe[32768]{};DWORD len=GetModuleFileNameW(nullptr,exe,32768);
        if(!len||len>=32768){RegCloseKey(key);return false;}
        std::wstring cmd=L"\""+std::wstring(exe)+L"\"";
        result=RegSetValueExW(key,RUN_NAME,0,REG_SZ,reinterpret_cast<const BYTE*>(cmd.c_str()),DWORD((cmd.size()+1)*sizeof(wchar_t)));
    }else{
        result=RegDeleteValueW(key,RUN_NAME);if(result==ERROR_FILE_NOT_FOUND)result=ERROR_SUCCESS;
    }
    RegCloseKey(key);return result==ERROR_SUCCESS;
}
void save_settings(){if(!remoji_set_settings(settings)){++saves_failed;MessageBeep(MB_ICONWARNING);}}
bool register_custom(UINT mods,UINT vk){
    if(custom_registered&&settings.modifiers==mods&&settings.key==vk)return true;
    Settings old=settings;
    if(custom_registered){UnregisterHotKey(window,HK_CUSTOM);custom_registered=false;}
    custom_registered=RegisterHotKey(window,HK_CUSTOM,mods|MOD_NOREPEAT,vk)!=FALSE;
    if(custom_registered){settings.modifiers=mods;settings.key=vk;return true;}
    custom_registered=RegisterHotKey(window,HK_CUSTOM,old.modifiers|MOD_NOREPEAT,old.key)!=FALSE;
    settings=old;return false;
}
void initial_hotkeys(){
    custom_registered=RegisterHotKey(window,HK_CUSTOM,settings.modifiers|MOD_NOREPEAT,settings.key)!=FALSE;
    if(!custom_registered){
        constexpr UINT choices[]={VK_F11,VK_F9,VK_F8,VK_F7};
        for(UINT vk:choices)if(RegisterHotKey(window,HK_CUSTOM,MOD_CONTROL|MOD_SHIFT|MOD_NOREPEAT,vk)){
            custom_registered=true;settings.modifiers=MOD_CONTROL|MOD_SHIFT;settings.key=vk;save_settings();break;}
    }
    // Windows reserves these shortcuts on many builds. No global keyboard hook.
    dot_registered=RegisterHotKey(window,HK_WIN_DOT,MOD_WIN|MOD_NOREPEAT,VK_OEM_PERIOD)!=FALSE;
    emoji_registered=RegisterHotKey(window,HK_EMOJI_KEY,MOD_WIN|MOD_SHIFT|MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,VK_SPACE)!=FALSE;
}
std::wstring hotkey_label(){
    std::wstring s;
    if(settings.modifiers&MOD_CONTROL)s+=L"Ctrl+";
    if(settings.modifiers&MOD_SHIFT)s+=L"Shift+";
    if(settings.modifiers&MOD_ALT)s+=L"Alt+";
    if(settings.modifiers&MOD_WIN)s+=L"Win+";
    wchar_t key[64]{};UINT scan=MapVirtualKeyW(settings.key,MAPVK_VK_TO_VSC);
    if(GetKeyNameTextW(LONG(scan<<16),key,64))s+=key;else s+=std::to_wstring(settings.key);
    if(!custom_registered)s+=L" (unavailable)";
    return s;
}
std::wstring stats(){
    std::wostringstream out;out<<std::fixed<<std::setprecision(3);
    out<<L"REmoji 0.1.2 | Win32 / Direct2D / DirectWrite | Unicode Emoji 15.1\r\n";
    wchar_t cpu[512]{};GetEnvironmentVariableW(L"PROCESSOR_IDENTIFIER",cpu,512);
    SYSTEM_INFO si{};GetNativeSystemInfo(&si);
    out<<L"CPU: "<<cpu<<L" | logical processors: "<<si.dwNumberOfProcessors<<L"\r\n";
    out<<L"UI font: "<<ui_family<<L"\r\n";
    out<<L"Emoji renderer: "<<mode_name()<<L" | mode changes: "<<mode_changes<<L"\r\n";
    out<<L"DPI: "<<dpi<<L" | entries: "<<remoji_catalog_count()<<L" | total uptime: "<<ms(tick()-init_tick)/1000<<L" s\r\n";
    PROCESS_MEMORY_COUNTERS_EX pm{};pm.cb=sizeof(pm);
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm),sizeof(pm))){
        constexpr double mib=1024.*1024.;
        out<<L"Working set: "<<pm.WorkingSetSize/mib<<L" MiB | peak: "<<pm.PeakWorkingSetSize/mib
           <<L" MiB | private commit: "<<pm.PrivateUsage/mib<<L" MiB\r\n";
    }
    out<<L"Release graphics on hide: "<<(release_on_hide?L"yes":L"no")<<L"\r\n";
    out<<L"Memory report state: "<<(shown?L"visible":L"hidden")<<L"\r\n";
    print_memory(out,L"Memory after startup (hidden)",memory_startup);
    print_memory(out,L"Memory before most recent open (hidden)",memory_before_open);
    print_memory(out,L"Memory immediately after last hide",memory_after_hide);
    double elapsed=ms(tick()-init_tick);
    if(elapsed>0)out<<L"Process CPU (lifetime, one core=100%): "<<double(cpu_now())/10000.0/elapsed*100<<L"%\r\n";
    if(idle_sample_ticks)out<<L"CPU during completed hidden intervals: "<<double(idle_cpu_ticks)/10000.0/ms(idle_sample_ticks)*100<<L"%\r\n";
    else out<<L"CPU while hidden: no completed interval\r\n";
    out<<L"Initialization: "<<init_ms<<L" ms\r\n";
    out<<L"Opens: "<<opens<<L" | queries: "<<searches<<L" | selections: "<<inserts<<L" | clipboard copies: "<<copies
       <<L" | paste input accepted: "<<pastes<<L" | copy/input failures: "<<failures<<L" | save failures: "<<saves_failed<<L"\r\n";
    open_latency.report(out,L"Open to first paint (may contain pending emoji)");
    open_ready.report(out,L"Open to first fully painted page");page_ready.report(out,L"View change to fully painted page");open_after_long_idle.report(out,L"Open after >=5 min hidden");paint_latency.report(out,L"Paint total (excluding target creation)");
    target_creation.report(out,L"Render target creation");
    paint_first.report(out,L"First paint after opening");
    paint_followup.report(out,L"Subsequent paints");
    paint_commands.report(out,L"Paint command generation");
    paint_enddraw.report(out,L"EndDraw (driver/flush/presentation)");
    const wchar_t* labels[]={L"Paint / used",L"Paint / emoji",L"Paint / kaomoji",L"Paint / symbols",L"Paint / extra"};
    for(UINT i=0;i<5;i++)paint_by_tab[i].report(out,labels[i]);
    out<<L"Visible page cache: hits="<<page_cache_hits<<L" misses="<<page_cache_misses<<L"\r\n";
    UINT live=0;for(const auto& slot:atlas_slots)if(slot.stamp)++live;
    out<<L"Emoji atlas: "<<live<<L"/"<<ATLAS_CAPACITY<<L" tiles | rasterized="<<atlas_tiles
       <<L" | hits="<<atlas_hits<<L" | pending draws="<<atlas_misses<<L" | evictions="<<atlas_evictions
       <<L" | abandoned views="<<abandoned_views<<L"\r\n";
    out<<L"Atlas bitmap bytes: "<<UINT64(tile_px_w)*tile_px_h*ATLAS_CAPACITY*4
       <<L" | coloured tiles="<<atlas_coloured<<L" | empty tiles="<<atlas_empty
       <<L" | failures="<<atlas_failures<<L" | last HRESULT=0x"<<std::hex<<uint32_t(atlas_last_error)<<std::dec<<L"\r\n";
    atlas_creation_time.report(out,L"Atlas creation");raster_tile_time.report(out,L"Rasterize/upload one emoji");
    raster_batch_time.report(out,L"Incremental raster batch");
    search_latency.report(out,L"Search/filter");insert_latency.report(out,L"Selection/copy/dispatch");
    idle_gap.report(out,L"Hidden intervals");
    out<<L"Hotkey: "<<hotkey_label()<<L" | Win+.: "<<(dot_registered?L"registered":L"reserved/unavailable")
       <<L" | Emoji key: "<<(emoji_registered?L"registered":L"reserved/unavailable")<<L"\r\n";
    out<<L"Tray: "<<(tray_added?L"on":L"off")<<L" | persistent settings: "<<(settings.autostart?L"autostart":L"manual")<<L"\r\n";
    return out.str();
}
enum MenuId {MENU_OPEN=100,MENU_STATS,MENU_TRAY,MENU_START,MENU_HOTKEY,MENU_PASTE,MENU_SETTING_FILE,MENU_QUIT,MENU_PIN,MENU_ATLAS,MENU_MONO,MENU_DIRECT,MENU_RELEASE_GRAPHICS,MENU_RELEASE_ON_HIDE};
void change_mode(EmojiMode mode){
    ++mode_changes;release_atlas();emoji_mode=mode;atlas_failed=false;
    view_changed();redraw();
}
void menu(POINT p){
    cancel_fill();
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING,MENU_OPEN,shown?L"Ocultar":L"Abrir REmoji");
    AppendMenuW(m,MF_STRING,MENU_STATS,L"Copiar estadísticas de rendimiento");
    if(shown&&result_count)AppendMenuW(m,MF_STRING,MENU_PIN,remoji_pinned(selected)?L"Desfijar selección":L"Fijar selección");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    auto key=L"Cambiar atajo ("+hotkey_label()+L")";
    AppendMenuW(m,MF_STRING,MENU_HOTKEY,key.c_str());
    if(!emoji_registered)AppendMenuW(m,MF_STRING|MF_GRAYED,0,L"Tecla Emoji: reservada o en uso por Windows");
    if(!dot_registered)AppendMenuW(m,MF_STRING|MF_GRAYED,0,L"Win + . : reservado o en uso por Windows");
    AppendMenuW(m,MF_STRING|(settings.paste?MF_CHECKED:0),MENU_PASTE,L"Pegar automáticamente al seleccionar");
    AppendMenuW(m,MF_STRING|(settings.autostart?MF_CHECKED:0),MENU_START,L"Iniciar con Windows");
    AppendMenuW(m,MF_STRING|(tray_added?MF_CHECKED:0),MENU_TRAY,L"Mostrar icono de bandeja");
    AppendMenuW(m,MF_STRING,MENU_SETTING_FILE,L"Abrir carpeta de configuración");
    HMENU render_menu=CreatePopupMenu();
    if(render_menu){
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Atlas&&!atlas_failed?MF_CHECKED:0),MENU_ATLAS,L"Color optimizado (caché)");
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Monochrome||atlas_failed?MF_CHECKED:0),MENU_MONO,L"Monocromo (comparación)");
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Direct?MF_CHECKED:0),MENU_DIRECT,L"Color directo (compatibilidad)");
        AppendMenuW(render_menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(render_menu,MF_STRING,MENU_RELEASE_GRAPHICS,L"Liberar caché y superficie gráfica");
        AppendMenuW(render_menu,MF_STRING|(release_on_hide?MF_CHECKED:0),MENU_RELEASE_ON_HIDE,L"Liberar gráficos al ocultar (prueba)");
        AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(render_menu),L"Renderizado de emojis");
    }
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,MENU_QUIT,L"Salir de REmoji");
    menu_active=true;SetForegroundWindow(window);
    UINT cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,p.x,p.y,0,window,nullptr);
    DestroyMenu(m);menu_active=false;PostMessageW(window,WM_NULL,0,0);
    switch(cmd){
    case MENU_OPEN:show_picker();break;
    case MENU_STATS:{
        auto report=stats();
        if(set_clipboard(report.c_str())){if(shown)hide_picker(true);MessageBeep(MB_OK);}
        else MessageBeep(MB_ICONWARNING);
        break;}
    case MENU_PIN:if(!remoji_record(selected,true))++saves_failed;query();break;
    case MENU_TRAY:
        if(tray_added&&!custom_registered&&!dot_registered&&!emoji_registered){
            MessageBoxW(window,L"Configura primero un atajo disponible para poder volver a abrir REmoji.",L"REmoji",MB_OK|MB_ICONWARNING);break;
        }
        set_tray(!tray_added);settings.tray=tray_added?1:0;save_settings();break;
    case MENU_START:
        if(set_startup(!settings.autostart)){settings.autostart=!settings.autostart;save_settings();}
        else MessageBoxW(window,L"No se pudo modificar el inicio con Windows.",L"REmoji",MB_OK|MB_ICONWARNING);break;
    case MENU_HOTKEY:
        if(!shown)show_picker();
        capture=true;SetFocus(edit);redraw();break;
    case MENU_PASTE:settings.paste=!settings.paste;save_settings();break;
    case MENU_SETTING_FILE:{
        wchar_t path[32768]{};remoji_settings_path(path,32768);
        std::wstring dir(path);auto slash=dir.find_last_of(L"\\/");
        if(slash!=std::wstring::npos){dir.resize(slash);CreateDirectoryW(dir.c_str(),nullptr);ShellExecuteW(window,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);}break;}
    case MENU_ATLAS:change_mode(EmojiMode::Atlas);break;
    case MENU_MONO:change_mode(EmojiMode::Monochrome);break;
    case MENU_DIRECT:change_mode(EmojiMode::Direct);break;
    case MENU_RELEASE_GRAPHICS:discard_target();if(shown){view_changed(false);redraw();}break;
    case MENU_RELEASE_ON_HIDE:release_on_hide=!release_on_hide;if(release_on_hide&&!shown)discard_target();break;
    case MENU_QUIT:DestroyWindow(window);return;
    default:break;
    }
    if(shown)redraw();
}
void pin_current(){if(result_count){if(!remoji_record(selected,true))++saves_failed;query();}}
bool keyboard(WPARAM vk,bool system){
    if(!shown)return false;
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0, shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if(capture){
        if(vk==VK_ESCAPE){capture=false;redraw();return true;}
        if(vk==VK_CONTROL||vk==VK_SHIFT||vk==VK_MENU||vk==VK_LWIN||vk==VK_RWIN)return true;
        UINT mods=(ctrl?MOD_CONTROL:0)|(shift?MOD_SHIFT:0)|
           ((GetKeyState(VK_MENU)&0x8000)?MOD_ALT:0)|
           ((GetKeyState(VK_LWIN)&0x8000)||(GetKeyState(VK_RWIN)&0x8000)?MOD_WIN:0);
        if(!mods){MessageBeep(MB_ICONWARNING);return true;}
        if(register_custom(mods,UINT(vk))){capture=false;save_settings();redraw();}
        else MessageBoxW(window,L"Atajo reservado o en uso. Prueba otro.",L"REmoji",MB_ICONWARNING|MB_OK);
        return true;
    }
    if(vk==VK_ESCAPE){hide_picker(true);return true;}
    if(vk==VK_TAB){set_tab((tab+(shift?4:1))%5);return true;}
    if(vk==VK_RETURN){select_item(ctrl);return true;}
    if(vk==VK_F2){pin_current();return true;}
    if(vk==VK_F10){POINT p{};GetCursorPos(&p);menu(p);return true;}
    if(vk==VK_UP){move_selection(-int(columns()));return true;}
    if(vk==VK_DOWN){move_selection(int(columns()));return true;}
    if(vk==VK_LEFT&&!ctrl){move_selection(-1);return true;}
    if(vk==VK_RIGHT&&!ctrl){move_selection(1);return true;}
    if(vk==VK_PRIOR){move_selection(-int(page_size()));return true;}
    if(vk==VK_NEXT){move_selection(int(page_size()));return true;}
    (void)system;return false;
}
LRESULT CALLBACK wndproc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(taskbar_created&&msg==taskbar_created){tray_added=false;if(settings.tray)set_tray(true);return 0;}
    switch(msg){
    case WM_PAINT:paint();return 0;
    case WM_TIMER:
        if(wp==EMOJI_FILL_TIMER){fill_visible();return 0;}break;
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:if(rt){RECT r{};GetClientRect(h,&r);if(FAILED(rt->Resize(D2D1::SizeU(std::max<LONG>(1,r.right),std::max<LONG>(1,r.bottom)))))discard_target();}return 0;
    case WM_DPICHANGED:{
        release_atlas();view_changed();dpi=HIWORD(wp);auto* r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);
        if(rt)rt->SetDpi(float(dpi),float(dpi));layout_edit();redraw();return 0;}
    case WM_CTLCOLOREDIT:{
        HDC dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(227,240,230));SetBkColor(dc,RGB(27,34,37));
        return reinterpret_cast<LRESULT>(edit_brush);}
    case WM_COMMAND:if(reinterpret_cast<HWND>(lp)==edit&&HIWORD(wp)==EN_CHANGE&&!changing&&shown&&!capture)query();return 0;
    case WM_HOTKEY:show_picker(true);return 0;
    case WM_REOPEN:
        if(!shown)show_picker(false);
        else{SetForegroundWindow(window);SetFocus(edit);}
        return 0;
    case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE&&shown&&!menu_active&&!capture)hide_picker(false);return 0;
    case WM_LBUTTONDOWN:{
        float x=GET_X_LPARAM(lp)/scale(),y=GET_Y_LPARAM(lp)/scale();
        if(y<29&&x>WIDTH-100){POINT p{};GetCursorPos(&p);menu(p);return 0;}
        if(y>=TAB_TOP&&y<TAB_BOTTOM&&x>=10&&x<WIDTH-10){set_tab(UINT((x-10)/((WIDTH-20)/5)));SetFocus(edit);return 0;}
        if(!capture&&y>=GRID_TOP&&y<GRID_BOTTOM&&x>=SCROLL_X&&x<SCROLL_X+SCROLL_WIDTH){
            SetFocus(edit);scroll_press(y);return 0;}
        if(!capture&&y>=GRID_TOP&&y<GRID_BOTTOM&&x>=GRID_LEFT&&x<GRID_RIGHT){
            UINT n=UINT((y-GRID_TOP)/cell_h())*columns()+UINT((x-GRID_LEFT)/cell_w());
            if(offset+n<result_count&&n<page_size()){
                selected=offset+n;
                snapshot_page();
                if(use_atlas()&&n<page_count&&page_cells[n].kind==1&&atlas_lookup(page_cells[n].value)<0)redraw();
                else select_item(false);
            }return 0;}
        SetFocus(edit);return 0;}
    case WM_MOUSEMOVE:
        if(scroll_dragging){scroll_drag_to(GET_Y_LPARAM(lp)/scale());return 0;}break;
    case WM_LBUTTONUP:
        if(scroll_dragging){stop_scroll_drag();return 0;}break;
    case WM_CAPTURECHANGED:
        if(scroll_dragging){scroll_dragging=false;last_view_change=0;redraw();}return 0;
    case WM_CANCELMODE:
        stop_scroll_drag();return 0;
    case WM_MOUSEWHEEL:{
        if(!capture){
            wheel_remainder+=GET_WHEEL_DELTA_WPARAM(wp);
            int notches=wheel_remainder/WHEEL_DELTA;
            wheel_remainder%=WHEEL_DELTA;
            if(notches)scroll_rows(-notches*2);
        }return 0;}
    case WM_CONTEXTMENU:{POINT p{};GetCursorPos(&p);menu(p);return 0;}
    case WM_TRAY:
        if(lp==WM_LBUTTONUP){show_picker();}
        else if(lp==WM_RBUTTONUP){POINT p{};GetCursorPos(&p);menu(p);}return 0;
    case WM_CLOSE:hide_picker(true);return 0;
    case WM_DESTROY:
        cancel_fill();set_tray(false);UnregisterHotKey(h,HK_CUSTOM);UnregisterHotKey(h,HK_WIN_DOT);UnregisterHotKey(h,HK_EMOJI_KEY);
        PostQuitMessage(0);return 0;
    default:break;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
} // namespace
extern "C" int remoji_native_run(){
    QueryPerformanceFrequency(&frequency);init_tick=tick();
    // Single instance per interactive session. No background service.
    HANDLE singleton=CreateMutexW(nullptr,FALSE,L"Local\\REmoji.Native.SingleInstance");
    if(!singleton)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        HWND existing=FindWindowW(CLASS_NAME,nullptr);
        if(existing)PostMessageW(existing,WM_REOPEN,0,0);
        CloseHandle(singleton);return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    instance=GetModuleHandleW(nullptr);remoji_init();settings=remoji_get_settings();
    if(!init_drawing()){MessageBoxW(nullptr,L"Direct2D / DirectWrite initialization failed.",L"REmoji",MB_ICONERROR);CloseHandle(singleton);return 2;}
    app_icon=LoadIconW(nullptr,IDI_APPLICATION);
    edit_brush=CreateSolidBrush(RGB(27,34,37));
    taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=wndproc;wc.hInstance=instance;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=app_icon;wc.hIconSm=app_icon;wc.lpszClassName=CLASS_NAME;
    if(!RegisterClassExW(&wc)){CloseHandle(singleton);return 3;}
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,CLASS_NAME,L"REmoji",WS_POPUP|WS_BORDER|WS_CLIPCHILDREN,
        0,0,int(WIDTH),int(HEIGHT),nullptr,nullptr,instance,nullptr);
    if(!window){CloseHandle(singleton);return 4;}
    edit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|WS_TABSTOP,
        0,0,0,0,window,reinterpret_cast<HMENU>(1),instance,nullptr);
    if(!edit){DestroyWindow(window);CloseHandle(singleton);return 5;}
    SendMessageW(edit,EM_LIMITTEXT,255,0);
    SendMessageW(edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Buscar..."));
    dpi=GetDpiForWindow(window);if(!dpi)dpi=96;layout_edit();
    initial_hotkeys();
    set_tray(settings.tray!=0||(!custom_registered&&!dot_registered&&!emoji_registered));
    if(!tray_added&&!custom_registered&&!dot_registered&&!emoji_registered){
        MessageBoxW(window,L"No hay atajos ni bandeja disponibles.",L"REmoji",MB_OK|MB_ICONERROR);DestroyWindow(window);CloseHandle(singleton);return 6;
    }
    init_ms=ms(tick()-init_tick);memory_startup=sample_memory();hide_tick=tick();idle_cpu_start=cpu_now();
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    bool show_now=false;
    if(argv){
        for(int i=1;i<argc;i++){
            if(wcscmp(argv[i],L"--show")==0)show_now=true;
            else if(wcscmp(argv[i],L"--mono")==0)emoji_mode=EmojiMode::Monochrome;
            else if(wcscmp(argv[i],L"--direct-color")==0)emoji_mode=EmojiMode::Direct;
            else if(wcscmp(argv[i],L"--release-on-hide")==0)release_on_hide=true;
        }
        LocalFree(argv);
    }
    if(show_now)show_picker(false);
    MSG message{};
    BOOL result;
    while((result=GetMessageW(&message,nullptr,0,0))>0){
        if(shown&&(message.hwnd==window||message.hwnd==edit)&&
          (message.message==WM_KEYDOWN||message.message==WM_SYSKEYDOWN)&&keyboard(message.wParam,message.message==WM_SYSKEYDOWN))continue;
        TranslateMessage(&message);DispatchMessageW(&message);
    }
    discard_target();release(wic_factory);release(small_font);release(regular);release(emoji_font);
    release(kao_font);release(symbol_font);release(title_font);
    release(ui_collection);
    if(font_loader&&dw5)dw5->UnregisterFontFileLoader(font_loader);
    release(font_loader);release(dw5);release(dw);release(d2d);
    if(wic_com_initialized)CoUninitialize();
    if(edit_font)DeleteObject(edit_font);if(gdi_font)RemoveFontMemResourceEx(gdi_font);if(edit_brush)DeleteObject(edit_brush);CloseHandle(singleton);
    return result<0?7:0;
}
