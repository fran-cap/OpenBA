// ============================================================================
// src/ext/map_preview/map_preview_dialog.cpp -- ext.map_preview: the New Game dialog's preview panel
// ============================================================================
// See map_preview_dialog.h. The elements are Dialog/MapPreview.rsc: rowMapPreview (the panel),
// imageMapPreview and textPreviewCaption, and buttonPrevSeed / buttonNextSeed (added to the dialog's seed
// row).
// The picture is made the way the Custom map picker makes a thumbnail (map_picker.cpp): an ImageBuffer, a
// material instance and a one-sprite sheet.
// Standalone code: each failed step is logged as [MapPreview] and leaves the dialog as it was.
// ============================================================================
#include "ui/TextElement.h"
#include "ui/ImageElement.h"
#include "ui/ComboElement.h"
#include "ui/RibbonElement.h"
#include "ui/LayoutElement.h"
#include "ui/TableElement.h"
#include "collection/Collection.h"
#include "ui/NumberEditElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "ui/Sprite.h"
#include "ui/SpriteSheet.h"
#include "video/ImageBuffer.h"
#include "graphics/Material.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "system/String.h"
#include "Game/TerrainGenerator.h"
#include "Dialog/NewGameDialog.h"

#include "ext/map_preview/map_preview_dialog.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "ext/custom_maps/custom_maps.h"
#include "ext/map_preview/map_preview.h"
#include "ext/map_preview/map_preview_gen.h"
#include "ext/registry.h"
#include "ext/resources/text_provider.h"
#include "ext/toolbar/toolbar.h"   // SetTableText: Dialog/ExtensionsStringTable.rsc
#include "ext/phone_menu/size_math.h"   // kTouchSide: a finger-sized button's side

