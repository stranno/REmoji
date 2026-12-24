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
#include <new>
#include <cstddef>
#include "quick_select.h"
#include "ui_text.h"

struct Settings { uint32_t tray, autostart, modifiers, key, paste, quick_select, language; };
static_assert(sizeof(Settings)==7*sizeof(uint32_t));
extern "C" {
    void remoji_init();
    const uint8_t* remoji_font_data(uint32_t*);
    const uint8_t* remoji_atlas_page(uint32_t,uint32_t*);
    uint32_t remoji_atlas_pages_size();
    const uint8_t* remoji_atlas_sources(uint32_t*);
    uint32_t remoji_item_id(uint32_t);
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
constexpr UINT ATLAS_TILE=32;
// 48 slots of 8 tiles each = 1.5 MiB, enough to protect every block
// referenced by even a completely scattered 40-cell visible page.
constexpr UINT BLOCK_TILES=8, BLOCK_WIDTH=BLOCK_TILES*ATLAS_TILE;
constexpr UINT BLOCK_COLS=2, BLOCK_SLOTS=48;
constexpr UINT COMPACT_WIDTH=BLOCK_WIDTH*BLOCK_COLS, COMPACT_HEIGHT=ATLAS_TILE*(BLOCK_SLOTS/BLOCK_COLS);
constexpr UINT BLOCK_BYTES=BLOCK_WIDTH*ATLAS_TILE*4;
constexpr UINT NO_BLOCK=UINT(-1);
static_assert(BLOCK_SLOTS%BLOCK_COLS==0);
constexpr float EMOJI_DIP=32.f;
constexpr int HK_CUSTOM=1, HK_WIN_DOT=2, HK_EMOJI_KEY=3;
constexpr UINT MOD_MASK=MOD_ALT|MOD_CONTROL|MOD_SHIFT|MOD_WIN;
constexpr UINT_PTR QUICK_TIMER=0x5245;
constexpr UINT QUICK_INTERVAL_MS=16;
constexpr float WIDTH=524, HEIGHT=407, GRID_TOP=88, GRID_BOTTOM=341;
constexpr float TAB_TOP=55, TAB_BOTTOM=85;
constexpr float GRID_LEFT=10, GRID_RIGHT=WIDTH-32;
constexpr float SCROLL_X=WIDTH-28, SCROLL_WIDTH=18, SCROLL_BUTTON=18;
constexpr wchar_t CLASS_NAME[]=L"REmoji.Native.1";
constexpr wchar_t RUN_NAME[]=L"REmoji";
constexpr wchar_t RUN_PATH[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
HWND window=nullptr, edit=nullptr, target=nullptr;
HINSTANCE instance=nullptr;
HICON app_icon=nullptr, tray_icon=nullptr;
bool owns_app_icon=false, owns_tray_icon=false;
UINT taskbar_created=0;
Settings settings{};
ui_text::Language language=ui_text::Language::English;
const wchar_t* tr(ui_text::Text value){return ui_text::translate(language,value);}
void apply_ui_language(){
    language=ui_text::resolve(settings.language,PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_SPANISH);
    if(edit)SendMessageW(edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(tr(ui_text::search)));
}
bool shown=false, menu_active=false, capture=false, tray_added=false, changing=false;
bool custom_registered=false, dot_registered=false, emoji_registered=false;
UINT tab=0, selected=0, offset=0, dpi=96;
UINT result_count=0, edit_dpi=0;
bool scroll_dragging=false;
float scroll_grab=0;
int wheel_remainder=0;
quick_select::State quick;
POINT quick_origin{};
UINT quick_key=0,quick_mods=0;
UINT64 quick_armed=0,quick_taps=0,quick_activated=0,quick_picks=0,quick_pastes=0;
UINT64 quick_cancelled=0,quick_timeouts=0,quick_ticks=0,quick_timer_failures=0,quick_tab_switches=0;
UINT64 quick_scroll_sessions=0,quick_space_rows=0,quick_wheel_rows=0;
UINT64 view_revision=0;
struct PageCell { wchar_t value[256]{}; UINT kind=0, id=UINT(-1); bool pinned=false; };
std::array<PageCell,40> page_cells{};
static_assert(BLOCK_SLOTS>=std::tuple_size<decltype(page_cells)>::value);
UINT64 page_revision=UINT64(-1);
UINT page_offset=0, page_count=0;
UINT64 page_cache_hits=0, page_cache_misses=0;
enum class EmojiMode { Atlas, Monochrome, Direct };
EmojiMode emoji_mode=EmojiMode::Atlas;
bool atlas_failed=false, wic_com_initialized=false;
// Software avoids the extra target/atlas allocation observed with the
// automatic target. The override is process-local; settings stay unchanged.
enum class TargetMode { Automatic, Software };
TargetMode target_mode=TargetMode::Software;
HRESULT target_last_error=S_OK;
UINT64 peak_app_staging_bytes=0;
enum class OpeningState : UINT { RetainedAtlas, TargetOnly, ColdTarget, OtherRenderer };
OpeningState opening_state=OpeningState::ColdTarget;
UINT64 view_ready_tick=0, open_ready_tick=0;
UINT64 fluent_draws=0, twemoji_draws=0, mono_fallback_draws=0;
UINT64 atlas_failures=0, abandoned_views=0, mode_changes=0, atlas_loads=0;
HRESULT atlas_last_error=S_OK;
UINT atlas_width=0,atlas_height=0;
IWICImagingFactory* wic_factory=nullptr;
ID2D1Bitmap* emoji_atlas=nullptr;
struct BlockSlot {UINT block=NO_BLOCK;UINT64 used=0;};
std::array<BlockSlot,BLOCK_SLOTS> block_slots{};
UINT64 block_clock=0,block_hits=0,block_misses=0,block_uploads=0,block_evictions=0;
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
Samples page_ready,open_ready;
Samples compact_texture_time,compact_prepare_time,compact_decode_time,compact_upload_time,compact_block_time;
std::array<Samples,5> paint_by_tab;
std::array<Samples,4> opens_by_resource_state;
struct MemorySnapshot {
    bool valid=false;
    double working=0, private_commit=0, peak_working=0;
    bool private_working_valid=false;
    double private_working=0;
};
// PROCESS_MEMORY_COUNTERS_EX2 adds PrivateWorkingSetSize and SharedCommitUsage
// after EX, according to the documented ABI. Keep compatibility with SDKs
// whose psapi.h pre-dates EX2 and probe runtime support through cb.
struct ProcessCountersEx2 {
    PROCESS_MEMORY_COUNTERS_EX base;
    SIZE_T private_working_set;
    ULONG64 shared_commit_usage;
};
static_assert(offsetof(ProcessCountersEx2,private_working_set)==sizeof(PROCESS_MEMORY_COUNTERS_EX));
MemorySnapshot memory_startup, memory_before_open, memory_after_hide;
MemorySnapshot memory_target_before, memory_target_after;
MemorySnapshot memory_atlas_before, memory_atlas_bitmap, memory_atlas_after;
MemorySnapshot sample_memory(){
    constexpr double mib=1024.*1024.;
    ProcessCountersEx2 pm{};pm.base.cb=sizeof(pm);
    pm.private_working_set=SIZE_T(-1);
    if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm),sizeof(pm))){
        const bool available=pm.private_working_set!=SIZE_T(-1);
        return {true,pm.base.WorkingSetSize/mib,pm.base.PrivateUsage/mib,pm.base.PeakWorkingSetSize/mib,
            available,available?pm.private_working_set/mib:0.};
    }
    PROCESS_MEMORY_COUNTERS_EX old{};old.cb=sizeof(old);
    if(!GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&old),sizeof(old)))return {};
    return {true,old.WorkingSetSize/mib,old.PrivateUsage/mib,old.PeakWorkingSetSize/mib,false,0.};
}
void print_memory(std::wostringstream& out,const wchar_t* name,const MemorySnapshot& value){
    if(!value.valid)return;
    out<<name<<L": WS "<<value.working<<L" MiB | private commit "<<value.private_commit<<L" MiB";
    if(value.private_working_valid)out<<L" | private WS "<<value.private_working<<L" MiB";
    out<<L"\r\n";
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
void release_atlas(){
    release(emoji_atlas);atlas_width=atlas_height=0;
    block_slots={};block_clock=0;
}
void discard_target(){release_atlas();release(brush);release(rt);}
bool use_atlas(){return emoji_mode==EmojiMode::Atlas&&!atlas_failed;}
const wchar_t* mode_name(){
    if(emoji_mode==EmojiMode::Direct)return L"Direct color";
    if(emoji_mode==EmojiMode::Monochrome)return L"Monochrome";
    return atlas_failed?L"Monochrome (atlas failed)":L"Embedded Fluent Flat + Twemoji atlas";
}
void atlas_error(HRESULT hr){
    atlas_last_error=hr;++atlas_failures;atlas_failed=true;release_atlas();
}
UINT atlas_source(UINT id){
    uint32_t count=0;const uint8_t* sources=remoji_atlas_sources(&count);
    return id<count?sources[id]:0;
}
HRESULT ensure_wic_factory(){
    if(wic_factory)return S_OK;
    HRESULT hr=S_OK;
    if(!wic_com_initialized){
        hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(SUCCEEDED(hr))wic_com_initialized=true;
        else if(hr==RPC_E_CHANGED_MODE)hr=S_OK;
    }
    if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&wic_factory));
    return hr;
}
UINT compact_slot(UINT block){
    for(UINT i=0;i<BLOCK_SLOTS;i++)if(block_slots[i].block==block)return i;
    return NO_BLOCK;
}
HRESULT create_compact_atlas(){
    if(emoji_atlas)return S_OK;
    if(!remoji_atlas_pages_size())return E_FAIL;
    const UINT64 start=tick();
    memory_atlas_before=sample_memory();
    memory_atlas_bitmap={};memory_atlas_after={};
    HRESULT hr=ensure_wic_factory();
    if(SUCCEEDED(hr)&&(COMPACT_WIDTH>rt->GetMaximumBitmapSize()||COMPACT_HEIGHT>rt->GetMaximumBitmapSize()))
        hr=E_INVALIDARG;
    const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
        D2D1_ALPHA_MODE_PREMULTIPLIED),96.f,96.f);
    if(SUCCEEDED(hr))hr=rt->CreateBitmap(D2D1::SizeU(COMPACT_WIDTH,COMPACT_HEIGHT),nullptr,0,&props,&emoji_atlas);
    if(FAILED(hr))return hr;
    // Uninitialized portions are never drawn. Each referenced slot is filled
    // completely, synchronously, before BeginDraw.
    atlas_width=COMPACT_WIDTH;atlas_height=COMPACT_HEIGHT;
    ++atlas_loads;atlas_last_error=S_OK;
    compact_texture_time.add(ms(tick()-start));
    memory_atlas_bitmap=sample_memory();
    return S_OK;
}
HRESULT load_compact_block(UINT block,UINT slot){
    const UINT64 start=tick();
    uint32_t length=0;const uint8_t* data=remoji_atlas_page(block,&length);
    if(!length)return E_INVALIDARG;
    IWICStream* stream=nullptr;IWICBitmapDecoder* decoder=nullptr;
    IWICBitmapFrameDecode* frame=nullptr;IWICFormatConverter* converter=nullptr;
    HRESULT hr=wic_factory->CreateStream(&stream);
    if(SUCCEEDED(hr))hr=stream->InitializeFromMemory(const_cast<BYTE*>(data),length);
    if(SUCCEEDED(hr))hr=wic_factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnDemand,&decoder);
    if(SUCCEEDED(hr))hr=decoder->GetFrame(0,&frame);
    UINT width=0,height=0;
    if(SUCCEEDED(hr))hr=frame->GetSize(&width,&height);
    if(SUCCEEDED(hr)&&(width!=BLOCK_WIDTH||height!=ATLAS_TILE))hr=E_INVALIDARG;
    if(SUCCEEDED(hr))hr=wic_factory->CreateFormatConverter(&converter);
    if(SUCCEEDED(hr))hr=converter->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,
        WICBitmapDitherTypeNone,nullptr,0.,WICBitmapPaletteTypeCustom);
    // One small reusable-scope staging buffer; no large decoded PNG or
    // per-block Direct2D bitmap retained. Copy the full premultiplied strip.
    std::array<BYTE,BLOCK_BYTES> pixels;
    if(SUCCEEDED(hr)){
        const UINT64 decode_start=tick();
        hr=converter->CopyPixels(nullptr,BLOCK_WIDTH*4,BLOCK_BYTES,pixels.data());
        compact_decode_time.add(ms(tick()-decode_start));
        peak_app_staging_bytes=std::max(peak_app_staging_bytes,UINT64(BLOCK_BYTES));
    }
    release(converter);release(frame);release(decoder);release(stream);
    if(SUCCEEDED(hr)){
        const UINT left=(slot%BLOCK_COLS)*BLOCK_WIDTH,top=(slot/BLOCK_COLS)*ATLAS_TILE;
        const D2D1_RECT_U dst={left,top,left+BLOCK_WIDTH,top+ATLAS_TILE};
        const UINT64 upload_start=tick();
        hr=emoji_atlas->CopyFromMemory(&dst,pixels.data(),BLOCK_WIDTH*4);
        compact_upload_time.add(ms(tick()-upload_start));
    }
    if(SUCCEEDED(hr))++block_uploads;
    compact_block_time.add(ms(tick()-start));
    return hr;
}
// Pin every required block for this frame before admitting any miss. Even
// with forty unrelated search results, no slot used by the current page can
// be evicted to make room for a later cell in the same frame.
HRESULT prepare_compact_page(){
    const UINT64 start=tick();
    std::array<UINT,std::tuple_size<decltype(page_cells)>::value> needed{};
    UINT count=0;
    for(UINT n=0;n<page_count;n++){
        const auto& cell=page_cells[n];
        if(cell.kind!=1||!atlas_source(cell.id))continue;
        const UINT block=cell.id/BLOCK_TILES;
        if(std::find(needed.begin(),needed.begin()+count,block)==needed.begin()+count)
            needed[count++]=block;
    }
    if(!count)return S_OK;
    const bool created=!emoji_atlas;
    HRESULT hr=create_compact_atlas();
    for(UINT n=0;SUCCEEDED(hr)&&n<count;n++){
        const UINT block=needed[n];
        UINT slot=compact_slot(block);
        if(slot!=NO_BLOCK){++block_hits;block_slots[slot].used=++block_clock;continue;}
        ++block_misses;
        UINT victim=NO_BLOCK;
        for(UINT i=0;i<BLOCK_SLOTS;i++){
            const auto& entry=block_slots[i];
            if(entry.block==NO_BLOCK){victim=i;break;}
            if(std::find(needed.begin(),needed.begin()+count,entry.block)!=needed.begin()+count)continue;
            if(victim==NO_BLOCK||entry.used<block_slots[victim].used)victim=i;
        }
        if(victim==NO_BLOCK){hr=E_FAIL;break;}
        const bool evict=block_slots[victim].block!=NO_BLOCK;
        hr=load_compact_block(block,victim);
        if(SUCCEEDED(hr)){
            if(evict)++block_evictions;
            block_slots[victim]={block,++block_clock};
        }
    }
    if(created&&SUCCEEDED(hr))memory_atlas_after=sample_memory();
    compact_prepare_time.add(ms(tick()-start));
    return hr;
}
bool prepare_visible_atlas(){
    const HRESULT hr=prepare_compact_page();
    if(SUCCEEDED(hr))return true;
    // Target loss is recoverable: recreate the texture and start with an
    // empty cache on the next paint. Other failures use the monochrome
    // renderer for the complete page; selecting atlas mode retries it.
    if(hr==D2DERR_RECREATE_TARGET){
        atlas_last_error=hr;++atlas_failures;discard_target();return false;
    }
    atlas_error(hr);
    return true;
}
bool has_atlas_tile(UINT id){
    return emoji_atlas&&compact_slot(id/BLOCK_TILES)!=NO_BLOCK;
}
void paint_atlas_tile(UINT id,float x,float y,float width,float height){
    // Fixed 96-DPI source bitmap; a transparent one-pixel border prevents
    // adjacent tiles from bleeding when scaled on higher-DPI screens.
    const UINT slot=compact_slot(id/BLOCK_TILES);
    if(slot==NO_BLOCK)return;
    const UINT left=(slot%BLOCK_COLS)*BLOCK_WIDTH+(id%BLOCK_TILES)*ATLAS_TILE;
    const UINT top=(slot/BLOCK_COLS)*ATLAS_TILE;
    const D2D1_RECT_F src=D2D1::RectF(float(left),float(top),float(left+ATLAS_TILE),float(top+ATLAS_TILE));
    const float side=std::min({width,height,EMOJI_DIP});
    const D2D1_RECT_F dst=D2D1::RectF(x+(width-side)*.5f,y+(height-side)*.5f,
        x+(width+side)*.5f,y+(height+side)*.5f);
    rt->DrawBitmap(emoji_atlas,&dst,1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&src);
}
bool make_target(){
    if(rt)return true;
    RECT r{};GetClientRect(window,&r);
    auto props=D2D1::RenderTargetProperties(target_mode==TargetMode::Software
        ?D2D1_RENDER_TARGET_TYPE_SOFTWARE:D2D1_RENDER_TARGET_TYPE_DEFAULT);
    props.dpiX=float(dpi);props.dpiY=float(dpi);
    memory_target_before=sample_memory();
    target_last_error=d2d->CreateHwndRenderTarget(props,D2D1::HwndRenderTargetProperties(window,
        D2D1::SizeU(std::max<LONG>(1,r.right),std::max<LONG>(1,r.bottom))),&rt);
    if(SUCCEEDED(target_last_error))
        target_last_error=rt->CreateSolidColorBrush(color(0xffffff),&brush);
    // Never switch target types silently: a failed software target must not
    // be counted as a successful comparison with the automatic target.
    if(FAILED(target_last_error))discard_target();
    memory_target_after=sample_memory();
    return SUCCEEDED(target_last_error);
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
UINT grid_item(float x,float y){
    if(x<GRID_LEFT||x>=GRID_RIGHT||y<GRID_TOP||y>=GRID_BOTTOM)return quick_select::no_item;
    const UINT col=UINT((x-GRID_LEFT)/cell_w()),row=UINT((y-GRID_TOP)/cell_h());
    if(col>=columns()||row>=rows())return quick_select::no_item;
    const UINT n=row*columns()+col;
    return n<page_size()&&offset+n<result_count?offset+n:quick_select::no_item;
}
UINT tab_item(float x,float y){
    if(x<10||x>=WIDTH-10||y<TAB_TOP||y>=TAB_BOTTOM)return quick_select::no_item;
    UINT i=UINT((x-10)/((WIDTH-20)/5));
    return i<5?i:quick_select::no_item;
}
bool pointer_over_picker(POINT p){
    const HWND under=WindowFromPoint(p);
    return under==window||(under&&IsChild(window,under));
}
bool physical_key_down(UINT vk){return (GetAsyncKeyState(int(vk))&0x8000)!=0;}
UINT physical_modifiers(){
    return (physical_key_down(VK_CONTROL)?MOD_CONTROL:0)|
        (physical_key_down(VK_SHIFT)?MOD_SHIFT:0)|
        (physical_key_down(VK_MENU)?MOD_ALT:0)|
        ((physical_key_down(VK_LWIN)||physical_key_down(VK_RWIN))?MOD_WIN:0);
}
bool quick_chord_down(){return physical_key_down(quick_key)&&(physical_modifiers()&quick_mods)==quick_mods;}
bool quick_scroll_key(WPARAM vk){return vk==VK_SPACE&&quick_key!=VK_SPACE;}
bool quick_related_key(WPARAM vk){
    return vk==quick_key||vk==VK_CONTROL||vk==VK_LCONTROL||vk==VK_RCONTROL||
        vk==VK_SHIFT||vk==VK_LSHIFT||vk==VK_RSHIFT||
        vk==VK_MENU||vk==VK_LMENU||vk==VK_RMENU||vk==VK_LWIN||vk==VK_RWIN;
}
void stop_quick(bool restore_pointer=false,bool cancelled=true){
    if(!quick.running())return;
    const bool tracked=quick.tracking();
    if(tracked&&cancelled)++quick_cancelled;
    KillTimer(window,QUICK_TIMER);
    quick.reset();
    quick_key=quick_mods=0;
    if(tracked){
        // No cursor lock, global hook, capture or ShowCursor balance. Only
        // restore the origin on a deliberate completion/cancellation while
        // the picker is still foreground. Never warp on focus loss or click.
        if(restore_pointer&&shown&&GetForegroundWindow()==window)SetCursorPos(quick_origin.x,quick_origin.y);
        POINT p{};
        if(GetCursorPos(&p)&&pointer_over_picker(p))SetCursor(LoadCursorW(nullptr,IDC_ARROW));
        redraw();
    }
}
void view_changed(bool keep_quick=false){
    if(!keep_quick)stop_quick(false);
    else quick.invalidate_view();
    if(view_ready_tick)++abandoned_views;
    view_ready_tick=tick();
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
int scroll_to_row(int64_t row,bool keep_quick=false){
    if(!result_count)return 0;
    const UINT next=UINT(std::clamp<int64_t>(row,0,max_scroll_row()))*columns();
    if(next==offset)return 0;
    const int changed=int(next/columns())-int(offset/columns());
    offset=next;
    const UINT end=std::min(result_count-1,offset+page_size()-1);
    selected=std::clamp(selected,offset,end);
    if(keep_quick)quick.moved=true;
    view_changed(keep_quick);redraw();
    return changed;
}
int scroll_rows(int delta,bool keep_quick=false){return scroll_to_row(int64_t(offset/columns())+delta,keep_quick);}
void stop_scroll_drag(){
    bool was=scroll_dragging;
    scroll_dragging=false;
    if(was&&GetCapture()==window)ReleaseCapture();
    if(was)redraw();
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
        scroll_dragging=true;scroll_grab=y-s.thumb_top;SetCapture(window);redraw();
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
        cell.kind=remoji_kind(offset+n);cell.id=remoji_item_id(offset+n);cell.pinned=remoji_pinned(offset+n);
    }
}
void query(bool quick_tab=false){
    if(scroll_dragging)stop_scroll_drag();
    wchar_t q[256]{};GetWindowTextW(edit,q,256);
    UINT64 start=tick();remoji_query(tab,q,uint32_t(wcslen(q)));
    result_count=remoji_count();++view_revision;search_latency.add(ms(tick()-start));++searches;
    selected=offset=0;ensure_visible();view_changed(quick_tab);redraw();
}
void set_tab(UINT value,bool quick_tab=false){stop_scroll_drag();tab=value%5;selected=offset=0;wheel_remainder=0;query(quick_tab);}
void move_selection(int delta){
    if(!result_count)return;
    int64_t n=int64_t(selected)+delta;
    selected=UINT(std::clamp<int64_t>(n,0,int64_t(result_count)-1));
    const UINT old_offset=offset;
    ensure_visible();if(old_offset!=offset)view_changed();redraw();
}
void paint(){
    // A pending WM_PAINT must not recreate resources after a hidden eviction.
    if(!shown){PAINTSTRUCT p{};BeginPaint(window,&p);EndPaint(window,&p);return;}
    const UINT64 paint_start=tick();
    const bool created=!rt;
    if(!make_target()){
        // Device/driver failure is visible, rather than a silently blank picker.
        PAINTSTRUCT p{};HDC dc=BeginPaint(window,&p);
        RECT r{};GetClientRect(window,&r);
        FillRect(dc,&r,reinterpret_cast<HBRUSH>(COLOR_WINDOW+1));
        const wchar_t* message=target_mode==TargetMode::Software
            ?tr(ui_text::software_target_error)
            :tr(ui_text::d2d_target_error);
        DrawTextW(dc,message,-1,&r,DT_CENTER|DT_WORDBREAK);
        EndPaint(window,&p);
        return;
    }
    if(created)target_creation.add(ms(tick()-paint_start));
    PAINTSTRUCT p{};BeginPaint(window,&p);
    UINT64 start=tick();
    // Resolve every required color tile before BeginDraw. No pending tiles
    // or mid-frame eviction: the page appears complete in a single paint.
    if(!capture){
        snapshot_page();
        if(use_atlas()&&!prepare_visible_atlas()){EndPaint(window,&p);redraw();return;}
    }
    const UINT64 command_start=tick();
    rt->BeginDraw();rt->Clear(color(0x111418));
    text(L"REMOJI / 1.0.10",title_font,12,2,290,25,0x9fe0c0);
    text(tr(ui_text::menu_title),regular,WIDTH-97,2,89,25,0x9fe0c0);
    if(capture)text(tr(ui_text::capture_hotkey),small_font,12,GRID_TOP,WIDTH-24,36,0xdcdcaa);
    const wchar_t* tabs[]={tr(ui_text::used),tr(ui_text::emoji),tr(ui_text::kaomoji),tr(ui_text::symbols),tr(ui_text::extra)};
    for(UINT i=0;i<5;i++){
        float x=10+i*(WIDTH-20)/5;
        if(i==tab)rect(x,TAB_TOP,(WIDTH-20)/5-2,TAB_BOTTOM-TAB_TOP,0x245044);
        const bool dwelling=quick.tracking()&&i==quick.pending_tab;
        if(dwelling)rect(x,TAB_BOTTOM-2,(WIDTH-20)/5-2,2,0x9fe0c0);
        text(tabs[i],regular,x+7,TAB_TOP,(WIDTH-20)/5-9,TAB_BOTTOM-TAB_TOP,
            i==tab?0xffffff:dwelling?0x9fe0c0:0x9ba8b5);
    }
    line(10,TAB_BOTTOM,WIDTH-10,TAB_BOTTOM,0x456259);
    if(!capture){
        if(!result_count)text(tr(ui_text::no_results),regular,18,GRID_TOP+10,WIDTH-36,30,0x8c939a);
        const UINT cols=columns();
        const UINT highlighted=quick.tracking()?quick.candidate:selected;
        for(UINT n=0;n<page_count;n++){
            UINT i=offset+n;float x=GRID_LEFT+(n%cols)*cell_w(), y=GRID_TOP+(n/cols)*cell_h();
            if(i==highlighted){rect(x+1,y+1,cell_w()-2,cell_h()-2,0x24493d);line(x+1,y+cell_h()-2,x+cell_w()-1,y+cell_h()-2,0x9fe0c0);}
            const auto& cell=page_cells[n];
            const UINT source=cell.kind==1&&use_atlas()&&has_atlas_tile(cell.id)?atlas_source(cell.id):0;
            if(source){
                if(source==1)++fluent_draws;else ++twemoji_draws;
                paint_atlas_tile(cell.id,x+3,y+1,cell_w()-6,cell_h()-2);
            }else{
                if(cell.kind==1&&emoji_mode==EmojiMode::Atlas)++mono_fallback_draws;
                auto* font=cell.kind==1?emoji_font:cell.kind==3?symbol_font:kao_font;
                text(cell.value,font,x+3,y+1,cell_w()-6,cell_h()-2,0xe9f0e9,
                    cell.kind==1&&emoji_mode==EmojiMode::Direct);
            }
            if(cell.pinned)text(L"*",small_font,x+4,y,12,12,0xe9d783);
        }
        paint_scrollbar();
    }
    line(10,GRID_BOTTOM,WIDTH-10,GRID_BOTTOM,0x456259);
    wchar_t description[256]{}, count[64]{};
    const UINT described=quick.tracking()?quick.candidate:selected;
    if(described<result_count)remoji_item(described,1,description,256);
    swprintf_s(count,L"%u / %u",described<result_count?described+1:0,result_count);
    text(description,small_font,12,GRID_BOTTOM+3,WIDTH-110,20,0xaed0bc);
    text(count,small_font,WIDTH-93,GRID_BOTTOM+3,83,20,0xaed0bc);
    if(quick.tracking()){
        text(quick.phase==quick_select::Phase::Cancelling?tr(ui_text::cancelled):
            quick.scrolling?tr(ui_text::scrolling):
            quick.phase==quick_select::Phase::Releasing?tr(ui_text::releasing):
            quick.pending_tab!=quick_select::no_item?tr(ui_text::dwell):
            tr(ui_text::choose),small_font,12,366,WIDTH-24,18,0x9fe0c0);
        text(quick_key==VK_SPACE?tr(ui_text::wheel):
            tr(ui_text::space_wheel),small_font,12,384,WIDTH-24,18,0xa0a8ad);
    }else{
        text(tr(ui_text::normal_keys),small_font,12,366,WIDTH-24,18,0xa0a8ad);
        text(tr(ui_text::menu_keys),small_font,12,384,WIDTH-24,18,0xa0a8ad);
    }
    const UINT64 enddraw_start=tick();
    HRESULT hr=rt->EndDraw();const UINT64 enddraw_end=tick();EndPaint(window,&p);
    if(hr==D2DERR_RECREATE_TARGET){discard_target();redraw();return;}
    if(SUCCEEDED(hr)){
        UINT64 end=tick();double duration=ms(end-start);
        paint_latency.add(duration);
        paint_commands.add(ms(enddraw_start-command_start));
        paint_enddraw.add(ms(enddraw_end-enddraw_start));
        paint_by_tab[tab].add(duration);
        if(first_draw_tick){
            paint_first.add(duration);double opening=ms(end-first_draw_tick);
            open_latency.add(opening);if(last_idle_ms>=300000)open_after_long_idle.add(opening);first_draw_tick=0;
        }else paint_followup.add(duration);
        if(!capture){
            if(view_ready_tick){page_ready.add(ms(end-view_ready_tick));view_ready_tick=0;}
            if(open_ready_tick){
                const double opening=ms(end-open_ready_tick);
                open_ready.add(opening);opens_by_resource_state[UINT(opening_state)].add(opening);
                open_ready_tick=0;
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
    stop_quick(restore);
    if(!shown)return;
    shown=false;capture=false;stop_scroll_drag();
    if(view_ready_tick)++abandoned_views;view_ready_tick=open_ready_tick=0;ShowWindow(window,SW_HIDE);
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
quick_select::ScrollBounds quick_scroll_bounds(POINT anchor){
    // Snapshot screen bounds once per Space press, including the taskbar.
    // The top and bottom pixel both reach full speed, even when the anchor
    // is off-center or the monitor has negative virtual-desktop coordinates.
    MONITORINFO info{};info.cbSize=sizeof(info);
    if(GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&info))
        return {float(info.rcMonitor.top)/scale(),float(info.rcMonitor.bottom-1)/scale()};
    const int top=GetSystemMetrics(SM_YVIRTUALSCREEN),height=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    return {float(top)/scale(),float(top+std::max(1,height)-1)/scale()};
}
void advance_quick(){
    if(!quick.running())return;
    if(!shown||GetForegroundWindow()!=window){stop_quick(false);return;}
    POINT p{};
    if(!GetCursorPos(&p)){stop_quick(false);return;}
    POINT client=p;
    if(!ScreenToClient(window,&client)){stop_quick(false);return;}
    const float dx=float(p.x-quick_origin.x)/scale(),dy=float(p.y-quick_origin.y)/scale();
    const bool moved=dx*dx+dy*dy>=quick_select::dead_zone_dip*quick_select::dead_zone_dip;
    const bool inside=pointer_over_picker(p);
    const float x=client.x/scale(),y=client.y/scale();
    const UINT hovered=inside?grid_item(x,y):quick_select::no_item;
    const UINT hovered_tab=inside?tab_item(x,y):quick_select::no_item;
    const UINT mods=physical_modifiers();
    const bool key_down=physical_key_down(quick_key);
    const bool scroll_down=quick_key!=VK_SPACE&&physical_key_down(VK_SPACE);
    const auto previous_phase=quick.phase;
    const bool previously_scrolling=quick.scrolling;
    const auto bounds=scroll_down&&!previously_scrolling&&
        (previous_phase==quick_select::Phase::Pending||previous_phase==quick_select::Phase::Tracking)&&
        key_down&&(mods&quick_mods)==quick_mods?quick_scroll_bounds(p):quick_select::ScrollBounds{};
    const UINT previous_candidate=quick.candidate,previous_tab=quick.pending_tab;
    const auto outcome=quick.update(ms(tick()-init_tick),key_down&&(mods&quick_mods)==quick_mods,
        !key_down&&!mods,moved,hovered,!first_draw_tick&&!view_ready_tick,hovered_tab,tab,scroll_down,float(p.y)/scale(),bounds);
    if(previous_phase==quick_select::Phase::Pending&&quick.tracking())++quick_activated;
    if(!previously_scrolling&&quick.scrolling)++quick_scroll_sessions;
    if(inside&&(previous_phase!=quick.phase||previously_scrolling!=quick.scrolling)&&quick.tracking())
        SetCursor(LoadCursorW(nullptr,quick.scrolling?IDC_SIZENS:IDC_CROSS));
    switch(outcome){
    case quick_select::Outcome::Tap:
        ++quick_taps;stop_quick(false,false);return;
    case quick_select::Outcome::Timeout:
        ++quick_timeouts;
        [[fallthrough]];
    case quick_select::Outcome::Cancel:
        hide_picker(true);return;
    case quick_select::Outcome::Commit:{
        const UINT choice=quick.candidate;
        stop_quick(true,false);
        if(choice>=result_count){++quick_cancelled;hide_picker(true);return;}
        selected=choice;
        const UINT64 before=inserts,before_paste=pastes;
        select_item(false);
        if(inserts!=before)++quick_picks;else ++quick_cancelled;
        if(pastes!=before_paste)++quick_pastes;
        return;}
    case quick_select::Outcome::SwitchTab:
        // Intentional tab/scroll changes retain the original target and
        // timer. The new page must be painted before selection.
        if(hovered_tab<5&&hovered_tab!=tab){++quick_tab_switches;set_tab(hovered_tab,true);}
        else stop_quick(false);
        return;
    case quick_select::Outcome::Scroll:
        quick_space_rows+=std::abs(scroll_rows(quick.scroll_delta,true));
        break;
    case quick_select::Outcome::None:break;
    }
    if(previous_phase!=quick.phase||previously_scrolling!=quick.scrolling||
        previous_candidate!=quick.candidate||previous_tab!=quick.pending_tab)redraw();
}
void picker_wheel(WPARAM wp){
    if(!shown||capture)return;
    bool keep_quick=false;
    if(quick.running()){
        if(quick.phase==quick_select::Phase::Cancelling||
            (quick.scrolling&&!quick_chord_down())){
            advance_quick();return;
        }
        if(quick.phase==quick_select::Phase::Releasing){
            // A wheel event after the choice was frozen must not paste
            // an item from a different page.
            stop_quick(false);return;
        }
        keep_quick=quick_chord_down();
        if(!keep_quick)stop_quick(false);
        else if(quick.pending_tab!=quick_select::no_item){quick.invalidate_view();redraw();}
    }
    wheel_remainder+=GET_WHEEL_DELTA_WPARAM(wp);
    const int notches=wheel_remainder/WHEEL_DELTA;
    wheel_remainder%=WHEEL_DELTA;
    if(notches){
        const int changed=scroll_rows(-notches*2,keep_quick);
        if(keep_quick)quick_wheel_rows+=std::abs(changed);
    }
}
void place(){
    // The cursor is the anchor even if the original app exposes a text caret.
    POINT p{};GetCursorPos(&p);
    HMONITOR mon=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
    MONITORINFO m{};m.cbSize=sizeof(m);
    if(!GetMonitorInfoW(mon,&m)){m.rcWork={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};}
    // Move first to let per-monitor DPI notification update our pixel size.
    SetWindowPos(window,nullptr,p.x,p.y,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE);
    UINT current=GetDpiForWindow(window);if(current)dpi=current;
    const int w=px(WIDTH),h=px(HEIGHT);
    const int left=std::clamp<int>(p.x-w/2,m.rcWork.left,std::max<int>(m.rcWork.left,m.rcWork.right-w));
    const int top=std::clamp<int>(p.y-h/2,m.rcWork.top,std::max<int>(m.rcWork.top,m.rcWork.bottom-h));
    SetWindowPos(window,HWND_TOPMOST,left,top,w,h,SWP_NOACTIVATE);
    layout_edit();
}
void show_picker(bool from_hotkey=false){
    if(shown){hide_picker(true);return;}
    first_draw_tick=tick();open_ready_tick=first_draw_tick;memory_before_open=sample_memory();
    opening_state=!use_atlas()?OpeningState::OtherRenderer:
        !rt?OpeningState::ColdTarget:emoji_atlas?OpeningState::RetainedAtlas:OpeningState::TargetOnly;
    if(hide_tick){
        UINT64 dt=first_draw_tick-hide_tick;last_idle_ms=ms(dt);idle_gap.add(last_idle_ms);idle_sample_ticks+=dt;
        UINT64 cpu=cpu_now();if(cpu>=idle_cpu_start)idle_cpu_ticks+=cpu-idle_cpu_start;
    }
    target=from_hotkey?GetForegroundWindow():nullptr;if(target==window)target=nullptr;
    tab=0;selected=offset=0;capture=false;wheel_remainder=0;
    changing=true;SetWindowTextW(edit,L"");changing=false;
    place();shown=true;++opens;query();ShowWindow(window,SW_SHOWNORMAL);
    SetForegroundWindow(window);SetFocus(edit);InvalidateRect(window,nullptr,FALSE);
    UpdateWindow(window);
}
void open_from_hotkey(LPARAM lp){
    if(shown||!settings.quick_select){show_picker(true);return;}
    POINT origin{};const bool valid_origin=GetCursorPos(&origin)!=FALSE;
    const double started=ms(tick()-init_tick);
    const UINT key=HIWORD(lp),mods=LOWORD(lp)&MOD_MASK;
    show_picker(true);
    // A short tap may already have ended during the synchronous first paint.
    // In that case do not start a timer or enter gesture mode.
    if(!shown||!valid_origin||!key||!mods||GetForegroundWindow()!=window)return;
    if(!physical_key_down(key)||(physical_modifiers()&mods)!=mods){++quick_taps;return;}
    quick_origin=origin;quick_key=key;quick_mods=mods;
    quick.arm(started);
    if(!SetTimer(window,QUICK_TIMER,QUICK_INTERVAL_MS,nullptr)){
        quick.reset();quick_key=quick_mods=0;++quick_timer_failures;return;
    }
    ++quick_armed;
}
NOTIFYICONDATAW nid(){
    NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=window;n.uID=1;
    n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;n.uCallbackMessage=WM_TRAY;
    n.hIcon=tray_icon;wcscpy_s(n.szTip,L"REmoji");return n;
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
std::wstring hotkey_label(bool localized=false){
    std::wstring s;
    if(settings.modifiers&MOD_CONTROL)s+=L"Ctrl+";
    if(settings.modifiers&MOD_SHIFT)s+=L"Shift+";
    if(settings.modifiers&MOD_ALT)s+=L"Alt+";
    if(settings.modifiers&MOD_WIN)s+=L"Win+";
    wchar_t key[64]{};UINT scan=MapVirtualKeyW(settings.key,MAPVK_VK_TO_VSC);
    if(GetKeyNameTextW(LONG(scan<<16),key,64))s+=key;else s+=std::to_wstring(settings.key);
    if(!custom_registered)s+=localized?tr(ui_text::unavailable):L" (unavailable)";
    return s;
}
std::wstring stats(){
    std::wostringstream out;out<<std::fixed<<std::setprecision(3);
    out<<L"REmoji 1.0.10 | Win32 / Direct2D / DirectWrite | Unicode Emoji 15.1\r\n";
    wchar_t cpu[512]{};GetEnvironmentVariableW(L"PROCESSOR_IDENTIFIER",cpu,512);
    SYSTEM_INFO si{};GetNativeSystemInfo(&si);
    out<<L"CPU: "<<cpu<<L" | logical processors: "<<si.dwNumberOfProcessors<<L"\r\n";
    out<<L"UI language: "<<ui_text::language_name(language)<<L" | preference: "<<ui_text::preference_name(settings.language)<<L"\r\n";
    out<<L"UI font: "<<ui_family<<L" | app icon: "<<(owns_app_icon?L"Fluent Flat":L"system fallback")<<L"\r\n";
    out<<L"Emoji renderer: "<<mode_name()<<L" | mode changes: "<<mode_changes<<L"\r\n";
    out<<L"D2D render target mode: "<<(target_mode==TargetMode::Software?L"Software (forced)":L"Automatic (hardware preferred)")
       <<L" | last creation HRESULT=0x"<<std::hex<<uint32_t(target_last_error)<<std::dec<<L"\r\n";
    out<<L"DPI: "<<dpi<<L" | entries: "<<remoji_catalog_count()<<L" | total uptime: "<<ms(tick()-init_tick)/1000<<L" s\r\n";
    const auto current_memory=sample_memory();
    if(current_memory.valid){
        out<<L"Working set: "<<current_memory.working<<L" MiB | peak: "<<current_memory.peak_working
           <<L" MiB | private commit: "<<current_memory.private_commit<<L" MiB\r\n";
        if(current_memory.private_working_valid)out<<L"Private working set (resident): "<<current_memory.private_working<<L" MiB\r\n";
        else out<<L"Private working set: unavailable on this Windows version\r\n";
    }
    out<<L"Live graphics: target="<<(rt?L"yes":L"no")<<L" | atlas="<<(emoji_atlas?L"yes":L"no")<<L"\r\n";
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
    open_latency.report(out,L"Open to first paint (complete page)");
    open_ready.report(out,L"Open to first fully painted page");
    opens_by_resource_state[0].report(out,L"Open / started with atlas retained");
    opens_by_resource_state[1].report(out,L"Open / started with target only");
    opens_by_resource_state[2].report(out,L"Open / started without target");
    opens_by_resource_state[3].report(out,L"Open / other renderer");
    page_ready.report(out,L"View change to fully painted page");open_after_long_idle.report(out,L"Open after >=5 min hidden");paint_latency.report(out,L"Paint total (excluding target creation)");
    target_creation.report(out,L"Render target creation");
    print_memory(out,L"Render target memory before creation",memory_target_before);
    print_memory(out,L"Render target memory after creation",memory_target_after);
    paint_first.report(out,L"First paint after opening");
    paint_followup.report(out,L"Subsequent paints");
    paint_commands.report(out,L"Paint command generation (excluding atlas load)");
    paint_enddraw.report(out,L"EndDraw (driver/flush/presentation)");
    const wchar_t* labels[]={L"Paint / used",L"Paint / emoji",L"Paint / kaomoji",L"Paint / symbols",L"Paint / extra"};
    for(UINT i=0;i<5;i++)paint_by_tab[i].report(out,labels[i]);
    out<<L"Visible page cache: hits="<<page_cache_hits<<L" misses="<<page_cache_misses<<L"\r\n";
    uint32_t source_count=0;
    const uint8_t* sources=remoji_atlas_sources(&source_count);
    UINT fluent=0,twemoji=0,fallback=0;
    for(UINT i=0;i<source_count;i++){
        if(sources[i]==1)++fluent;else if(sources[i]==2)++twemoji;else ++fallback;
    }
    out<<L"Embedded compact atlas: "<<remoji_atlas_pages_size()<<L" bytes | Fluent Flat="<<fluent
       <<L" | Twemoji="<<twemoji<<L" | missing artwork="<<fallback<<L" | indexed="<<source_count<<L"\r\n";
    out<<L"Atlas texture: "<<atlas_width<<L"x"<<atlas_height<<L" | bitmap bytes="<<UINT64(atlas_width)*atlas_height*4
       <<L" | loads="<<atlas_loads<<L" | failures="<<atlas_failures
       <<L" | last HRESULT=0x"<<std::hex<<uint32_t(atlas_last_error)<<std::dec<<L"\r\n";
    out<<L"Emoji draws: Fluent="<<fluent_draws<<L" | Twemoji="<<twemoji_draws
       <<L" | monochrome fallback="<<mono_fallback_draws<<L" | superseded views="<<abandoned_views<<L"\r\n";
    UINT block_resident=0;
    for(const auto& slot:block_slots)if(slot.block!=NO_BLOCK)++block_resident;
    out<<L"Atlas layout: Compact PNG strips | tiles/block="<<BLOCK_TILES
       <<L" | cache slots="<<BLOCK_SLOTS<<L" | capacity bytes="<<UINT64(COMPACT_WIDTH)*COMPACT_HEIGHT*4<<L"\r\n";
    out<<L"Compact cache: "<<block_resident<<L"/"<<BLOCK_SLOTS<<L" blocks | hits="<<block_hits
       <<L" | misses="<<block_misses<<L" | uploads="<<block_uploads<<L" | evictions="<<block_evictions<<L"\r\n";
    compact_texture_time.report(out,L"Compact texture creation");
    compact_prepare_time.report(out,L"Compact prepare complete page");
    compact_block_time.report(out,L"Compact block load incl WIC setup/cleanup");
    compact_decode_time.report(out,L"Compact decode one block");
    compact_upload_time.report(out,L"Compact upload one block");
    out<<L"Peak explicit atlas staging bytes (excludes WIC/driver): "<<peak_app_staging_bytes<<L"\r\n";
    print_memory(out,L"Atlas memory before creation",memory_atlas_before);
    print_memory(out,L"Atlas memory after bitmap creation",memory_atlas_bitmap);
    print_memory(out,L"Atlas memory after first complete page",memory_atlas_after);
    search_latency.report(out,L"Search/filter");insert_latency.report(out,L"Selection/copy/dispatch");
    idle_gap.report(out,L"Hidden intervals");
    out<<L"Hotkey: "<<hotkey_label()<<L" | Win+.: "<<(dot_registered?L"registered":L"reserved/unavailable")
       <<L" | Emoji key: "<<(emoji_registered?L"registered":L"reserved/unavailable")<<L"\r\n";
    out<<L"Quick select: "<<(settings.quick_select?L"on":L"off")<<L" | armed="<<quick_armed
       <<L" | taps="<<quick_taps<<L" | gestures="<<quick_activated<<L" | picks="<<quick_picks
       <<L" | pasted="<<quick_pastes<<L" | cancelled="<<quick_cancelled<<L" | timeouts="<<quick_timeouts
       <<L" | tab switches="<<quick_tab_switches<<L" | space scrolls="<<quick_scroll_sessions
       <<L" | space rows="<<quick_space_rows<<L" | wheel rows="<<quick_wheel_rows<<L" | timer ticks="<<quick_ticks<<L" | timer failures="<<quick_timer_failures
       <<L" | timer active="<<(quick.running()?L"yes":L"no")<<L"\r\n";
    out<<L"Tray: "<<(tray_added?L"on":L"off")<<L" | persistent settings: "<<(settings.autostart?L"autostart":L"manual")<<L"\r\n";
    return out.str();
}
enum MenuId {MENU_OPEN=100,MENU_STATS,MENU_TRAY,MENU_START,MENU_HOTKEY,MENU_PASTE,MENU_SETTING_FILE,MENU_QUIT,MENU_PIN,MENU_ATLAS,MENU_MONO,MENU_DIRECT,MENU_QUICK,MENU_LANG_SYSTEM,MENU_LANG_EN,MENU_LANG_ES};
void change_mode(EmojiMode mode){
    ++mode_changes;release_atlas();emoji_mode=mode;atlas_failed=false;
    view_changed();redraw();
}
void menu(POINT p){
    stop_quick(false);
    HMENU m=CreatePopupMenu();if(!m)return;
    AppendMenuW(m,MF_STRING,MENU_OPEN,shown?tr(ui_text::hide):tr(ui_text::open));
    AppendMenuW(m,MF_STRING,MENU_STATS,tr(ui_text::stats));
    if(shown&&result_count)AppendMenuW(m,MF_STRING,MENU_PIN,remoji_pinned(selected)?tr(ui_text::unpin):tr(ui_text::pin));
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    auto key=tr(ui_text::change_hotkey)+hotkey_label(true)+L")";
    AppendMenuW(m,MF_STRING,MENU_HOTKEY,key.c_str());
    if(!emoji_registered)AppendMenuW(m,MF_STRING|MF_GRAYED,0,tr(ui_text::emoji_reserved));
    if(!dot_registered)AppendMenuW(m,MF_STRING|MF_GRAYED,0,tr(ui_text::win_dot_reserved));
    AppendMenuW(m,MF_STRING|(settings.paste?MF_CHECKED:0),MENU_PASTE,tr(ui_text::auto_paste));
    AppendMenuW(m,MF_STRING|(settings.quick_select?MF_CHECKED:0),MENU_QUICK,tr(ui_text::quick_select));
    AppendMenuW(m,MF_STRING|(settings.autostart?MF_CHECKED:0),MENU_START,tr(ui_text::autostart));
    AppendMenuW(m,MF_STRING|(tray_added?MF_CHECKED:0),MENU_TRAY,tr(ui_text::tray));
    AppendMenuW(m,MF_STRING,MENU_SETTING_FILE,tr(ui_text::settings_folder));
    HMENU render_menu=CreatePopupMenu();
    if(render_menu){
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Atlas&&!atlas_failed?MF_CHECKED:0),MENU_ATLAS,tr(ui_text::atlas));
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Monochrome||atlas_failed?MF_CHECKED:0),MENU_MONO,tr(ui_text::monochrome));
        AppendMenuW(render_menu,MF_STRING|(emoji_mode==EmojiMode::Direct?MF_CHECKED:0),MENU_DIRECT,tr(ui_text::direct_color));
        AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(render_menu),tr(ui_text::renderer));
    }
    HMENU lang_menu=CreatePopupMenu();
    if(lang_menu){
        AppendMenuW(lang_menu,MF_STRING|(settings.language==0?MF_CHECKED:0),MENU_LANG_SYSTEM,tr(ui_text::system_language));
        AppendMenuW(lang_menu,MF_STRING|(settings.language==1?MF_CHECKED:0),MENU_LANG_EN,tr(ui_text::english));
        AppendMenuW(lang_menu,MF_STRING|(settings.language==2?MF_CHECKED:0),MENU_LANG_ES,tr(ui_text::spanish));
        if(!AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(lang_menu),tr(ui_text::language)))DestroyMenu(lang_menu);
    }
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING,MENU_QUIT,tr(ui_text::exit));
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
            MessageBoxW(window,tr(ui_text::tray_warning),L"REmoji",MB_OK|MB_ICONWARNING);break;
        }
        set_tray(!tray_added);settings.tray=tray_added?1:0;save_settings();break;
    case MENU_START:
        if(set_startup(!settings.autostart)){settings.autostart=!settings.autostart;save_settings();}
        else MessageBoxW(window,tr(ui_text::autostart_error),L"REmoji",MB_OK|MB_ICONWARNING);break;
    case MENU_HOTKEY:
        if(!shown)show_picker();
        capture=true;SetFocus(edit);redraw();break;
    case MENU_PASTE:settings.paste=!settings.paste;save_settings();break;
    case MENU_QUICK:settings.quick_select=!settings.quick_select;save_settings();break;
    case MENU_SETTING_FILE:{
        wchar_t path[32768]{};remoji_settings_path(path,32768);
        std::wstring dir(path);auto slash=dir.find_last_of(L"\\/");
        if(slash!=std::wstring::npos){dir.resize(slash);CreateDirectoryW(dir.c_str(),nullptr);ShellExecuteW(window,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);}break;}
    case MENU_ATLAS:change_mode(EmojiMode::Atlas);break;
    case MENU_MONO:change_mode(EmojiMode::Monochrome);break;
    case MENU_DIRECT:change_mode(EmojiMode::Direct);break;
    case MENU_LANG_SYSTEM:
    case MENU_LANG_EN:
    case MENU_LANG_ES:
        settings.language=cmd==MENU_LANG_EN?1:cmd==MENU_LANG_ES?2:0;
        apply_ui_language();save_settings();break;
    case MENU_QUIT:DestroyWindow(window);return;
    default:break;
    }
    if(shown)redraw();
}
void pin_current(){if(result_count){if(!remoji_record(selected,true))++saves_failed;query();}}
bool keyboard(WPARAM vk,bool system){
    if(!shown)return false;
    if(quick.running()){
        if(vk==VK_ESCAPE){hide_picker(true);return true;}
        if(quick_scroll_key(vk)){
            if(quick.phase==quick_select::Phase::Pending&&!quick_chord_down()){
                ++quick_taps;stop_quick(false,false);
            }else{
                // Space is a local gesture control, not a search character.
                advance_quick();return true;
            }
        }else if(quick_related_key(vk)){
            // Do not type a repeated shortcut key into the focused edit box.
            // If a pending tap has already ended, restore normal typing.
            if(quick.phase==quick_select::Phase::Pending&&
                (!physical_key_down(quick_key)||(physical_modifiers()&quick_mods)!=quick_mods)){
                ++quick_taps;stop_quick(false,false);
            }else return true;
        }else stop_quick(false);
    }
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0, shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if(capture){
        if(vk==VK_ESCAPE){capture=false;redraw();return true;}
        if(vk==VK_CONTROL||vk==VK_SHIFT||vk==VK_MENU||vk==VK_LWIN||vk==VK_RWIN)return true;
        UINT mods=(ctrl?MOD_CONTROL:0)|(shift?MOD_SHIFT:0)|
           ((GetKeyState(VK_MENU)&0x8000)?MOD_ALT:0)|
           ((GetKeyState(VK_LWIN)&0x8000)||(GetKeyState(VK_RWIN)&0x8000)?MOD_WIN:0);
        if(!mods){MessageBeep(MB_ICONWARNING);return true;}
        if(register_custom(mods,UINT(vk))){capture=false;save_settings();redraw();}
        else MessageBoxW(window,tr(ui_text::hotkey_error),L"REmoji",MB_ICONWARNING|MB_OK);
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
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:if(rt){RECT r{};GetClientRect(h,&r);if(FAILED(rt->Resize(D2D1::SizeU(std::max<LONG>(1,r.right),std::max<LONG>(1,r.bottom)))))discard_target();}return 0;
    case WM_DPICHANGED:{
        stop_quick(false);view_changed();dpi=HIWORD(wp);auto* r=reinterpret_cast<RECT*>(lp);
        SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);
        if(rt)rt->SetDpi(float(dpi),float(dpi));layout_edit();redraw();return 0;}
    case WM_CTLCOLOREDIT:{
        HDC dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(227,240,230));SetBkColor(dc,RGB(27,34,37));
        return reinterpret_cast<LRESULT>(edit_brush);}
    case WM_COMMAND:if(reinterpret_cast<HWND>(lp)==edit&&HIWORD(wp)==EN_CHANGE&&!changing&&shown&&!capture)query();return 0;
    case WM_HOTKEY:open_from_hotkey(lp);return 0;
    case WM_TIMER:
        if(wp==QUICK_TIMER){if(quick.running()){++quick_ticks;advance_quick();}return 0;}break;
    case WM_SETCURSOR:
        if(shown&&quick.tracking()&&LOWORD(lp)==HTCLIENT){SetCursor(LoadCursorW(nullptr,quick.scrolling?IDC_SIZENS:IDC_CROSS));return TRUE;}
        break;
    case WM_REOPEN:
        stop_quick(false);
        if(!shown)show_picker(false);
        else{SetForegroundWindow(window);SetFocus(edit);}
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE){stop_quick(false);if(shown&&!menu_active&&!capture)hide_picker(false);}
        return 0;
    case WM_LBUTTONDOWN:{
        stop_quick(false);
        float x=GET_X_LPARAM(lp)/scale(),y=GET_Y_LPARAM(lp)/scale();
        if(y<29&&x>WIDTH-100){POINT p{};GetCursorPos(&p);menu(p);return 0;}
        const UINT clicked_tab=tab_item(x,y);
        if(clicked_tab!=quick_select::no_item){set_tab(clicked_tab);SetFocus(edit);return 0;}
        if(!capture&&y>=GRID_TOP&&y<GRID_BOTTOM&&x>=SCROLL_X&&x<SCROLL_X+SCROLL_WIDTH){
            SetFocus(edit);scroll_press(y);return 0;}
        if(!capture&&y>=GRID_TOP&&y<GRID_BOTTOM&&x>=GRID_LEFT&&x<GRID_RIGHT){
            const UINT choice=grid_item(x,y);
            if(choice!=quick_select::no_item){selected=choice;select_item(false);}
            return 0;}
        SetFocus(edit);return 0;}
    case WM_MOUSEMOVE:
        if(scroll_dragging){scroll_drag_to(GET_Y_LPARAM(lp)/scale());return 0;}break;
    case WM_LBUTTONUP:
        if(scroll_dragging){stop_scroll_drag();return 0;}break;
    case WM_CAPTURECHANGED:
        if(scroll_dragging){scroll_dragging=false;redraw();}return 0;
    case WM_CANCELMODE:
        stop_quick(false);stop_scroll_drag();return 0;
    case WM_MOUSEWHEEL:picker_wheel(wp);return 0;
    case WM_CONTEXTMENU:{POINT p{};GetCursorPos(&p);menu(p);return 0;}
    case WM_TRAY:
        if(lp==WM_LBUTTONUP){show_picker();}
        else if(lp==WM_RBUTTONUP){POINT p{};GetCursorPos(&p);menu(p);}return 0;
    case WM_CLOSE:hide_picker(true);return 0;
    case WM_DESTROY:
        stop_quick(false);set_tray(false);UnregisterHotKey(h,HK_CUSTOM);UnregisterHotKey(h,HK_WIN_DOT);UnregisterHotKey(h,HK_EMOJI_KEY);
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
    instance=GetModuleHandleW(nullptr);remoji_init();settings=remoji_get_settings();apply_ui_language();
    if(!init_drawing()){MessageBoxW(nullptr,tr(ui_text::d2d_init_error),L"REmoji",MB_ICONERROR);CloseHandle(singleton);return 2;}
    // Resource 101 contains the same Fluent Flat icon at multiple sizes.
    app_icon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,
        GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),0));
    owns_app_icon=app_icon!=nullptr;
    if(!app_icon)app_icon=LoadIconW(nullptr,IDI_APPLICATION);
    tray_icon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    owns_tray_icon=tray_icon!=nullptr;
    if(!tray_icon)tray_icon=app_icon;
    edit_brush=CreateSolidBrush(RGB(27,34,37));
    taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=wndproc;wc.hInstance=instance;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=app_icon;wc.hIconSm=tray_icon;wc.lpszClassName=CLASS_NAME;
    if(!RegisterClassExW(&wc)){CloseHandle(singleton);return 3;}
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,CLASS_NAME,L"REmoji",WS_POPUP|WS_BORDER|WS_CLIPCHILDREN,
        0,0,int(WIDTH),int(HEIGHT),nullptr,nullptr,instance,nullptr);
    if(!window){CloseHandle(singleton);return 4;}
    edit=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|WS_TABSTOP,
        0,0,0,0,window,reinterpret_cast<HMENU>(1),instance,nullptr);
    if(!edit){DestroyWindow(window);CloseHandle(singleton);return 5;}
    SendMessageW(edit,EM_LIMITTEXT,255,0);
    SendMessageW(edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(tr(ui_text::search)));
    dpi=GetDpiForWindow(window);if(!dpi)dpi=96;layout_edit();
    initial_hotkeys();
    set_tray(settings.tray!=0||(!custom_registered&&!dot_registered&&!emoji_registered));
    if(!tray_added&&!custom_registered&&!dot_registered&&!emoji_registered){
        MessageBoxW(window,tr(ui_text::no_hotkeys),L"REmoji",MB_OK|MB_ICONERROR);DestroyWindow(window);CloseHandle(singleton);return 6;
    }
    init_ms=ms(tick()-init_tick);memory_startup=sample_memory();hide_tick=tick();idle_cpu_start=cpu_now();
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    bool show_now=false;
    if(argv){
        for(int i=1;i<argc;i++){
            if(wcscmp(argv[i],L"--show")==0)show_now=true;
            else if(wcscmp(argv[i],L"--mono")==0)emoji_mode=EmojiMode::Monochrome;
            else if(wcscmp(argv[i],L"--direct-color")==0)emoji_mode=EmojiMode::Direct;
            else if(wcscmp(argv[i],L"--software-target")==0)target_mode=TargetMode::Software;
            else if(wcscmp(argv[i],L"--automatic-target")==0)target_mode=TargetMode::Automatic;
        }
        LocalFree(argv);
    }
    if(show_now)show_picker(false);
    MSG message{};
    BOOL result;
    while((result=GetMessageW(&message,nullptr,0,0))>0){
        if(shown&&(message.hwnd==window||message.hwnd==edit)){
            if(quick.running()){
                if((message.message==WM_KEYUP||message.message==WM_SYSKEYUP)&&(quick_related_key(message.wParam)||quick_scroll_key(message.wParam))){
                    advance_quick();continue;
                }
                if(message.message==WM_MOUSEWHEEL){picker_wheel(message.wParam);continue;}
                // Clicking switches back to the conventional picker,
                // including clicks on the child edit.
                if(message.message==WM_LBUTTONDOWN||message.message==WM_RBUTTONDOWN||
                    message.message==WM_MBUTTONDOWN||message.message==WM_XBUTTONDOWN||
                    message.message==WM_MOUSEHWHEEL)stop_quick(false);
            }
            if((message.message==WM_KEYDOWN||message.message==WM_SYSKEYDOWN)&&
              keyboard(message.wParam,message.message==WM_SYSKEYDOWN))continue;
        }
        TranslateMessage(&message);DispatchMessageW(&message);
    }
    stop_quick(false);discard_target();release(wic_factory);release(small_font);release(regular);release(emoji_font);
    release(kao_font);release(symbol_font);release(title_font);
    release(ui_collection);
    if(font_loader&&dw5)dw5->UnregisterFontFileLoader(font_loader);
    release(font_loader);release(dw5);release(dw);release(d2d);
    if(wic_com_initialized)CoUninitialize();
    UnregisterClassW(CLASS_NAME,instance);
    if(owns_tray_icon)DestroyIcon(tray_icon);
    if(owns_app_icon)DestroyIcon(app_icon);
    if(edit_font)DeleteObject(edit_font);if(gdi_font)RemoveFontMemResourceEx(gdi_font);if(edit_brush)DeleteObject(edit_brush);CloseHandle(singleton);
    return result<0?7:0;
}
