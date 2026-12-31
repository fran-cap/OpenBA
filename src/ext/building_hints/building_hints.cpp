// ============================================================================
// src/ext/building_hints/building_hints.cpp -- ext.building_hints (see building_hints.h)
// ============================================================================
#include "ext/building_hints/building_hints.h"

#include "ext/building_hints/hint_text.h"
#include "ext/registry.h"
#include "ext/toolbar/toolbar.h"

#include "Component/AttendanceDescription.h"
#include "Component/BuildDescription.h"
#include "Component/ComponentDescription.h"
#include "Component/ConsumeProduceDescription.h"
#include "Component/FishingDescription.h"
#include "Component/ForesterDescription.h"
#include "Component/HappinessDescription.h"
#include "Component/HerbalistDescription.h"
#include "Component/HuntDescription.h"
#include "Component/MarketDescription.h"
#include "Component/RadiusDescription.h"
#include "Component/RawMaterialDescription.h"
#include "Component/ResidenceDescription.h"
#include "Component/StorageDescription.h"
#include "Component/StorageLocationDescription.h"
#include "Component/TradeDescription.h"
#include "Component/WorkDescription.h"
#include "Component/WorkPlaceDescription.h"
#include "Game/Profession.h"
#include "collection/Collection.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/Filename.h"
#include "system/String.h"
#include "ui/Dialog.h"
#include "ui/DialogInstance.h"
#include "ui/Element.h"
#include "ui/ElementDescription.h"
#include "ui/ImageElement.h"
#include "ui/LayoutElement.h"
#include "ui/RibbonElement.h"
#include "ui/Sprite.h"
#include "ui/SpriteSheet.h"
#include "ui/String.h"
#include "ui/TextElement.h"

#include <string>
#include <vector>