namespace Ext {
namespace MapPreview {

namespace {

constexpr const char* kResource = "Dialog/MapPreview.rsc";
constexpr const char* kRowObject = "Dialog/MapPreview.rsc:rowMapPreview";
// the Load screen's own thumbnail material (map_picker.cpp)
constexpr const char* kMaterial = "Material/UI/UIMaterialNoBlend.rsc";
constexpr int kPictureEdge = 224;
// The picture box before a picture is made: the dark brown-grey of the dialog's own sunken boxes.
constexpr Pixel kEmptyColor = {40, 47, 52, 255};   // blue, green, red, alpha
constexpr int32_t kLeftToRight = 2;   // LayoutHorizontal: the panel starts at the right edge of the table
constexpr int32_t kTopToTop = 1;      // LayoutVertical: its top is the table's top
constexpr int32_t kGapToTable = 8;    // pixels between the two
constexpr int32_t kUsageDefault = 2;
constexpr int32_t kFormatBGRA8  = 5;
constexpr int32_t kLinear       = 1;
constexpr int32_t kClamp        = 1;

// -1: not checked yet; 0: unusable; 1: every object loads
int g_resourceState = -1;

bool ResourceUsable() {
    int& state = g_resourceState;
    if (state >= 0) return state == 1;
    state = 0;
    ::Object::ExternalFactory* const factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) return false;
    const std::string prefix = std::string(kResource) + ":";
    int checked = 0;
    int missing = 0;
    bool sawRoot = false;
    for (int i = 0, n = ::Ext::Resources::TextObjectCount(); i < n; ++i) {
        std::string path;
        if (!::Ext::Resources::TextObjectAt(i, path) || path.compare(0, prefix.size(), prefix) != 0) continue;
        ++checked;
        if (path == prefix + "rowMapPreview") sawRoot = true;
        if (factory->FindOrLoad(System::Filename(path.c_str())) == nullptr) {
            std::fprintf(stderr, "[MapPreview] %s did not load\n", path.c_str());
            ++missing;
        }
    }
    state = (sawRoot && checked > 0 && missing == 0) ? 1 : 0;
    std::fprintf(stderr, "[MapPreview] %d object(s) of %s checked, %d missing: %s\n", checked, kResource,
                 missing, state == 1 ? "the preview panel is added" : "the New Game dialog is left as it is");
    return state == 1;
}

UI::Element* Find(NewGameDialog* dialog, const char* name) {
    return dialog == nullptr ? nullptr : dialog->FindElement(System::String(name)).Get();
}

// A diagnostic line that says the same thing each time the dialog opens is printed once.
std::vector<std::string> g_told;
void TellOnce(const std::string& line) {
    for (const std::string& told : g_told) {
        if (told == line) return;
    }
    g_told.push_back(line);
    std::fprintf(stderr, "[MapPreview] %s\n", line.c_str());
}

// One caption line, a label and a value in the caption table's two columns (the label left-justified, the
// value right-justified, so the figures line up): the key of the label's text in
// Dialog/ExtensionsStringTable.rsc, and the value.
struct Line {
    const char* key;
    std::string value;
};

void SetText(NewGameDialog* dialog, const char* element, const char* key, const std::string& param) {
    UI::Element* e = Find(dialog, element);
    if (e == nullptr || !::Object::IsDerivedFromNullSafe(e, UI::TextElement::TypeId())) return;
    if (key != nullptr) ::Ext::Toolbar::SetTableText(e, key);
    static_cast<UI::TextElement*>(e)->SetParameter(0, System::String(param.c_str()));
}

constexpr int kCaptionLines = 4;
constexpr const char* kLabelNames[kCaptionLines] = {"textPreviewLabel1", "textPreviewLabel2",
    "textPreviewLabel3", "textPreviewLabel4"};
constexpr const char* kValueNames[kCaptionLines] = {"textPreviewValue1", "textPreviewValue2",
    "textPreviewValue3", "textPreviewValue4"};

void SetCaption(NewGameDialog* dialog, const std::vector<Line>& lines) {
    for (int i = 0; i < kCaptionLines && i < static_cast<int>(lines.size()); ++i) {
        const Line& line = lines[static_cast<size_t>(i)];
        SetText(dialog, kLabelNames[i], line.key, std::string());
        SetText(dialog, kValueNames[i], nullptr, line.value);   // the value's text is "@0" in the resource
    }
    // A value is right-justified: its left edge depends on its width. The dialog lays its elements out
    // before this frame's update and draws after it, so a value set here would be drawn once at the old
    // value's left edge (a longer one then pokes out to the right for a frame). Each value is laid out again
    // here, in its cell: the value column's width (the column's empty sizing box) and the value's own row.
    // (The sizing box itself is laid out with no width; the column is its minimum width, and ends where
    // every value ends.)
    const UI::Element* column = Find(dialog, "widthPreviewValues");
    for (int i = 0; i < kCaptionLines; ++i) {
        UI::Element* value = Find(dialog, kValueNames[i]);
        if (column == nullptr || value == nullptr) continue;
        if (value->_layoutRight > 0 && value->_layoutBottom > value->_layoutTop) {
            value->ComputeLayout(value->_layoutRight - column->_minWidth, value->_layoutTop,
                                 value->_layoutRight, value->_layoutBottom);
        }
    }
}

// The picture the panel holds. One at a time: a new one replaces the old after the element points at the new.
struct Held {
    Video::ImageBuffer* image = nullptr;
    Graphics::MaterialInstance* material = nullptr;
    UI::SpriteSheet* sheet = nullptr;
    void Free() {
        if (material != nullptr) delete material;
        if (sheet != nullptr) delete sheet;
        if (image != nullptr) delete image;
        image = nullptr;
        material = nullptr;
        sheet = nullptr;
    }
};
Held g_held;

// The pictures made so far. Kept for the game session: going back to a terrain and size already seen is
// instant.
Cache g_cache;
NewGameDialog* g_panel = nullptr;   // the dialog the panel was added to (null: none open)
Key g_shownKey;                     // the key of the picture in the panel
bool g_shown = false;
Key g_wanted;                       // what the dialog's choices are now
bool g_haveWanted = false;
int64_t g_wantedAtMs = 0;           // when they last changed
Key g_failed;                       // a key the generator could not make (not tried again)
bool g_haveFailed = false;
std::string g_caption;   // every line (key and text), to tell a change
bool g_entryCaptioned = false;   // the caption is a finished picture's facts, not a note or a spinner

// The seed box and the two buttons added beside it, and whether the box has been shortened to make room.
UI::Element* g_fitEdit = nullptr;
UI::Element* g_fitPrev = nullptr;
UI::Element* g_fitNext = nullptr;
bool g_fitDone = false;

// The panel and the box on its left, and the minimum heights they had before the shorter was given the
// taller's height.
UI::Element* g_levelPanel = nullptr;
UI::Element* g_levelTable = nullptr;
int32_t g_levelPanelBase = 0;
int32_t g_levelTableBase = 0;

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// One picture being made on its own thread. The thread owns a share of the job, so it may outlive the dialog
// (the result is then taken, or dropped, whenever a dialog next looks).
struct Job {
    std::mutex mutex;
    std::condition_variable done;
    bool finished = false;
    bool ok = false;
    long long ms = 0;
    Entry entry;
};
std::shared_ptr<Job> g_job;   // main thread only
Key g_jobKey;

void RunJob(const std::shared_ptr<Job>& job, TerrainGenerator* gen, const Key& key,
            const std::string& label, const std::shared_ptr<const ::Ext::CustomMaps::Map>& map) {
    Entry entry;
    entry.key = key;
    entry.label = label;
    bool ok = false;
    const auto t0 = std::chrono::steady_clock::now();
    try {
        std::vector<float> heights;
        int edge = 0;
        if (GenerateHeights(gen, key.size, static_cast<uint32_t>(key.seed < 0 ? 0 : key.seed), map.get(),
                            heights, edge)) {
            entry.pixels = Render(heights, edge, kPictureEdge, kZoomPercent);
            const Shares shares = ComputeShares(heights, edge, kZoomPercent);
            entry.waterPercent = static_cast<int>(shares.water * 100.0f + 0.5f);
            entry.mountainPercent = static_cast<int>(shares.mountain * 100.0f + 0.5f);
            entry.flatPercent = static_cast<int>(shares.flat * 100.0f + 0.5f);
            entry.mountainPercent = 100 - entry.waterPercent - entry.flatPercent;   // so the three add up
            if (entry.mountainPercent < 0) entry.mountainPercent = 0;
            ok = !entry.pixels.empty();
        }
    } catch (...) {
        ok = false;
    }
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - t0).count();
    {
        std::lock_guard<std::mutex> lock(job->mutex);
        job->ok = ok;
        job->ms = ms;
        job->entry = std::move(entry);
        job->finished = true;
    }
    job->done.notify_all();
    SetWorkerBusy(false);   // last: a world build or the exit may go on from here
}

void StartJob(TerrainGenerator* gen, const Key& key) {
    std::shared_ptr<Job> job = std::make_shared<Job>();
    g_job = job;
    g_jobKey = key;
    // A picked custom map's name labels the picture, and the thread gets its own copy of the map (both
    // read here, on the main thread): the dialog's Load and Clear then change the pending slot without
    // waiting for the picture.
    std::string label;
    std::shared_ptr<const ::Ext::CustomMaps::Map> copy;
    const ::Ext::CustomMaps::Map* map = ::Ext::CustomMaps::Pending();
    if (map != nullptr) {
        copy = std::make_shared<const ::Ext::CustomMaps::Map>(*map);
        label = map->name;
        if (label.size() > 16) label = label.substr(0, 15) + "..";
    }
    SetWorkerBusy(true);
    try {
        std::thread(RunJob, job, gen, key, label, copy).detach();
    } catch (...) {
        SetWorkerBusy(false);
        g_job.reset();
        g_failed = key;
        g_haveFailed = true;
        return;
    }
    std::fprintf(stderr, "[MapPreview] terrain %d size %d seed %d%s%s: started\n", key.terrain, key.size,
                 key.seed, key.customMap != 0 ? " custom map " : "", label.c_str());
}

// Takes the finished job's picture into the cache (or notes the key as one that could not be made).
void CollectJob() {
    if (!g_job) return;
    Entry entry;
    bool ok = false;
    long long ms = 0;
    {
        std::lock_guard<std::mutex> lock(g_job->mutex);
        if (!g_job->finished) return;
        ok = g_job->ok;
        ms = g_job->ms;
        entry = std::move(g_job->entry);
    }
    g_job.reset();
    if (ok) {
        std::fprintf(stderr, "[MapPreview] terrain %d size %d seed %d: ready in %lld ms\n", entry.key.terrain,
                     entry.key.size, entry.key.seed, ms);
        g_cache.Put(std::move(entry));
    } else {
        std::fprintf(stderr, "[MapPreview] terrain %d size %d seed %d: no heights\n", g_jobKey.terrain,
                     g_jobKey.size, g_jobKey.seed);
        g_failed = g_jobKey;
        g_haveFailed = true;
    }
}

// Sets the caption when it is not the one showing (the text is rebuilt on every set).
void Caption(NewGameDialog* dialog, const std::vector<Line>& lines) {
    std::string both;
    for (const Line& l : lines) both += std::string(l.key) + "=" + l.value + "|";
    if (both == g_caption) return;
    g_caption = both;
    SetCaption(dialog, lines);
}

// No picture's facts to show: the four labels stay as they are and every value is `value` (a spinner's
// character while a picture is made, a dash when there is none), so nothing in the panel moves.
void CaptionNote(NewGameDialog* dialog, const std::string& value) {
    g_entryCaptioned = false;
    const char* first = (g_haveWanted && g_wanted.customMap != 0) ? "MapPreviewMap" : "MapPreviewSeed";
    Caption(dialog, std::vector<Line>{Line{first, value}, Line{"MapPreviewWater", value},
                                      Line{"MapPreviewMountains", value}, Line{"MapPreviewFlat", value}});
}

Video::ImageBuffer* MakeImage(const std::vector<Pixel>& pixels, int edge) {
    Video::ImageBuffer* image = new Video::ImageBuffer();
    if (image == nullptr) return nullptr;
    Video::ImageBuffer::LevelArray levels;
    levels.SetSize(1);
    Collection::Array<uint8_t>& level = levels[0];
    const size_t bytes = pixels.size() * sizeof(Pixel);
    level.SetSize(static_cast<int>(bytes));
    std::memcpy(level.GetData(), pixels.data(), bytes);
    if (!image->Create(0, kUsageDefault, kFormatBGRA8, 0u, edge, edge, kLinear, kClamp, kClamp, kClamp,
                       &levels)) {
        delete image;
        return nullptr;
    }
    return image;
}

// Puts `pixels` (edge x edge) into the panel's image element; the old picture is freed after.
bool ShowPicture(NewGameDialog* dialog, const std::vector<Pixel>& pixels, int edge) {
    UI::Element* e = Find(dialog, "imageMapPreview");
    if (e == nullptr || !::Object::IsDerivedFromNullSafe(e, UI::ImageElement::TypeId())) return false;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) return false;
    const ::Object::External* materialRes = factory->FindOrLoad(System::Filename(kMaterial));
    if (!::Object::IsDerivedFromNullSafe(materialRes, Graphics::Material::TypeId())) return false;
    Held next;
    next.image = MakeImage(pixels, edge);
    if (next.image == nullptr) return false;
    void* matMem = System::MemoryAllocator::MemAlloc(sizeof(Graphics::MaterialInstance), 8);
    void* sheetMem = System::MemoryAllocator::MemAlloc(sizeof(UI::SpriteSheet), 8);
    if (matMem == nullptr || sheetMem == nullptr) {
        next.Free();
        return false;
    }
    next.material = ::new (matMem) Graphics::MaterialInstance();
    Graphics::Material* const material = static_cast<Graphics::Material*>(
        const_cast<::Object::External*>(materialRes));   // CAST-OK: const_api
    next.material->SetMaterial(Object::ExternalPtr<Graphics::Material>(material));
    next.material->AddTexture(System::String("diffuse"), Object::ExternalPtr<Video::ImageBuffer>(next.image));
    next.material->BuildParameters();
    next.sheet = ::new (sheetMem) UI::SpriteSheet();
    next.sheet->m_materialInstance = next.material;
    next.sheet->m_groupName = System::String("");
    next.sheet->m_textureName = System::String("");
    next.sheet->m_imageWidth = edge;
    next.sheet->m_imageHeight = edge;
    next.sheet->m_padForFiltering = false;
    next.sheet->AddSpriteInfo(System::String(""), System::String(""), 0, 0, edge, edge);
    next.sheet->SetSpriteInfo(0, edge, edge, 0.0f, 0.0f, 1.0f, 1.0f);
    UI::Sprite sprite(Object::ExternalPtr<UI::SpriteSheet>(next.sheet), 0);
    static_cast<UI::ImageElement*>(e)->SetSprite(&sprite);
    g_held.Free();
    g_held = next;
    return true;
}

// The terrain generator the dialog's Terrain box has chosen, or null.
TerrainGenerator* ChosenGenerator(NewGameDialog* dialog, int& terrainIdx) {
    terrainIdx = -1;
    if (dialog->comboTerrain == nullptr || dialog->terrainGeneratorList == nullptr) return nullptr;
    terrainIdx = dialog->comboTerrain->_currentItem;
    void* item = dialog->comboTerrain->GetItemData(terrainIdx);
    ::Object::External* res = dialog->terrainGeneratorList->_resources[reinterpret_cast<intptr_t>(item)];
    if (res == nullptr || !::Object::IsDerivedFromNullSafe(res, TerrainGenerator::TypeId())) return nullptr;
    return static_cast<TerrainGenerator*>(res);
}

// The picked custom map, if any, as a number that changes when the pick does and when the map's content does
// (0: none). A map edited and loaded again under the same name and size is another picture. The hash is made
// once for each change of the pending slot (a map is up to 1024 cells a side), not every frame.
uint64_t CustomMapId() {
    const ::Ext::CustomMaps::Map* map = ::Ext::CustomMaps::Pending();
    if (map == nullptr) return 0;
    static uint64_t madeFor = ~0ull;
    static uint64_t made = 0;
    const uint64_t generation = ::Ext::CustomMaps::PendingGeneration();
    if (generation != madeFor) {
        madeFor = generation;
        ContentHash hash;
        hash.Text(map->name);
        hash.Bytes(&map->mapSize, sizeof(map->mapSize));
        hash.Bytes(map->heights.data(), map->heights.size() * sizeof(int16_t));
        for (const ::Ext::CustomMaps::Path& path : map->paths) {
            const uint32_t count = static_cast<uint32_t>(path.points.size());
            hash.Bytes(&count, sizeof(count));
            hash.Bytes(path.points.data(), path.points.size() * sizeof(::Ext::CustomMaps::PathPoint));
        }
        made = hash.Value();
    }
    return made;
}