namespace Ext {
namespace BuildingHints {

namespace {

constexpr const char* kColumn = "Dialog/BuildingHint.rsc:ribbonBuildingHint";
constexpr const char* kRow = "Dialog/BuildingHint.rsc:ribbonBuildingHintRow";
constexpr const char* kPart = "Dialog/BuildingHint.rsc:ribbonBuildingHintPart";
constexpr const char* kSprites = "Dialog/SpriteSheet.rsc";
constexpr const char* kWoodenHouse = "Template\\WoodHouse.rsc";
constexpr int kRoom = 216;      // the width of a row: the description wraps at 200, the title is often wider
constexpr int kPartGap = 8;     // BuildingHint.rsc: ribbonBuildingHintRow's _cellPad
constexpr int kGoodsSize = 16;   // the costs' icons (Dialog/ToolTipToolBar.rsc)
constexpr int kWorkGap = 6;     // from the last cost to the work

const char* TextOf(const System::String& text) { return text._data != nullptr ? text._data : ""; }

// The text of a key of Dialog/ExtensionsStringTable.rsc. Empty: no such key.
std::string Word(const std::string& key) {
    const UI::String word = Toolbar::OurString(key.c_str());
    if (!word.IsValid()) return std::string();
    const System::String text = word;
    return TextOf(text);
}

template <class T>
bool Has(const ComponentDescription& building) {
    return building.FindDescription<T>() != nullptr;
}

template <class T>
T* FindIn(UI::DialogInstance* hint, const char* name) {
    UI::Element* found = hint->FindElement(System::String(name)).Get();
    return ::Object::IsDerivedFromNullSafe(found, T::TypeId()) ? static_cast<T*>(found) : nullptr;
}

const Profession* JobOf(const ComponentDescription& building) {
    const WorkPlaceDescription* place = building.FindDescription<WorkPlaceDescription>();
    return place != nullptr ? place->_profession0 : nullptr;
}

const ResidenceDescription* WoodenHouse() {
    const ComponentDescription* house = ::Object::ExternalFactory::_singleton->FindOrLoadAs<ComponentDescription>(
        System::Filename(kWoodenHouse));
    return house != nullptr ? house->FindDescription<ResidenceDescription>() : nullptr;
}

// The radius is where these work or whom they serve.
bool WorksInCircle(const ComponentDescription& building) {
    return Has<FishingDescription>(building) || Has<ForesterDescription>(building) ||
           Has<HerbalistDescription>(building) || Has<HuntDescription>(building) || Has<MarketDescription>(building);
}

// The homes in the radius are happier (HappinessComponent::UpdateInfluence). Kind 5 is the mines' and quarries': less.
bool MakesHappy(const ComponentDescription& building) {
    const HappinessDescription* happiness = building.FindDescription<HappinessDescription>();
    return happiness != nullptr && happiness->_happinessType < 5;
}

Facts FactsOf(const ComponentDescription& building) {
    Facts facts;
    // houses and barns have a work entry too, for the builders: only a job makes it a workplace
    const Profession* job = JobOf(building);
    const WorkDescription* work = building.FindDescription<WorkDescription>();
    if (job != nullptr && work != nullptr) {
        const UI::String name(::Object::ExternalPtr<UI::StringTable>(job->stringTable), job->stringName);
        const System::String shown = name.operator System::String();
        facts.job = TextOf(shown);
        facts.workers = work->_defaultWorkers;
        facts.maxWorkers = work->_allowCountChange ? work->_maxWorkerCount : work->_defaultWorkers;
        facts.workersBySize = work->_scaleWorkersWithSize;
    }
    if (const AttendanceDescription* places = building.FindDescription<AttendanceDescription>()) {
        const System::Filename path = job != nullptr ? job->GetPath() : System::Filename();
        const std::string resource = path._data != nullptr ? path._data : "";
        facts.places = places->_maxCitizens;
        facts.teacher = resource.substr(resource.rfind(':') + 1);
    }
    const ResidenceDescription* home = building.FindDescription<ResidenceDescription>();
    if (home != nullptr) {
        facts.families = home->_maxFamilies;
        facts.familySize = home->_maxResidentsPerFamily;
        // a tent is heated on warmer days too, so its fuel does not compare
        const ResidenceDescription* wooden = WoodenHouse();
        if (wooden != nullptr && home->_coldThreshold == wooden->_coldThreshold) {
            facts.fuelTime = home->_heatInterval;
            facts.woodenFuelTime = wooden->_heatInterval;
        }
    }
    // a workshop's own store is what it works with
    const StorageDescription* storage = building.FindDescription<StorageDescription>();
    if (storage != nullptr && !Has<ConsumeProduceDescription>(building) &&
        (home != nullptr || Has<StorageLocationDescription>(building) || Has<MarketDescription>(building) ||
         Has<TradeDescription>(building))) {
        facts.storage = storage->_pickupValue;
        facts.storagePerTile = storage->_flagA;
    }
    if (const RadiusDescription* radius = building.FindDescription<RadiusDescription>()) {
        if (WorksInCircle(building)) {
            facts.radius = radius->_radius;
        } else if (MakesHappy(building)) {
            facts.happyRadius = radius->_radius;
        }
    }
    if (const ConsumeProduceDescription* production = building.FindDescription<ConsumeProduceDescription>()) {
        if (production->_maximumProduction > 0) facts.loads = production->_maximumProduction;
    }
    if (const BuildDescription* build = building.FindDescription<BuildDescription>()) {
        facts.work = build->_workRequired;
    }
    return facts;
}

UI::Sprite SpriteNamed(const char* name) {
    UI::SpriteSheet* sheet =
        ::Object::ExternalFactory::_singleton->FindOrLoadAs<UI::SpriteSheet>(System::Filename(kSprites));
    return UI::Sprite(::Object::ExternalPtr<UI::SpriteSheet>(sheet), System::String(name));
}

UI::Sprite SpriteOf(Icon icon, const ComponentDescription& building) {
    switch (icon) {
        case Icon::Job:
            if (const Profession* job = JobOf(building)) {
                return UI::Sprite(::Object::ExternalPtr<UI::SpriteSheet>(job->spriteSheet), job->stringName);
            }
            break;
        case Icon::Product: {
            const ConsumeProduceDescription* production = building.FindDescription<ConsumeProduceDescription>();
            const ComponentDescription* product =
                production != nullptr && production->_recipeCount == 1 ? production->_recipes[0].product : nullptr;
            const RawMaterialDescription* material =
                product != nullptr ? product->FindDescription<RawMaterialDescription>() : nullptr;
            if (material != nullptr) {
                return UI::Sprite(::Object::ExternalPtr<UI::SpriteSheet>(material->_spriteSheet), material->_nameSmall);
            }
            break;
        }
        case Icon::People: return SpriteNamed("ResidenceTab");
        case Icon::Storage: break;
        case Icon::Radius: return SpriteNamed("ToolCenter");
        case Icon::Firewood: return SpriteNamed("FirewoodSmall");
    }
    return SpriteNamed("StorageTab");
}

// An element of BuildingHint.rsc, null when it is not a T.
template <class T>
T* Make(const char* rsc, const UI::Dialog* window, ::Object::InternalPtr<UI::Element>* out) {
    const ::Object::External* ext = ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename(rsc));
    if (!::Object::IsDerivedFromNullSafe(ext, UI::ElementDescription::TypeId())) return nullptr;
    static_cast<const UI::ElementDescription*>(ext)->CreateInstance(out, window);
    if (::Object::IsDerivedFromNullSafe(out->Get(), T::TypeId())) return static_cast<T*>(out->Get());
    out->DeletePtr();
    return nullptr;
}

// An icon and its words. A goods icon is as large as the ones of the costs, the white signs look as large at less.
bool MakePart(const UI::Dialog* window, const UI::Sprite& icon, bool goods, const std::string& words,
              ::Object::InternalPtr<UI::Element>* out) {
    if (Make<UI::RibbonElement>(kPart, window, out) == nullptr) return false;
    UI::Element* image = out->Get()->FindElement(System::String("imageBuildingHint")).Get();
    UI::Element* text = out->Get()->FindElement(System::String("textBuildingHint")).Get();
    if (!::Object::IsDerivedFromNullSafe(image, UI::ImageElement::TypeId()) ||
        !::Object::IsDerivedFromNullSafe(text, UI::TextElement::TypeId())) {
        out->DeletePtr();
        return false;
    }
    static_cast<UI::ImageElement*>(image)->SetSprite(&icon);
    if (goods) {
        static_cast<UI::ImageElement*>(image)->SetWidthHeight(kGoodsSize, kGoodsSize);
        image->_leftPad = image->_rightPad = image->_topPad = image->_bottomPad = 0;
    }
    static_cast<UI::TextElement*>(text)->SetParameter(0, System::String(words.c_str()));
    return true;
}

int IndexIn(UI::Element* parent, const UI::Element* child) {
    for (int i = 0; i < parent->_children.GetSize(); ++i) {
        if (parent->_children.GetData()[i] == child) return i;
    }
    return -1;
}

// The line's rows under the description, in one column that takes the description's place. What the window's layout
// hangs under the description (the costs) then hangs under the column.
void AddRows(const UI::Dialog* window, UI::Element* text, const ComponentDescription& building, const Facts& facts) {
    UI::Element* holder = text->_parent;
    const int slot = holder != nullptr ? IndexIn(holder, text) : -1;
    if (slot < 0) return;
    std::vector<::Object::InternalPtr<UI::Element>> parts;
    std::vector<int> widths;
    for (const Part& part : PartsOf(facts, Word)) {
        ::Object::InternalPtr<UI::Element> made;
        const bool goods = part.icon == Icon::Product || part.icon == Icon::Firewood;
        if (!MakePart(window, SpriteOf(part.icon, building), goods, part.text, &made)) continue;
        int width = 0;
        int height = 0;
        made->GetPaddedSize(width, height);
        parts.push_back(made);
        widths.push_back(width);
    }
    if (parts.empty()) return;
    ::Object::InternalPtr<UI::Element> made;
    UI::RibbonElement* column = Make<UI::RibbonElement>(kColumn, window, &made);
    if (column == nullptr) {
        for (::Object::InternalPtr<UI::Element>& part : parts) part.DeletePtr();
        return;
    }
    holder->_children.GetData()[slot] = column;
    column->_parent = holder;
    ::Object::InternalPtr<UI::Element> own(text);
    column->AddItem(&own);
    const std::vector<int> rows = RowsOf(widths, kPartGap, kRoom);
    UI::RibbonElement* row = nullptr;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i == 0 || rows[i] != rows[i - 1]) {
            ::Object::InternalPtr<UI::Element> line;
            row = Make<UI::RibbonElement>(kRow, window, &line);
            if (row != nullptr) column->AddItem(&line);
        }
        if (row != nullptr) {
            row->AddItem(&parts[i]);
        } else {
            parts[i].DeletePtr();
        }
    }
    holder->SetNeedsSizeCalc();
}