// Adds the panel to the dialog. Preferred: beside the table, on its right, as one more item of the dialog's
// layout, so the dialog grows wider and not taller (a mod's New Game dialog is often tall already). When the
// table is not an item of a layout, the panel goes at the end of the ribbon that holds the description box.
void PlacePanel(UI::Element* ribbon, Object::InternalPtr<UI::Element>* row) {
    UI::LayoutElement* layout = nullptr;
    int tableIndex = -1;
    for (UI::Element* n = ribbon; n != nullptr && n->_parent != nullptr; n = n->_parent) {
        UI::Element* up = n->_parent;
        if (!::Object::IsDerivedFromNullSafe(up, UI::LayoutElement::TypeId())) continue;
        UI::LayoutElement* candidate = static_cast<UI::LayoutElement*>(up);
        if (candidate->_childRecords._size == candidate->_children.GetSize()) {
            for (int i = 0; i < candidate->_children.GetSize(); ++i) {
                if (candidate->_children.GetData()[i] == n) tableIndex = i;
            }
            if (tableIndex >= 0) layout = candidate;
        }
        break;
    }
    if (layout == nullptr) {
        TellOnce("the panel goes at the end of the description's ribbon");
        ribbon->AddChild(row);
        return;
    }
    // The record is what the layout keeps for each child, in the same order as its children
    // (LayoutDescription::CreateInstance appends one per item the same way).
    layout->AddChild(row);
    UI::LayoutElement::ChildRecord record = {};
    record.alignX = kLeftToRight;
    record.alignY = kTopToTop;
    record.refX = tableIndex;
    record.refY = tableIndex;
    record.offsetX = kGapToTable;
    ::rtcoll::RtColl_ArraySetSizeFill_180043b40(&layout->_childRecords, layout->_childRecords._size + 1,
                                                &record);
    g_levelPanel = row->Get();
    g_levelTable = layout->_children.GetData()[tableIndex];
    g_levelPanelBase = g_levelPanel->_minHeight;
    g_levelTableBase = g_levelTable->_minHeight;
    TellOnce("the panel is beside the table (item " + std::to_string(tableIndex) + " of the layout)");
}

int32_t NaturalHeight(const UI::Element* e) {
    return e->_layoutHeight + e->_topPad + e->_bottomPad;
}

// The panel's title takes the place and the height of the dialog table's first row (Town Name), so the two
// read as one line: the panel's top pad becomes the pads above that row (the box on the left and what is
// between it and the table), and the title is padded to the row's height with its text in the middle.
// Without the dialog's table (a mod's own layout) the resource's pads stay.
void FitTitle(NewGameDialog* dialog) {
    if (g_levelPanel == nullptr || g_levelTable == nullptr) return;
    UI::Element* found = Find(dialog, "tableNew");
    UI::Element* title = Find(dialog, "textPreviewTitle");
    if (found == nullptr || title == nullptr) return;
    if (!::Object::IsDerivedFromNullSafe(found, UI::TableElement::TypeId())) return;
    UI::TableElement* table = static_cast<UI::TableElement*>(found);
    int32_t above = 0;
    bool inside = false;
    for (UI::Element* n = table; n != nullptr; n = n->_parent) {
        above += n->_topPad;
        if (n == g_levelTable) {
            inside = true;
            break;
        }
    }
    if (!inside || table->_rowCount < 1) return;
    table->ComputeSize();
    title->ComputeSize();
    const int32_t rowHeight = table->_rowSizes._data[0];
    const int32_t spare = rowHeight - title->_layoutHeight;
    if (rowHeight <= 0 || title->_layoutHeight <= 0 || spare < 0) return;
    g_levelPanel->_topPad = above;
    title->_topPad = spare / 2;
    title->_bottomPad = spare - spare / 2;
    title->SetNeedsSizeCalc();
    TellOnce("title: " + std::to_string(above) + " above the first row, row " + std::to_string(rowHeight) +
             " high, text " + std::to_string(title->_layoutHeight));
}