// The work to build it, behind the last cost. "per unit of length" comes after it: the game counts the work of a road,
// a fence or a bridge that way too.
void AddWork(const UI::Dialog* window, UI::DialogInstance* hint, const ComponentDescription& building,
             const Facts& facts) {
    const std::string words = WorkText(facts, Word);
    const UI::Element* first = FindIn<UI::Element>(hint, "labelBuild0");
    UI::Element* perLength = FindIn<UI::Element>(hint, "labelBuildMulti");
    if (words.empty() || first == nullptr || perLength == nullptr ||
        !::Object::IsDerivedFromNullSafe(perLength->_parent, UI::LayoutElement::TypeId())) {
        return;
    }
    UI::LayoutElement* layout = static_cast<UI::LayoutElement*>(perLength->_parent);
    const int slot = IndexIn(layout, perLength);
    const int firstIndex = IndexIn(layout, first);
    if (firstIndex < 0 || layout->_childRecords._size != layout->_children.GetSize()) return;
    ::Object::InternalPtr<UI::Element> made;
    if (!MakePart(window, SpriteNamed("BuildArea"), true, words, &made)) return;
    // the work takes the place of "per unit of length", which moves to the end and stands beside it
    ::Object::InternalPtr<UI::Element> moved(perLength);
    layout->AddChild(&moved);
    layout->_children.GetData()[slot] = made.Get();
    made->_parent = layout;
    UI::LayoutElement::ChildRecord last = layout->_childRecords._data[slot];
    last.refX = slot;
    last.offsetY -= 1;   // level with the work, whose words stand a little higher than a cost's
    UI::LayoutElement::ChildRecord& record = layout->_childRecords._data[slot];
    record.refY = firstIndex;
    record.offsetX = building.FindDescription<BuildDescription>()->_costCount > 0 ? kWorkGap : 0;
    record.offsetY = 0;
    ::rtcoll::RtColl_ArraySetSizeFill_180043b40(&layout->_childRecords, layout->_childRecords._size + 1, &last);
}

}  // namespace

void Opened(UI::DialogInstance* hint, const ComponentDescription* building) {
    if (!::Ext::Ext().building_hints || hint == nullptr || building == nullptr) return;
    UI::Element* text = FindIn<UI::Element>(hint, "textToolTip");
    if (text == nullptr) return;
    const Facts facts = FactsOf(*building);
    const UI::Dialog* window = hint->_dialog;
    AddRows(window, text, *building, facts);
    AddWork(window, hint, *building, facts);
}

}  // namespace BuildingHints
}  // namespace Ext