// Every frame: the shorter of the panel and the box on its left takes the taller one's height, so the two
// bottoms are level in any dialog. The heights compared are the natural padded ones (what the layout makes of
// the children, before `_minHeight` floors them), so the fit follows the panel when its captions change (the
// first line is empty until a picture is made) and the box when its description does.
void FitPanelHeight() {
    if (g_levelPanel == nullptr || g_levelTable == nullptr) return;
    if (g_levelPanel->_layoutHeight <= 0 || g_levelTable->_layoutHeight <= 0) return;
    const int32_t panelHeight = NaturalHeight(g_levelPanel);
    const int32_t tableHeight = NaturalHeight(g_levelTable);
    const int32_t panelWant = panelHeight < tableHeight ? tableHeight : g_levelPanelBase;
    const int32_t tableWant = tableHeight < panelHeight ? panelHeight : g_levelTableBase;
    bool changed = false;
    if (g_levelPanel->_minHeight != panelWant) {
        g_levelPanel->_minHeight = panelWant;
        g_levelPanel->SetNeedsSizeCalc();
        changed = true;
    }
    if (g_levelTable->_minHeight != tableWant) {
        g_levelTable->_minHeight = tableWant;
        g_levelTable->SetNeedsSizeCalc();
        changed = true;
    }
    if (!changed) return;   // the line below is built only when a height was set, not every frame
    TellOnce("panel " + std::to_string(panelHeight) + " high, table " + std::to_string(tableHeight) +
             " high: both " + std::to_string(panelHeight > tableHeight ? panelHeight : tableHeight));
}

// The caption of a finished picture, one fact a line: the seed (or the custom map's name), then the shares of
// the part shown. The last three add up to 100 (the mountains include their slopes).
void CaptionEntry(NewGameDialog* dialog, const Entry& entry) {
    std::vector<Line> lines;
    if (entry.key.customMap != 0 && !entry.label.empty()) {
        lines.push_back(Line{"MapPreviewMap", entry.label});
    } else {
        lines.push_back(Line{"MapPreviewSeed", std::to_string(entry.key.seed)});
    }
    lines.push_back(Line{"MapPreviewWater", std::to_string(entry.waterPercent) + "%"});
    lines.push_back(Line{"MapPreviewMountains", std::to_string(entry.mountainPercent) + "%"});
    lines.push_back(Line{"MapPreviewFlat", std::to_string(entry.flatPercent) + "%"});
    Caption(dialog, lines);
    g_entryCaptioned = true;
}

// Puts a finished picture into the panel and captions it.
bool ShowEntry(NewGameDialog* dialog, const Entry& entry) {
    if (!ShowPicture(dialog, entry.pixels, kPictureEdge)) return false;
    CaptionEntry(dialog, entry);
    g_shownKey = entry.key;
    g_shown = true;
    return true;
}

// The key of what the dialog's choices are now; false when the Terrain box has no usable generator.
bool CurrentKey(NewGameDialog* dialog, TerrainGenerator*& gen, Key& key) {
    gen = nullptr;
    if (dialog->editSeed == nullptr || dialog->comboTerrainSize == nullptr) return false;
    int terrainIdx = -1;
    gen = ChosenGenerator(dialog, terrainIdx);
    key.terrain = terrainIdx;
    key.size = dialog->comboTerrainSize->_currentItem;
    key.seed = dialog->editSeed->GetValue();
    key.customMap = CustomMapId();
    key.channel = ::Ext::Ext().river_channel;
    return gen != nullptr;
}

// Adds a Previous or Next seed button to the dialog's seed row (the ribbon that holds the seed box), so the
// two sit beside the box. When the seed box is not in a ribbon they go in the panel instead. True when
// added.
bool AddSeedButton(NewGameDialog* dialog, UI::Element* panelRibbon, const char* object, int32_t id,
                   UI::Element** made) {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* res =
        factory != nullptr ? factory->FindOrLoad(System::Filename(object)) : nullptr;
    if (!::Object::IsDerivedFromNullSafe(res, UI::ElementDescription::TypeId())) return false;
    Object::InternalPtr<UI::Element> button;
    static_cast<const UI::ElementDescription*>(res)->CreateInstance(&button, dialog->_dialog);
    if (button.Get() == nullptr) return false;
    button.Get()->SetElementId(id);
    // With ext.phone_menu on, a text button is only made finger-high (its text is taken to be wide), which
    // left these one-glyph buttons too narrow to hit. They are made a finger-sized square here, the size
    // the row gives the seed row's icon button; a button whose minimum is not its description's is then
    // left alone by that row (phone_menu/touch_size.cpp FitButton).
    if (::Ext::Ext().phone_menu) {
        button.Get()->_minWidth = ::Ext::PhoneMenu::kTouchSide;
        button.Get()->_minHeight = ::Ext::PhoneMenu::kTouchSide;
    }
    if (made != nullptr) *made = button.Get();
    UI::Element* seedRow = dialog->editSeed != nullptr ? dialog->editSeed->_parent : nullptr;
    UI::Element* home =
        ::Object::IsDerivedFromNullSafe(seedRow, UI::RibbonElement::TypeId()) ? seedRow : panelRibbon;
    if (home == nullptr || !::Object::IsDerivedFromNullSafe(home, UI::RibbonElement::TypeId())) return false;
    static_cast<UI::RibbonElement*>(home)->AddItem(&button);
    return home == seedRow;
}

// Shortens the seed box by what the two added buttons take, so the seed row ends where the Town Name row does
// (the table column is as wide as its widest row). Once, on the first frame the buttons have a size.
void FitSeedBox() {
    if (g_fitDone || g_fitEdit == nullptr || g_fitPrev == nullptr || g_fitNext == nullptr) return;
    if (g_fitEdit->_layoutWidth <= 0 || g_fitPrev->_layoutWidth <= 0 || g_fitNext->_layoutWidth <= 0) return;
    g_fitDone = true;
    int32_t spacing = 0;
    if (::Object::IsDerivedFromNullSafe(g_fitEdit->_parent, UI::RibbonElement::TypeId())) {
        spacing = static_cast<UI::RibbonElement*>(g_fitEdit->_parent)->_spacing;
    }
    // A button's width in the row is its content's, or its minimum width when that is more (the two seed
    // buttons share one minimum, so "-" is as wide as "+").
    const int32_t prevWidth =
        g_fitPrev->_layoutWidth > g_fitPrev->_minWidth ? g_fitPrev->_layoutWidth : g_fitPrev->_minWidth;
    const int32_t nextWidth =
        g_fitNext->_layoutWidth > g_fitNext->_minWidth ? g_fitNext->_layoutWidth : g_fitNext->_minWidth;
    const int32_t take = prevWidth + nextWidth + 2 * spacing;
    const int32_t width = g_fitEdit->_layoutWidth - take;
    TellOnce("seed box " + std::to_string(g_fitEdit->_layoutWidth) + " wide, the buttons take " +
             std::to_string(take) + " (" + std::to_string(prevWidth) + " + " +
             std::to_string(nextWidth) + " + 2 x " + std::to_string(spacing) + "): box now " +
             std::to_string(width));
    if (width < 60) return;
    g_fitEdit->_minWidth = width;
    g_fitEdit->SetNeedsSizeCalc();
}

}  // namespace

void NewGamePreviewOpened(NewGameDialog* dialog) {
    g_panel = nullptr;
    g_fitEdit = nullptr;
    g_fitPrev = nullptr;
    g_fitNext = nullptr;
    g_levelPanel = nullptr;
    g_levelTable = nullptr;
    if (dialog == nullptr || !::Ext::Ext().map_preview || !ResourceUsable()) return;
    // A picture from a closed dialog is dropped; the new panel starts empty. The cache and a picture still
    // being made are kept: the next look at the same terrain, size and seed is instant.
    g_held.Free();
    g_shown = false;
    g_haveWanted = false;
    g_haveFailed = false;
    g_caption.clear();
    g_entryCaptioned = false;
    UI::Element* description = Find(dialog, "textDescription");
    UI::Element* ribbon = description != nullptr ? description->_parent : nullptr;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* rowRes =
        factory != nullptr ? factory->FindOrLoad(System::Filename(kRowObject)) : nullptr;
    if (ribbon == nullptr || !::Object::IsDerivedFromNullSafe(rowRes, UI::ElementDescription::TypeId())) {
        TellOnce("no place for the preview panel");
        return;
    }
    Object::InternalPtr<UI::Element> row;
    static_cast<const UI::ElementDescription*>(rowRes)->CreateInstance(&row, dialog->_dialog);
    if (row.Get() == nullptr) {
        TellOnce("the preview panel did not build");
        return;
    }
    UI::Element* panel = row.Get();
    PlacePanel(ribbon, &row);
    g_fitEdit = dialog->editSeed;
    g_fitPrev = nullptr;
    g_fitNext = nullptr;
    g_fitDone = false;
    const bool prev =
        AddSeedButton(dialog, panel, "Dialog/MapPreview.rsc:buttonPrevSeed", kPrevSeedButtonId, &g_fitPrev);
    const bool next =
        AddSeedButton(dialog, panel, "Dialog/MapPreview.rsc:buttonNextSeed", kNextSeedButtonId, &g_fitNext);
    if (!(prev && next)) g_fitDone = true;   // not beside the box: nothing to shorten
    // Size the three now and shorten the box before the first frame is drawn: waiting for the layout showed
    // the dialog too wide for a moment. When a size is still unknown here, the first frame does it
    // (NewGamePreviewUpdate).
    if (!g_fitDone && g_fitPrev != nullptr && g_fitNext != nullptr && g_fitEdit != nullptr) {
        g_fitPrev->ComputeSize();
        g_fitNext->ComputeSize();
        g_fitEdit->ComputeSize();
        FitSeedBox();
    }
    TellOnce(std::string("the seed buttons are ") +
             (prev && next ? "beside the seed box" : "in the panel (the seed box is not in a ribbon)"));
    g_panel = dialog;
    // Dashes, not empty lines: the panel is as high now as it will be with a picture, so the two heights
    // are level from the first frame.
    CaptionNote(dialog, "-");
    // Until the first picture is made the box is a flat color of the dialog's own (the resource's stand-in
    // sprite is plain white, which flashed on a dark dialog).
    ShowPicture(dialog, std::vector<Pixel>(static_cast<size_t>(kPictureEdge) * kPictureEdge, kEmptyColor),
                kPictureEdge);
    // Size the panel and the box now and level them before the first frame is drawn (waiting for the first
    // update showed them different for a frame).
    if (g_levelPanel != nullptr && g_levelTable != nullptr) {
        FitTitle(dialog);
        g_levelPanel->ComputeSize();
        g_levelTable->ComputeSize();
        FitPanelHeight();
    }
}

void NewGamePreviewUpdate(NewGameDialog* dialog) {
    if (dialog == nullptr || dialog != g_panel || !::Ext::Ext().map_preview) return;
    CollectJob();
    FitSeedBox();
    FitPanelHeight();
    TerrainGenerator* gen = nullptr;
    Key key;
    const bool usable = CurrentKey(dialog, gen, key);
    const int64_t now = NowMs();
    if (!g_haveWanted || key != g_wanted) {
        g_wanted = key;
        g_haveWanted = true;
        g_wantedAtMs = now;
    }
    if (g_shown && g_shownKey == g_wanted) {
        // after a spinner, back to its facts (once: not rebuilt every frame the picture shows)
        if (!g_entryCaptioned) {
            if (const Entry* shown = g_cache.Find(g_shownKey)) CaptionEntry(dialog, *shown);
        }
        return;
    }
    if (const Entry* cached = g_cache.Find(g_wanted)) {
        ShowEntry(dialog, *cached);   // seen before: at once, nothing to wait for
        return;
    }
    if (!usable) {
        CaptionNote(dialog, "-");   // no picture can be made for these choices
        return;
    }
    if (g_haveFailed && g_failed == g_wanted) {
        CaptionNote(dialog, "-");
        return;
    }
    if (!Settled(now - g_wantedAtMs)) return;   // still being changed
    if (!g_job) StartJob(gen, g_wanted);
    // A spinner turns in each value's place until the picture is made.
    CaptionNote(dialog, std::string(1, SpinnerChar(now)));
}

// Ok is not handled here and waits for nothing: the world build waits for a picture still being made
// itself, on the loader thread behind the loading screen (WorldGeometry::BuildTerrain, WaitForWorker).
bool NewGamePreviewButton(NewGameDialog* dialog, int32_t id) {
    if (id != kPrevSeedButtonId && id != kNextSeedButtonId) return false;
    if (dialog == nullptr || dialog->editSeed == nullptr) return true;
    if (id == kPrevSeedButtonId) dialog->editSeed->SetValue(PreviousSeed(dialog->editSeed->GetValue()));
    if (id == kNextSeedButtonId) dialog->editSeed->SetValue(NextSeed(dialog->editSeed->GetValue()));
    return true;   // the picture follows the seed box on the next frame
}

}  // namespace MapPreview
}  // namespace Ext
